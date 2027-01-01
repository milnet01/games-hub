#pragma once

#include "cards/card.h"
#include "cards/cardflight.h"
#include "cards/hintglow.h"
#include "cards/solitairerecord.h"
#include "cards/wincelebration.h"
#include "gameview.h"
#include "settle.h"
#include "spider/spidertable.h"

#include <QPoint>
#include <QPointF>
#include <QRectF>

#include <array>
#include <vector>

class QTimer;

class SpiderView : public GameView
{
    Q_OBJECT

public:
    // GHUB-0438: the hint on show, and how many this deal has asked for.
    HintGlow& hintForTest() { return m_hint; }
    // Whether paintEvent draws the keyboard cursor: not while a hint ring is lit.
    bool keyCursorPainted() const { return keyboardCursorShown() && !m_hint.ringsLit(); }
    WinCelebration& celebrationForTest() { return m_celebration; }
    SolitaireRecord& recordForTest() { return m_record; }
    // The felt the hint's sentence may cover: all but the stock.
    QRectF hintArea() const;
    int hintsUsed() const { return m_hintsUsed; }
    explicit SpiderView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    QString rulesText() const override;
    double smallestCardWidth() const override { return cardWidth(); }
    void activate() override;
    // A game that owns a QTimer overrides this — structural, not observed
    // (GHUB-0046). The flight timer is one.
    void deactivate() override;
    // The caption band comes off the height these views solve their card size
    // from, so the switch moves every rect on the surface. A flight carries a
    // destination captured when the card left (cardflight.h), so it has to be
    // landed rather than left pointing at an address that has moved.
    void applyLegibility(bool enabled) override;

    // Exists so a test can ask what no rendered picture can answer: whether a
    // card is actually in the air, rather than whether two frames differ. Same
    // reasoning as SudokuView::marksFitAt — a check that cannot reach the state
    // it is about ends up asserting something weaker and calling it coverage.
    int flightsInTheAir() const { return int(m_flights.size()); }
    // A card in the air is what settle() in the UI test waits on (GHUB-0205).
    bool hasPendingAnimation() const override { return !m_flights.empty() || m_settle.playing(); }
    // GHUB-0449: what is settling or glinting, for a test.
    const Settle& settleForTest() const { return m_settle; }

    // Whether a run is still off the table. Exists because no picture and no
    // save answers it: saveState() patches a lifted run back onto its pile, so
    // the save looks complete whether or not the table is. See
    // settleForChange().
    bool holdingARun() const { return m_dragging || m_table.holding(); }

    // The keyboard cursor, as {column, depth}: columns 0-9, and column 10 is
    // the stock in the corner. Depth is a card's index in the column (-1 on
    // the stock). Exists for the reason KlondikeView::cursorSpot does.
    QPoint cursorSpot() const { return { m_cursorCol, m_cursorDepth }; }
    // Where the cursor is drawn, as KlondikeView::cursorRect is: paintEvent
    // draws this rect, so a test clicking inside it clicks what the player sees.
    QRectF cursorRect() const;

    // The bottom edge of the longest column, and the height it must stay
    // inside. Exists so a test can ask whether a fully dealt table still fits,
    // which no rendered picture answers -- same reasoning as flightsInTheAir().
    double deepestColumnBottom() const;
    double roomForColumns() const;
    // Deals a row, as clicking the stock does. A test cannot reach the private
    // handler, and driving it by synthetic click would be testing the hit test.
    bool dealARowForTest() { if (!m_table.canDealRow()) return false; dealRow(); return true; }

    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;

    // The table's shape belongs to the rules; kept under the name the
    // painter already used.
    static constexpr int kColumns = SpiderTable::kColumns;

protected:
    void paintEvent(QPaintEvent* event) override;
    // Lands every card in flight: each carries the absolute place it was
    // aimed at, which a new layout moves (GHUB-0302).
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool canCancelWithEscape() const override { return m_keyHolding; }
    QSize sizeHint() const override { return { 900, 640 }; }
    QSize minimumSizeHint() const override { return { 620, 440 }; }

private:
    // Lands any card in flight and returns a run held in mid-drag, so a change
    // to the table underneath never strands either. See the definition.
    void settleForChange();

    void buildActions(int initialSuits);
    // A deal the player asked for: the table, then the cards flying to it
    // (GHUB-0065). The deal made when the view is built is dealTable() alone,
    // because nobody asked for it and the view has no size yet. Changing the
    // suit count is a deal the player asked for too (GHUB-0229).
    void newGame();
    void dealTable(int suits);
    void undo();

    double cardWidth() const;
    double cardHeight() const { return cardWidth() * 1.4; }
    double fanStep(const std::vector<Card>& column, int index) const;
    // A scale applied to every step in one column when its natural fan would
    // run past the bottom. 1.0 whenever it fits, which is the whole deal.
    double fanScale(const std::vector<Card>& column) const;
    QRectF columnOrigin(int column) const;
    QRectF cardRect(int column, int index) const;
    QRectF stockRect() const;

    int movableRunLength(int column) const { return m_table.movableRunLength(column); }
    void dealRow();
    void checkWin();
    void refresh();

    // Drops the held run on `target` and, when that completes a run, sends
    // the thirteen cards on their way from where the run was DRAWN
    // (`runTopLeft`). One function for the drag and the keyboard, so the two
    // cannot disagree about a move. The caller decides what a refusal means:
    // the drag puts the run back, the keyboard keeps it in hand.
    SpiderTable::Drop dropHeldOn(int target, QPointF runTopLeft);
    // The column a drop at `pos` lands on, or -1: anywhere down its run, and
    // half a card past the end, which is far more forgiving to aim at than the
    // top card. A drag's release and a click while holding share it.
    int columnAt(QPointF pos) const;

    // Keyboard play (GHUB-0168), the boards' scheme. See KlondikeView.
    static constexpr int kStockStop = kColumns; // the cursor column of the stock
    void clampCursor();
    void pressAtCursor();
    void dropAtCursor();
    QRectF heldLandingRect() const;

    // GHUB-0065. A completed run is thirteen cards leaving a column at once,
    // and until this existed the only sign it had happened was a count in the
    // status bar. They fly to the stock corner, staggered, so the run reads as
    // a sequence rather than a disappearance.
    // `after` holds the whole run in place first, for a run a dealt card
    // finished: it waits for that card to land, then leaves.
    void launchCompletedRun(const std::vector<Card>& run, const std::vector<QRectF>& fromRects,
                            double after = 0.0);
    // A dealt row, card by card from the stock, so the player sees which card
    // went where rather than ten cards arriving at once.
    // `before` and `beforeRects` are the columns as they stood before the
    // deal, `dealt` the card each column was given.
    void launchDealtRow(const std::array<std::vector<Card>, kColumns>& before,
                        const std::array<std::vector<QRectF>, kColumns>& beforeRects,
                        const std::vector<Card>& dealt, const std::vector<int>& harvested);
    // The opening deal, card by card from the stock across the columns a row
    // at a time, as a dealer lays them. Called after dealTable() has laid them
    // out in the model.
    void launchDeal();
    void startFlights();
    // Puts every dealt card in the air down where it was going. A dealt card
    // is hidden at its column until it lands, so a press that could lift it,
    // or a deal that re-fans its column, must land it first. A completed run
    // keeps flying: nothing on the table is waiting for it.
    void landDealtCards();

    std::vector<cardflight::Flight> m_flights;
    // One match per flight; see cardflight::suppressAt.
    std::vector<char> m_flightConsumed;
    QTimer* m_flightTimer = nullptr;

    QList<QAction*> m_actions;
    QAction* m_undoAction = nullptr;

    // The rules. What is left here is the pointer, the drag and the drawing.
    SpiderTable m_table;

    std::vector<Card> m_drag;
    int m_dragFrom = -1;
    int m_dragIndex = -1;
    QPointF m_dragPos;
    QPointF m_dragGrab;
    QPointF m_pressPos;
    bool m_dragging = false;
    bool m_pressValid = false;

    // A run lifted with Space; the table holds it, m_drag and m_dragFrom carry
    // the view's copy exactly as a drag does, so saveState patches either.
    bool m_keyHolding = false;
    // Opens on the top card of the first column; clamped to it on first use.
    int m_cursorCol = 0;
    int m_cursorDepth = 99;

    // Restoring a save clears the table's undo history, so canUndo() alone reads
    // a resumed deal as untouched and saveState() then returns {}, which the hub
    // treats as "delete the stored game". This says the deal is worth keeping.
    bool m_resumed = false;
    // GHUB-0438: rings the card to move, then where it goes, and says why.
    void showHint();
    HintGlow m_hint { this };
    // A finished run glints as its last card is put away (GHUB-0449).
    Settle m_settle { this, [this](int) { return stockRect(); }, 0.15 };

    // GHUB-0440: the statistics, and the cards falling on a win.
    SolitaireRecord m_record { QStringLiteral("spider") }; // untranslated: settings group
    WinCelebration m_celebration { this };
    void showStatistics();
    std::vector<WinCelebration::Pile> celebrationPiles() const;
    int m_hintsUsed = 0;
    bool m_won = false;
};
