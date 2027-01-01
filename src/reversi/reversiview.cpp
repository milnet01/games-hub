#include "reversiview.h"

#include "boardframe.h"
#include "dealseed.h"
#include "legibility.h"
#include "reversihint.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QActionGroup>
#include <QCoreApplication>
#include <QDataStream>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QTimer>
#include <QSettings>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace {
constexpr QColor kGrid { 0x0d, 0x3d, 0x27 };
constexpr QColor kBlackDisc { 0x22, 0x24, 0x26 };
constexpr QColor kWhiteDisc { 0xf4, 0xf3, 0xee };

constexpr BoardFrame kFrame { 0.12, 10 };
// More discs turned than this and the move is a good one: it sounds, and
// yours glint.
constexpr int kFewFlips = 2;

// Blob version 2 adds the keyboard cursor (GHUB-0168). A version 1 save still
// restores and leaves the cursor where a fresh game puts it -- the corpus in
// tests/saves/ is version 1, and this is what keeps it readable.
constexpr quint32 kBlobVersion = 2;

// A short pause before the computer answers — an instant reply feels jarring.
constexpr int kThinkDelayMs = 320;

QString playerName(Player p)
{
    return p == Player::Black ? QCoreApplication::translate("ReversiView", "Black")
                              : QCoreApplication::translate("ReversiView", "White");
}
}

ReversiView::ReversiView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(ReversiView::minimumSizeHint());
    // GHUB-0168. Without this the board takes no keys at all: HubWindow::openGame
    // already calls setFocus() on every view, and setFocus() does nothing under
    // the default Qt::NoFocus policy.
    setFocusPolicy(Qt::StrongFocus);
    m_turnTimer = new QTimer(this);
    m_turnTimer->setInterval(Theme::kTurnLightTickMs);
    connect(m_turnTimer, &QTimer::timeout, this, &ReversiView::stepTurnLight);
    bool ok = false;
    const int level = QSettings().value(QStringLiteral("reversi/level")).toInt(&ok);
    if (ok && level >= int(Difficulty::Easy) && level <= int(Difficulty::Hard))
        m_difficulty = Difficulty(level);
    buildActions();
    newGame();
}

void ReversiView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &ReversiView::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &ReversiView::undo);
    m_actions.append(m_undoAction);

    // H, as in the solitaires.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show which move is good: which part of the board, then which square, then why (H)"));
    connect(hint, &QAction::triggered, this, &ReversiView::showHint);
    m_actions.append(hint);

    auto* separator = new QAction(this);
    separator->setSeparator(true);
    m_actions.append(separator);

    m_levelGroup = new QActionGroup(this);
    m_levelGroup->setExclusive(true);
    const struct { const char* name; Difficulty value; } kLevels[] = {
        { QT_TRANSLATE_NOOP("ReversiView", "Easy"), Difficulty::Easy },
        { QT_TRANSLATE_NOOP("ReversiView", "Medium"), Difficulty::Medium },
        { QT_TRANSLATE_NOOP("ReversiView", "Hard"), Difficulty::Hard },
    };
    for (const auto& entry : kLevels) {
        auto* a = new QAction(tr(entry.name), this);
        a->setCheckable(true);
        a->setChecked(entry.value == m_difficulty);
        m_levelGroup->addAction(a);
        const Difficulty value = entry.value;
        connect(a, &QAction::triggered, this, [this, value] {
            // A search already running is answering at the old strength.
            abandonSearch();
            m_difficulty = value;
            QSettings().setValue(QStringLiteral("reversi/level"), int(value));
            if (!m_finished && m_toMove != m_human)
                advance();
        });
        m_actions.append(a);
    }

    auto* hints = new QAction(tr("Hints"), this);
    hints->setCheckable(true);
    m_showHints = QSettings().value(QStringLiteral("reversi/hints"), true).toBool();
    hints->setChecked(m_showHints);
    connect(hints, &QAction::toggled, this, [this](bool on) {
        m_showHints = on;
        QSettings().setValue(QStringLiteral("reversi/hints"), on);
        update();
    });
    m_actions.append(hints);
}

// GHUB-0016. The rules as Board enforces them and the controls as
// mousePressEvent, keyPressEvent and buildActions take them.
QString ReversiView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Have more discs of your colour on the board than the computer when the "
        "game ends.</p>"

        "<h3>How it plays</h3>"
        "<p>The board is 8 by 8 squares. You play Black and the computer plays "
        "White. Black always moves first.</p>"
        "<p>The game starts with four discs in the middle, two of each colour, "
        "standing corner to corner.</p>"
        "<p>On your turn you put one disc on an empty square. The square has to "
        "trap at least one of the computer's discs, or you cannot play there.</p>"
        "<p>To trap means this. Your new disc and one of your old discs sit at the "
        "two ends of a straight row of White discs, with no gap. The row can run "
        "across, up and down, or on a slant.</p>"
        "<ul>"
        "<li>Every trapped disc turns over and becomes yours.</li>"
        "<li>One disc can trap rows in several directions at once. All of them "
        "turn over.</li>"
        "<li>The computer plays by the same rule, and turns your discs to "
        "White.</li>"
        "</ul>"
        "<p>If you have no square that traps anything, your turn is passed and the "
        "computer moves again. The same happens to the computer. A message says "
        "who passed.</p>"
        "<p>The game ends when neither side can move, which is usually when the "
        "board is full. Whoever has more discs wins. The same number each is a "
        "draw.</p>"
        "<p>The computer has three strengths: Easy, Medium and Hard. A stronger "
        "computer thinks further ahead. When you win, your disc count is kept as "
        "your best at that strength.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Click an empty square to put a disc there. A square where you may "
        "not play does nothing.</li>"
        "<li>While Hints is on, a small dot marks every square where you may "
        "play.</li>"
        "<li>A ring marks the last disc that was put down, so you can see the "
        "computer's reply.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>The arrow keys move a frame from square to square. The frame shows "
        "once you press a key, and hides again when you click.</li>"
        "<li>Space or Enter puts a disc on the square inside the frame.</li>"
        "</ul>"
        "<p><b>On the toolbar:</b></p>"
        "<ul>"
        "<li><b>New Game</b> (Ctrl+N) starts again from the opening four "
        "discs.</li>"
        "<li><b>Undo</b> (Ctrl+Z) takes back your last move and the computer's "
        "reply to it.</li>"
        "<li><b>Hint</b> (H) helps a little at a time. The first press shows "
        "which quarter of the board to look in, the second the square, and the "
        "third says why. It is counted and costs nothing.</li>"
        "<li><b>Easy</b>, <b>Medium</b> and <b>Hard</b> set the computer's "
        "strength. You can change it in the middle of a game.</li>"
        "<li><b>Hints</b> turns the dots on or off.</li>"
        "</ul>");
}

void ReversiView::deactivate()
{
    // An answer for a board the hub has left must not place a disc on it.
    m_paused = true;
    m_hint.clear();
    abandonSearch();
    // The cross-fade freezes rather than finishing: deactivate() stops a game
    // where it stands, and both levels stay put until activate() picks them up.
    m_turnFades = false;
    m_turnTimer->stop();
    // A turning disc is a QTimer too (GHUB-0046); it finishes rather than
    // freezes.
    clearFlights();
    m_settle.clear();
}

void ReversiView::activate()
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

void ReversiView::newGame()
{
    m_resumed = false;
    abandonSearch();
    clearFlights();
    m_settle.clear();
    m_board.reset();
    m_passNotice.clear();
    m_toMove = Player::Black;
    m_human = Player::Black;
    m_hintsUsed = 0;
    m_lastMove.reset();
    m_history.clear();
    m_thinking = false;
    m_finished = false;
    m_undoAction->setEnabled(false);
    advance();
}

void ReversiView::undo()
{
    if (m_history.empty())
        return;
    // Undo works while the engine is thinking; the search is abandoned.
    abandonSearch();
    clearFlights();
    m_settle.clear();

    // Step back to the last position where it was the player's turn, so one
    // undo rewinds both their move and the computer's reply.
    while (!m_history.empty()) {
        const Snapshot s = m_history.back();
        m_history.pop_back();
        m_board = s.board;
        m_toMove = s.toMove;
        m_lastMove = s.lastMove;
        if (m_toMove == m_human)
            break;
    }

    m_finished = false;
    m_passNotice.clear();
    m_undoAction->setEnabled(!m_history.empty());
    advance();
}

void ReversiView::advance()
{
    m_hint.clear(); // every change of position comes through here
    // The pass branch below schedules advance() on a timer that nothing can
    // cancel, so it can fire inside announceResult's modal exec() and declare
    // the game over a second time -- a second dialog, and a second write to the
    // stored best score. Once finished, this is not ours to re-enter.
    if (m_finished || m_paused)
        return;

    if (m_board.gameOver()) {
        m_finished = true;
        refresh();
        announceResult();
        return;
    }

    if (m_board.legalMoves(m_toMove).empty()) {
        // Two whole sentences rather than one built from pieces: the verb
        // changes with who passed, and a translation orders the words its own way.
        const QString notice = (m_toMove == m_human)
            ? tr("You have no legal move — turn passes.")
            : tr("The computer has no legal move — turn passes.");
        m_toMove = opponent(m_toMove);
        // Kept rather than emitted once: advance() runs again on the timer below
        // and its refresh() would replace this sentence too soon to read, and
        // it is the only sign a pass happened at all.
        m_passNotice = notice;
        refresh();
        const quint64 passGeneration = m_generation;
        QTimer::singleShot(kThinkDelayMs, this, [this, passGeneration] {
            afterPass(passGeneration);
        });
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

void ReversiView::afterPass(quint64 generation)
{
    if (generation == m_generation && m_toMove != m_human && !m_thinking)
        advance();
}

void ReversiView::playEngineMove()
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

void ReversiView::startSearch()
{
    ++m_searchesStarted;
    if (m_search == nullptr) {
        m_search = new QFutureWatcher<SearchResult>(this);
        connect(m_search, &QFutureWatcherBase::finished, this, [this] {
            if (!m_search->isCanceled() && m_search->future().resultCount() > 0)
                engineMoveReady(m_search->result());
        });
    }

    // By value: Board is a value type and the search relies on that, which is
    // what makes it safe to hand to another thread.
    const Board position = m_board;
    const Player toMove = m_toMove;
    const Difficulty difficulty = m_difficulty;
    const quint64 generation = m_generation;
    // Drawn here on the main thread, so the order of seeds follows the order
    // searches start in, not the order workers reach them (GHUB-0308).
    const unsigned seed = dealSeed();
    m_search->setFuture(QtConcurrent::run([position, toMove, difficulty, generation, seed] {
        SearchResult result;
        result.generation = generation;
        result.move = chooseMove(position, toMove, difficulty, seed);
        return result;
    }));
}

void ReversiView::abandonSearch()
{
    ++m_generation;
    m_thinking = false;
}

void ReversiView::engineMoveReady(const SearchResult& result)
{
    if (result.generation != m_generation)
        return;

    // Defence in depth for the same hazard playEngineMove() guards.
    if (m_finished || m_toMove == m_human)
        return;

    const std::optional<Move> m = result.move;
    m_thinking = false;

    if (!m) {
        advance();
        return;
    }

    m_passNotice.clear();
    const Board before = m_board;
    m_board.play(m_toMove, *m);
    launchFlips(*m, before);
    Sound::instance().play(Sound::kDiscPlace);
    m_lastMove = m;
    m_toMove = opponent(m_toMove);
    advance();
}

namespace {

// A hint's reason in words. Each sentence says only what reasonFor() checked.
QString reasonSentence(const ReversiReason& r)
{
    switch (r.why) {
    case ReversiWhy::None: break;
    case ReversiWhy::Corner: return ReversiView::tr("It takes a corner, and a corner can never be turned back.");
    case ReversiWhy::Wins: return ReversiView::tr("It ends the game with more discs on your side. You win.");
    case ReversiWhy::OnlyMove: return ReversiView::tr("It is the only square where you may play.");
    case ReversiWhy::GoAgain: return ReversiView::tr("The computer will have no move, so you play again.");
    case ReversiWhy::DeniesCorner:
        return ReversiView::tr("The computer could take a corner now. After this it cannot.");
    case ReversiWhy::FewReplies:
        return ReversiView::tr("It cuts the squares the computer can play on from %1 to %2.").arg(r.before).arg(r.count);
    case ReversiWhy::Edge:
        return ReversiView::tr("On the edge a disc is hard to turn, and this opens no corner to the computer.");
    case ReversiWhy::MostDiscs:
        return ReversiView::tr("It turns over the most discs you can: %1.").arg(r.count);
    case ReversiWhy::Searched:
        return ReversiView::tr("Looking a few moves ahead, the computer liked this square best.");
    }
    return {};
}

// Reversi has no piece to pick up, so a hint starts with the quarter of the
// board the square is in.
QString quarterSentence(Move m)
{
    const bool top = m.row < kSize / 2;
    const bool left = m.col < kSize / 2;
    if (top)
        return left ? ReversiView::tr("Look in the top left quarter. Press Hint again to see the square.")
                    : ReversiView::tr("Look in the top right quarter. Press Hint again to see the square.");
    return left ? ReversiView::tr("Look in the bottom left quarter. Press Hint again to see the square.")
                : ReversiView::tr("Look in the bottom right quarter. Press Hint again to see the square.");
}

} // namespace

void ReversiView::showHint()
{
    if (m_finished || m_thinking || m_toMove != m_human)
        return;
    // A fixed seed: asking twice about one position names one square.
    const bool asked = m_hint.press([board = m_board, me = m_human] {
        BoardHint::Answer a;
        const std::optional<Move> move = chooseMove(board, me, Difficulty::Hard, 1);
        if (!move)
            return a;
        const int half = kSize / 2;
        a.which = { move->col / half * half, move->row / half * half, half, half };
        a.where = { move->col, move->row, 1, 1 };
        a.whichText = quarterSentence(*move);
        a.whereText = tr("Put a disc in the ring. Press Hint again to see why.");
        a.whyText = reasonSentence(reasonFor(board, me, *move));
        return a;
    });
    if (asked) {
        ++m_hintsUsed;
        refresh();
    }
}

void ReversiView::launchFlips(Move m, const Board& before)
{
    // A reply played before the last turn finished: that one finishes now.
    clearFlights();
    m_settle.hurry();
    m_settle.land(m.row * kSize + m.col);
    // More than a few turned by you glint as they finish, which is when the
    // flip sound plays too.
    const bool glints = m_board.count(m_human) - before.count(m_human) - 1 > kFewFlips;

    for (int row = 0; row < kSize; ++row) {
        for (int col = 0; col < kSize; ++col) {
            const Cell was = before.at(row, col);
            if (was == Cell::Empty || was == m_board.at(row, col))
                continue;
            // Every captured disc lies on a straight line from the one placed,
            // so its distance in squares is its place in that line.
            const int distance = std::max(std::abs(row - m.row), std::abs(col - m.col));
            cardflight::Flight f;
            f.destination = row * kSize + col;
            f.delay = (distance - 1) * 0.09;
            f.speed = 3.0;
            m_flights.push_back(f);
            m_settle.drop(f.destination);
            if (glints)
                m_settle.glint(f.destination, f.delay + 1.0 / f.speed);
        }
    }
    if (m_flights.empty())
        return;

    cardflight::startFlightTimer(m_flightTimer, this, m_flights);
}

void ReversiView::clearFlights()
{
    cardflight::landFlights(m_flights, m_flightTimer);
    update();
}

void ReversiView::refresh(const QString& message)
{
    m_hints = m_board.legalMoves(m_toMove);
    // Seat 0 is you, seat 1 the computer; a finished game lights nobody
    // (GHUB-0063 § 4.2).
    m_turn.setSeat(m_finished ? -1 : (m_toMove == m_human ? 0 : 1), m_turnFades);
    if (m_turnFades && m_turn.moving() && !m_turnTimer->isActive())
        m_turnTimer->start();
    update();

    const bool humanTurn = !m_finished && !m_thinking && m_toMove == m_human;
    const QString score = tr("You %1 — %2 Computer")
                              .arg(m_board.count(m_human))
                              .arg(m_board.count(opponent(m_human)));

    QString state;
    if (!message.isEmpty())
        state = message;
    else if (m_finished)
        state = tr("Game over.");
    else if (humanTurn)
        state = tr("Your turn (%1).").arg(playerName(m_human));
    else
        state = tr("Computer thinking…");

    // In front of whatever comes next, so it survives until a disc is actually
    // placed rather than being replaced by the following turn's line.
    if (!m_passNotice.isEmpty())
        state = m_passNotice + QStringLiteral("   ") + state;

    QString line = state + QStringLiteral("   ") + score;
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
    Q_EMIT statusChanged(line);
}

const char* ReversiView::jingleFor(int mine, int theirs)
{
    // Silent on a draw, as Chess and Draughts are.
    if (mine == theirs)
        return nullptr;
    return mine > theirs ? Sound::kWin : Sound::kLose;
}

void ReversiView::announceResult()
{
    const int mine = m_board.count(m_human);
    const int theirs = m_board.count(opponent(m_human));

    QString headline;
    if (mine > theirs)
        headline = tr("You win!");
    else if (theirs > mine)
        headline = tr("The computer wins.");
    else
        headline = tr("A draw.");

    if (const char* jingle = jingleFor(mine, theirs))
        Sound::instance().play(QString::fromLatin1(jingle));

    // Only a win counts towards the record, and the record is how many discs
    // you finished with — a 40-24 win beats a 33-31 one.
    bool newBest = false;
    if (mine > theirs)
        newBest = Scores::instance().recordHigh(Scores::reversiBest(int(m_difficulty)), mine);

    QMessageBox box(this);
    box.setWindowTitle(tr("Game over"));
    box.setText(headline);
    const int record = Scores::instance().best(Scores::reversiBest(int(m_difficulty)));
    QString detail = tr("Final score %1 – %2.").arg(mine).arg(theirs);
    if (newBest)
        detail = tr("%1\nA new best win at this level!").arg(detail);
    else if (record > 0)
        detail = tr("%1\nYour best win here: %n discs.", nullptr, record).arg(detail);
    box.setInformativeText(detail);
    QAbstractButton* again = box.addButton(tr("Play Again"), QMessageBox::AcceptRole);
    box.addButton(tr("Close"), QMessageBox::RejectRole);
    box.exec();

    if (box.clickedButton() == again)
        newGame();
}

void ReversiView::stepTurnLight()
{
    if (!m_turn.step(Theme::kTurnLightTickMs))
        m_turnTimer->stop();
    update();
}

QRectF ReversiView::frameRect() const
{
    return kFrame.around(QRectF(boardRect()), kSize);
}

QRectF ReversiView::turnBand(int seat) const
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

QRect ReversiView::boardRect() const
{
    // Keep cells on whole pixels so the grid lines stay crisp, and leave room
    // for the frame drawn around the playing surface.
    // Under the legibility switch the board gives up a strip at the bottom for
    // the caption, and moves up by it, so the sentence never covers a piece.
    const int band = int(captionBand(QRectF(rect())));
    // Room outside the frame, top and bottom, for the two turn bands.
    const int available = std::min(width(), height() - band - 2 * Theme::turnBandDepth(height() - band));
    const int cell = kFrame.largestCell(available, kSize);
    const int side = cell * kSize;
    return { (width() - side) / 2, (height() - band - side) / 2, side, side };
}

std::optional<Move> ReversiView::cellAt(QPointF pos) const
{
    const QRect r = boardRect();
    if (r.width() <= 0 || !r.contains(pos.toPoint()))
        return std::nullopt;

    const double cell = r.width() / double(kSize);
    const int col = int((pos.x() - r.x()) / cell);
    const int row = int((pos.y() - r.y()) / cell);
    if (!Board::inBounds(row, col))
        return std::nullopt;
    return Move { row, col };
}

void ReversiView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), palette().window());

    const QRect r = boardRect();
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

    const double cell = r.width() / double(kSize);

    // Wooden frame, then the felt playing surface inside it.
    const int rim = kFrame.widthFor(cell);
    Theme::paintWoodFrame(p, r, rim, 7);
    Theme::paintFelt(p, r, Theme::kFeltGreenTop, Theme::kFeltGreenBottom);

    p.setPen(QPen(kGrid, 1));
    for (int i = 1; i < kSize; ++i) {
        const double x = r.x() + i * cell;
        const double y = r.y() + i * cell;
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }

    // The four traditional guide dots at the 2/6 intersections.
    p.setBrush(kGrid);
    p.setPen(Qt::NoPen);
    for (int gr : { 2, 6 })
        for (int gc : { 2, 6 })
            p.drawEllipse(QPointF(r.x() + gc * cell, r.y() + gr * cell), cell * 0.06, cell * 0.06);

    const bool humanTurn = !m_finished && !m_thinking && m_toMove == m_human;

    for (int row = 0; row < kSize; ++row) {
        for (int col = 0; col < kSize; ++col) {
            const QPointF centre(r.x() + (col + 0.5) * cell, r.y() + (row + 0.5) * cell);
            const Cell c = m_board.at(row, col);

            if (c == Cell::Empty) {
                const bool isHint = m_showHints && humanTurn
                    && std::find(m_hints.begin(), m_hints.end(), Move { row, col }) != m_hints.end();
                if (isHint) {
                    // These are the whole affordance in Reversi -- where you may
                    // play is not otherwise visible on the board -- and they
                    // ignored the switch. Draughts already rejected an alpha of
                    // 60 as "a hint you can look past, which is the wrong thing
                    // to be for the player the switch is for"; 70 was no better,
                    // and a dot of 0.12 of a square is small on top of that.
                    const bool large = Legibility::instance().enabled();
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(255, 255, 255, large ? 190 : 70));
                    const double dot = cell * (large ? 0.18 : 0.12);
                    p.drawEllipse(centre, dot, dot);
                }
                continue;
            }

            // A captured disc turning over shows its old colour until it is
            // edge-on, then its new one, narrowing and widening as a counter
            // flipped on its axis does. One still waiting its turn is the old
            // colour, full width.
            Cell shown = c;
            double across = 1.0;
            const auto turning = std::find_if(m_flights.begin(), m_flights.end(),
                                              [&](const cardflight::Flight& f) {
                                                  return f.destination == row * kSize + col;
                                              });
            if (turning != m_flights.end()) {
                const double t = std::clamp(turning->progress, 0.0, 1.0);
                if (t < 0.5)
                    shown = (c == Cell::Black) ? Cell::White : Cell::Black;
                // Never quite zero: an edge-on disc is still a disc on its square.
                across = std::max(0.08, std::abs(std::cos(t * std::numbers::pi)));
            }

            const QColor face = (shown == Cell::Black) ? kBlackDisc : kWhiteDisc;
            const double radius = cell * 0.40 * m_settle.scaleAt(row * kSize + col);

            // Contact shadow — it is what makes the counter sit on the board
            // rather than float above it.
            Theme::paintContactShadow(p, centre, radius);

            // A soft radial fill reads as a physical counter rather than a dot.
            QRadialGradient g(centre - QPointF(radius * 0.3, radius * 0.35), radius * 1.6);
            g.setColorAt(0.0, face.lighter(shown == Cell::Black ? 260 : 108));
            g.setColorAt(1.0, face.darker(shown == Cell::Black ? 130 : 118));
            p.setBrush(g);
            p.setPen(QPen(QColor(0, 0, 0, 60), 1));
            p.drawEllipse(centre, radius * across, radius);
        }
    }

    if (m_lastMove) {
        const QPointF centre(r.x() + (m_lastMove->col + 0.5) * cell,
                             r.y() + (m_lastMove->row + 0.5) * cell);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0xff, 0xd5, 0x4f), std::max(2.0, cell * 0.05)));
        p.drawEllipse(centre, cell * 0.45, cell * 0.45);
    }

    m_settle.paintGlints(p);

    m_hint.paintRings(p, QRectF(r), QSize(kSize, kSize), legible);

    // The keyboard cursor, over everything else on the board: it says where the
    // next Space lands, so nothing may sit on top of it.
    // Only once the keys are in use (GHUB-0219).
    if (keyboardCursorShown() && !m_hint.hidesCursor())
        Theme::paintCellCursor(p, QRectF(r.x() + m_cursorCol * cell, r.y() + m_cursorRow * cell,
                                         cell, cell),
                               legible);

    // Reversi's status line is already the right sentence for the board: whose
    // turn it is AND the score, which is the number a player checks most and
    // the one the corner counters make you add up by eye.
    paintStatusCaption(p, QRectF(rect()));

    const QRectF surface(0, 0, width(), height() - captionBand(QRectF(rect())));
    const QRectF frame = frameRect();
    std::vector<int> worth;
    if (!m_hint.sentence().isEmpty())
        for (int i = 0; i < kCells; ++i)
            worth.push_back(m_board.at(i / kSize, i % kSize) == Cell::Empty ? 0 : 1);
    m_hint.paintSentence(p, BoardHint::besideBoard(frame, surface), QRectF(r), QSize(kSize, kSize), surface, legible,
                         worth);
}

void ReversiView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;

    const std::optional<Move> m = cellAt(event->position());
    if (!m)
        return;

    // The cursor follows the mouse, so the two ways of playing never disagree
    // about where you are on the board.
    m_cursorRow = m->row;
    m_cursorCol = m->col;
    update();
    playAt(*m);
}

void ReversiView::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Left:  m_cursorCol = std::max(0, m_cursorCol - 1); break;
    case Qt::Key_Right: m_cursorCol = std::min(kSize - 1, m_cursorCol + 1); break;
    case Qt::Key_Up:    m_cursorRow = std::max(0, m_cursorRow - 1); break;
    case Qt::Key_Down:  m_cursorRow = std::min(kSize - 1, m_cursorRow + 1); break;
    case Qt::Key_H:
        showHint();
        return;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        playAt(Move { m_cursorRow, m_cursorCol });
        return;
    default:
        GameView::keyPressEvent(event);
        return;
    }
    m_hint.cursorMoved();
    update();
}

void ReversiView::playAt(Move m)
{
    if (m_finished || m_thinking || m_toMove != m_human)
        return;
    if (m_board.flipCount(m_human, m) == 0)
        return;

    m_history.push_back({ m_board, m_toMove, m_lastMove });
    m_undoAction->setEnabled(true);
    m_passNotice.clear();

    const Board before = m_board;
    const int flipped = m_board.play(m_human, m);
    launchFlips(m, before);
    Sound::instance().play(Sound::kDiscPlace);
    // The flip sound joins the placement sound when more than a few turned.
    if (flipped > kFewFlips)
        Sound::instance().play(Sound::kDiscFlip);
    m_lastMove = m;
    m_toMove = opponent(m_toMove);
    advance();
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

// The board, not the moves that made it. There is no move log to replay, so
// Board::restore() is what stands in for a rules check on the way back in, and
// advance() is what puts the game back in motion — including handing straight
// over to the engine when it was the computer's turn when you left.
//
// The undo history is deliberately not saved: a resumed game starts a fresh one.
QByteArray ReversiView::saveState() const
{
    // Nothing worth coming back to: a finished game, or one nobody has moved in.
    // An empty state also clears whatever was stored before.
    if (m_finished || (m_history.empty() && !m_resumed))
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << kBlobVersion << qint8(m_toMove) << qint8(m_human) << qint8(m_difficulty)
        << qint8(m_lastMove ? 1 : 0) << qint8(m_lastMove ? m_lastMove->row : 0)
        << qint8(m_lastMove ? m_lastMove->col : 0);
    for (Cell c : m_board.cells())
        out << qint8(c);
    out << qint8(m_cursorRow) << qint8(m_cursorCol);
    return blob;
}

bool ReversiView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint8 toMove = 0;
    qint8 human = 0;
    qint8 difficulty = 0;
    qint8 hasLast = 0;
    qint8 lastRow = 0;
    qint8 lastCol = 0;
    in >> version >> toMove >> human >> difficulty >> hasLast >> lastRow >> lastCol;
    if (version < 1 || version > kBlobVersion || in.status() != QDataStream::Ok)
        return false;
    if ((toMove != 1 && toMove != -1) || (human != 1 && human != -1))
        return false;
    if (difficulty < qint8(Difficulty::Easy) || difficulty > qint8(Difficulty::Hard))
        return false;
    if (hasLast != 0 && hasLast != 1)
        return false;
    if (hasLast == 1 && !Board::inBounds(lastRow, lastCol))
        return false;

    std::array<Cell, kCells> cells {};
    for (Cell& c : cells) {
        qint8 value = 0;
        in >> value;
        c = Cell(value);
    }
    if (in.status() != QDataStream::Ok)
        return false;

    // Read into a board of its own, so a blob that turns out to be nonsense
    // leaves the game already on screen alone.
    Board board;
    if (!board.restore(cells) || board.gameOver())
        return false;

    // The cursor, where the save carries one. Read after the board so a
    // version 1 blob -- which has nothing here -- is still a clean read.
    if (version >= 2) {
        qint8 cursorRow = 0;
        qint8 cursorCol = 0;
        in >> cursorRow >> cursorCol;
        if (in.status() != QDataStream::Ok || !Board::inBounds(cursorRow, cursorCol))
            return false;
        m_cursorRow = cursorRow;
        m_cursorCol = cursorCol;
    }

    m_board = board;
    m_toMove = Player(toMove);
    m_human = Player(human);
    m_hintsUsed = 0;
    abandonSearch();
    clearFlights();
    m_settle.clear();
    m_difficulty = Difficulty(difficulty);
    m_lastMove = (hasLast == 1) ? std::optional<Move>(Move { lastRow, lastCol }) : std::nullopt;
    m_history.clear();
    m_thinking = false;
    m_finished = false;
    m_resumed = true;
    m_undoAction->setEnabled(false);
    if (m_levelGroup != nullptr)
        m_levelGroup->actions().at(difficulty)->setChecked(true);
    advance();
    return true;
}
