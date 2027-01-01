#include "draughtsview.h"

#include "boardframe.h"
#include "dealseed.h"
#include "draughtshint.h"
#include "draughtsrecord.h"
#include "legibility.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QActionGroup>
#include <QDataStream>
#include <QMessageBox>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadialGradient>
#include <QTimer>
#include <QWheelEvent>
#include <QSettings>
#include <QtConcurrent>

#include <algorithm>

namespace {
constexpr QColor kDarkSquare { 0x6b, 0x46, 0x2c };
constexpr QColor kLightSquare { 0xd9, 0xbe, 0x96 };
constexpr QColor kRedPiece { 0xb5, 0x3a, 0x30 };
constexpr QColor kWhitePiece { 0xef, 0xe9, 0xdd };
constexpr BoardFrame kFrame { 0.12, 10 };
constexpr int kThinkDelayMs = 340;

// A function for the reason scores.h's own key helpers are: nothing is built
// at static-initialisation time, and QStringLiteral's data is static, so the
// copy this returns costs nothing.
QString winsKey() { return QStringLiteral("draughts/wins"); } // untranslated: settings key

// One piece, centred on `centre` in a square `cell` wide. The board and the
// taken pieces beside it both draw with this.
void paintDraught(QPainter& p, QPointF centre, double cell, Piece piece)
{
    const double radius = cell * 0.38;
    const QColor face = belongsTo(piece, Side::Red) ? kRedPiece : kWhitePiece;

    Theme::paintContactShadow(p, centre, radius);

    QRadialGradient g(centre - QPointF(radius * 0.3, radius * 0.35), radius * 1.7);
    g.setColorAt(0.0, face.lighter(135));
    g.setColorAt(1.0, face.darker(130));
    p.setBrush(g);
    p.setPen(QPen(QColor(0, 0, 0, 70), 1));
    p.drawEllipse(centre, radius, radius);

    // A ridge, so a draught reads as a stacked counter.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 0, 0, 45), std::max(1.0, cell * 0.02)));
    p.drawEllipse(centre, radius * 0.78, radius * 0.78);

    if (isKing(piece)) {
        // A crown for a king: a simple gold band and points.
        p.setPen(QPen(Theme::kGold, std::max(1.5, cell * 0.05)));
        const double cr = radius * 0.44;
        QPolygonF crown;
        crown << centre + QPointF(-cr, cr * 0.5) << centre + QPointF(-cr, -cr * 0.3)
              << centre + QPointF(-cr * 0.5, cr * 0.1) << centre + QPointF(0, -cr * 0.7)
              << centre + QPointF(cr * 0.5, cr * 0.1) << centre + QPointF(cr, -cr * 0.3)
              << centre + QPointF(cr, cr * 0.5);
        p.drawPolyline(crown);
    }
}

// Version 2 appends the draw rule's count (GHUB-0169); version 3 appends the
// keyboard cursor (GHUB-0168); version 4 puts the moves so far before that
// cursor (GHUB-0444). Every earlier version still loads, with what it
// lacks left at its default -- Canasta's route, a migration rather than a break
// (docs/standards/versioning-overrides.md § 1).
constexpr quint32 kBlobVersion = 4;
// Longer than any game the draw rule allows: twenty-four captures and the few
// steps each man has, at most eighty plies apart.
constexpr qint32 kMaxSavedMoves = 20000;
// The draw should not arrive as a surprise, so the board counts down the last
// ten moves each.
constexpr int kDrawWarnPlies = kDrawPlies - 20;
}

DraughtsView::DraughtsView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(DraughtsView::minimumSizeHint());
    // GHUB-0168. Without this the board takes no keys at all: HubWindow::openGame
    // already calls setFocus() on every view, and setFocus() does nothing under
    // the default Qt::NoFocus policy.
    setFocusPolicy(Qt::StrongFocus);
    m_turnTimer = new QTimer(this);
    m_turnTimer->setInterval(Theme::kTurnLightTickMs);
    connect(m_turnTimer, &QTimer::timeout, this, &DraughtsView::stepTurnLight);
    bool ok = false;
    const int level = QSettings().value(QStringLiteral("draughts/level")).toInt(&ok);
    if (ok && level >= int(DraughtsLevel::Easy) && level <= int(DraughtsLevel::Hard))
        m_level = DraughtsLevel(level);
    buildActions();
    newGame();
}

void DraughtsView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &DraughtsView::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &DraughtsView::undo);
    m_actions.append(m_undoAction);

    // H, as in the solitaires.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show which move is good: which piece, then where, then why (H)"));
    connect(hint, &QAction::triggered, this, &DraughtsView::showHint);
    m_actions.append(hint);

    m_actions.append(m_side.actions());

    auto* sep = new QAction(this);
    sep->setSeparator(true);
    m_actions.append(sep);

    m_levelGroup = new QActionGroup(this);
    m_levelGroup->setExclusive(true);
    const struct { const char* name; DraughtsLevel level; } kLevels[] = {
        { QT_TRANSLATE_NOOP("DraughtsView", "Easy"), DraughtsLevel::Easy },
        { QT_TRANSLATE_NOOP("DraughtsView", "Medium"), DraughtsLevel::Medium },
        { QT_TRANSLATE_NOOP("DraughtsView", "Hard"), DraughtsLevel::Hard },
    };
    for (const auto& entry : kLevels) {
        auto* a = new QAction(tr(entry.name), this);
        a->setCheckable(true);
        a->setChecked(entry.level == m_level);
        m_levelGroup->addAction(a);
        const DraughtsLevel level = entry.level;
        connect(a, &QAction::triggered, this, [this, level] {
            // A search already running is answering at the old strength.
            const bool wasThinking = m_thinking;
            abandonSearch();
            m_level = level;
            QSettings().setValue(QStringLiteral("draughts/level"), int(level));
            if (wasThinking)
                advance();
        });
        m_actions.append(a);
    }
}

// GHUB-0016. The rules as DraughtsBoard enforces them and the controls as
// pressSquare, keyPressEvent and buildActions take them.
QString DraughtsView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Take all of the computer's pieces, or block them so the computer has "
        "no move left. Either way you win.</p>"

        "<h3>How it plays</h3>"
        "<p>This is draughts as played in England, on a board of 8 by 8 squares. "
        "Only the dark squares are used.</p>"
        "<p>Each side starts with twelve pieces on the three rows nearest to it. "
        "You play Red, at the bottom, and you move first. The computer plays "
        "White.</p>"
        "<p>A plain piece is called a <b>man</b>.</p>"
        "<ul>"
        "<li>A man steps one square on a slant, forward only, onto an empty "
        "square.</li>"
        "<li>To take a piece, jump over it on a slant. The piece must be right "
        "next to yours, and the square just beyond it must be empty. The piece "
        "you jump over leaves the board. A man only jumps forward.</li>"
        "<li>If the piece that jumped can jump again from where it lands, it must "
        "keep going. One move can take several pieces this way.</li>"
        "<li>Taking is not optional. If any of your pieces can take, you must "
        "take. When there is more than one way to take, you choose which. It does "
        "not have to be the one that takes the most.</li>"
        "</ul>"
        "<p>A man that reaches the far side of the board is crowned and becomes a "
        "<b>king</b>. A king moves and jumps like a man, one square at a time, but "
        "backwards as well as forwards. If a man is crowned in the middle of a "
        "run of jumps, the move stops there.</p>"
        "<p>A side that has no move on its turn loses. That happens when all its "
        "pieces are gone, or when every one of them is blocked.</p>"
        "<p>The game is a draw after forty moves each in which no piece is taken "
        "and no man moves, so that only kings have stepped about. A message warns "
        "you as that count gets close.</p>"
        "<p>The computer has three strengths: Easy, Medium and Hard. A stronger "
        "computer thinks further ahead. The game counts how many games you have "
        "won.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Click one of your pieces to pick it up. A dot marks each square it can "
        "finish on.</li>"
        "<li>Beside the board are the pieces each side has taken and a list of "
        "the moves. A move is written with the numbers of the squares it runs "
        "between, which are shown on the board. The newest move is lit. Turn "
        "the mouse wheel over a long list to look back.</li>"
        "<li>Click a dot to make the move. For a run of jumps, click the square "
        "where the run ends. The whole run is played for you.</li>"
        "<li>Sometimes two runs end on the same square but take different pieces. "
        "That square has a ring round it. Click it, and dots then mark the squares "
        "where the runs split. Click the square you want to jump to next.</li>"
        "<li>Click another of your pieces to pick that one up instead. Click "
        "anywhere else to put the piece back down.</li>"
        "<li>If the piece you click cannot move, a message says so, and says when "
        "it is because another piece must take.</li>"
        "<li>The last move is shaded, so you can follow the computer's reply.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>The arrow keys move a frame from square to square. The frame shows "
        "once you press a key, and hides again when you click.</li>"
        "<li>Space or Enter does what a click does on the square inside the "
        "frame.</li>"
        "<li>Escape puts the piece you are holding back down, and drops a choice "
        "between two runs.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li><b>New Game</b> (Ctrl+N) sets the pieces up again.</li>"
        "<li><b>Undo</b> (Ctrl+Z) takes back your last move and the computer's "
        "reply to it.</li>"
        "<li><b>Hint</b> (H) helps a little at a time. The first press shows "
        "which piece to look at, the second where it goes, and the third says "
        "why. Hints are counted and cost nothing.</li>"
        "<li><b>Move Dots</b>, <b>Taken Pieces</b> and <b>Move List</b> turn "
        "each of those on or off. The last two need a window wider than the "
        "board.</li>"
        "<li><b>Easy</b>, <b>Medium</b> and <b>Hard</b> set the computer's "
        "strength. You can change it in the middle of a game.</li>"
        "</ul>");
}

void DraughtsView::newGame()
{
    m_resumed = false;
    abandonSearch();
    clearFlights();
    m_settle.clear();
    m_board.reset();
    m_toMove = Side::Red;
    m_human = Side::Red;
    m_hintsUsed = 0;
    m_selected.reset();
    m_selectedMoves.clear();
    m_choices.clear();
    m_chooseStep = -1;
    m_lastMove.reset();
    m_history.clear();
    m_record.reset();
    m_thinking = false;
    m_finished = false;
    m_winCounted = false;
    m_undoAction->setEnabled(false);
    advance();
}

void DraughtsView::undo()
{
    if (m_history.empty())
        return;
    // Undo works while the engine is thinking; the search is abandoned.
    abandonSearch();
    clearFlights();
    m_settle.clear();
    // Step back to the player's own turn, so one undo takes back the reply too.
    while (!m_history.empty()) {
        const Snapshot s = m_history.back();
        m_history.pop_back();
        m_board = s.board;
        m_toMove = s.toMove;
        m_lastMove = s.lastMove;
        m_record.truncate(s.plies);
        if (m_toMove == m_human)
            break;
    }
    m_selected.reset();
    m_selectedMoves.clear();
    m_choices.clear();
    m_chooseStep = -1;
    m_finished = false;
    m_undoAction->setEnabled(!m_history.empty());
    advance();
}

void DraughtsView::deactivate()
{
    // An answer for a board the hub has left must not move a piece on it.
    m_paused = true;
    m_hint.clear();
    abandonSearch();
    // The cross-fade freezes rather than finishing: deactivate() stops a game
    // where it stands, and both levels stay put until activate() picks them up.
    m_turnFades = false;
    m_turnTimer->stop();
    // A move in the air is a QTimer too (GHUB-0046); it lands rather than
    // freezes.
    clearFlights();
    m_settle.clear();
}

void DraughtsView::activate()
{
    m_paused = false;
    m_turnFades = true;
    if (m_turn.moving())
        m_turnTimer->start();
    // Picks the thinking back up if it was abandoned on the way out.
    if (!m_finished && m_toMove != m_human) {
        abandonSearch();
        advance();
        return;
    }
    refresh();
}

void DraughtsView::advance()
{
    m_hint.clear(); // every change of position comes through here
    m_side.showNewest();
    if (m_board.legalMoves(m_toMove).empty()) {
        // A side with no move has lost — trapped counts the same as wiped out.
        m_finished = true;
        refresh();
        announceResult(other(m_toMove));
        return;
    }
    if (m_board.drawn()) {
        m_finished = true;
        refresh();
        announceResult(std::nullopt);
        return;
    }

    refresh();

    if (m_toMove != m_human) {
        m_thinking = true;
        refresh();
        // Stamped, so a timer posted before an Undo or New Game starts no
        // search when it fires (GHUB-0308).
        const quint64 generation = m_generation;
        QTimer::singleShot(kThinkDelayMs, this, [this, generation] {
            if (generation == m_generation)
                playEngineMove();
        });
    }
}

void DraughtsView::playEngineMove()
{
    // A scheduled search can outlive the position it was scheduled for. New
    // Game, Undo, a level change and activate() all leave a singleShot in
    // flight that abandonSearch() cannot cancel -- and when it fires,
    // startSearch() captures the CURRENT board and the CURRENT generation, so
    // engineMoveReady's generation test passes and the engine plays the human's
    // move. m_thinking is the flag to read: advance() is the only thing that
    // sets it and every abandon path clears it.
    if (m_paused || m_finished || !m_thinking || m_toMove == m_human)
        return;
    startSearch();
}

void DraughtsView::startSearch()
{
    ++m_searchesStarted;
    if (m_search == nullptr) {
        m_search = new QFutureWatcher<SearchResult>(this);
        connect(m_search, &QFutureWatcherBase::finished, this, [this] {
            if (!m_search->isCanceled() && m_search->future().resultCount() > 0)
                engineMoveReady(m_search->result());
        });
    }

    // By value, so the worker cannot reach back into the game.
    const DraughtsBoard position = m_board;
    const Side toMove = m_toMove;
    const DraughtsLevel level = m_level;
    const quint64 generation = m_generation;
    // Drawn here on the main thread, so the order of seeds follows the order
    // searches start in, not the order workers reach them (GHUB-0308).
    const unsigned seed = dealSeed();
    m_search->setFuture(QtConcurrent::run([position, toMove, level, generation, seed] {
        SearchResult result;
        result.generation = generation;
        result.found = chooseDraughtsMove(position, toMove, level, result.move, seed);
        return result;
    }));
}

void DraughtsView::abandonSearch()
{
    ++m_generation;
    m_thinking = false;
}

void DraughtsView::engineMoveReady(const SearchResult& result)
{
    if (result.generation != m_generation)
        return;

    // Defence in depth for the same hazard playEngineMove() guards.
    if (m_finished || m_toMove == m_human)
        return;

    const DraughtsMove move = result.move;
    m_thinking = false;
    if (!result.found) {
        advance();
        return;
    }

    const DraughtsBoard before = m_board;
    m_board.apply(move);
    m_record.add(move);
    launchMove(move, before);
    m_lastMove = move;
    Sound::instance().play(move.isCapture() ? Sound::kDiscFlip : Sound::kDiscPlace);
    m_toMove = other(m_toMove);
    advance();
}

namespace {

// A hint's reason in words. Each sentence says only what reasonFor() checked.
QString reasonSentence(const DraughtsReason& r)
{
    switch (r.why) {
    case DraughtsWhy::None: break;
    case DraughtsWhy::Wins: return DraughtsView::tr("It leaves the computer with no move, so you win.");
    case DraughtsWhy::OnlyMove:
        return r.taken > 0 ? DraughtsView::tr("You must take, and this is the only way to do it.")
                           : DraughtsView::tr("It is the only move you have.");
    case DraughtsWhy::Crowns: return DraughtsView::tr("Your man reaches the far side and becomes a king.");
    case DraughtsWhy::TakesSafe:
        return DraughtsView::tr("You must take. This takes %n, and the computer can take nothing back.", nullptr,
                                r.taken);
    case DraughtsWhy::TakesMost:
        return DraughtsView::tr("You must take. This takes %n, more than any other way.", nullptr, r.taken);
    case DraughtsWhy::Rescues:
        return DraughtsView::tr("The computer was ready to take. After this it can take nothing.");
    case DraughtsWhy::Shot: return DraughtsView::tr("The computer must take, and then you take more back.");
    case DraughtsWhy::EvenSwap: return DraughtsView::tr("The computer must take, and then you can take as many back.");
    case DraughtsWhy::Safe: return DraughtsView::tr("After this the computer can take nothing.");
    case DraughtsWhy::Searched:
        return DraughtsView::tr("Looking a few moves ahead, the computer liked this move best.");
    }
    return {};
}

} // namespace

void DraughtsView::showHint()
{
    clearFlights();
    if (m_finished || m_thinking || m_toMove != m_human)
        return;
    // A fixed seed: asking twice about one position names one move.
    const bool asked = m_hint.press([board = m_board, side = m_human] {
        BoardHint::Answer a;
        DraughtsMove move;
        if (!chooseDraughtsMove(board, side, DraughtsLevel::Hard, move, 1))
            return a;
        const Square to = move.destination();
        const bool king = isKing(board.at(move.from.row, move.from.col));
        a.which = { move.from.col, move.from.row, 1, 1 };
        a.where = { to.col, to.row, 1, 1 };
        a.whichText = king ? tr("Look at the king with the ring round it. Press Hint again to see where it goes.")
                           : tr("Look at the man with the ring round it. Press Hint again to see where it goes.");
        a.whereText = move.isCapture() ? tr("Jump to the second ring. Press Hint again to see why.")
                                       : tr("Move it to the second ring. Press Hint again to see why.");
        a.whyText = reasonSentence(reasonFor(board, side, move));
        return a;
    });
    if (asked) {
        ++m_hintsUsed;
        refresh();
    }
}

void DraughtsView::announceResult(std::optional<Side> winner)
{
    const bool playerWon = winner == m_human;
    // A draw is neither, so it gets no jingle rather than the losing one.
    if (winner)
        Sound::instance().play(playerWon ? Sound::kWin : Sound::kLose);

    int wins = Scores::instance().best(winsKey());
    if (playerWon && !m_winCounted) {
        ++wins;
        Scores::instance().recordHigh(winsKey(), wins);
        m_winCounted = true;
    }

    QMessageBox box(this);
    box.setWindowTitle(tr("Game over"));
    if (winner) {
        box.setText(playerWon ? tr("You win!") : tr("The computer wins."));
        box.setInformativeText(tr("Pieces left — you %1, computer %2.\nGames won: %3.")
                                   .arg(m_board.count(m_human))
                                   .arg(m_board.count(other(m_human)))
                                   .arg(wins));
    } else {
        box.setText(tr("Drawn."));
        box.setInformativeText(
            tr("%n moves each with no capture and no man moved.\nGames won: %1.", nullptr,
               kDrawPlies / 2)
                .arg(wins));
    }
    QAbstractButton* again = box.addButton(tr("Play Again"), QMessageBox::AcceptRole);
    box.addButton(tr("Close"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == again)
        newGame();
}

void DraughtsView::refresh(const QString& message)
{
    // Seat 0 is you, seat 1 the computer; a finished game lights nobody
    // (GHUB-0063 § 4.2).
    m_turn.setSeat(m_finished ? -1 : (m_toMove == m_human ? 0 : 1), m_turnFades);
    if (m_turnFades && m_turn.moving() && !m_turnTimer->isActive())
        m_turnTimer->start();
    update();

    const bool humanTurn = !m_finished && !m_thinking && m_toMove == m_human;
    QString state;
    if (!message.isEmpty())
        state = message;
    else if (m_finished)
        state = m_board.gameOver(m_toMove) ? tr("Game over.") : tr("Drawn.");
    else if (humanTurn)
        state = m_board.legalMoves(m_human).front().isCapture()
            ? tr("Your turn — you must take.")
            : tr("Your turn.");
    else
        state = tr("Computer thinking…");

    if (!m_finished && m_board.pliesWithoutProgress() >= kDrawWarnPlies)
        state = tr("%1  No capture or man moved in %2 of %n moves.", nullptr, kDrawPlies / 2)
                    .arg(state)
                    .arg(m_board.pliesWithoutProgress() / 2);

    // State and the piece counts, but not the win tally: a running total of
    // past games is worth a glance in the status bar and not a line of board.
    m_caption = tr("%1   You %2 — %3 Computer")
                    .arg(state)
                    .arg(m_board.count(m_human))
                    .arg(m_board.count(other(m_human)));
    QString line = tr("%1   You %2 — %3 Computer   Won %4")
                       .arg(state)
                       .arg(m_board.count(m_human))
                       .arg(m_board.count(other(m_human)))
                       .arg(Scores::instance().best(winsKey()));
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
    Q_EMIT statusChanged(line);
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

void DraughtsView::stepTurnLight()
{
    if (!m_turn.step(Theme::kTurnLightTickMs))
        m_turnTimer->stop();
    update();
}

QRectF DraughtsView::frameRect() const
{
    return kFrame.around(QRectF(boardRect()), kBoardSize);
}

QRectF DraughtsView::turnBand(int seat) const
{
    const QRect r = boardRect();
    if (r.width() <= 0)
        return {};
    const QRectF frame = frameRect();
    const double depth = Theme::turnBandDepth(height() - int(captionBand(QRectF(rect()))));
    // Three times the depth, positioned so exactly `depth` of it shows outside
    // the frame and the rest is hidden behind the board. The hidden part is
    // what does the work: it gives the visible arc the gentle curvature of a
    // big light while costing the board only the strip that shows.
    const double wide = depth;
    if (seat == 0)
        return { frame.left() - wide, frame.bottom() - 2 * depth, frame.width() + 2 * wide, depth * 3 };
    return { frame.left() - wide, frame.top() - depth, frame.width() + 2 * wide, depth * 3 };
}

BoardSide::Place DraughtsView::boardPlace() const
{
    // Under the legibility switch the board gives up a strip at the bottom for
    // the caption, and moves up by it, so the sentence never covers a piece.
    const int band = int(captionBand(QRectF(rect())));
    // Room outside the frame, top and bottom, for the two turn bands.
    const int available = std::min(width(), height() - band - 2 * Theme::turnBandDepth(height() - band));
    const int cell = kFrame.largestCell(available, kBoardSize);
    const int side = cell * kBoardSize;
    const QRect natural((width() - side) / 2, (height() - band - side) / 2, side, side);
    return m_side.place(natural, kBoardSize, kFrame.widthFor(cell) + BoardFrame::kMargin, size());
}

std::optional<Square> DraughtsView::squareAt(QPointF pos) const
{
    const QRect r = boardRect();
    if (!r.contains(pos.toPoint()))
        return std::nullopt;
    const double cell = r.width() / double(kBoardSize);
    const int col = int((pos.x() - r.x()) / cell);
    const int row = int((pos.y() - r.y()) / cell);
    if (!DraughtsBoard::inBounds(row, col))
        return std::nullopt;
    return Square { row, col };
}

std::vector<DraughtsMove> DraughtsView::movesFrom(Square s) const
{
    std::vector<DraughtsMove> out;
    for (const DraughtsMove& m : m_board.legalMoves(m_human))
        if (m.from == s)
            out.push_back(m);
    return out;
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void DraughtsView::paintEvent(QPaintEvent* event)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), palette().window());

    const BoardSide::Place place = boardPlace();
    const QRect r = place.board;
    if (r.width() <= 0)
        return;

    // Whose turn it is, before the board goes over it. The leaving light is
    // painted first so the arriving one sits on top where they meet.
    const TurnLight lit = m_turn.value();
    const bool legible = Legibility::instance().enabled();
    if (lit.leavingSeat >= 0)
        Theme::paintTurnLight(p, turnBand(lit.leavingSeat), lit.leavingLevel, legible);
    if (lit.seat >= 0)
        Theme::paintTurnLight(p, turnBand(lit.seat), lit.level, legible);

    const double cell = r.width() / double(kBoardSize);

    const int rim = kFrame.widthFor(cell);
    Theme::paintWoodFrame(p, r, rim, 7);

    for (int row = 0; row < kBoardSize; ++row) {
        for (int col = 0; col < kBoardSize; ++col) {
            const QRectF square(r.x() + col * cell, r.y() + row * cell, cell, cell);
            p.fillRect(square, DraughtsBoard::isPlayable(row, col) ? kDarkSquare : kLightSquare);
        }
    }

    // The move just played, so the computer's reply is easy to follow.
    if (m_lastMove) {
        // 60 is a hint you can look past, which is the wrong thing to be for the
        // player the switch is for.
        p.setBrush(QColor(0xff, 0xd5, 0x4f, Legibility::instance().enabled() ? 150 : 60));
        p.setPen(Qt::NoPen);
        for (const Square& s : { m_lastMove->from, m_lastMove->destination() })
            p.drawRect(QRectF(r.x() + s.col * cell, r.y() + s.row * cell, cell, cell));
    }

    // The move list names a square by its number, so the squares carry theirs
    // while it is on show: in the corner, where no piece reaches.
    if (m_side.moves() && !place.column.isEmpty()) {
        QFont numbers = font();
        numbers.setBold(true);
        numbers.setPixelSize(std::max(8, int(cell * (legible ? 0.24 : 0.20))));
        p.setFont(numbers);
        p.setPen(QColor(0xff, 0xf3, 0xdc, 220));
        for (int row = 0; row < kBoardSize; ++row)
            for (int col = 0; col < kBoardSize; ++col)
                if (DraughtsBoard::isPlayable(row, col))
                    p.drawText(QRectF(r.x() + (col + 0.03) * cell, r.y() + row * cell, cell, cell),
                               Qt::AlignLeft | Qt::AlignTop | Qt::TextDontClip,
                               QString::number(draughtsSquareNumber({ row, col })));
    }

    // Where the selected piece can go.
    const auto centreOf = [&](const Square& sq) {
        return QPointF(r.x() + (sq.col + 0.5) * cell, r.y() + (sq.row + 0.5) * cell);
    };
    p.setPen(Qt::NoPen);
    if (m_chooseStep >= 0) {
        // A route is being chosen, so the dots move to the squares the
        // candidates part company at. The destination is the same either way,
        // which is exactly why marking it again would say nothing.
        for (const DraughtsMove& m : m_choices) {
            if (std::size_t(m_chooseStep) >= m.steps.size())
                continue;
            p.setBrush(QColor(0xff, 0xd5, 0x4f, 200));
            p.drawEllipse(centreOf(m.steps[std::size_t(m_chooseStep)]), cell * 0.20, cell * 0.20);
        }
    } else if (m_side.dots()) {
        for (const DraughtsMove& m : m_selectedMoves) {
            const Square d = m.destination();
            p.setBrush(QColor(0x66, 0xe0, 0x8a, m.isCapture() ? 150 : 110));
            p.drawEllipse(centreOf(d), cell * 0.16, cell * 0.16);

            // More than one chain finishes here, taking different pieces.
            // English draughts lets you play either, so the square is ringed:
            // the choice is visible BEFORE it is made rather than discovered
            // afterwards by counting what went missing.
            const auto ways = std::count_if(
                m_selectedMoves.begin(), m_selectedMoves.end(),
                [&](const DraughtsMove& other) { return other.destination() == d; });
            if (ways > 1) {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(0xff, 0xd5, 0x4f), std::max(2.0, cell * 0.05)));
                p.drawEllipse(centreOf(d), cell * 0.26, cell * 0.26);
                p.setPen(Qt::NoPen);
            }
        }
    }

    if (m_selected) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0xff, 0xd5, 0x4f), std::max(2.0, cell * 0.06)));
        p.drawRect(QRectF(r.x() + m_selected->col * cell, r.y() + m_selected->row * cell,
                          cell, cell));
    }

    const auto paintPieceAt = [&](QPointF centre, Piece piece, double scale = 1.0) {
        paintDraught(p, centre, cell * scale, piece);
    };
    const auto centreAt = [&](QPointF square) {
        return QPointF(r.x() + (square.x() + 0.5) * cell, r.y() + (square.y() + 0.5) * cell);
    };
    const auto arriving = [this](int row, int col) {
        return std::any_of(m_flights.begin(), m_flights.end(), [&](const cardflight::Flight& f) {
            return f.destination == row * kBoardSize + col;
        });
    };

    for (int row = 0; row < kBoardSize; ++row) {
        for (int col = 0; col < kBoardSize; ++col) {
            const Piece piece = m_board.at(row, col);
            if (piece != Piece::Empty && !arriving(row, col))
                paintPieceAt(centreAt(QPointF(col, row)), piece, m_settle.scaleAt(row * kBoardSize + col));
        }
    }
    // The men a jump took, until the jumper has passed over each.
    const int stillShown = takenPiecesShown();
    for (int i = int(m_taken.size()) - stillShown; i < int(m_taken.size()); ++i) {
        const Square s = m_taken[std::size_t(i)].first;
        paintPieceAt(centreAt(QPointF(s.col, s.row)), m_taken[std::size_t(i)].second);
    }
    // Over the board, the one leg under way.
    for (const cardflight::Flight& f : m_flights) {
        if (f.delay > f.appearsWithin)
            continue;
        const Square end { f.destination / kBoardSize, f.destination % kBoardSize };
        paintPieceAt(centreAt(cardflight::positionOf(f)), m_board.at(end.row, end.col));
    }

    m_settle.paintGlints(p);

    m_hint.paintRings(p, QRectF(r), QSize(kBoardSize, kBoardSize), legible);

    // The keyboard cursor, over the pieces: it says where the next Space lands,
    // so nothing may sit on top of it.
    // Only once the keys are in use (GHUB-0219).
    if (keyboardCursorShown() && !m_hint.hidesCursor())
        Theme::paintCellCursor(p, QRectF(r.x() + m_cursorCol * cell, r.y() + m_cursorRow * cell,
                                         cell, cell),
                               Legibility::instance().enabled());

    paintStatusCaption(p, QRectF(rect()));

    const QRectF surface(0, 0, width(), height() - captionBand(QRectF(rect())));
    const QRectF frame = frameRect();
    std::vector<QRectF> free = BoardHint::besideBoard(frame, surface);
    if (!place.column.isEmpty()) {
        // The hint's words go at the foot of the column.
        const bool hinting = m_hint.step() != BoardHint::Step::Off;
        if (hinting || event->rect().intersects(place.column.toAlignedRect()))
            free = { m_side.paint(p, place.column, cell, sideContent(), font(), legible, hinting) };
    }
    std::vector<int> worth;
    if (!m_hint.sentence().isEmpty())
        for (int i = 0; i < kBoardSize * kBoardSize; ++i)
            worth.push_back(m_board.at(i / kBoardSize, i % kBoardSize) == Piece::Empty ? 0 : 1);
    m_hint.paintSentence(p, free, QRectF(r), QSize(kBoardSize, kBoardSize), surface, legible, worth);
}

namespace {

// The first step at which a set of routes parts company. Two chains that finish
// on the same square must differ somewhere earlier, and THAT square is what the
// player is actually choosing between -- not the destination, which is the same
// either way. Returns -1 when there is nothing to choose.
int firstDivergingStep(const std::vector<DraughtsMove>& moves)
{
    if (moves.size() < 2)
        return -1;
    std::size_t longest = 0;
    for (const DraughtsMove& m : moves)
        longest = std::max(longest, m.steps.size());

    for (std::size_t i = 0; i < longest; ++i) {
        bool seen = false;
        Square first {};
        for (const DraughtsMove& m : moves) {
            if (i >= m.steps.size())
                return int(i);   // one route stops here and another goes on
            if (!seen) {
                first = m.steps[i];
                seen = true;
            } else if (!(m.steps[i] == first)) {
                return int(i);
            }
        }
    }
    return -1;
}

} // namespace

void DraughtsView::playMove(const DraughtsMove& m)
{
    m_history.push_back({ m_board, m_toMove, m_lastMove, m_record.moves().size() });
    m_undoAction->setEnabled(true);
    const DraughtsBoard before = m_board;
    m_board.apply(m);
    m_record.add(m);
    launchMove(m, before);
    m_lastMove = m;
    Sound::instance().play(m.isCapture() ? Sound::kDiscFlip : Sound::kDiscPlace);
    m_selected.reset();
    m_selectedMoves.clear();
    m_choices.clear();
    m_chooseStep = -1;
    m_toMove = other(m_toMove);
    advance();
}

void DraughtsView::launchMove(const DraughtsMove& m, const DraughtsBoard& before)
{
    // A reply played before the last move landed: that one lands now.
    clearFlights();

    const Square end = m.destination();
    Square from = m.from;
    for (std::size_t i = 0; i < m.steps.size(); ++i) {
        cardflight::Flight f;
        f.from = QPointF(from.col, from.row);
        f.to = QPointF(m.steps[i].col, m.steps[i].row);
        f.speed = 2.2;
        // Each leg sets off as the one before it lands, and is not drawn
        // until then, so the piece is never on screen twice.
        f.delay = double(i) / f.speed;
        f.appearsWithin = 0.0;
        f.destination = end.row * kBoardSize + end.col;
        m_flights.push_back(f);
        from = m.steps[i];
    }
    m_legs = int(m_flights.size());
    for (const Square& s : m.captured)
        m_taken.emplace_back(s, before.at(s.row, s.col));

    // The piece settles as it lands, and glints when yours took something or
    // was crowned.
    const int home = end.row * kBoardSize + end.col;
    m_settle.hurry();
    m_settle.drop(m.from.row * kBoardSize + m.from.col);
    m_settle.drop(home);
    if (!m_flights.empty()) {
        const double arrives = double(m_legs) / m_flights.front().speed;
        const Piece mover = before.at(m.from.row, m.from.col);
        m_settle.land(home, arrives);
        if (belongsTo(mover, m_human) && (m.isCapture() || mover != m_board.at(end.row, end.col)))
            m_settle.glint(home, arrives);
    }

    if (m_flightTimer == nullptr) {
        m_flightTimer = new QTimer(this);
        // 16ms is the frame budget the bench in gameshub_uitest measures.
        m_flightTimer->setInterval(cardflight::kFrameMs);
        connect(m_flightTimer, &QTimer::timeout, this, [this] {
            if (!cardflight::advance(m_flights, cardflight::kFrameSeconds))
                clearFlights();
            update();
        });
    }
    if (!m_flights.empty())
        m_flightTimer->start();
}

void DraughtsView::clearFlights()
{
    m_flights.clear();
    m_taken.clear();
    m_legs = 0;
    if (m_flightTimer != nullptr)
        m_flightTimer->stop();
    update();
}

int DraughtsView::takenPiecesShown() const
{
    // A jumped piece goes as the leg that jumps it lands.
    const int landed = m_legs - int(m_flights.size());
    return std::max(0, int(m_taken.size()) - landed);
}

BoardSide::Content DraughtsView::sideContent() const
{
    BoardSide::Content content;
    for (const Side lost : { Side::Red, Side::White }) {
        const DraughtsRecord::Taken taken = m_record.lostBy(lost);
        std::vector<BoardSide::Pile>& piles = lost == m_human ? content.byComputer : content.byYou;
        const auto add = [&piles](Piece piece, int count) {
            if (count > 0)
                piles.push_back({ [piece](QPainter& p, const QRectF& box) {
                                     paintDraught(p, box.center(), box.width(), piece);
                                 },
                                  count });
        };
        add(lost == Side::Red ? Piece::RedKing : Piece::WhiteKing, taken.kings);
        add(lost == Side::Red ? Piece::RedMan : Piece::WhiteMan, taken.men);
    }
    content.tray = kDarkSquare;
    content.plies = int(m_record.moves().size());
    content.secondFirst = m_record.first() == Side::White;
    content.fromTheStart = m_record.fromTheOpening();
    content.move = [this](int ply) {
        return QString::fromStdString(draughtsNotation(m_record.moves()[std::size_t(ply)]));
    };
    content.widestMove = QStringLiteral("22x15"); // untranslated: draughts notation
    return content;
}

void DraughtsView::sideChanged()
{
    refresh(m_side.wanted() && boardPlace().column.isEmpty()
                ? tr("There is no room beside the board. Make the window wider to see it.")
                : QString());
}

void DraughtsView::wheelEvent(QWheelEvent* event)
{
    if (!m_side.scroll(*event, boardPlace().column, int(m_record.moves().size()), m_record.first() == Side::White))
        GameView::wheelEvent(event);
}

void DraughtsView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;

    const std::optional<Square> clicked = squareAt(event->position());
    if (!clicked) {
        clearSelection();
        return;
    }

    // The cursor follows the mouse, so the two ways of playing never disagree
    // about where you are on the board.
    m_cursorRow = clicked->row;
    m_cursorCol = clicked->col;
    update();
    pressSquare(*clicked);
}

void DraughtsView::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Left:  m_cursorCol = std::max(0, m_cursorCol - 1); break;
    case Qt::Key_Right: m_cursorCol = std::min(kBoardSize - 1, m_cursorCol + 1); break;
    case Qt::Key_Up:    m_cursorRow = std::max(0, m_cursorRow - 1); break;
    case Qt::Key_Down:  m_cursorRow = std::min(kBoardSize - 1, m_cursorRow + 1); break;
    case Qt::Key_H:
        showHint();
        return;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        pressSquare(Square { m_cursorRow, m_cursorCol });
        return;
    case Qt::Key_Escape:
        // Putting a lifted piece back down, and abandoning a route being
        // chosen. The mouse does this by clicking elsewhere; a player who has
        // moved the cursor onto a destination and changed their mind should not
        // have to hunt for a square that means "no".
        clearSelection();
        return;
    default:
        GameView::keyPressEvent(event);
        return;
    }
    m_hint.cursorMoved();
    update();
}

void DraughtsView::pressSquare(Square pressed)
{
    // First, and whoever's turn it is: the piece arriving here is hidden until
    // it lands, and must not be lifted unseen.
    clearFlights();
    if (m_finished || m_thinking || m_toMove != m_human)
        return;

    // Already being asked which route: the dots are on the squares the
    // candidates part company at, so a click on one of them narrows the choice
    // and plays it as soon as only one is left.
    if (m_chooseStep >= 0) {
        std::vector<DraughtsMove> still;
        for (const DraughtsMove& m : m_choices) {
            if (std::size_t(m_chooseStep) < m.steps.size()
                && m.steps[std::size_t(m_chooseStep)] == pressed)
                still.push_back(m);
        }
        if (still.size() > 1) {
            m_choices = std::move(still);
            m_chooseStep = firstDivergingStep(m_choices);
            refresh(tr("Still more than one way — click the next square to jump to."));
            return;
        }
        if (still.size() == 1) {
            playMove(still.front());
            return;
        }
        // A click anywhere else abandons the choice and is handled below as an
        // ordinary click, rather than being swallowed.
        m_choices.clear();
        m_chooseStep = -1;
    }

    // Clicking a highlighted destination plays that move -- unless more than one
    // chain ends there, in which case the board asks which rather than guessing.
    if (m_selected) {
        std::vector<DraughtsMove> ending;
        for (const DraughtsMove& m : m_selectedMoves)
            if (m.destination() == pressed)
                ending.push_back(m);

        if (ending.size() > 1) {
            m_choices = std::move(ending);
            m_chooseStep = firstDivergingStep(m_choices);
            refresh(tr("Two ways to take that — click the square you want to "
                       "jump to first."));
            return;
        }
        if (ending.size() == 1) {
            playMove(ending.front());
            return;
        }
    }

    // Otherwise select one of the player's own pieces that has a move.
    if (belongsTo(m_board.at(pressed.row, pressed.col), m_human)) {
        std::vector<DraughtsMove> moves = movesFrom(pressed);
        if (moves.empty()) {
            refresh(m_board.legalMoves(m_human).front().isCapture()
                        ? tr("A capture is available — you must take it.")
                        : tr("That piece has no move."));
            return;
        }
        m_selected = pressed;
        m_selectedMoves = std::move(moves);
        refresh();
        return;
    }

    clearSelection();
}

void DraughtsView::clearSelection()
{
    m_selected.reset();
    m_selectedMoves.clear();
    m_choices.clear();
    m_chooseStep = -1;
    refresh();
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

// The board, as in Reversi, with the moves that led to it beside it for the
// move list (version 4). The board is what is believed: a save from before the
// moves were kept has only that, so DraughtsBoard::restore() stands in for a
// rules check on the way back in and advance() puts the game back in motion.
// The undo history is not saved; a resumed game starts a fresh
// one. The last move is, because the board marks where it went and losing that
// mark is the difference between coming back to a game and coming back to a
// puzzle.
QByteArray DraughtsView::saveState() const
{
    // Nothing worth coming back to: a finished game, or one nobody has moved in.
    // An empty state also clears whatever was stored before.
    if (m_finished || (m_history.empty() && !m_resumed))
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << kBlobVersion << qint8(m_toMove) << qint8(m_human) << qint8(m_level);

    const auto writeSquare = [&out](const Square& s) { out << qint8(s.row) << qint8(s.col); };
    out << qint8(m_lastMove ? 1 : 0);
    if (m_lastMove) {
        writeSquare(m_lastMove->from);
        out << quint8(m_lastMove->steps.size());
        for (const Square& s : m_lastMove->steps)
            writeSquare(s);
        out << quint8(m_lastMove->captured.size());
        for (const Square& s : m_lastMove->captured)
            writeSquare(s);
    }

    for (Piece p : m_board.cells())
        out << qint8(p);
    // Version 2's tail.
    out << qint8(m_board.pliesWithoutProgress());
    // Version 4: the position the record starts from, and the moves since.
    out << qint8(m_record.first());
    for (Piece p : m_record.start().cells())
        out << qint8(p);
    out << qint32(m_record.moves().size());
    for (const DraughtsMove& m : m_record.moves()) {
        writeSquare(m.from);
        out << quint8(m.steps.size());
        for (const Square& s : m.steps)
            writeSquare(s);
        out << quint8(m.captured.size());
        for (const Square& s : m.captured)
            writeSquare(s);
    }
    out << qint8(m_cursorRow) << qint8(m_cursorCol);
    return blob;
}

bool DraughtsView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint8 toMove = 0;
    qint8 human = 0;
    qint8 level = 0;
    in >> version >> toMove >> human >> level;
    if (version < 1 || version > kBlobVersion || in.status() != QDataStream::Ok)
        return false;
    if (toMove < qint8(Side::Red) || toMove > qint8(Side::White))
        return false;
    if (human < qint8(Side::Red) || human > qint8(Side::White))
        return false;
    if (level < qint8(DraughtsLevel::Easy) || level > qint8(DraughtsLevel::Hard))
        return false;

    const auto readSquare = [&in](Square& s) {
        qint8 row = 0;
        qint8 col = 0;
        in >> row >> col;
        s = Square { row, col };
        return DraughtsBoard::inBounds(row, col);
    };
    // A jump chain cannot be longer than the men it takes, so twelve bounds
    // both lists and stops a nonsense length reserving nonsense memory.
    const auto readSquares = [&](std::vector<Square>& out, int least) {
        quint8 count = 0;
        in >> count;
        if (count < least || count > 12)
            return false;
        out.resize(count);
        for (Square& s : out)
            if (!readSquare(s))
                return false;
        return true;
    };

    std::optional<DraughtsMove> lastMove;
    qint8 hasLast = 0;
    in >> hasLast;
    if (hasLast != 0 && hasLast != 1)
        return false;
    if (hasLast == 1) {
        DraughtsMove move;
        if (!readSquare(move.from) || !readSquares(move.steps, 1)
            || !readSquares(move.captured, 0))
            return false;
        lastMove = move;
    }

    std::vector<Piece> cells(kBoardCells);
    for (Piece& p : cells) {
        qint8 value = 0;
        in >> value;
        p = Piece(value);
    }
    // Version 1 predates the draw rule, so its count starts at nought.
    qint8 sinceProgress = 0;
    if (version >= 2)
        in >> sinceProgress;

    // The moves so far, where the save carries them.
    qint8 recordFirst = 0;
    std::vector<Piece> recordStart(kBoardCells);
    std::vector<DraughtsMove> recordMoves;
    if (version >= 4) {
        in >> recordFirst;
        for (Piece& p : recordStart) {
            qint8 value = 0;
            in >> value;
            p = Piece(value);
        }
        qint32 count = 0;
        in >> count;
        if (in.status() != QDataStream::Ok || count < 0 || count > kMaxSavedMoves)
            return false;
        for (qint32 i = 0; i < count; ++i) {
            DraughtsMove move;
            if (!readSquare(move.from) || !readSquares(move.steps, 1) || !readSquares(move.captured, 0))
                return false;
            recordMoves.push_back(std::move(move));
        }
    }

    // The cursor, where the save carries one. A version 1 or 2 blob has
    // nothing here and is still a clean read.
    qint8 cursorRow = -1;
    qint8 cursorCol = -1;
    if (version >= 3) {
        in >> cursorRow >> cursorCol;
        if (in.status() != QDataStream::Ok || !DraughtsBoard::inBounds(cursorRow, cursorCol))
            return false;
    }
    if (in.status() != QDataStream::Ok)
        return false;

    // Read into a board of its own, so a blob that turns out to be nonsense
    // leaves the game already on screen alone.
    DraughtsBoard board;
    if (!board.restore(cells, sinceProgress))
        return false;
    // A side with no move has lost, which is a finished game rather than a
    // saved one.
    if (board.gameOver(Side(toMove)))
        return false;

    // Moves that do not lead to this board are not this game's. The board has
    // passed its own check, so the game goes on without them, as one saved
    // before version 4 does.
    DraughtsRecord record;
    DraughtsBoard recordBoard;
    const bool sideKnown = recordFirst == qint8(Side::Red) || recordFirst == qint8(Side::White);
    if (version >= 4 && sideKnown && recordBoard.restore(recordStart)) {
        record.startFrom(recordBoard, Side(recordFirst));
        for (const DraughtsMove& m : recordMoves)
            record.add(m);
    }
    if (version < 4 || !record.leadsTo(board, Side(toMove)))
        record.startFrom(board, Side(toMove));
    m_record = record;

    m_board = board;
    m_toMove = Side(toMove);
    m_human = Side(human);
    m_hintsUsed = 0;
    abandonSearch();
    clearFlights();
    m_settle.clear();
    m_level = DraughtsLevel(level);
    m_selected.reset();
    m_selectedMoves.clear();
    m_choices.clear();
    m_chooseStep = -1;
    m_lastMove = lastMove;
    m_history.clear();
    m_thinking = false;
    m_finished = false;
    m_winCounted = false;
    if (cursorRow >= 0) {
        m_cursorRow = cursorRow;
        m_cursorCol = cursorCol;
    }
    m_resumed = true;
    m_undoAction->setEnabled(false);
    if (m_levelGroup != nullptr)
        m_levelGroup->actions().at(level)->setChecked(true);
    advance();
    return true;
}
