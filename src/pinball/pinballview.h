#pragma once

#include "gameview.h"
#include "pinballtable.h"

#include <QColor>
#include <QPointF>

#include <deque>
#include <random>
#include <vector>

class FramePacer;
class QPainter;

// Draws PinballTable and feeds it input. All the physics lives in the table.
class PinballView : public GameView
{
    Q_OBJECT

public:
    explicit PinballView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    // How to play, as the hub's Help window shows it (GHUB-0016).
    QString rulesText() const override;
    // No cards on this board. Said out loud because the base now answers
    // -1 for "nobody answered", so a game that simply forgot is no longer
    // indistinguishable from one with nothing to measure.
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    // The base class asks every game with a clock or an animation to stop it
    // here, and Pinball had no override at all: leaving the table for another
    // game left the ball rolling, and it drained while nobody was watching.
    void deactivate() override;
    // Read-only, so a check can see which flippers are up (GHUB-0232).
    const PinballTable& table() const { return m_table; }
    // For the UI test: one frame on, the table to set a hit up on, and what
    // the effects are showing (GHUB-0431).
    void tickForTest() { tick(0.016); }
    PinballTable& tableForTest() { return m_table; }
    int sparksShown() const { return int(m_sparks.size()); }
    int hitPointsShown() const { return int(m_hitPoints.size()); }
    QStringList hitPointsTextShown() const;
    // The longest ball trail showing.
    int trailLength() const;
    // The words being called out on the table now, oldest first (GHUB-0428).
    QStringList calloutsShown() const;
    // How far the table is shaking now, in pixels, after the Effects setting
    // (GHUB-0430).
    double shakeShown() const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    QSize sizeHint() const override { return { 460, 760 }; }
    QSize minimumSizeHint() const override { return { 300, 460 }; }

private:
    friend void reviewChecks();
    void buildActions();
    void newGame();
    void tick(double frame);
    void refresh();
    void recordBest();
    void announceGameOver();
    // Every launch route goes through here, so each one sounds the same.
    void launchBall();

    // A flipper is up while anything holds it: a key, or the mouse. Lowering
    // it on one release would drop a flipper another key still holds
    // (GHUB-0232). One bit per thing that can hold it.
    enum Hold : unsigned { kHoldArrow = 1, kHoldLetter = 2, kHoldShift = 4, kHoldMouse = 8 };
    void hold(bool left, unsigned source, bool down);
    // Drops every hold, flippers and plunger, for when a release may never
    // arrive (GHUB-0306, GHUB-0309).
    void releaseHolds();

    void paintFlipper(QPainter& p, const PinballTable::Flipper& f) const;
    void paintPlayfieldArt(QPainter& p) const;
    void paintLamps(QPainter& p) const;
    void buildLamps();
    // The top lanes with their rollovers, and the skill-shot lane lit.
    void paintTopLanes(QPainter& p) const;
    // The plunger meter in the launch lane, marked where each top lane is.
    void paintPlungerMeter(QPainter& p) const;
    // The multiplier lamps under the top lanes.
    void paintMultiplier(QPainter& p) const;
    // The drop bank, with its reset sweep while one runs.
    void paintDropBank(QPainter& p) const;
    void paintSpinner(QPainter& p) const;
    // The kickback's lamp at the foot of the left outlane.
    void paintKickback(QPainter& p) const;
    // A round insert lamp at `at` (table units), lit to `level` (0 to 1).
    void paintInsert(QPainter& p, QPointF at, double radius, const QColor& colour, double level) const;
    // The ball saver's countdown glow over the drain.
    void paintBallSaver(QPainter& p) const;
    void paintCallouts(QPainter& p) const;
    // Calls out words in the callout band below the bumpers, on the line
    // under any callout still showing; a third pushes the oldest off.
    void callout(const QString& text, const QColor& colour, double life);
    // The mission on offer, its progress, a lamp per mission and the bonus,
    // painted on the table below the bumpers (GHUB-0428).
    void paintMission(QPainter& p) const;
    // What the status bar used to say, on the table: how to launch while the
    // ball waits, and the game over with the best score.
    void paintGuide(QPainter& p) const;
    QString missionName(int mission) const;
    // Every ball with its trail and the glint that turns as it rolls.
    void paintBalls(QPainter& p) const;
    void paintBall(QPainter& p, QPointF at, const std::deque<QPointF>& trail, double turn) const;
    // The lock's saucer, with any ball held in it (GHUB-0429).
    void paintSaucer(QPainter& p) const;
    // Sparks and the points scored, at the place each hit happened.
    void paintHits(QPainter& p) const;
    // Throws a burst of sparks at `at` (table units).
    void burst(QPointF at, const QColor& colour, int count);
    // Moves the sparks, points, trail and the ball's turn on by `seconds`.
    void advanceEffects(double seconds);
    // Words painted on the table, outlined so they read over anything, at
    // `centre` in table units and `height` table units tall.
    void paintTableText(QPainter& p, const QString& text, QPointF centre, double height,
                        const QColor& colour, double opacity) const;
    // Turns what the table reports into sounds and callouts.
    void handleEvents();

    // Painted light inserts. They are decoration only — the table's physics
    // knows nothing about them — so they live here rather than in the model.
    struct Lamp {
        QPointF at;      // table units
        QColor colour;
        int group = 0;   // lamps in a group light together in the chase
        double radius = 7.0;
    };

    // Table units -> widget pixels.
    double scale() const;
    QPointF toScreen(QPointF p) const;
    // The strip across the top of the cabinet. Reserved out of the height
    // before the table is scaled, because it is opaque and used to be painted
    // OVER the playfield -- and the legibility switch makes it taller, so the
    // switch that exists to help hid more of the board rather than less.
    // Derived from the widget rather than from scale(), which it constrains.
    double glassHeight() const;

    QList<QAction*> m_actions;
    FramePacer* m_pacer = nullptr;
    PinballTable m_table;
    std::vector<Lamp> m_lamps;

    // A large word or two painted on the table for a moment -- SKILL SHOT,
    // BALL SAVED -- slow to fade, so it can be read (the status bar is not).
    struct Callout {
        QString text;
        QPointF at;      // table units
        QColor colour;
        double age = 0.0;
        double life = 0.0; // seconds on the table, fading over the last one
    };
    std::vector<Callout> m_callouts;

    // A spark from a hit: flies out, slows and fades.
    struct Spark {
        QPointF at;       // table units
        QPointF velocity; // table units a second
        QColor colour;
        double age = 0.0;
        double life = 0.5;
    };
    std::vector<Spark> m_sparks;
    // The points a hit scored, shown where it happened, large and slow to fade.
    struct HitPoints {
        QString text;
        int points = 0;
        QPointF at;
        QColor colour;
        double age = 0.0;
    };
    std::vector<HitPoints> m_hitPoints;
    void showHitPoints(int points, QPointF at, const QColor& colour);
    // Where each ball has been, newest first, for its trail, and how far it
    // has turned as it rolls, in radians; one each per ball in play.
    std::vector<std::deque<QPointF>> m_trails;
    std::vector<double> m_ballTurns;
    std::mt19937 m_fxRandom;
    double m_animSeconds = 0.0;
    // When the spinner last clicked, so a fast spin is a run of clicks
    // rather than one smeared noise.
    double m_lastSpinClick = -1.0;
    // Rises to 1 whenever the score moves and decays away, driving the
    // everything-flashes moment after a hit.
    double m_celebrate = 0.0;
    // Rises to 1 on a nudge and settles fast: the table's shake.
    double m_shake = 0.0;
    int m_lastScore = 0;
    bool m_plungerHeld = false;
    unsigned m_leftHolds = 0;
    unsigned m_rightHolds = 0;
    bool m_newBest = false;
    bool m_announced = false;
};
