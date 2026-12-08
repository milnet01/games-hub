#pragma once

#include "canasta/canastaai.h"
#include "canasta/canastaengine.h"
#include "gameview.h"

#include <QFont>
#include <QPoint>
#include <QPointF>
#include <QRectF>

#include <array>
#include <utility>
#include <vector>

class QTimer;

// The House rule set as stored, or as it comes on a profile that has never
// saved one. Out here, rather than private, so the UI test can check what a
// fresh profile gets.
canasta::Rules loadHouse();
// What loadHouse gives a profile that has never saved a House rule, which is
// also what Restore Defaults in the House dialog puts back.
canasta::Rules houseDefaults();

// Canasta's table. Presentation and timing only — every rule lives in
// canasta::Engine, and every computer decision in canasta::Ai.
class CanastaView : public GameView
{
    Q_OBJECT

public:
    explicit CanastaView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as the hub's Help window shows it (GHUB-0016).
    QString rulesText() const override;
    void activate() override;
    void deactivate() override;
    TurnLight turnLight() const override { return m_turn.value(); }
    // Canasta caches nothing, but it does hold cards in the air whose
    // destinations were worked out from the old geometry, and the switch moves
    // the geometry — so this is a re-layout point rather than a repaint.
    void applyLegibility(bool enabled) override;
    // Plays every seat, seat 0 included -- there is no player at a screenshot.
    // See GameView::advanceForShot for what the flag is for.
    bool advanceForShot(int turns) override;
    // A game to 5000 is several sittings, so the whole table is kept and put
    // back. Nothing in the air is saved — a restored game shows the position as
    // it settles, which is where the cards were going anyway.
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;

    // The width of the smallest card this game draws a FACE on — a melded one.
    // The legibility contract is about that number rather than about
    // cardWidth(): a game holds CardArt::kFaceMinWidth at the smallest scale it
    // actually draws at, not at 1.0
    // (docs/specs/GHUB-0017-legibility-switch.md § 4.4). Public because it is
    // what the UI test asserts; nothing in the game calls it.
    double smallestFaceWidth() const;
    // The same number, under the name every game answers to. Canasta's melds
    // are the smallest scale it draws a card at, which is exactly what the
    // base class asks for.
    double smallestCardWidth() const override { return smallestFaceWidth(); }
    // Answered from its flights, as every game that flies cards does
    // (GHUB-0205): applyLegibility lands every card in flight, and a landed
    // card cannot be un-landed.
    bool hasPendingAnimation() const override { return animating(); }

    // The keyboard cursor, as {index, row} (GHUB-0168). Row 0 is your hand and
    // the index a card in it; row 1 is your melds and the index a meld's RANK,
    // so the cursor stays on its meld when another one lands beside it; row 2
    // is the stock (0) and the pile (1). Exposed for the tests, as
    // KlondikeView::cursorSpot is.
    static constexpr int kHandRow = 0;
    static constexpr int kMeldRow = 1;
    static constexpr int kCentreRow = 2;
    QPoint cursorSpot() const { return { m_cursorIndex, m_cursorRow }; }
    // Whether a drag is in hand, and how many cards are picked up. Exposed for
    // the tests: both have to be gone once the table is settled for a new game.
    bool dragging() const { return m_dragging; }
    int pickedCount() const { return int(m_selected.size()); }

    // True when the table is big enough to lay this card out on its own, with
    // cardWidth()'s floor never having to lift it. Floor and minimum size move
    // together or not at all (§ 4.4): a floored card is one the table has no
    // room for, and it overflows rather than reading better. A test that
    // asserts only the width has therefore seen half the contract.
    bool cardsFitTable() const;

    // Where the table says why a move was refused, and an empty rect when it
    // has nothing to say. The refusals are the most useful sentences this game
    // produces, and until GHUB-0040 they were delivered only to the status bar
    // — which is the one place the player never looks. Public because it is
    // what the UI test asserts; the panel itself is drawn from it.
    QRectF messageRect() const;

    // Where the `index`th finished canasta of a stack of `count` is laid, when
    // the house rule stacks them on the red threes. The index is the order they
    // were COMPLETED in, and the orientation alternates with it -- across,
    // upright, across -- which is how the stack is counted at a glance.
    //
    // Takes the count rather than reading it, so a test can walk a stack of any
    // depth without playing a position into existence. Public for the same
    // reason messageRect() is: it is what the UI test asserts.
    QRectF canastaStackRect(int team, int index, int count) const;
    // The same canasta's WHOLE footprint: the card, the ring drawn round it and
    // the badge under it. That is what has to fit the band, and the card alone
    // does not -- both are drawn wider or taller than the card they belong to.
    QRectF canastaStackExtent(int team, int index, int count) const;
    // The strip of table a team's melds and canastas are laid out in. Public
    // for the same reason messageRect() is: it is what the UI test asserts the
    // stack against, and a stack that leaves the band lands on the centre row.
    QRectF bandFor(int team) const;
    // The ranks of `team`'s finished canastas, oldest first, and empty unless
    // the house rule is on. The ORDER is the view's own: a meld becomes a
    // canasta long after it was laid, so the engine's meld order is not it, and
    // sorting by that would make an earlier canasta stand up when a later one
    // completed.
    std::vector<int> canastaOrder(int team) const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void leaveEvent(QEvent* event) override;
    QSize sizeHint() const override { return { 1000, 740 }; }
    QSize minimumSizeHint() const override;

private:
    // Where a card in the air is heading. Arrivals are suppressed at their
    // destination until they land, so a travelling card is never drawn twice.
    enum class Dest { Nowhere, Hand, Pile, Meld };

    struct Flight {
        Card card;
        QPointF from;
        QPointF to;
        double fromAngle = 0.0;
        double toAngle = 0.0;
        double progress = 0.0; // 0 at `from`, 1 at `to`
        double delay = 0.0;    // seconds still to wait before moving
        double speed = 4.5;    // progress per second
        bool faceUp = true;
        bool flips = false;    // turns face up on the way
        Dest dest = Dest::Nowhere;
        int destSeat = -1;
        int destTeam = -1;
        int destRank = 0;
    };

    void buildActions();
    void newGame();
    // One step back: the discard, or the last lay-down (GHUB-0018).
    void undo();
    void rememberForUndo(const QByteArray& point);
    void forgetUndo();
    // Lets go of everything in hand or in the air: flights, picked cards, hover,
    // a press or drag, the flourish, the last thrown card and the message. Every
    // way onto a fresh table (new game, next hand, a restored game, a shot)
    // calls this, so a new piece of transient state is added in one place. What
    // is NOT here is m_pause, which differs: a deal waits, a restore does not.
    void settleTable();
    // Puts the toolbar's rule set onto the game in progress, without dealing.
    // What moved decides what is announced: picking a new target is not a
    // change of rule set, and saying it was is what GHUB-0154 found.
    enum class Changed { RuleSet, Target };
    void applyRules(Changed what = Changed::RuleSet);
    // Sets each seat's strength, which is not simply the chosen level: the
    // partner can be sharpened on its own.
    void applyLevels();
    void tick();

    // --- geometry ---
    QRectF tableRect() const;
    double naturalCardWidth() const;
    double cardWidth() const;
    double cardHeight() const;
    QPointF stockCentre() const;
    QPointF pileCentre() const;
    QPointF handCentre(int index, int count, bool lifted) const;
    double handAngle(int index, int count) const;
    QPointF opponentCentre(int seat, int index, int count) const;
    // Where a card laid on rank `rank` belongs, whether that rank is still a
    // meld in the row or a canasta that has left it for the stack. One answer,
    // so the animation and the table can never point at different places.
    QPointF meldCardTarget(int team, int rank, int index) const;
    // Keeps m_canastaOrder in step with the melds. Called wherever they can
    // change: refresh, a new game, a restored one.
    void trackCanastas();
    // How far the meld row may run before the canasta stack begins. The stack
    // grows leftward out of the red threes into the room the canastas leaving
    // the row just freed, so the two share one budget rather than overlapping.
    double meldRowWidth(int team) const;
    // Where the card that froze the pile sits, given the point in the stack it
    // belongs at. Classic lays it squarely across; the house rule slides it
    // along its own length into a T.
    QPointF freezeCardCentre(const QPointF& seat) const;
    double stackRingPad() const;
    double opponentAngle(int seat, int index, int count) const;
    // Melds are laid out in fixed slots so a meld does not jump sideways when
    // another one appears next to it. Under the stacking house rule the row
    // re-spaces once per canasta, when the finished one leaves it for the
    // stack -- see meldCardCentre.
    std::vector<int> meldOrder(int team) const;
    QPointF meldCardCentre(int team, int slot, int index) const;
    // The badge's height. Shared with paintMeldBadge, because the fan below has
    // to leave room for it and two copies of the figure would be two answers.
    double meldBadgeHeight() const;
    // The step down a meld column, tightened when the longest meld in the band
    // would otherwise carry its badge out of bandFor(team).
    double meldStep(int team) const;
    QPointF seatAnchor(int seat) const;
    // The Lay down button, on the felt between your melds and your hand. Empty
    // when there is nothing to lay down, which is also when it is not drawn.
    QRectF layDownButton() const;

    // --- hit testing ---
    static bool hits(const QPointF& pos, const QPointF& centre, double w, double h, double angle);
    int handIndexAt(const QPointF& pos) const;
    int meldRankAt(const QPointF& pos) const;

    // --- selection ---
    bool isSelected(int index) const;
    std::vector<Card> selectedCards() const;
    void clearSelection();
    // Fans your hand back into order, carrying the selection across. Does
    // nothing unless the Sort toggle is on.
    void sortHand();
    // A click on a card in your hand, and Space on it: pick it up or put it
    // back down.
    void toggleHandCard(int index);

    // --- keyboard (GHUB-0168) ---
    // Your melds as cursor stops, each a rank and the rect it is drawn in,
    // left to right as the table shows them -- the finished canastas in their
    // stack included, since a canasta can still be added to.
    std::vector<std::pair<int, QRectF>> meldStops() const;
    QRectF centreStopRect(int index) const;
    void stepCursor(int dx, int dy);
    // Puts the cursor back on something that exists: a hand that shrank, a
    // meld that went at the end of a hand.
    void clampCursor();
    // Space: what a click on the thing under the cursor does.
    void pressAtCursor();
    // A scored hand waits for a click; this is that click, and the keys'.
    void continueAfterHand();
    // The once-only work when a hand or the game has just ended; see tick().
    void handEnded();
    void paintCursor(QPainter& p);

    // --- moves ---
    void humanDraw();
    void humanTakePile();
    void humanMeld(int targetRank);
    void humanDiscard();
    void aiHalfTurn();
    void refresh();
    void announce(const QString& text);

    // --- animation ---
    bool animating() const;
    // Whose turn § 4.2 lights, and the square its light fills. Clipping an
    // edge seat's square against the table is what makes its light elliptical.
    int litSeat() const;
    QRectF turnArea(int seat) const;
    void addFlight(Flight f);
    // Flights for every card that has just arrived. Both walk the destination
    // as it now stands and match against what was gained, so several cards
    // landing at once each get their own slot rather than stacking on one.
    void flyHandArrivals(int seat, std::vector<Card> gained, const QPointF& from, bool faceUp,
                         double& delay, double stagger = 0.035);
    void flyMeldArrivals(int team, std::vector<std::pair<int, Card>> gains, const QPointF& from,
                         double& delay);
    void flyToPile(const Card& c, const QPointF& from);
    void flyTheDeal();
    // Consumes one suppression slot if a flight is still carrying this card to
    // this destination; returns true when the caller should skip drawing it.
    bool suppressed(Dest dest, int seatOrTeam, int rank, const Card& c) const;

    // --- painting ---
    void paintTable(QPainter& p);
    void paintMelds(QPainter& p);
    void paintCanastaStack(QPainter& p, int team);
    // The plate that names a meld, shared by the row and the stack. `topCentre`
    // is where its top edge is centred.
    void paintMeldBadge(QPainter& p, const canasta::Meld& m, const QPointF& topCentre,
                        bool canasta);
    void paintOpponents(QPainter& p);
    void paintCentre(QPainter& p);
    void paintCentreStrip(QPainter& p);
    void paintHand(QPainter& p);
    void paintLayDown(QPainter& p);
    void paintMessagePanel(QPainter& p);
    QFont messageFont() const;
    void paintDrag(QPainter& p);
    void paintFlights(QPainter& p);
    void paintScores(QPainter& p);
    void paintSummary(QPainter& p);
    void paintCard(QPainter& p, const Card& c, const QPointF& centre, double angle, bool faceUp,
                   double scale = 1.0) const;

    QList<QAction*> m_actions;
    QAction* m_undoAction = nullptr;
    // The position before the player's last move, as saveState() writes it.
    // Canasta keeps no move log -- which is why its save serialises the engine
    // where Chess replays a move list -- so one step back is one snapshot
    // rather than a move to invert. Empty means there is nothing to undo.
    QByteArray m_undo;
    QAction* m_meldAction = nullptr;
    QAction* m_discardAction = nullptr;
    QAction* m_rulesAction = nullptr;

    // Everything a save holds, read whole before any of it is applied.
    struct SavedGame {
        canasta::Engine engine;
        qint32 level = 0;
        bool useHouse = false;
        qint32 target = 0;
        bool sortHand = false;
        bool hasBudget = false;
        std::array<std::pair<qint32, qint32>, canasta::kSeats> budget {};
        int cursorRow = kHandRow;
        int cursorIndex = 0;
    };
    // The one reader of saveState()'s format; false on anything it refuses.
    bool readSave(const QByteArray& blob, SavedGame& into) const;

    canasta::Engine m_engine;
    std::array<canasta::Ai, canasta::kSeats> m_ai;
    canasta::Level m_level = canasta::Level::Medium;
    // The house set the owner's family plays by, kept alongside the classic one
    // rather than replacing it.
    canasta::Rules m_house;
    bool m_useHouse = false;
    // How long a game runs. Held apart from the two rule sets because it is a
    // choice about this evening rather than about how Canasta works.
    int m_target = 5000;

    std::vector<int> m_selected; // indices into the human's hand
    int m_hover = -1;
    int m_hoverMeld = -1;
    // A press is only a click once the mouse comes up without having moved;
    // past a few pixels it is a drag, and the picked cards follow the cursor.
    int m_pressIndex = -1;
    QPointF m_pressPos;
    QPointF m_dragPos;
    bool m_dragging = false;
    bool m_overButton = false;
    bool m_showHints = true;
    bool m_sortHand = true;
    // North plays Expert whatever the opponents are set to.
    bool m_sharpPartner = false;

    // Each team's finished canastas in the order they were completed, which is
    // what decides whether one lies across or upright. Kept here rather than in
    // the engine because it is a fact about the picture: nothing about play
    // changes with it. Rebuilt from the melds on restore -- a resumed game
    // shows the position as it settles, which is where the cards were anyway.
    std::array<std::vector<int>, canasta::kTeams> m_canastaOrder;

    std::vector<Flight> m_flights;
    // Cleared and refilled every paint, so one flight suppresses exactly one
    // card wherever it is heading.
    mutable std::vector<int> m_consumed;

    // The last card thrown and who threw it, kept on screen until the next one
    // replaces it. Three computer seats play faster than a card can be read.
    Card m_lastThrown;
    int m_lastThrownBy = -1;

    // The window size from before the legibility switch clamped it larger, so
    // turning the switch off puts the window back. Invalid while the switch is
    // off. See CanastaView::applyLegibility.
    QSize m_normalWindowSize;

    QTimer* m_timer = nullptr;
    double m_pause = 0.0;    // seconds to wait before the next computer move
    double m_celebrate = 0.0; // countdown on the canasta flourish
    // GHUB-0063. Rides m_timer rather than owning one: this game already ticks
    // at a frame's pace. m_turnFades is false until activate() has run, so a
    // table opened, restored or photographed shows its light at once.
    TurnLightState m_turn;
    bool m_turnFades = false;
    int m_canastasShown = 0;
    QString m_message;
    bool m_awaitingContinue = false;
    int m_cursorRow = kHandRow;
    // What it means depends on the row: a position in the hand (kHandRow), a
    // meld's RANK, not its position (kMeldRow), or 0 for the stock and 1 for
    // the pile (kCentreRow). See cursorSpot().
    int m_cursorIndex = 0;
};
