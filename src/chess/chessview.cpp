#include "chessview.h"

#include "boardframe.h"
#include "chessart.h"
#include "chesshint.h"
#include "dealseed.h"
#include "legibility.h"
#include "scores.h"
#include "sound.h"
#include "theme.h"

#include <QActionGroup>
#include <QCoreApplication>
#include <QDataStream>
#include <QIODevice>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadialGradient>
#include <QTimer>
#include <QWheelEvent>
#include <QSettings>
#include <QtConcurrent>

#include <algorithm>

using namespace chess;

namespace {
// Thick enough to carry the letters and numbers, larger under the legibility
// switch, which makes those larger too.
BoardFrame boardFrame()
{
    return { Legibility::instance().enabled() ? 0.38 : 0.28, 18 };
}

// Blob version 2 adds the keyboard cursor (GHUB-0168). A version 1 save still
// restores and leaves the cursor where a fresh game puts it -- the corpus in
// tests/saves/ is version 1, and this is what keeps it readable.
constexpr quint32 kBlobVersion = 2;
// The longest game the automatic fifty-move draw allows is about 5,950
// moves, so no game the board can play runs past this many plies.
constexpr qint32 kMaxSavedPlies = 12000;
constexpr int kThinkDelayMs = 260;

// A function rather than a file-scope constant, which is the shape scores.h
// already uses for its own keys. A QString built at static-initialisation time
// can in principle throw where nothing can catch it; QStringLiteral's data is
// static, so returning a copy costs nothing.
QString winsKey() { return QStringLiteral("chess/wins"); } // untranslated: settings key

// The toolbar's name for a strength. One list, because a resumed game has to
// tick the level it was saved at and two lists would drift.
QString levelName(Level level)
{
    switch (level) {
    case Level::Easy: return QCoreApplication::translate("ChessView", "Easy");
    case Level::Hard: return QCoreApplication::translate("ChessView", "Hard");
    default:          return QCoreApplication::translate("ChessView", "Medium");
    }
}

QString pieceName(PieceType type)
{
    switch (type) {
    case PieceType::Queen:  return QCoreApplication::translate("ChessView", "Queen");
    case PieceType::Rook:   return QCoreApplication::translate("ChessView", "Rook");
    case PieceType::Bishop: return QCoreApplication::translate("ChessView", "Bishop");
    case PieceType::Knight: return QCoreApplication::translate("ChessView", "Knight");
    default:                return QCoreApplication::translate("ChessView", "Pawn");
    }
}

QString drawText(DrawReason reason)
{
    switch (reason) {
    case DrawReason::Stalemate:
        return QCoreApplication::translate(
            "ChessView", "Stalemate — the side to move has no legal move but is not in check.");
    case DrawReason::FiftyMove:
        return QCoreApplication::translate(
            "ChessView", "Fifty moves have passed with no capture and no pawn moved.");
    case DrawReason::Repetition:
        return QCoreApplication::translate(
            "ChessView", "The same position has appeared three times.");
    case DrawReason::InsufficientMaterial:
        return QCoreApplication::translate(
            "ChessView", "Neither side has enough material to force mate.");
    case DrawReason::None:
        break;
    }
    return QCoreApplication::translate("ChessView", "A draw.");
}
}

ChessView::ChessView(QWidget* parent)
    : GameView(parent)
{
    setMinimumSize(ChessView::minimumSizeHint());
    // GHUB-0168. Without this the board takes no keys at all: HubWindow::openGame
    // already calls setFocus() on every view, and setFocus() does nothing under
    // the default Qt::NoFocus policy.
    setFocusPolicy(Qt::StrongFocus);
    m_turnTimer = new QTimer(this);
    m_turnTimer->setInterval(Theme::kTurnLightTickMs);
    connect(m_turnTimer, &QTimer::timeout, this, &ChessView::stepTurnLight);
    bool ok = false;
    const int level = QSettings().value(QStringLiteral("chess/level")).toInt(&ok);
    if (ok && level >= int(chess::Level::Easy) && level <= int(chess::Level::Hard))
        m_level = chess::Level(level);
    buildActions();
    newGame();
}

void ChessView::buildActions()
{
    auto* newAction = new QAction(tr("New Game"), this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &ChessView::newGame);
    m_actions.append(newAction);

    m_undoAction = new QAction(tr("Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoAction, &QAction::triggered, this, &ChessView::undo);
    m_actions.append(m_undoAction);

    // H, as in the solitaires.
    auto* hint = new QAction(tr("Hint"), this);
    hint->setToolTip(tr("Show which move is good: which piece, then where, then why (H)"));
    connect(hint, &QAction::triggered, this, &ChessView::showHint);
    m_actions.append(hint);

    m_actions.append(m_side.actions());

    auto* sep = new QAction(this);
    sep->setSeparator(true);
    m_actions.append(sep);

    auto* group = new QActionGroup(this);
    group->setExclusive(true);
    for (const Level level : { Level::Easy, Level::Medium, Level::Hard }) {
        auto* a = new QAction(levelName(level), this);
        // Object names, not labels: restoreState matches on these. A label is
        // what the player reads, so the Qt standard asks for tr() around it --
        // and adding it would break the match silently, leaving the toolbar
        // claiming a setting the resumed game is not playing. GHUB-0186, the
        // same shape GHUB-0154 fixed in Canasta.
        a->setObjectName(QStringLiteral("chess-level-%1").arg(int(level)));
        a->setCheckable(true);
        a->setChecked(level == m_level);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, level] {
            // A search already running is answering at the old strength.
            const bool wasThinking = m_thinking;
            abandonSearch();
            m_level = level;
            QSettings().setValue(QStringLiteral("chess/level"), int(level));
            if (wasThinking)
                advance();
        });
        m_actions.append(a);
    }
}

// GHUB-0016. The rules as chess::Board and ChessGame enforce them and the
// controls as pressSquare, keyPressEvent and buildActions take them.
QString ChessView::rulesText() const
{
    return tr(
        "<h3>The aim</h3>"
        "<p>Attack the computer's king so that it has no way to escape. That is "
        "called checkmate, and it wins the game.</p>"

        "<h3>How it plays</h3>"
        "<p>The board is 8 by 8 squares. You play White, at the bottom, and you "
        "move first. The computer plays Black.</p>"
        "<p>Each side starts with a king, a queen, two rooks, two bishops, two "
        "knights and eight pawns. You move one piece each turn.</p>"
        "<ul>"
        "<li>The <b>king</b> steps one square in any direction.</li>"
        "<li>The <b>queen</b> goes any distance in a straight line or on a "
        "slant.</li>"
        "<li>The <b>rook</b> goes any distance in a straight line, across or up "
        "and down.</li>"
        "<li>The <b>bishop</b> goes any distance on a slant.</li>"
        "<li>The <b>knight</b> moves two squares one way and then one square to "
        "the side, like a letter L. It is the only piece that can jump over "
        "others.</li>"
        "<li>The <b>pawn</b> steps one square straight forward onto an empty "
        "square. From its starting square it may step two, if both squares are "
        "empty. It takes a piece only one square forward on a slant.</li>"
        "</ul>"
        "<p>To take a piece, move onto its square. The taken piece leaves the "
        "board. No piece may pass through another, apart from the knight.</p>"
        "<p><b>Check</b> means a king is under attack. When you are in check you "
        "must end it on this move. You may never make a move that leaves your own "
        "king under attack. The game only lets you make moves that are "
        "allowed.</p>"
        "<p>Three special moves:</p>"
        "<ul>"
        "<li><b>Castling.</b> The king moves two squares towards one of its rooks, "
        "and that rook jumps over to the king's other side. This is only allowed "
        "when neither piece has moved yet, the squares between them are empty, "
        "and the king is not in check. The king may not cross or land on a square "
        "that is under attack. To castle, move the king two squares. The rook "
        "follows by itself.</li>"
        "<li><b>Taking in passing.</b> When a pawn steps two squares and lands "
        "beside an enemy pawn, that enemy pawn may take it as if it had stepped "
        "only one. This must be done on the very next move or not at all.</li>"
        "<li><b>Promotion.</b> A pawn that reaches the far end of the board "
        "becomes a queen, rook, bishop or knight. A box asks which you want. "
        "Closing the box gives you a queen.</li>"
        "</ul>"
        "<p>The game ends in a win when one side is checkmated. It ends in a draw, "
        "by itself, in any of these cases:</p>"
        "<ul>"
        "<li>The side to move has no allowed move but is not in check. This is "
        "called stalemate.</li>"
        "<li>Fifty moves each go by with no piece taken and no pawn moved.</li>"
        "<li>The same position comes up for the third time.</li>"
        "<li>Neither side has enough pieces left to checkmate. That is two bare "
        "kings, kings with one knight or one bishop, or kings with bishops that "
        "all stand on squares of one colour.</li>"
        "</ul>"
        "<p>The computer has three strengths: Easy, Medium and Hard. Easy and "
        "Medium make the mistakes a person makes. Easy often looks only one "
        "move ahead, is quick to take a piece, and can miss an attack from "
        "across the board. Medium does so less often. Neither misses a "
        "checkmate it can give at once. Hard thinks furthest ahead and always "
        "plays the best move it finds. The game counts how many "
        "games you have won.</p>"

        "<h3>Controls</h3>"
        "<p><b>With the mouse:</b></p>"
        "<ul>"
        "<li>Click one of your pieces to pick it up. The squares it can move to "
        "are marked: a dot on an empty square, a ring round a piece it can "
        "take.</li>"
        "<li>Click a marked square to move there.</li>"
        "<li>Beside the board are the pieces each side has taken and a list of "
        "the moves. The newest move is lit. Turn the mouse wheel over a long "
        "list to look back.</li>"
        "<li>Click another of your pieces to pick that one up instead. Click "
        "anywhere else to put the piece back down.</li>"
        "<li>If the piece you click cannot move, a message says so, and says when "
        "it is because you are in check.</li>"
        "<li>The last move is shaded, so you can follow the computer's reply. A "
        "king in check is marked.</li>"
        "</ul>"
        "<p><b>With the keyboard:</b></p>"
        "<ul>"
        "<li>The arrow keys move a frame from square to square. The frame shows "
        "once you press a key, and hides again when you click.</li>"
        "<li>Space or Enter does what a click does on the square inside the "
        "frame: it picks a piece up, or moves the piece you are holding.</li>"
        "<li>Escape puts the piece you are holding back down.</li>"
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

void ChessView::newGame()
{
    abandonSearch();
    clearFlights();
    m_settle.clear();
    m_game.reset();
    m_human = Colour::White;
    m_hintsUsed = 0;
    m_selected.reset();
    m_selectedMoves.clear();
    m_lastMove.reset();
    m_thinking = false;
    m_finished = false;
    m_winCounted = false;
    m_undoAction->setEnabled(false);
    advance();
}

void ChessView::undo()
{
    if (!m_game.canUndo())
        return;
    // Undo works while the engine is thinking: the search's board is about to
    // be thrown away, so it is abandoned rather than waited for.
    abandonSearch();
    clearFlights();
    m_settle.clear();
    // Step back to the player's own turn, so one undo takes back the reply too.
    while (m_game.canUndo()) {
        m_game.undo();
        if (m_game.toMove() == m_human)
            break;
    }
    m_selected.reset();
    m_selectedMoves.clear();
    m_lastMove = m_game.history().empty() ? std::optional<Move> {} : m_game.history().back();
    m_finished = false;
    m_undoAction->setEnabled(m_game.canUndo());
    advance();
}

void ChessView::deactivate()
{
    m_paused = true;
    m_hint.clear();
    // An answer for a board the hub has left must not move a piece on it.
    // activate() starts the thinking again, so the game is not left stuck on
    // the computer's turn.
    abandonSearch();
    // The cross-fade freezes rather than finishing: deactivate() stops a game
    // where it stands, and both levels stay put until activate() picks them up.
    m_turnFades = false;
    m_turnTimer->stop();
    // A slide is a QTimer too (GHUB-0046); it lands rather than freezes.
    clearFlights();
    m_settle.clear();
}

void ChessView::activate()
{
    m_paused = false;
    m_turnFades = true;
    if (m_turn.moving())
        m_turnTimer->start();
    // Picks the search back up if it was abandoned on the way out.
    if (!m_finished && m_game.toMove() != m_human) {
        abandonSearch();
        advance();
        return;
    }
    refresh();
}

// The moves, not the position.
//
// A FEN would say where the pieces are and nothing else. Threefold repetition
// needs every position the game has passed through, and Undo needs the boards
// behind it — both of which ChessGame keeps privately and rebuilds itself from
// play(). Replaying the moves therefore restores all three from one list, with
// no second copy of the history to drift out of step with the first.
QByteArray ChessView::saveState() const
{
    // Nothing worth coming back to: a game already decided, or one nobody has
    // moved in. An empty state also clears whatever was stored before.
    if (m_game.isOver() || m_game.history().empty())
        return {};

    QByteArray blob;
    QDataStream out(&blob, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << kBlobVersion << qint32(m_level) << qint32(m_game.history().size());
    for (const chess::Move& m : m_game.history()) {
        out << qint8(m.from.row) << qint8(m.from.col) << qint8(m.to.row) << qint8(m.to.col)
            << qint8(m.promotion);
    }
    out << qint8(m_cursorRow) << qint8(m_cursorCol);
    return blob;
}

bool ChessView::restoreState(const QByteArray& blob)
{
    QDataStream in(blob);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 version = 0;
    qint32 level = 0;
    qint32 count = 0;
    in >> version >> level >> count;
    // A count from a corrupt file must not be trusted into a loop, but the
    // bound has to hold any game saveState() writes.
    if (version < 1 || version > kBlobVersion || in.status() != QDataStream::Ok || count < 0
        || count > kMaxSavedPlies)
        return false;
    // A level the menu does not offer is a damaged save: refused, as Reversi
    // refuses one, rather than clamped into a level nobody chose.
    if (level < int(chess::Level::Easy) || level > int(chess::Level::Hard))
        return false;

    // Played into a game of its own, so a stream that turns out to be nonsense
    // leaves the board already on screen alone.
    chess::ChessGame game;
    for (qint32 i = 0; i < count; ++i) {
        if (game.isOver())
            return false;
        qint8 fromRow = 0;
        qint8 fromCol = 0;
        qint8 toRow = 0;
        qint8 toCol = 0;
        qint8 promotion = 0;
        in >> fromRow >> fromCol >> toRow >> toCol >> promotion;
        if (in.status() != QDataStream::Ok)
            return false;

        chess::Move wanted;
        wanted.from = { int(fromRow), int(fromCol) };
        wanted.to = { int(toRow), int(toCol) };
        wanted.promotion = chess::PieceType(promotion);
        // Matched against the legal moves rather than trusted: it proves the
        // saved game is one this build would play, and the castling and
        // en-passant flags come back set by the generator rather than by the
        // file.
        const std::vector<chess::Move> legal = game.legalMoves();
        const auto found = std::find(legal.begin(), legal.end(), wanted);
        if (found == legal.end())
            return false;
        game.play(*found);
    }
    if (game.isOver())
        return false; // decided since it was saved; nothing to resume into

    // The cursor, where the save carries one. Read after the moves so a
    // version 1 blob -- which has nothing here -- is still a clean read.
    if (version >= 2) {
        qint8 cursorRow = 0;
        qint8 cursorCol = 0;
        in >> cursorRow >> cursorCol;
        if (in.status() != QDataStream::Ok || !chess::Square { cursorRow, cursorCol }.valid())
            return false;
        m_cursorRow = cursorRow;
        m_cursorCol = cursorCol;
    }

    m_game = game;
    m_hintsUsed = 0;
    abandonSearch();
    clearFlights();
    m_settle.clear();
    m_level = chess::Level(level);
    const QString wanted = QStringLiteral("chess-level-%1").arg(int(m_level)); // untranslated: an object name
    for (QAction* a : m_actions) {
        if (a->isCheckable() && a->objectName() == wanted)
            a->setChecked(true);
    }

    m_selected.reset();
    m_selectedMoves.clear();
    m_lastMove = m_game.history().empty() ? std::optional<chess::Move> {}
                                          : std::optional<chess::Move> { m_game.history().back() };
    m_thinking = false;
    m_finished = false;
    m_winCounted = false;
    m_undoAction->setEnabled(m_game.canUndo());
    // Not refresh(): if it is the engine's move, the game has to carry on from
    // where it stopped rather than sit waiting for a click that does nothing.
    advance();
    update();
    return true;
}

void ChessView::advance(const QString& message)
{
    m_hint.clear(); // every change of position comes through here
    m_side.showNewest();
    if (m_game.isOver()) {
        m_finished = true;
        refresh();
        announceResult();
        return;
    }

    refresh(message);

    if (m_game.toMove() != m_human) {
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

void ChessView::playEngineMove()
{
    // A scheduled search can outlive the position it was scheduled for. New
    // Game, Undo and a level change all call abandonSearch(), which discards an
    // answer already in flight -- but none of them can cancel a singleShot that
    // has not fired yet, and when it does fire startSearch() captures the CURRENT
    // board and the CURRENT generation, so engineMoveReady's generation test
    // passes and the engine plays the human's move on a board it was never
    // launched for. m_thinking is the flag to read: advance() is the only thing
    // that sets it and every abandon path clears it, so it says whether this
    // timer is still the live one.
    if (m_paused || m_finished || !m_thinking || m_game.toMove() == m_human)
        return;
    startSearch();
}

void ChessView::startSearch()
{
    ++m_searchesStarted;
    if (m_search == nullptr) {
        m_search = new QFutureWatcher<SearchResult>(this);
        connect(m_search, &QFutureWatcherBase::finished, this, [this] {
            // isCanceled() guards the case where the watcher was pointed at a
            // new search before this one reported: there is nothing to read.
            if (!m_search->isCanceled() && m_search->future().resultCount() > 0)
                engineMoveReady(m_search->result());
        });
    }

    // Everything the search needs, BY VALUE. The worker must not reach back
    // into the game: Board is copied per node by design and nothing is shared,
    // which is exactly what makes this safe to move off the GUI thread.
    const Board position = m_game.board();
    const Level level = m_level;
    const quint64 generation = m_generation;
    // Drawn here on the main thread, so the order of seeds follows the order
    // searches start in, not the order workers reach them (GHUB-0308).
    const unsigned seed = dealSeed();
    m_search->setFuture(QtConcurrent::run([position, level, generation, seed] {
        SearchResult result;
        result.generation = generation;
        result.found = chooseMove(position, level, result.move, seed);
        return result;
    }));
}

void ChessView::abandonSearch()
{
    // The answer in flight is now about a board that no longer exists. Bumping
    // the generation is what discards it; the worker runs on and harms nothing.
    ++m_generation;
    m_thinking = false;
}

void ChessView::engineMoveReady(const SearchResult& result)
{
    // The game moved on while this was being worked out -- a new game, an undo,
    // a change of level, or the hub leaving the page. Drop it.
    if (result.generation != m_generation)
        return;

    // Defence in depth for the same hazard playEngineMove() guards: a result
    // whose turn is no longer the engine's is not ours to play.
    if (m_finished || m_game.toMove() == m_human)
        return;

    m_thinking = false;
    const Move move = result.move;
    if (!result.found) {
        advance();
        return;
    }

    const bool capture = !m_game.board().at(move.to).empty() || move.enPassant;
    const QString text = QString::fromStdString(m_game.board().notation(move));
    const Board before = m_game.board();
    m_game.play(move);
    launchMove(move, before);
    m_lastMove = move;
    Sound::instance().play(capture ? Sound::kDiscFlip : Sound::kDiscPlace);

    // Through advance(), not around it. This used to re-implement advance()'s
    // over-check, refresh and announce inline -- a second path through the
    // function docs/design.md calls the single point that moves the game on.
    // The two agreed, but that second path is the structural reason the
    // stale-timer defect was reachable at all, and closing it is what stops
    // the next one.
    advance(m_game.board().inCheck() ? tr("Computer played %1 — check!").arg(text)
                                     : tr("Computer played %1.").arg(text));
}

namespace {

QString pieceWord(PieceType type)
{
    switch (type) {
    case PieceType::Queen:  return ChessView::tr("queen");
    case PieceType::Rook:   return ChessView::tr("rook");
    case PieceType::Bishop: return ChessView::tr("bishop");
    case PieceType::Knight: return ChessView::tr("knight");
    case PieceType::King:   return ChessView::tr("king");
    default:                return ChessView::tr("pawn");
    }
}

QString squareWord(Square s) { return QString::fromStdString(squareName(s)); }

// A hint's reason in words. Each sentence says only what reasonFor() checked.
QString reasonSentence(const Board& board, const Move& move, const HintReason& r)
{
    const QString piece = pieceWord(r.piece);
    const QString mover = pieceWord(board.at(move.from).type);
    const QString at = squareWord(r.at);
    const QString to = squareWord(move.to);
    switch (r.why) {
    case HintWhy::None: break;
    case HintWhy::Mate: return ChessView::tr("It is checkmate. You win the game.");
    case HintWhy::EndsCheck:
        return r.count == 1 ? ChessView::tr("Your king is in check, and this is the only move that ends it.")
                            : ChessView::tr("Your king is in check, and this move ends it.");
    case HintWhy::OnlyMove: return ChessView::tr("It is the only move you are allowed to make.");
    case HintWhy::Promotes: return ChessView::tr("Your pawn reaches the far side and becomes a %1.").arg(piece);
    case HintWhy::WinsFree: return ChessView::tr("It takes the %1, and nothing can take back.").arg(piece);
    case HintWhy::WinsBigger:
        return ChessView::tr("It takes the %1, which is worth more than your %2.").arg(piece, mover);
    case HintWhy::MovesToSafety:
        return ChessView::tr("The computer could win your %1 on %2. On %3 it is safe.").arg(piece, at, to);
    case HintWhy::GuardsPiece:
        return ChessView::tr("The computer could win your %1 on %2. This keeps it safe.").arg(piece, at);
    case HintWhy::ChecksAndHits:
        return ChessView::tr("It gives check, and attacks the %1 on %2 as well.").arg(piece, at);
    case HintWhy::HitsTwo:
        return ChessView::tr("It attacks two pieces at once. One is the %1 on %2.").arg(piece, at);
    case HintWhy::GivesCheck: return ChessView::tr("It puts the computer's king in check.");
    case HintWhy::Hits: return ChessView::tr("It attacks the %1 on %2, and could win it next.").arg(piece, at);
    case HintWhy::EvenSwap:
        return ChessView::tr("It takes the %1. If the computer takes back, the swap is even.").arg(piece);
    case HintWhy::Castles:
        return ChessView::tr("It moves your king away from the middle and brings the rook into play.");
    case HintWhy::ClearRun: return ChessView::tr("No enemy pawn stands in this pawn's way to the far side.");
    case HintWhy::MoreSquares:
        return ChessView::tr("From %1 your %2 can go to %3 squares. From %4 it has %5.")
            .arg(to, piece)
            .arg(r.count)
            .arg(at)
            .arg(r.before);
    case HintWhy::TakesCentre: return ChessView::tr("It puts a pawn in the middle of the board.");
    case HintWhy::OpensLine: return ChessView::tr("It clears the way for your %1 on %2.").arg(piece, at);
    case HintWhy::Searched: return ChessView::tr("Looking a few moves ahead, the computer liked this move best.");
    }
    return {};
}

} // namespace

void ChessView::showHint()
{
    clearFlights();
    if (m_finished || m_thinking || m_game.toMove() != m_human)
        return;
    // A fixed seed: asking twice about one position names one move.
    const bool asked = m_hint.press([board = m_game.board()] {
        BoardHint::Answer a;
        Move move;
        if (!chooseMove(board, Level::Hard, move, 1))
            return a;
        a.which = { move.from.col, move.from.row, 1, 1 };
        a.where = { move.to.col, move.to.row, 1, 1 };
        const QString piece = pieceWord(board.at(move.from).type);
        const QString from = squareWord(move.from);
        const QString to = squareWord(move.to);
        a.whichText = tr("Look at your %1 on %2. Press Hint again to see where it goes.").arg(piece, from);
        a.whereText = move.castle
            ? tr("Castle: move your king from %1 to %2, and the rook follows. Press Hint again to see why.").arg(from, to)
            : tr("Move your %1 from %2 to %3. Press Hint again to see why.").arg(piece, from, to);
        a.whyText = reasonSentence(board, move, reasonFor(board, move));
        return a;
    });
    if (asked) {
        ++m_hintsUsed;
        refresh();
    }
}

void ChessView::launchMove(const Move& move, const Board& before)
{
    // A reply played before the last slide landed: that one lands now, so two
    // moves are never in the air at once.
    clearFlights();

    const auto slide = [this](Square from, Square to) {
        cardflight::Flight f;
        f.from = QPointF(from.col, from.row);
        f.to = QPointF(to.col, to.row);
        f.speed = 2.2;
        f.destination = to.row * kFiles + to.col;
        m_flights.push_back(f);
    };
    slide(move.from, move.to);
    if (move.castle) {
        // The king has gone two files; the rook comes round to the square it
        // crossed.
        const CastleRookFiles rook = castleRookFiles(move.to.col > move.from.col);
        slide({ move.from.row, rook.from }, { move.from.row, rook.to });
    }

    // En passant takes a pawn beside the destination, not on it.
    const Square takenAt = move.enPassant ? Square { move.from.row, move.to.col } : move.to;
    if (!before.at(takenAt).empty())
        m_taken = std::make_pair(takenAt, before.at(takenAt));

    // The piece settles as it lands, and a good move of yours glints: a piece
    // taken, a pawn promoted, a mate.
    const int home = move.to.row * kFiles + move.to.col;
    const double arrives = 1.0 / m_flights.front().speed;
    m_settle.hurry();
    m_settle.drop(move.from.row * kFiles + move.from.col);
    m_settle.drop(home);
    m_settle.land(home, arrives);
    const bool good = m_taken || move.promotion != PieceType::None || m_game.result() != Result::Playing;
    if (before.at(move.from).colour == m_human && good && m_game.result() != Result::Draw)
        m_settle.glint(home, arrives);

    if (m_flightTimer == nullptr) {
        m_flightTimer = new QTimer(this);
        // 16ms is the frame budget the bench in gameshub_uitest measures.
        m_flightTimer->setInterval(cardflight::kFrameMs);
        connect(m_flightTimer, &QTimer::timeout, this, [this] {
            // Only the stretch of board a slide crosses changes; a whole 4K
            // window a tick cost 12.7 ms (GHUB-0345, boards-21).
            update(slideRegion());
            if (!cardflight::advance(m_flights, cardflight::kFrameSeconds))
                clearFlights();
        });
    }
    m_flightTimer->start();
}

void ChessView::clearFlights()
{
    m_flights.clear();
    m_taken.reset();
    if (m_flightTimer != nullptr)
        m_flightTimer->stop();
    update();
}

PieceType ChessView::choosePromotion()
{
    QMessageBox box(this);
    box.setWindowTitle(tr("Promotion"));
    box.setText(tr("Your pawn reaches the last rank."));
    box.setInformativeText(tr("What should it become?"));

    const PieceType offered[4] = { PieceType::Queen, PieceType::Rook, PieceType::Bishop,
                                   PieceType::Knight };
    QAbstractButton* buttons[4] {};
    for (int i = 0; i < 4; ++i)
        buttons[i] = box.addButton(pieceName(offered[i]), QMessageBox::AcceptRole);
    box.setDefaultButton(qobject_cast<QPushButton*>(buttons[0]));
    box.exec();

    for (int i = 0; i < 4; ++i) {
        if (box.clickedButton() == buttons[i])
            return offered[i];
    }
    // Closing the dialog without choosing still has to produce a legal move,
    // and a queen is what all but a handful of promotions want.
    return PieceType::Queen;
}

const char* ChessView::jingleFor(Result result, Colour human)
{
    const Result won = human == Colour::White ? Result::WhiteWins : Result::BlackWins;
    const Result lost = human == Colour::White ? Result::BlackWins : Result::WhiteWins;
    if (result == won)
        return Sound::kWin;
    if (result == lost)
        return Sound::kLose;
    // A draw is neither, so it gets no jingle rather than the losing one --
    // Draughts' rule since GHUB-0169.
    return nullptr;
}

void ChessView::announceResult()
{
    const Result result = m_game.result();
    const bool playerWon = result == (m_human == Colour::White ? Result::WhiteWins
                                                               : Result::BlackWins);
    const bool drawn = result == Result::Draw;
    if (const char* jingle = jingleFor(result, m_human))
        Sound::instance().play(jingle);

    int wins = Scores::instance().best(winsKey());
    if (playerWon && !m_winCounted) {
        ++wins;
        Scores::instance().recordHigh(winsKey(), wins);
        m_winCounted = true;
    }

    QMessageBox box(this);
    box.setWindowTitle(tr("Game over"));
    if (drawn)
        box.setText(tr("Drawn."));
    else
        box.setText(playerWon ? tr("Checkmate — you win!")
                              : tr("Checkmate — the computer wins."));
    box.setInformativeText(drawn ? tr("%1\nGames won: %2.")
                                       .arg(drawText(m_game.drawReason()))
                                       .arg(wins)
                                 : tr("Moves played: %1.\nGames won: %2.")
                                       .arg(m_game.history().size())
                                       .arg(wins));
    QAbstractButton* again = box.addButton(tr("Play Again"), QMessageBox::AcceptRole);
    box.addButton(tr("Close"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == again)
        newGame();
}

void ChessView::refresh(const QString& message)
{
    // Seat 0 is you, seat 1 the computer; a finished game lights nobody
    // (GHUB-0063 § 4.2).
    m_turn.setSeat(m_finished ? -1 : (m_game.toMove() == m_human ? 0 : 1), m_turnFades);
    if (m_turnFades && m_turn.moving() && !m_turnTimer->isActive())
        m_turnTimer->start();
    update();

    QString state;
    if (!message.isEmpty())
        state = message;
    else if (m_finished)
        state = tr("Game over.");
    else if (m_thinking)
        state = tr("Computer thinking…");
    else if (m_game.toMove() == m_human)
        state = m_game.board().inCheck() ? tr("You are in check.")
                                         : tr("Your move.");
    else
        state = tr("Computer to move.");

    m_caption = state;
    QString line = tr("%1   Material %2 — %3   Won %4")
                       .arg(state)
                       .arg(m_game.board().material(m_human))
                       .arg(m_game.board().material(other(m_human)))
                       .arg(Scores::instance().best(winsKey()));
    if (m_hintsUsed > 0)
        line = tr("%1   Hints %2").arg(line).arg(m_hintsUsed);
    Q_EMIT statusChanged(line);
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

void ChessView::stepTurnLight()
{
    if (!m_turn.step(Theme::kTurnLightTickMs))
        m_turnTimer->stop();
    update(turnLightRegion());
}

QRegion ChessView::slideRegion() const
{
    // Each slide's two squares and the board between them, with half a square
    // round it for the piece's shadow, which reaches below its square.
    const QRect r = boardRect();
    const double cell = r.width() / double(kFiles);
    QRegion dirty;
    for (const cardflight::Flight& f : m_flights) {
        const QRectF from(r.x() + f.from.x() * cell, r.y() + f.from.y() * cell, cell, cell);
        const QRectF to(r.x() + f.to.x() * cell, r.y() + f.to.y() * cell, cell, cell);
        const double room = cell * 0.5;
        dirty += from.united(to).adjusted(-room, -room, room, room).toAlignedRect();
    }
    return dirty;
}

QRegion ChessView::turnLightRegion() const
{
    QRegion dirty;
    for (int seat : { 0, 1 })
        dirty += turnBand(seat).toAlignedRect().adjusted(-1, -1, 1, 1);
    return dirty;
}

QRectF ChessView::frameRect() const
{
    return boardFrame().around(QRectF(boardRect()), kFiles);
}

QRectF ChessView::turnBand(int seat) const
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

BoardSide::Place ChessView::boardPlace() const
{
    // Under the legibility switch the board gives up a strip at the bottom for
    // the caption, and moves up by it, so the sentence never covers a piece.
    const int band = int(captionBand(QRectF(rect())));
    // Room outside the frame, top and bottom, for the two turn bands.
    const int depth = Theme::turnBandDepth(height() - band);
    const int cell = boardFrame().largestCell(std::min(width(), height() - band - 2 * depth), kFiles);
    const int side = cell * kFiles;
    const QRect natural((width() - side) / 2, (height() - band - side) / 2, side, side);
    return m_side.place(natural, kFiles, boardFrame().widthFor(cell) + BoardFrame::kMargin, size());
}

std::optional<Square> ChessView::squareAt(QPointF pos) const
{
    const QRect r = boardRect();
    if (!r.contains(pos.toPoint()))
        return std::nullopt;
    const double cell = r.width() / double(kFiles);
    const Square s { int((pos.y() - r.y()) / cell), int((pos.x() - r.x()) / cell) };
    return s.valid() ? std::optional<Square>(s) : std::nullopt;
}

std::vector<Move> ChessView::movesFrom(Square s) const
{
    std::vector<Move> out;
    for (const Move& m : m_game.legalMoves())
        if (m.from == s)
            out.push_back(m);
    return out;
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void ChessView::paintEvent(QPaintEvent* event)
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

    const double cell = r.width() / double(kFiles);

    const int rim = boardFrame().widthFor(cell);
    Theme::paintWoodFrame(p, r, rim, 7);

    for (int row = 0; row < kRanks; ++row)
        for (int col = 0; col < kFiles; ++col)
            p.fillRect(QRectF(r.x() + col * cell, r.y() + row * cell, cell, cell),
                       (row + col) % 2 ? ChessArt::kDarkSquare : ChessArt::kLightSquare);

    const auto squareRect = [&](Square s) {
        return QRectF(r.x() + s.col * cell, r.y() + s.row * cell, cell, cell);
    };

    // The move just played, so the computer's reply is easy to follow.
    if (m_lastMove) {
        p.setPen(Qt::NoPen);
        // Faint enough to be missed at 70; the switch is exactly the player who
        // would miss it, so it goes to a wash you cannot look past.
        p.setBrush(QColor(0xff, 0xd5, 0x4f, Legibility::instance().enabled() ? 150 : 70));
        for (const Square& s : { m_lastMove->from, m_lastMove->to })
            p.drawRect(squareRect(s));
    }

    // A king in check has to be impossible to miss.
    if (!m_finished && m_game.board().inCheck()) {
        const Square king = m_game.board().kingSquare(m_game.toMove());
        if (king.valid()) {
            QRadialGradient glow(squareRect(king).center(), cell * 0.6);
            glow.setColorAt(0.0, QColor(0xe0, 0x3b, 0x2f, 190));
            glow.setColorAt(1.0, QColor(0xe0, 0x3b, 0x2f, 0));
            p.setPen(Qt::NoPen);
            p.setBrush(glow);
            p.drawRect(squareRect(king));
        }
    }

    // Where the selected piece can go: a dot on an empty square, a ring around
    // a piece it can take.
    p.setPen(Qt::NoPen);
    for (const Move& m : m_selectedMoves) {
        if (!m_side.dots())
            break;
        const QRectF box = squareRect(m.to);
        const bool capture = !m_game.board().at(m.to).empty() || m.enPassant;
        if (capture) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(0x66, 0xe0, 0x8a, 200), std::max(2.0, cell * 0.07)));
            p.drawEllipse(box.center(), cell * 0.42, cell * 0.42);
            p.setPen(Qt::NoPen);
        } else {
            p.setBrush(QColor(0x66, 0xe0, 0x8a, 150));
            p.drawEllipse(box.center(), cell * 0.14, cell * 0.14);
        }
    }

    if (m_selected) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0xff, 0xd5, 0x4f), std::max(2.0, cell * 0.06)));
        p.drawRect(squareRect(*m_selected));
    }

    const auto paintPieceIn = [&](const QRectF& box, const Piece& piece) {
        ChessArt::paintPiece(p, box.adjusted(cell * 0.06, cell * 0.04, -cell * 0.06, -cell * 0.02),
                             piece.type, piece.colour);
    };
    const auto arriving = [this](int row, int col) {
        return std::any_of(m_flights.begin(), m_flights.end(), [&](const cardflight::Flight& f) {
            return f.destination == row * kFiles + col;
        });
    };
    for (int row = 0; row < kRanks; ++row) {
        for (int col = 0; col < kFiles; ++col) {
            const Piece piece = m_game.board().at(row, col);
            if (!piece.empty() && !arriving(row, col))
                paintPieceIn(m_settle.settled(squareRect({ row, col }), row * kFiles + col), piece);
        }
    }
    if (m_taken)
        paintPieceIn(squareRect(m_taken->first), m_taken->second);
    // Over the board, so a slide crossing other pieces is never hidden by one.
    for (const cardflight::Flight& f : m_flights) {
        const QPointF at = cardflight::positionOf(f);
        const Square dest { f.destination / kFiles, f.destination % kFiles };
        paintPieceIn(QRectF(r.x() + at.x() * cell, r.y() + at.y() * cell, cell, cell),
                     m_game.board().at(dest));
    }

    // Files and ranks, engraved on the frame — the notation in the status line
    // is unreadable without them.
    // After the pieces, whose shadows reach the frame. Sized by the frame, so
    // they stay on it. The files' baseline is set by the ink from the top of b
    // to the tail of g; a line box would hang the tail off the edge.
    QFont labels = font();
    labels.setBold(true);
    // Smaller where a tall typeface would leave no bare wood either side.
    QRectF ink;
    for (int px = std::max(1, int(std::lround(rim * 0.92)));; --px) {
        labels.setPixelSize(px);
        ink = QFontMetricsF(labels).tightBoundingRect(QStringLiteral("bg")); // untranslated: measured, never shown
        if (px == 1 || ink.height() <= rim - 4.0)
            break;
    }
    p.setFont(labels);
    p.setPen(Theme::kGold);
    const QFontMetricsF metrics(labels);
    const double baseline = r.y() + r.height() + (rim - ink.height()) / 2.0 - ink.top();
    for (int i = 0; i < kFiles; ++i) {
        const QString file(QChar('a' + i));
        p.drawText(QPointF(r.x() + (i + 0.5) * cell - metrics.horizontalAdvance(file) / 2.0, baseline), file);
        p.drawText(QRectF(r.x() - rim, r.y() + i * cell, rim, cell),
                   Qt::AlignCenter | Qt::TextDontClip, QString::number(kRanks - i));
    }

    m_settle.paintGlints(p);

    m_hint.paintRings(p, QRectF(r), QSize(kFiles, kFiles), legible);

    // The keyboard cursor, over the pieces: it says where the next Space lands,
    // so nothing may sit on top of it. The lifted-piece highlight above is a
    // plain line UNDER the pieces, which is what keeps the two cues apart.
    // Only once the keys are in use (GHUB-0219).
    if (keyboardCursorShown() && !m_hint.hidesCursor())
        Theme::paintCellCursor(p, squareRect({ m_cursorRow, m_cursorCol }),
                               Legibility::instance().enabled());

    paintStatusCaption(p, QRectF(rect()));

    const QRectF surface(0, 0, width(), height() - captionBand(QRectF(rect())));
    const QRectF frame = frameRect();
    std::vector<QRectF> free = BoardHint::besideBoard(frame, surface);
    if (!place.column.isEmpty()) {
        // The hint's words go at the foot of the column. A slide's tick does
        // not reach the column, so it does not pay for it.
        const bool hinting = m_hint.step() != BoardHint::Step::Off;
        if (hinting || event->rect().intersects(place.column.toAlignedRect()))
            free = { m_side.paint(p, place.column, cell, sideContent(), font(), legible, hinting) };
    }
    std::vector<int> worth;
    if (!m_hint.sentence().isEmpty())
        for (int i = 0; i < kRanks * kFiles; ++i)
            worth.push_back(m_game.board().at(i / kFiles, i % kFiles).empty() ? 0 : 1);
    m_hint.paintSentence(p, free, QRectF(r), QSize(kFiles, kFiles), surface, legible, worth);
}

BoardSide::Content ChessView::sideContent() const
{
    BoardSide::Content content;
    const std::vector<Piece> taken = m_game.taken();
    for (const Colour lost : { Colour::White, Colour::Black }) {
        std::vector<BoardSide::Pile>& piles = lost == m_human ? content.byComputer : content.byYou;
        for (const PieceType type : { PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight,
                                      PieceType::Pawn }) {
            const auto count = std::count_if(taken.begin(), taken.end(), [&](const Piece& piece) {
                return piece.type == type && piece.colour == lost;
            });
            if (count > 0)
                piles.push_back({ [type, lost](QPainter& p, const QRectF& box) {
                                     ChessArt::paintPiece(p, box, type, lost);
                                 },
                                  int(count) });
        }
    }
    content.tray = ChessArt::kDarkSquare;
    content.plies = int(m_game.history().size());
    content.move = [this](int ply) { return QString::fromStdString(m_game.notationAt(std::size_t(ply))); };
    content.widestMove = QStringLiteral("Qd8xd4+"); // untranslated: chess notation
    return content;
}

void ChessView::sideChanged()
{
    refresh(m_side.wanted() && boardPlace().column.isEmpty()
                ? tr("There is no room beside the board. Make the window wider to see it.")
                : QString());
}

void ChessView::wheelEvent(QWheelEvent* event)
{
    if (!m_side.scroll(*event, boardPlace().column, int(m_game.history().size())))
        GameView::wheelEvent(event);
}

void ChessView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;

    const std::optional<Square> clicked = squareAt(event->position());
    if (!clicked) {
        // Off the board: the rules text promises "click anywhere else" puts
        // a lifted piece back down, the margin included.
        if (m_selected) {
            m_selected.reset();
            m_selectedMoves.clear();
            refresh();
            update();
        }
        return;
    }

    // The cursor follows the mouse, so the two ways of playing never disagree
    // about where you are on the board.
    m_cursorRow = clicked->row;
    m_cursorCol = clicked->col;
    update();
    pressSquare(*clicked);
}

void ChessView::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Left:  m_cursorCol = std::max(0, m_cursorCol - 1); break;
    case Qt::Key_Right: m_cursorCol = std::min(kFiles - 1, m_cursorCol + 1); break;
    case Qt::Key_Up:    m_cursorRow = std::max(0, m_cursorRow - 1); break;
    case Qt::Key_Down:  m_cursorRow = std::min(kRanks - 1, m_cursorRow + 1); break;
    case Qt::Key_H:
        showHint();
        return;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        pressSquare(Square { m_cursorRow, m_cursorCol });
        return;
    case Qt::Key_Escape:
        // Putting a lifted piece back down. The mouse does this by clicking an
        // empty square, which the keyboard can do too -- but a player who has
        // moved the cursor onto a destination and changed their mind should
        // not have to hunt for a square that means "no".
        m_selected.reset();
        m_selectedMoves.clear();
        refresh();
        return;
    default:
        GameView::keyPressEvent(event);
        return;
    }
    m_hint.cursorMoved();
    update();
}

void ChessView::pressSquare(Square pressed)
{
    // First, and whoever's turn it is: the piece arriving here is hidden until
    // it lands, and must not be lifted unseen.
    clearFlights();
    if (m_finished || m_thinking || m_game.toMove() != m_human)
        return;

    // Pressing a highlighted destination plays that move.
    if (m_selected) {
        std::vector<Move> matching;
        for (const Move& m : m_selectedMoves)
            if (m.to == pressed)
                matching.push_back(m);

        if (!matching.empty()) {
            Move chosen = matching.front();
            if (matching.size() > 1) {
                const PieceType promotion = choosePromotion();
                for (const Move& m : matching)
                    if (m.promotion == promotion)
                        chosen = m;
            }

            const bool capture = !m_game.board().at(chosen.to).empty() || chosen.enPassant;
            const Board before = m_game.board();
            m_game.play(chosen);
            launchMove(chosen, before);
            m_lastMove = chosen;
            m_undoAction->setEnabled(true);
            Sound::instance().play(capture ? Sound::kDiscFlip : Sound::kDiscPlace);
            m_selected.reset();
            m_selectedMoves.clear();
            advance();
            return;
        }
    }

    // Otherwise select one of the player's own pieces that has a move.
    if (m_game.board().at(pressed).is(m_human)) {
        std::vector<Move> moves = movesFrom(pressed);
        if (moves.empty()) {
            refresh(m_game.board().inCheck()
                        ? tr("You are in check — that piece cannot help.")
                        : tr("That piece has no legal move."));
            return;
        }
        m_selected = pressed;
        m_selectedMoves = std::move(moves);
        refresh();
        return;
    }

    m_selected.reset();
    m_selectedMoves.clear();
    refresh();
}
