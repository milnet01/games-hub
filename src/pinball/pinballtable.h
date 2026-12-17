#pragma once

#include <QPointF>

#include <vector>

// The pinball simulation, with no widget attached: geometry, ball, flippers,
// scoring. Keeping it separate is what lets the self-test launch a ball and
// check it actually reaches the play field.
class PinballTable
{
public:
    static constexpr double kWidth = 400.0;
    static constexpr double kHeight = 720.0;
    // Left of this line is the play field; right of it is the launch lane.
    static constexpr double kLaneX = 352.0;
    // The lane's outer wall, and the lane's middle between the two.
    static constexpr double kLaneOuterX = 386.0;
    static constexpr double kLaneCentre = (kLaneX + kLaneOuterX) / 2.0;
    static constexpr double kDomeCentreX = 200.0;
    static constexpr double kDrainY = 706.0;
    static constexpr double kBallPark = 660.0;
    static constexpr double kDomeCentreY = 210.0;
    static constexpr double kDomeRadius = 186.0;
    static constexpr double kGravity = 900.0;

    // A wall is a fat line segment: the ball meets a wall as a circle against
    // it. A bumper is a circle and a flipper a moving segment; each finds its
    // contact point and restitution itself (collideWall, collideBumper,
    // collideFlipper) and shares the push-out and reflect steps (touch, bounce).
    struct Wall {
        QPointF a;
        QPointF b;
        double radius = 4.0;
        double bounce = 0.62;
        double kick = 0.0; // slingshots push the ball away rather than just stopping it
        int score = 0;
        double flash = 0.0;
        bool oneWayUp = false; // a gate the ball passes upward but cannot fall back through
        // Which way a kicking wall faces. A slingshot's rubber is on its
        // playfield side and its back is plain wood, so the kick fires only
        // where this normal points. Unset on a wall that does not kick.
        QPointF kickFace;
    };

    struct Bumper {
        QPointF centre;
        double radius = 26.0;
        double kick = 200.0;
        int score = 100;
        double flash = 0.0;
    };

    // A rollover switch in a top lane. The ball rolls over it rather than
    // into it, so it has no wall; it notices the ball's centre crossing it.
    struct Rollover {
        QPointF at;
        bool lit = false;
        double flash = 0.0;
    };

    // A drop target: a short wall that falls into the table when hit and
    // stays down until the whole bank is down and the bank resets.
    struct DropTarget {
        QPointF a;
        QPointF b;
        bool down = false;
        double flash = 0.0;
    };

    // A spinner: a flag on a wire across the left orbit. The ball passes
    // through it and sets it turning; each half turn scores.
    struct Spinner {
        QPointF a;
        QPointF b;
        double angle = 0.0; // radians the flag has turned
        double rate = 0.0;  // radians a second
    };

    // A ball on the table: in play, or parked on the plunger in the launch
    // lane. A locked ball is not one of these; it is counted by locked().
    struct Ball {
        QPointF at;
        QPointF velocity;
        bool inLane = false;
    };

    // Something that happened on the table: what, where, and what it scored.
    // The view drains these each frame and shows them on the table itself --
    // a callout, a spark, a sound -- so the table stays free of any drawing
    // or audio. A new toy adds a kind here and pushes it through award().
    struct Event {
        enum class Kind {
            Bumper,
            Sling,
            Rollover,
            SkillShot,
            BallSaved,
            LanesComplete, // every top lane lit: the multiplier goes up
            DropTarget,
            DropBank,      // the last target of the bank went down
            Spinner,       // one half turn of the spinner
            Kickback,
            MissionComplete, // the mission on offer is done; mission() is the next
            FinaleStart,     // every mission done: the finale begins
            FinaleEnd,       // the finale ran out; the missions start again
            Bonus,           // the end-of-ball bonus, counted as the ball is lost
            Lock,            // a ball locked in the saucer; locked() says how many
            MultiballStart,  // the last lock: every ball comes out to play
            MultiballEnd,    // down to one ball again
            Jackpot,         // the saucer hit while multiball runs
            Nudge,           // the table shoved; the balls in play pushed
            TiltWarning,     // nudged too often: one more and it tilts
            Tilt,            // flippers dead and bonus gone, for this ball
        };
        Kind kind = Kind::Bumper;
        QPointF at;
        int points = 0;
        // For a Bonus, the multiplier it was counted at: points is the bonus
        // times this.
        int times = 1;
        // For a Lock, how many balls are locked with this one. Carried here
        // because the lock that starts multiball releases them all before
        // anyone reads the event.
        int locked = 0;
    };

    static constexpr int kTopLanes = 3;
    // How long the ball saver runs once a ball reaches the play field.
    static constexpr double kBallSaveSeconds = 10.0;
    // How long each top lane stays the skill-shot lane while the ball waits.
    static constexpr double kSkillLaneSeconds = 1.2;
    static constexpr int kRolloverPoints = 100;
    static constexpr int kSkillShotPoints = 5000;
    static constexpr int kMaxMultiplier = 5;
    static constexpr int kLanesPoints = 1000;
    static constexpr int kDropTargetPoints = 250;
    static constexpr int kDropBankPoints = 2500;
    static constexpr int kSpinnerPoints = 20;
    // How long the drop bank waits once down, then how long its reset sweep
    // takes to travel along it, raising each target as it passes.
    static constexpr double kBankPause = 1.0;
    static constexpr double kBankSweepSeconds = 0.9;

    // The missions, offered one at a time in this order. Each is plain to
    // read and takes some doing (Lockhart 2014); all four done opens the
    // finale, and when the finale ends they start again from the first.
    enum class Mission { Lanes, Bank, Spinner, Bumpers };
    static constexpr int kMissions = 4;
    // A mission scores this times the round, so a second lap is worth more.
    static constexpr int kMissionPoints = 5000;
    static constexpr int kSpinnerMissionHalves = 30;
    static constexpr double kFinaleSeconds = 30.0;
    // In the finale every lane, bumper, slingshot and drop target scores this
    // on top of its own points.
    static constexpr int kFinaleHitPoints = 1000;
    // What each thing adds to the end-of-ball bonus, before the multiplier.
    static constexpr int kBonusPerLane = 100;
    static constexpr int kBonusPerTarget = 100;
    static constexpr int kBonusPerBumper = 50;
    static constexpr int kBonusPerMission = 2000;

    // The lock: a saucer, a shallow hole in the upper right that holds a
    // slow ball. Each ball it takes is locked and a new one is served to the
    // plunger; the second lock starts multiball, kicking both locked balls
    // out and launching a third. In multiball the saucer is the jackpot.
    static constexpr QPointF kSaucer { 306.0, 236.0 };
    // How near the saucer's middle a ball's centre must come to drop in, and
    // the fastest ball it holds; a faster one skims over.
    static constexpr double kSaucerCatch = 12.0;
    static constexpr double kSaucerMaxSpeed = 1000.0;
    static constexpr int kLocksForMultiball = 2;
    static constexpr int kLockPoints = 2500;
    static constexpr int kJackpotPoints = 10000;

    // The nudge: a shove that lifts every ball in play and pushes it towards
    // the middle. A second inside the cooldown pushes nothing. Every nudge
    // shakes the table by 1, which settles at kTiltSettle a second; shaken
    // to kTiltWarnAt it warns, to kTiltAt it tilts. So one nudge every three
    // seconds is safe, and three inside a second and a half tilt.
    static constexpr double kNudgeLift = 260.0;
    static constexpr double kNudgeSide = 120.0;
    static constexpr double kNudgeCooldown = 0.5;
    static constexpr double kTiltSettle = 1.0 / 3.0;
    static constexpr double kTiltWarnAt = 1.5;
    static constexpr double kTiltAt = 2.5;

    struct Flipper {
        QPointF pivot;
        double length = 74.0;
        double restAngle = 0.52;
        double activeAngle = -0.42;
        double angle = 0.52;
        double previousAngle = 0.52;
        bool pressed = false;
        bool facingRight = true;
    };

    PinballTable();

    void newGame();
    // Advances the simulation by `seconds`, internally in small fixed slices.
    void advance(double seconds);

    void setFlipper(bool left, bool pressed);
    // Places the first ball outright, in play. The same idea as Canasta's
    // newGameFromStock: a check builds the exact position it wants to reason
    // about rather than hunting for a launch that happens to produce it.
    void placeBall(QPointF at, QPointF velocity);
    // Places ball `index` of balls() outright, in play, for a check that
    // moves one ball of several.
    void placeBall(size_t index, QPointF at, QPointF velocity);
    void chargePlunger(double seconds);
    // The launch speed a plunger charge (0 to 1) gives. The soft half of the
    // stroke covers the top lanes evenly, so it can aim the skill shot; the
    // upper half adds the rest of the power.
    static double launchSpeedFor(double charge);
    // The charge that drops the ball into top lane `lane`, for the marks on
    // the plunger meter.
    static double skillCharge(int lane);
    // Fires the plunger. Does nothing unless the ball is waiting in the lane.
    void launch();
    // Shoves the table (GHUB-0430). Nothing while no ball is in play or the
    // table has tilted.
    void nudge();

    // Every ball on the table. One, except in multiball and the moment a
    // lock serves a new ball; never empty while the game runs.
    const std::vector<Ball>& balls() const { return m_balls; }
    // The first ball: the only one, outside multiball.
    QPointF ball() const { return m_balls.empty() ? QPointF() : m_balls.front().at; }
    QPointF velocity() const { return m_balls.empty() ? QPointF() : m_balls.front().velocity; }
    double ballRadius() const { return m_ballRadius; }
    // A ball waits on the plunger.
    bool ballInLane() const;
    // A ball is out in the play field.
    bool ballInPlayfield() const;
    // A ball has left the plunger: in the play field or on its way up.
    bool ballRolling() const;
    // Balls held in the lock, waiting for multiball.
    int locked() const { return m_locked; }
    bool multiball() const { return m_multiball; }
    // Tilted: the flippers are dead and the bonus lost until the next ball.
    bool tilted() const { return m_tilted; }
    // How shaken the table is, 0 up to kTiltAt.
    double tiltLevel() const { return m_tiltLevel; }
    // Balls about to be kicked out of the saucer.
    int inSaucer() const { return m_saucerQueue; }
    double plunger() const { return m_plunger; }

    int score() const { return m_score; }
    int ballsLeft() const { return m_ballsLeft; }
    bool gameOver() const { return m_gameOver; }
    // True on the frame a ball was lost, so the view can react once.
    bool takeBallLost() { const bool v = m_ballLost; m_ballLost = false; return v; }

    // Hit counts since the last call. The table stays free of any audio
    // dependency; the view drains these each frame and makes the noise.
    int takeBumperHits() { const int v = m_bumperHits; m_bumperHits = 0; return v; }
    int takeSlingHits() { const int v = m_slingHits; m_slingHits = 0; return v; }
    // Everything that happened since the last call, oldest first.
    std::vector<Event> takeEvents() { std::vector<Event> v; v.swap(m_events); return v; }

    const std::vector<Rollover>& rollovers() const { return m_rollovers; }
    // The top lane worth a skill shot, or -1 once the launch has missed it.
    // It moves along the lanes while the ball waits in the launch lane.
    int skillLane() const { return m_skillLive || ballInLane() ? m_skillLane : -1; }
    // Seconds of ball saver left. Full while the ball waits, counting down
    // once it reaches the play field; 0 once it is spent or has run out.
    double ballSaveLeft() const { return m_saveLeft; }

    // What the end-of-ball bonus is multiplied by: 1, and one more each time
    // all the top lanes are lit, reset with each ball. It multiplies the
    // bonus only, the genre's custom, so every hit scores its own points.
    int multiplier() const { return m_multiplier; }
    // The end-of-ball bonus gathered so far this ball, before the multiplier.
    int bonus() const { return m_bonus; }

    // The mission on offer, as an index into Mission, or kMissions while the
    // finale runs. Progress carries from ball to ball; a new game resets it.
    int mission() const { return m_mission; }
    bool finaleRunning() const { return m_mission == kMissions; }
    // How far the mission on offer has got, and what finishes it.
    int missionProgress() const;
    int missionGoal() const;
    // Seconds of finale left, counting while a ball is in play.
    double finaleLeft() const { return m_finaleLeft; }
    // Which lap of the missions this is, from 1.
    int round() const { return m_round; }
    const std::vector<DropTarget>& dropTargets() const { return m_targets; }
    // How far the drop bank's reset sweep has travelled, 0 to 1, or -1 when
    // no reset is under way.
    double bankSweep() const;
    const Spinner& spinner() const { return m_spinner; }
    // The kickback in the left outlane: lit, it fires a ball back into play.
    bool kickbackLit() const { return m_kickbackLit; }
    // The left outlane, left of the post that splits it from the inlane.
    static constexpr double kOutlaneX = 50.0;
    const std::vector<Wall>& walls() const { return m_walls; }
    const std::vector<Bumper>& bumpers() const { return m_bumpers; }
    const Flipper& leftFlipper() const { return m_left; }
    const Flipper& rightFlipper() const { return m_right; }
    QPointF flipperTip(const Flipper& f) const;

    // The slowest launch that still clears the dome. Every launch is this plus
    // the plunger's charge, so even a limp stroke reaches the play field.
    static double minimumLaunchSpeed();

private:
    void buildTable();
    void resetBall();
    void parkBall(Ball& b);
    // What became of a ball over one physics slice.
    enum class Fate { Rolling, Drained, Caught };
    void stepPhysics(double dt);
    Fate stepBall(Ball& b, double dt);
    void collideBalls();
    bool touch(Ball& b, QPointF closest, double reach, QPointF& normal);
    void bounce(Ball& b, QPointF normal, double removed, QPointF surface = QPointF());
    void collideWall(Ball& b, Wall& w);
    void collideBumper(Ball& b, Bumper& bumper);
    void collideFlipper(Ball& b, Flipper& f, double dt);
    // A ball dropped into the saucer: locked, or a jackpot in multiball.
    void catchInSaucer();
    void advanceSaucer(double seconds);
    // The ball the plunger holds, or null.
    Ball* laneBall();
    void loseBall();
    void newBall();
    // Scores the points and reports the event. A bumper hit names which
    // bumper, for the mission that wants each of them.
    void award(Event::Kind kind, QPointF at, int points, int bumper = -1);
    void report(const Event& e);
    void progressMission(Event::Kind kind, QPointF at, int bumper);
    void completeMission(QPointF at);
    void endFinale();
    void checkRollovers(const Ball& b, QPointF from);
    void checkSpinner(const Ball& b, QPointF from);
    void collideDropTarget(Ball& b, DropTarget& t);
    void advanceDropBank(double seconds);
    void checkKickback(Ball& b);
    // Moves the lit top lanes one place along: the flippers' lane change.
    void shiftLanes(bool left);

    std::vector<Wall> m_walls;
    std::vector<Bumper> m_bumpers;
    std::vector<Rollover> m_rollovers;
    std::vector<DropTarget> m_targets;
    Spinner m_spinner;
    int m_multiplier = 1;
    int m_bonus = 0;
    int m_mission = 0;
    // The spinner's half turns, or a bit per bumper hit, for the mission
    // that counts them.
    int m_missionCount = 0;
    double m_finaleLeft = 0.0;
    int m_round = 1;
    bool m_kickbackLit = true;
    // Counts up once the whole bank is down: the pause, then the sweep.
    // Negative while the bank is standing.
    double m_bankClock = -1.0;
    std::vector<Event> m_events;
    Flipper m_left;
    Flipper m_right;

    std::vector<Ball> m_balls;
    double m_ballRadius = 11.0;
    int m_locked = 0;
    bool m_multiball = false;
    // Balls waiting in the saucer to be kicked out, and the time to the next.
    int m_saucerQueue = 0;
    double m_saucerClock = 0.0;
    bool m_tilted = false;
    double m_tiltLevel = 0.0;
    // Seconds until a nudge pushes again.
    double m_nudgeClock = 0.0;

    double m_plunger = 0.0;
    int m_ballsLeft = 3;
    int m_score = 0;
    bool m_gameOver = false;
    bool m_ballLost = false;
    int m_bumperHits = 0;
    int m_slingHits = 0;

    // The skill shot: which lane is on offer, the clock that moves it along
    // while the ball waits, and whether the launched ball can still take it.
    int m_skillLane = 0;
    double m_skillClock = 0.0;
    bool m_skillLive = false;
    // The ball saver. Armed with each new ball, counting once the ball is in
    // the play field, and spent by the one save it makes.
    double m_saveLeft = 0.0;
    bool m_saveCounting = false;
};
