#pragma once

#include "boardhint.h"
#include "boardside.h"
#include "cards/cardflight.h"
#include "chessai.h"
#include "chessboard.h"
#include "gameview.h"
#include "settle.h"

#include <QFutureWatcher>
#include <QRegion>
#include <QTimer>

#include <optional>
#include <utility>
#include <vector>

class ChessView : public GameView
{
    Q_OBJECT

public:
    explicit ChessView(QWidget* parent = nullptr);

    // How many engine searches have started, so a check can see a stale
    // think-delay timer start a second one (GHUB-0308).
    int searchesStarted() const { return m_searchesStarted; }
    // GHUB-0443: the hint on show, and how many this game has asked for.
    const BoardHint& hintForTest() const { return m_hint; }
    int hintsUsed() const { return m_hintsUsed; }
    // GHUB-0444: the pieces taken and the moves played, as the column has them.
    const BoardSide& sideForTest() const { return m_side; }
    BoardSide::Content sideContentForTest() const { return sideContent(); }

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as this game plays it (GHUB-0016).
    QString rulesText() const override;
    // No cards on this board. Said out loud because the base now answers
    // -1 for "nobody answered", so a game that simply forgot is no longer
    // indistinguishable from one with nothing to measure.
    double smallestCardWidth() const override { return 0.0; }
    // The state sentence alone. The status line adds material and a win count
    // after it, which are worth a glance but not worth a line of the board.
    QString captionText() const override { return m_caption; }
    void activate() override;
    // Not a QTimer, but the same duty: an answer arriving for a board the hub
    // has left must not move a piece on it.
    void deactivate() override;
    TurnLight turnLight() const override { return m_turn.value(); }
    // A game in progress is kept as the moves that made it, and replayed to
    // restore it — see saveState() for why that beats storing the position.
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;

    // Which jingle a finished game earns, or nullptr for none. Public because
    // the result box is modal, and a modal dialog in an offscreen test hangs
    // rather than fails -- so the choice is checked here instead.
    static const char* jingleFor(chess::Result result, chess::Colour human);

    // Whether a moved piece is still sliding to its square, which no rendered
    // picture can answer -- see KlondikeView::flightsInTheAir. A castle slides
    // two.
    int flightsInTheAir() const { return int(m_flights.size()); }
    // Whether the piece a capture took is still drawn where it stood, waiting
    // for the taker to arrive. For the tests, for the same reason.
    bool showsTakenPiece() const { return m_taken.has_value(); }
    // A piece in the air is what settle() in the UI test waits on (GHUB-0205).
    bool hasPendingAnimation() const override { return !m_flights.empty() || m_settle.playing(); }
    // GHUB-0449: what is settling or glinting, for a test.
    const Settle& settleForTest() const { return m_settle; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    // GHUB-0168. Arrow keys move the cursor, Space or Return does to the square
    // under it what a click does, and Escape puts a lifted piece back down.
    // Sudoku is the pattern; the focus policy set in the constructor is what
    // makes any of it reachable.
    void keyPressEvent(QKeyEvent* event) override;
    bool canCancelWithEscape() const override { return m_selected.has_value(); }
    QSize sizeHint() const override { return { 620, 620 }; }
    QSize minimumSizeHint() const override { return { 360, 360 }; }

    // Where the keyboard cursor is, as (column, row). Protected so a test can
    // read it without a copy of the geometry, the same reason boardRect() is.
    QPoint cursorCell() const { return { m_cursorCol, m_cursorRow }; }

    // Protected rather than private so a test can click a square without
    // keeping its own copy of this arithmetic. It had one, and GHUB-0063 moved
    // the board: the copy went stale and eight checks failed on geometry that
    // had nothing to do with what they assert. Same reason HeartsView exposes
    // handCardRect().
    QRect boardRect() const { return boardPlace().board; }
    // The wooden frame's outer edge.
    QRectF frameRect() const;
    // The board, and the column beside it for the taken pieces and the move
    // list (GHUB-0444).
    BoardSide::Place boardPlace() const;
    // What one tick of a slide, or of the turn light, repaints.
    QRegion slideRegion() const;
    QRegion turnLightRegion() const;

private:
    friend void reviewChecks();
    void buildActions();
    void newGame();
    void undo();
    // The single point that moves the game on, as in Reversi and Draughts. The message is what the engine's
    // own reply needs to say; every other caller lets refresh() compose it.
    void advance(const QString& message = {});
    void playEngineMove();
    // One press of Hint (GHUB-0443); advance() clears it.
    void showHint();

    // GHUB-0047. The engine used to search inside the signal handler that
    // started it, on the thread that also paints and handles input, so the
    // window was genuinely frozen for the duration -- no repaint, no resize,
    // and on some desktops a "not responding" prompt. It now searches on a
    // worker and the answer arrives here.
    //
    // The cancellation is the part that matters, and the roadmap said so: a
    // search still running when the player starts a new game, changes level or
    // leaves the page has to be ABANDONED rather than awaited. It is abandoned
    // by generation: every search carries the number the game held when it set
    // off, and an answer whose number no longer matches is dropped on the
    // floor. The worker itself is left to finish -- it holds only copies, it
    // cannot touch the game, and stopping it would mean teaching the search to
    // poll a flag for no benefit the player can see.
    struct SearchResult {
        chess::Move move;
        bool found = false;
        quint64 generation = 0;
    };
    void startSearch();
    void abandonSearch();
    void engineMoveReady(const SearchResult& result);
    void refresh(const QString& message = {});
    void announceResult();
    // What a press on one square does: play a highlighted destination, or pick
    // up one of your own pieces, or put down whatever was lifted. Reached by a
    // click and by the keyboard alike, so the two cannot drift apart.
    void pressSquare(chess::Square s);

    // The strip outside the frame that carries a seat's turn light: yours
    // below the board, the computer's above it, because that is where you
    // sit (GHUB-0063 § 4.5). boardRect() reserves the room for both.
    QRectF turnBand(int seat) const;
    void stepTurnLight();
    std::optional<chess::Square> squareAt(QPointF pos) const;
    std::vector<chess::Move> movesFrom(chess::Square s) const;
    // Four moves share a destination when a pawn promotes, so the player has
    // to be asked which piece they want.
    chess::PieceType choosePromotion();

    // GHUB-0065. The piece `move` moved slides from its old square to its new
    // one, and a castle's rook beside it; `before` is the board the move was
    // played on, which is the only place the taken piece is still recorded.
    // Called after the move is played, so the board is already the truth and
    // the slide is only the picture catching up with it.
    void launchMove(const chess::Move& move, const chess::Board& before);
    // Lands every slide at once. Anything that changes the position calls it,
    // and so does a press: the arriving piece is hidden at its square until
    // it lands, and must never be picked up unseen.
    void clearFlights();

    // What the column shows, and what one of its switches does when turned.
    BoardSide::Content sideContent() const;
    void sideChanged();
    BoardSide m_side { this, QStringLiteral("chess"), // untranslated: settings group
                       [this] { sideChanged(); } };

    BoardHint m_hint { this };
    // GHUB-0449. Keyed by square, row * 8 + column.
    Settle m_settle { this, [this](int key) {
                         const QRect r = boardRect();
                         const double cell = r.width() / 8.0;
                         return QRectF(r.x() + key % 8 * cell, r.y() + key / 8 * cell, cell, cell);
                     } };
    int m_hintsUsed = 0;

    QList<QAction*> m_actions;
    QAction* m_undoAction = nullptr;

    chess::ChessGame m_game;
    chess::Colour m_human = chess::Colour::White;
    chess::Level m_level = chess::Level::Medium;

    std::optional<chess::Square> m_selected;
    std::vector<chess::Move> m_selectedMoves;
    // The keyboard cursor. Row 0 is rank 8, so row 6 is White's pawn rank and
    // the first press of Space lifts a piece that can move. Saved from blob
    // version 2 (GHUB-0168); an older save leaves it where a fresh game puts it.
    int m_cursorRow = 6;
    int m_cursorCol = 4;
    std::optional<chess::Move> m_lastMove;
    bool m_thinking = false;
    int m_searchesStarted = 0;
    QFutureWatcher<SearchResult>* m_search = nullptr;
    // Bumped by anything that makes a search in flight answer the wrong
    // question. Never reset, so a stale answer can never collide with it.
    quint64 m_generation = 0;
    // True between deactivate() and activate(). advance() schedules the search
    // on a short timer, so abandoning what is in flight is not enough on its
    // own: without this, a search SCHEDULED before the hub left would still set
    // off afterwards and play a move on a board nobody is looking at, which is
    // the fault GHUB-0073 recorded for Pinball in another form.
    bool m_paused = false;
    bool m_finished = false;
    // This game's win is already in the score. Undo reopens a finished game,
    // and winning it again must not count it twice (GHUB-0286); only a new
    // game or a restored one clears it.
    bool m_winCounted = false;
    QString m_caption;
    // GHUB-0063. m_turnFades is false until activate() has run, so a game
    // opened, restored or photographed shows its light at once instead of
    // fading it in.
    TurnLightState m_turn;
    bool m_turnFades = false;
    QTimer* m_turnTimer = nullptr;

    // Measured in squares, (column, row), not pixels: the board can resize or
    // the legibility switch move it mid-slide, and a slide in squares still
    // lands on its square. `destination` is row * kFiles + column. The Card
    // goes unused -- what slides is whatever piece now stands there.
    std::vector<cardflight::Flight> m_flights;
    // The piece the move took, drawn where it stood until the taker arrives,
    // so the player sees what was taken rather than a square already empty.
    std::optional<std::pair<chess::Square, chess::Piece>> m_taken;
    QTimer* m_flightTimer = nullptr;
};
