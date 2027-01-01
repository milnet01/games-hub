#pragma once

#include "cards/cardflight.h"
#include "gameview.h"
#include "heartsengine.h"

#include <QRectF>

#include <optional>
#include <vector>

class QTimer;

class HeartsView : public GameView
{
    Q_OBJECT

public:
    explicit HeartsView(QWidget* parent = nullptr);

    // A card in the trick, as a share of a hand card's width.
    static constexpr double kTrickCardScale = 0.9;

    QList<QAction*> gameActions() override { return m_actions; }
    QString rulesText() const override;
    // The TRICK is the smallest face this game draws, at 0.9 of a hand card --
    // reporting the hand card overstated the floor by that factor.
    double smallestCardWidth() const override { return cardWidth() * kTrickCardScale; }
    // Names the suit that was led. That sentence exists nowhere else in this
    // game: the led card is one of up to four in a heap in the middle, and
    // which suit it is decides every legal play you have.
    QString captionText() const override;
    void activate() override;

    // The longest game in the hub after Canasta, so it is worth coming back to
    // (GHUB-0007). The engine writes the position; this adds what the VIEW
    // holds that the rules do not -- the cards lifted for a pass that has not
    // been confirmed, and whether a finished trick is still on the table.
    QByteArray saveState() const override;
    bool restoreState(const QByteArray& blob) override;
    // The computers stop playing when nobody is watching. Without it a hand
    // finishes while you are in another game and you come back to a score.
    void deactivate() override;
    TurnLight turnLight() const override { return m_turn.value(); }

    // The keyboard cursor: the place in your hand, 0 for the leftmost card.
    // It walks every card, dimmed ones included, so the hand can be read one
    // card at a time. Exposed for the tests, as KlondikeView::cursorSpot is.
    int cursorSpot() const { return m_cursor; }
    // GHUB-0441: the line saying why the last computer played its card, and
    // the level the computers play at.
    const QString& whyLine() const { return m_why; }
    HeartsEngine::Level level() const { return m_level; }

    // Whether a dealt card is still on its way to a seat, which no rendered
    // picture can answer -- see KlondikeView::flightsInTheAir.
    int flightsInTheAir() const { return int(m_flights.size()); }
    // A card in the air is what settle() in the UI test waits on (GHUB-0205).
    bool hasPendingAnimation() const override { return !m_flights.empty(); }
    // A dealt card's destination is a pixel point captured when it left, and
    // the switch moves every seat, so the deal lands at once.
    void applyLegibility(bool enabled) override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool canCancelWithEscape() const override
    {
        return m_engine.phase() == HeartsEngine::Phase::Passing && !m_selected.empty();
    }
    QSize sizeHint() const override { return { 880, 660 }; }
    QSize minimumSizeHint() const override { return { 620, 480 }; }

    // The strip the caption may use: below the trick, above the hand, and clear
    // of a card lifted for the pass. Reachable from a test with the two rects it
    // has to stay clear of, because a test that mirrored the trick's geometry
    // instead would go stale on exactly the change that reintroduces GHUB-0084.
    QRectF captionArea() const;
    QRectF handCardRect(int index) const;
    QRectF trickCardRect(int seat) const;

    // The room a seat's fanned stack of backs takes, at its fullest. Reachable
    // from a test because a stack that does not fit is invisible to every other
    // check here: it paints happily, off the edge of the window.
    QRectF opponentStackRect(int seat) const;
    // The strip an opponent's name is drawn in, under their stack, and the
    // font it is drawn in.
    QRectF seatLabelRect(int seat) const;
    QFont seatLabelFont() const;

    // One line per seat: points this hand and the running total. The hand-over
    // box reads it, and so does the panel drawn on the table between hands.
    QString scoreSummary() const;
    // Where that panel sits, or a null rect while a hand is being played.
    // Reachable from a test because a resumed hand-over has no box and no
    // status bar anyone reads: the panel is the only place its scores show.
    QRectF scorePanelRect() const;

private:
    void buildActions();
    // A deal the player asked for: the hands, then the cards flying round the
    // table to them (GHUB-0065). The deal made when the view is built is
    // dealTable() alone, because nobody asked for it and the view has no size
    // yet.
    void newGame();
    void dealTable();
    void confirmPass();
    // Deal the next hand. Reached from the hand-over box's accept button and
    // from the toolbar, so declining the box no longer ends the match.
    void startNextHand();
    // One timer tick: plays one computer seat, or sweeps up a full trick, and
    // re-arms the timer until it is the human's turn. Driven by a timer so the
    // play is watchable.
    void step();
    // The deal, one card to each seat in turn from the middle of the table,
    // as a dealer goes round: face up to your hand, face down to the others'
    // fans. Called after the engine has dealt. A seat's key is its number.
    void launchDeal();
    // Lands every card in the air. Any press calls it, so a card is never
    // played or picked unseen, and so does anything that changes the hands.
    void landDeal();
    void finishTrick();
    // `reason` is why the last press did nothing, shown until anything else
    // happens -- every change calls refresh(), and that is what clears it.
    void refresh(const QString& reason = {});

    // Keyboard (GHUB-0168). The one press for mouse and keyboard: picks or
    // unpicks a card while passing, plays it during play, and says why when
    // it cannot.
    void pressAtCursor();
    QString refusalFor(const Card& card) const;
    void announceHand();
    // What the score panel says: scoreSummary() and what to press, or empty
    // while a hand is being played. And the area paintCaption() places it in.
    QString scorePanelText() const;
    QRectF scorePanelArea() const;

    // Whose turn § 4.2 lights, and the area its light fills. The area is the
    // seat's own cards grown by half a card's width on every side and clipped
    // to the table, so the light spreads well past them without running off.
    int litSeat() const;
    QRectF turnArea(int seat) const;
    void stepTurnLight();

    double cardWidth() const;
    double cardHeight() const { return cardWidth() * 1.4; }
    QRectF opponentRect(int seat) const;

    QList<QAction*> m_actions;
    QAction* m_passAction = nullptr;
    QAction* m_nextHandAction = nullptr;

    // GHUB-0441: the computers' level, Undo of your last card, and a line on
    // the table saying why each computer played its card.
    void setLevel(HeartsEngine::Level level);
    void undoLastCard();
    QString whySentence(int seat, const HeartsEngine::AiPlay& play, Suit led) const;
    QRectF areaForCaption(const QString& text, const QFont* sentence) const;
    // How long the computers wait after a card of theirs: long enough to
    // read why, while the line is on.
    int pauseAfterComputer(bool trickDone) const;
    QAction* m_undoAction = nullptr;
    QAction* m_sayWhyAction = nullptr;
    HeartsEngine::Level m_level = HeartsEngine::Level::Medium;
    bool m_sayWhy = true;
    std::optional<HeartsEngine> m_beforeMyCard;
    QString m_why;

    HeartsEngine m_engine;
    std::vector<Card> m_selected; // cards chosen for passing
    QTimer* m_timer = nullptr;
    bool m_awaitingCollect = false;
    bool m_announced = false;
    // The hand-over box came due while the hub was on another page; activate()
    // raises it when we are back.
    bool m_announcePending = false;
    // Whether the game just over set a new best; recorded in finishTrick() and
    // read by the game-over box, which may open much later (GHUB-0299).
    bool m_newBest = false;
    int m_cursor = 0;
    QString m_reason;
    // GHUB-0063. m_turnFades is false until activate() has run, so a game
    // opened, restored or photographed shows its light at once instead of
    // fading it in. m_timer is the AI's clock and cannot carry the fade: it is
    // single-shot and runs at the computer's pace, not at a frame's.
    TurnLightState m_turn;
    bool m_turnFades = false;
    QTimer* m_turnTimer = nullptr;

    std::vector<cardflight::Flight> m_flights;
    // Per-repaint scratch for cardflight::suppressAt. Cleared at the top of
    // paintEvent, never read outside it.
    std::vector<char> m_flightConsumed;
    QTimer* m_flightTimer = nullptr;
};
