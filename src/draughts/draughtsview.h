#pragma once

#include "boardhint.h"
#include "boardside.h"
#include "cards/cardflight.h"
#include "draughtsboard.h"
#include "draughtsrecord.h"
#include "gameview.h"
#include "settle.h"

#include <QFutureWatcher>
#include <QTimer>

#include <optional>
#include <utility>
#include <vector>

class QActionGroup;

class DraughtsView : public GameView
{
    Q_OBJECT

public:
    explicit DraughtsView(QWidget* parent = nullptr);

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
    QString captionText() const override { return m_caption; }
    void activate() override;
    // Not a QTimer, but the same duty: an answer arriving for a board the hub
    // has left must not move a piece on it.
    void deactivate() override;
    TurnLight turnLight() const override { return m_turn.value(); }
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;

    // How many legs of the last move are still to be travelled, which no
    // rendered picture can answer -- see KlondikeView::flightsInTheAir. A
    // plain step is one leg; a jump chain is one per jump.
    int flightsInTheAir() const { return int(m_flights.size()); }
    // How many jumped pieces are still on their squares, waiting for the
    // mover to pass over them. For the tests, for the same reason.
    int takenPiecesShown() const;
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
    bool canCancelWithEscape() const override { return m_selected.has_value() || m_chooseStep >= 0; }
    QSize sizeHint() const override { return { 560, 560 }; }
    QSize minimumSizeHint() const override { return { 320, 320 }; }

    // Protected rather than private so a test can click a cell without keeping
    // its own copy of this arithmetic. It had one, and GHUB-0063 reserved room
    // outside the frame for the turn bands: the copy went stale and the checks
    // built on it failed on geometry none of them is about. Same reason
    // HeartsView exposes handCardRect().
    QRect boardRect() const { return boardPlace().board; }
    // The wooden frame's outer edge.
    QRectF frameRect() const;
    // The board, and the column beside it for the taken pieces and the move
    // list (GHUB-0444).
    BoardSide::Place boardPlace() const;

    // Where the keyboard cursor is, as (column, row). Protected so a test can
    // read it without a copy of the geometry, the same reason boardRect() is.
    QPoint cursorCell() const { return { m_cursorCol, m_cursorRow }; }

private:
    friend void reviewChecks();
    void buildActions();
    void newGame();
    void undo();
    // The single point that moves the game on, as in Reversi.
    void advance();
    void playEngineMove();
    // One press of Hint (GHUB-0443); advance() clears it.
    void showHint();
    void refresh(const QString& message = {});
    // No winner is a draw.
    void announceResult(std::optional<Side> winner);
    // The one place a human move is applied. Two click paths reach it now --
    // an unambiguous destination, and a route chosen from several.
    void playMove(const DraughtsMove& m);

    // GHUB-0065. The piece `m` moved travels its route a leg at a time, and
    // each piece it jumps stays on the board until the mover has passed over
    // it. `before` is the board the move was played on, which is the only
    // place the jumped pieces are still recorded. Called after the move, so
    // the board is already the truth and the travel is the picture catching
    // up with it.
    void launchMove(const DraughtsMove& m, const DraughtsBoard& before);
    // Lands the move at once. Anything that changes the position calls it,
    // and so does a press: the arriving piece is hidden at its square until
    // it lands, and must never be lifted unseen.
    void clearFlights();
    // What a press on one square does: narrow a route, play a destination,
    // pick up a piece, or put down whatever was lifted. Reached by a click and
    // by the keyboard alike, so the two cannot drift apart.
    void pressSquare(Square pressed);
    void clearSelection();

    // The strip outside the frame that carries a seat's turn light: yours
    // below the board, the computer's above it, because that is where you
    // sit (GHUB-0063 § 4.5). boardRect() reserves the room for both.
    QRectF turnBand(int seat) const;
    void stepTurnLight();
    std::optional<Square> squareAt(QPointF pos) const;
    // Moves the human can make from the currently selected square.
    std::vector<DraughtsMove> movesFrom(Square s) const;

    struct Snapshot {
        DraughtsBoard board;
        // Defaulted so a default-constructed snapshot holds a side rather than
        // whatever was on the stack. Every snapshot the undo stack pushes sets
        // it; this is about the one nobody sets.
        Side toMove = Side::Red;
        // The gold highlight is painted from m_lastMove. Without it here, undo
        // restored the board and left the highlight on a move that had been
        // taken back -- the surface pointing at something that did not happen,
        // which is worse than pointing at nothing (GHUB-0160).
        std::optional<DraughtsMove> lastMove;
        std::size_t plies = 0; // how long m_record was
    };

    // What the column shows, and what one of its switches does when turned.
    BoardSide::Content sideContent() const;
    void sideChanged();
    BoardSide m_side { this, QStringLiteral("draughts"), // untranslated: settings group
                       [this] { sideChanged(); } };

    BoardHint m_hint { this };
    // GHUB-0449. Keyed by square, row * 8 + column.
    Settle m_settle { this, [this](int key) {
                         const QRect r = boardRect();
                         const double cell = r.width() / 8.0;
                         return QRectF(r.x() + key % 8 * cell, r.y() + key / 8 * cell, cell, cell)
                             .adjusted(cell * 0.12, cell * 0.12, -cell * 0.12, -cell * 0.12);
                     }, 1.0 };
    int m_hintsUsed = 0;

    QList<QAction*> m_actions;
    QAction* m_undoAction = nullptr;
    QActionGroup* m_levelGroup = nullptr;

    DraughtsBoard m_board;
    Side m_toMove = Side::Red;
    Side m_human = Side::Red;
    DraughtsLevel m_level = DraughtsLevel::Medium;

    std::optional<Square> m_selected;
    std::vector<DraughtsMove> m_selectedMoves;
    // The keyboard cursor. Red is the human and starts on rows 5 to 7, so row 5
    // puts the first press of Space on a piece that can move. Saved from blob
    // version 2 (GHUB-0168); an older save leaves it where a fresh game puts it.
    int m_cursorRow = 5;
    int m_cursorCol = 0;
    // Two capture chains from one square can finish on the SAME square while
    // taking different pieces -- routine for a king, and English draughts lets
    // you play either. The board used to take the first one it found. These
    // hold the candidates while the player says which, and the step index at
    // which they part company: that square is what is really being chosen.
    std::vector<DraughtsMove> m_choices;
    int m_chooseStep = -1;
    std::optional<DraughtsMove> m_lastMove;
    std::vector<Snapshot> m_history;
    DraughtsRecord m_record;
    bool m_thinking = false;
    int m_searchesStarted = 0;
    // GHUB-0047. The search runs on a worker and the answer arrives back here;
    // see ChessView for the full reasoning. A search the game has outrun is
    // abandoned by generation rather than awaited, and m_paused stops one that
    // was merely SCHEDULED from setting off after the hub has gone.
    struct SearchResult {
        DraughtsMove move;
        bool found = false;
        quint64 generation = 0;
    };
    void startSearch();
    void abandonSearch();
    void engineMoveReady(const SearchResult& result);
    QFutureWatcher<SearchResult>* m_search = nullptr;
    quint64 m_generation = 0;
    bool m_paused = false;
    // Restoring a save clears the undo history, so m_history.empty() alone reads
    // a resumed game as untouched and saveState() then returns {}, which the hub
    // treats as "delete the stored game". This says the position is worth keeping.
    bool m_resumed = false;
    bool m_finished = false;
    // This game's win is already in the score. Undo reopens a finished game,
    // and winning it again must not count it twice (GHUB-0286); only a new
    // game or a restored one clears it.
    bool m_winCounted = false;
    // GHUB-0063. m_turnFades is false until activate() has run, so a game
    // opened, restored or photographed shows its light at once instead of
    // fading it in.
    TurnLightState m_turn;
    bool m_turnFades = false;
    QTimer* m_turnTimer = nullptr;
    QString m_caption;

    // One per leg, measured in squares, (column, row), so a resize or the
    // legibility switch mid-move still lands the piece on its square. Every
    // leg's `destination` is the route's last square, row * kBoardSize +
    // column, and a leg is drawn only once the one before it has landed. The
    // Card goes unused -- what travels is whatever piece now stands there.
    std::vector<cardflight::Flight> m_flights;
    // The jumped pieces in the order they were jumped: the i-th goes when the
    // i-th leg lands.
    std::vector<std::pair<Square, Piece>> m_taken;
    int m_legs = 0;
    QTimer* m_flightTimer = nullptr;
};
