#pragma once

#include "ai.h"
#include "board.h"
#include "boardhint.h"
#include "cards/cardflight.h"
#include "gameview.h"
#include "settle.h"

#include <QFutureWatcher>
#include <QTimer>

#include <optional>
#include <vector>

class QActionGroup;

class ReversiView : public GameView
{
    Q_OBJECT

public:
    explicit ReversiView(QWidget* parent = nullptr);

    // How many engine searches have started, so a check can see a stale
    // think-delay timer start a second one (GHUB-0308).
    int searchesStarted() const { return m_searchesStarted; }
    // GHUB-0443: the hint on show, and how many this game has asked for.
    const BoardHint& hintForTest() const { return m_hint; }
    int hintsUsed() const { return m_hintsUsed; }

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as this game plays it (GHUB-0016).
    QString rulesText() const override;
    // No cards on this board. Said out loud because the base now answers
    // -1 for "nobody answered", so a game that simply forgot is no longer
    // indistinguishable from one with nothing to measure.
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    // Not a QTimer, but the same duty: an answer arriving for a board the hub
    // has left must not place a disc on it.
    void deactivate() override;
    TurnLight turnLight() const override { return m_turn.value(); }
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;

    // Which jingle a finished game earns, or nullptr for a draw. Public for
    // the reason ChessView::jingleFor is: the result box is modal.
    static const char* jingleFor(int mine, int theirs);

    // How many captured discs are still turning over, which no rendered
    // picture can answer -- see KlondikeView::flightsInTheAir.
    int flightsInTheAir() const { return int(m_flights.size()); }
    // A disc mid-turn is what settle() in the UI test waits on (GHUB-0205).
    bool hasPendingAnimation() const override { return !m_flights.empty() || m_settle.playing(); }
    // GHUB-0449: what is settling or glinting, for a test.
    const Settle& settleForTest() const { return m_settle; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    // GHUB-0168. Arrow keys move the cursor, Space or Return plays the cell
    // under it. Sudoku is the pattern; the focus policy set in the constructor
    // is what makes any of it reachable.
    void keyPressEvent(QKeyEvent* event) override;
    QSize sizeHint() const override { return { 520, 520 }; }
    QSize minimumSizeHint() const override { return { 280, 280 }; }

    // Where the keyboard cursor is, as (column, row). Protected so a test can
    // read it without a copy of the geometry, the same reason boardRect() is.
    QPoint cursorCell() const { return { m_cursorCol, m_cursorRow }; }

    // Protected rather than private so a test can click a cell without keeping
    // its own copy of this arithmetic. It had one, and GHUB-0063 reserved room
    // outside the frame for the turn bands: the copy went stale and the checks
    // built on it failed on geometry none of them is about. Same reason
    // HeartsView exposes handCardRect().
    QRect boardRect() const;
    // The wooden frame's outer edge.
    QRectF frameRect() const;

private:
    friend void reviewChecks();
    void buildActions();
    void newGame();
    void undo();
    // The single point that moves the game on: refreshes, handles forced
    // passes, and hands over to the engine when it is the computer's turn.
    void advance();
    void afterPass(quint64 generation);
    void playEngineMove();
    // One press of Hint (GHUB-0443); advance() clears it.
    void showHint();
    void refresh(const QString& message = {});
    void announceResult();
    // The one place a human move is applied, reached by a click and by the
    // keyboard alike. Both paths had the same guards and the same body; two
    // copies of that is how one of them goes stale.
    void playAt(Move m);

    // The strip outside the frame that carries a seat's turn light: yours
    // below the board, the computer's above it, because that is where you sit
    // (GHUB-0063 § 4.5). boardRect() reserves the room for both.
    QRectF turnBand(int seat) const;
    void stepTurnLight();
    std::optional<Move> cellAt(QPointF pos) const;

    // GHUB-0065. Every disc `m` captured turns over, nearest first, so the
    // eye can follow each line out from the disc just placed. `before` is the
    // board the move was played on. Called after the move, so the board is
    // already the truth and the turning is the picture catching up.
    void launchFlips(Move m, const Board& before);
    void clearFlights();

    struct Snapshot {
        Board board;
        // Defaulted for the reason draughts' is: a default-constructed snapshot
        // must hold a player rather than whatever was on the stack. Black is
        // the opening side.
        Player toMove = Player::Black;
        std::optional<Move> lastMove;
    };

    BoardHint m_hint { this };
    // GHUB-0449. Keyed by square, row * 8 + column.
    Settle m_settle { this, [this](int key) {
                         const QRect r = boardRect();
                         const double cell = r.width() / 8.0;
                         return QRectF(r.x() + key % 8 * cell, r.y() + key / 8 * cell, cell, cell)
                             .adjusted(cell * 0.10, cell * 0.10, -cell * 0.10, -cell * 0.10);
                     }, 1.0 };
    int m_hintsUsed = 0;

    QList<QAction*> m_actions;
    QAction* m_undoAction = nullptr;
    QActionGroup* m_levelGroup = nullptr;

    Board m_board;
    Player m_toMove = Player::Black;
    Player m_human = Player::Black;
    Difficulty m_difficulty = Difficulty::Medium;
    std::optional<Move> m_lastMove;
    std::vector<Move> m_hints;
    // The keyboard cursor. It starts on one of Black's four opening moves, so
    // the first press of Space plays rather than doing nothing. Saved from blob
    // version 2 (GHUB-0168); an older save leaves it where a fresh game
    // puts it.
    int m_cursorRow = 3;
    int m_cursorCol = 2;
    // A pass leaves the board looking exactly as it did, so the sentence is the
    // only sign it happened. Held here and carried into the next status rather
    // than emitted once, because the message after it used to arrive 320ms
    // later and wipe it.
    QString m_passNotice;
    std::vector<Snapshot> m_history;
    bool m_showHints = true;
    bool m_thinking = false;
    int m_searchesStarted = 0;
    // GHUB-0047. The search runs on a worker and the answer arrives back here;
    // see ChessView for the full reasoning. A search the game has outrun is
    // abandoned by generation rather than awaited, and m_paused stops one that
    // was merely SCHEDULED from setting off after the hub has gone.
    struct SearchResult {
        std::optional<Move> move;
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
    // GHUB-0063. m_turnFades is false until activate() has run, so a game
    // opened, restored or photographed shows its light at once instead of
    // fading it in.
    TurnLightState m_turn;
    bool m_turnFades = false;
    QTimer* m_turnTimer = nullptr;

    // One per disc turning over. Only the timing is used: `destination` is
    // row * kSize + column, and progress runs the turn from the old colour,
    // edge-on at the half, to the new. Nothing moves, so nothing here depends
    // on where the board is drawn.
    std::vector<cardflight::Flight> m_flights;
    QTimer* m_flightTimer = nullptr;
};
