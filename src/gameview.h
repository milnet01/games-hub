#pragma once

#include "theme.h"

#include <QAction>
#include <QFont>
#include <QHideEvent>
#include <QList>
#include <QString>
#include <QWidget>

#include <algorithm>
#include <functional>

class QPainter;

// Whose turn is lit, how far its light has come up, and whose light is still
// going out behind it. GHUB-0063 § 4.2.
struct TurnLight {
    int seat = -1;              // -1 when it is nobody's turn
    double level = 0.0;         // 0 to 1: how far the arriving light has come
    int leavingSeat = -1;       // -1 when no light is on its way out
    double leavingLevel = 0.0;  // 1 down to 0: what is left of it
};

// The cross-fade GHUB-0063 § 4.3 describes, held in one place rather than
// copied into each game that has turns. The stepping is identical
// in all of them; all a view supplies is which seat § 4.2's rules light and
// how long its own tick was.
class TurnLightState
{
public:
    TurnLight value() const { return m_light; }

    // Call from refresh() with the seat § 4.2's rules pick. `fades` is the
    // view's m_turnFades — false until activate() has run, so a game opened,
    // restored or photographed shows its light without waiting.
    void setSeat(int seat, bool fades)
    {
        if (seat == m_light.seat)
            return;
        if (!fades) {
            m_light = { seat, seat < 0 ? 0.0 : 1.0, -1, 0.0 };
            return;
        }
        // The seat being replaced goes out from wherever it had reached; the
        // arriving one starts at nothing. One leaving slot is enough — a
        // second turn change replaces the first light before it has finished
        // going out, so two are never leaving at once. A leaving light never
        // becomes the arriving one, so a turn coming straight back restarts
        // that seat from 0.
        m_light.leavingSeat = m_light.seat;
        m_light.leavingLevel = m_light.seat < 0 ? 0.0 : m_light.level;
        m_light.seat = seat;
        m_light.level = 0.0;
    }

    // Advance both levels by `ms` of the fade, stopping at 1 and at 0.
    // Returns whether anything is still moving, which is the caller's timer
    // stop condition. Stepped, never clocked: a level worked out from elapsed
    // time would change between two renders of a stopped game.
    bool step(int ms)
    {
        const double delta = double(ms) / double(Theme::kTurnLightFadeMs);
        if (m_light.seat >= 0 && m_light.level < 1.0)
            m_light.level = std::min(1.0, m_light.level + delta);
        if (m_light.leavingSeat >= 0) {
            m_light.leavingLevel -= delta;
            if (m_light.leavingLevel <= 0.0) {
                m_light.leavingLevel = 0.0;
                m_light.leavingSeat = -1;
            }
        }
        return moving();
    }

    bool moving() const
    {
        return (m_light.seat >= 0 && m_light.level < 1.0) || m_light.leavingSeat >= 0;
    }

    // For --shot: land the arriving light and drop the leaving one, so a
    // picture taken after playing a game forward is lit rather than caught
    // half-way through a cross-fade.
    void land()
    {
        if (m_light.seat >= 0)
            m_light.level = 1.0;
        m_light.leavingSeat = -1;
        m_light.leavingLevel = 0.0;
    }

private:
    TurnLight m_light;
};

// Every game in the hub is a GameView. The hub supplies the window, the
// toolbar and the status line; a game supplies its board and the handful of
// actions that belong to it (New Game, difficulty, and so on).
class GameView : public QWidget
{
    Q_OBJECT

public:
    // Not `using QWidget::QWidget`: the base constructor is what connects every
    // game to the hub's legibility switch, including the ones that are built
    // but not on screen.
    explicit GameView(QWidget* parent = nullptr);

    // Actions the hub puts on the toolbar while this game is on screen.
    virtual QList<QAction*> gameActions() { return {}; }

    // How to play this game (GHUB-0016), as rich text the hub shows in one
    // shared window from Help -> How to play: the aim, the rules as THIS game
    // plays them, and the controls, since the controls are where a player
    // actually gets stuck. Written fresh for this collection, never copied
    // from a rulebook. Every game overrides it; the UI test fails one that
    // does not, so a new game cannot ship without its rules.
    virtual QString rulesText() const { return {}; }

    // Play the game forward by `turns` of its OWN turns, for --shot, and
    // return false where the game has no notion of one. Anything a card game
    // only shows once a hand has been played -- a frozen pack, a finished
    // canasta and the badge that names it -- does not exist at the deal, so a
    // picture taken the moment a game opens cannot reach it (GHUB-0166).
    // Getting one used to take a throwaway harness of five source edits.
    //
    // Synchronous, unanimated and silent by contract: the shot is taken the
    // moment this returns, so a card still in the air would be photographed
    // half-way to somewhere. A game that overrides this settles itself.
    //
    // Refusing is a real answer rather than a failure. --shot refuses a turn
    // count aimed at a game that cannot play itself, for the same reason it
    // refuses an unknown game: a picture of the wrong thing still gets written
    // and still looks like an answer.
    virtual bool advanceForShot(int turns)
    {
        Q_UNUSED(turns);
        return false;
    }

    // Called when the hub's legibility switch changes, and never at
    // construction: a game reads Legibility::instance().enabled() itself when
    // it builds. The default repaints, which is enough for a game that reads
    // the setting inside paintEvent; a game that caches geometry overrides it.
    virtual void applyLegibility(bool enabled)
    {
        Q_UNUSED(enabled);
        updateGeometry();
        update();
    }

    // Called when the game becomes visible in the hub. Games that need a fresh
    // deal on entry override this.
    virtual void activate() { }
    // Called when the hub leaves this game for another page. A game that runs a
    // clock or an animation stops it here: a background game that keeps ticking
    // costs the player a Minesweeper time they never spent, and its status
    // messages land in the status bar of whatever game IS on screen.
    virtual void deactivate() { }

    // A game long enough to be worth coming back to writes its whole position
    // here and takes it back in restoreState(). The hub keeps it, so a game is
    // where you left it next time you open it — there is no save dialog and
    // nothing to remember to press. An empty QByteArray means "nothing worth
    // keeping", which is also the answer for a game that has just finished.
    virtual QByteArray saveState() const { return {}; }
    // Returns false if the state is from an older build or is corrupt, in which
    // case the game keeps the fresh one it already dealt.
    virtual bool restoreState(const QByteArray&) { return false; }
    // Why the last restoreState() refused a save, in words the hub shows on
    // the board; empty says nothing. A game whose saves can stop loading
    // after a rules change answers here, so the game is never lost silently.
    virtual QString refusedSaveText() const { return {}; }

    // True while this game holds animation state that a settings change would
    // CONSUME rather than pause. Canasta's cards in flight carry a destination
    // captured when they left, so applyLegibility lands them — correctly, and
    // irreversibly. A game whose animation can simply be stopped and picked up
    // where it was answers false, which is why Pinball does not override it: a
    // frozen ball is exactly where it was.
    //
    // It exists because deactivate() FREEZES a game without SETTLING it, and
    // those are different things. A board frozen mid-deal is static — it will
    // pass any stillness probe — while still holding state the next settings
    // change will eat.
    //
    // Its consumer is the TEST HARNESS, by design, and nothing in the app
    // consults it — said here because a review has already read that absence as
    // dead machinery once (GHUB-0137). The every-game legibility block cannot
    // compare two renders of a game that is still dealing, and it cannot ask
    // the pixels either: a staggered deal has lulls where every remaining card
    // is only counting down its delay, so two matching frames mean nothing.
    // This is the one honest answer to "has it finished yet".
    //
    // The app deliberately does NOT wait on it. The one place that would
    // consult it is applyLegibility on the visible page, and Canasta already
    // clears its flights there on purpose: a card in the air carries a
    // destination captured when it left, so it would otherwise land where that
    // destination used to be. Deferring the switch until the deal settled would
    // leave it looking unresponsive for a second, which is a worse trade for
    // the reader the switch is for.
    virtual bool hasPendingAnimation() const { return false; }

    // Whose turn is lit, how far its light has come up, and whose light is
    // still going out behind it. GHUB-0063: whose turn it is was mostly text,
    // and text has to be read. The default is "nobody", which is right for
    // every game without turns, which never override this.
    //
    // It is not reported by hasPendingAnimation(): a cross-fade can be stopped
    // and picked up where it was, which is exactly what that comment reserves
    // a false answer for. Nothing in the app waits on it, and --shot does not
    // wait either — a view that was never activated opens at full level, which
    // is what keeps a photograph lit.
    virtual TurnLight turnLight() const { return {}; }

    // The narrowest card this game draws at its current size, measured at the
    // SMALLEST scale it draws one at — Canasta's melds are at 0.74, so its
    // answer is 0.74 of a full card. 0 for a game that draws no cards.
    //
    // GHUB-0017 withdrew INV-3 ("no game draws a card too small to show its
    // pips") because cardWidth() is private on all six card views and no test
    // could reach it. This is that access, and it is one line per game rather
    // than six headers opened up.
    //
    // -1 is "nobody answered", and 0 is "this game draws no cards" -- said by
    // the game, not inherited. They used to be the same value, so a card game
    // that forgot to override this was skipped by cardsKeepTheirFaces in
    // silence and shipped drawing faces too small to read. Every game answers
    // it now, and the check fails on a -1 rather than passing over it.
    virtual double smallestCardWidth() const { return -1.0; }

    // What this game says ON its own play surface while the legibility switch
    // is on. The hub has a status bar and it is not read during play, so a
    // game that only speaks there says nothing to the player who most needs
    // to hear it — every game therefore repeats its status line on the board.
    //
    // The default is whatever this game last emitted through statusChanged,
    // which for most of them is already the sentence that matters. A game
    // overrides it where the surface needs something the status bar does not
    // carry, or carries too wordily: Hearts names the suit that was led.
    virtual QString captionText() const { return m_lastStatus; }

    // The raw last line, without a game's own override of captionText(). Used
    // by the tests to read what a game actually emitted.
    const QString& lastStatus() const { return m_lastStatus; }


    // Draws captionText() on a plate inside `area`, and does nothing at all
    // while the legibility switch is off — so a game's pass is these three
    // lines at the end of its paintEvent rather than a copy in every game of the
    // same block. The font is sized from `area`, because a sentence that
    // stays put while the board grows is the thing being fixed.
    void paintStatusCaption(QPainter& p, const QRectF& area,
                            Qt::Alignment where = Qt::AlignBottom) const;
    // The font paintStatusCaption() would use. Exposed so a test can ask how
    // big the sentence is without rendering one.
    QFont captionFont(const QRectF& area) const;

    // The height to keep clear at the bottom of `area` for the caption, and 0
    // while the switch is off. A game whose board must not be covered shrinks
    // its board by exactly this and nothing is hidden.
    //
    // It is a FIXED two lines rather than the height of the current sentence:
    // a band that tracked the text would resize the board every time the text
    // changed length, and a board that jumps between moves is worse than a
    // slightly smaller one.
    double captionBand(const QRectF& area) const;

    // Run `fn` after `delayMs`, but only if the hub has not left this game in
    // the meantime, even if it has since come back. Use it for anything a game
    // announces on a delay — a congratulation, a game-over box — in place of
    // QTimer::singleShot.
    //
    // A posted single-shot cannot be cancelled, so the guard is read when the
    // callback ARRIVES: the generation moves on hide and on a new game, even
    // if the view is visible again by then. Without it a game that ends on a
    // clock — Pinball draining, Snake hitting a wall — opens its box over
    // whichever game or deal came next (GHUB-0179).
    //
    // A suppressed announcement is dropped rather than held: the score is
    // already banked before the post, so what is lost is the sentence, on a
    // page the player has just left. Hearts holds its hand-over box instead
    // and does not use this, because there the box gates the next hand.
    void announceLater(int delayMs, std::function<void()> fn);

    // announceLater() with the end-of-game box most games open: a title, a
    // sentence, and a detail line read when the box opens (so a best time
    // banked in between shows). It offers `againLabel` and "Close"; choosing
    // the first calls `again`.
    void announceEndLater(int delayMs, const QString& title, const QString& text,
                          std::function<QString()> detail, const QString& againLabel,
                          std::function<void()> again);

    // Whether the keyboard cursor is drawn: from the first key press, until
    // the next click. Someone playing with the mouse sees no frame on what
    // they are about to click (GHUB-0219). A game paints its cursor only
    // while this holds; Sudoku ignores it, its highlighted cell being where a
    // click puts the next digit.
    bool keyboardCursorShown() const { return m_keysInUse; }

Q_SIGNALS:
    // Text for the hub's status bar.
    void statusChanged(const QString& text);

protected:
    // Gives the board priority over the hub shortcut while Escape cancels a selection or hold.
    virtual bool canCancelWithEscape() const { return false; }

    // Watches every key press and click on the way to the game's own handlers,
    // so no game has to remember to set keyboardCursorShown() itself.
    bool event(QEvent* event) override;

    // Drop pending announcements when leaving the page or starting over.
    void cancelAnnouncements() { ++m_announcementGeneration; }
    void hideEvent(QHideEvent* event) override;

private:
    friend void reviewChecks();
    int m_announcementGeneration = 0;
    // The last text emitted through statusChanged, remembered by the base so
    // no game has to keep a second copy of its own status line.
    QString m_lastStatus;
    bool m_keysInUse = false;
};
