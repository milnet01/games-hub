#pragma once

#include "dealseed.h"
#include "runner/runperks.h"
#include "runner/seasons.h"

#include <QPointF>
#include <QRectF>

#include <optional>
#include <random>
#include <utility>
#include <vector>

// Ruin Runner: a runner dashes left to right through jungle ruins, jumping
// roots, carved stones, pits and rolling boulders, hopping over crumbling
// floors, and ducking under fallen lintels. The pace
// rises the longer the run lasts. The run ends when the runner loses its
// last heart or the guardian catches it.
//
// The rules only, in fixed course units (kWidth x kHeight, y down), so the
// window's size never changes the game. The runner stays at kRunnerX and the
// course scrolls past. No widget, no timer, no sound and no drawing: the view
// owns the clock and the look, and reads what happened from takeEvents().
//
// Every course is fair by construction: obstacles are spaced so a runner who
// has just landed has time to see the next one (but for a duck laid straight
// after a jump late in a run, which the jump before it announces), and every size is chosen so
// one jump clears it at any speed the run reaches. pilot() is a player that
// follows those rules exactly, and the self-test runs it for minutes on
// several seeds without a single hit.
class RunnerCourse
{
public:
    static constexpr double kWidth = 640.0;
    static constexpr double kHeight = 360.0;
    static constexpr double kGroundY = 300.0;

    // The runner: a box standing on its feet at kRunnerX.
    static constexpr double kRunnerX = 140.0;
    static constexpr double kRunnerHalfWidth = 14.0;
    static constexpr double kStandHeight = 58.0;
    static constexpr double kDuckHeight = 30.0;

    // One jump, always the same height, so its timing can be learned.
    static constexpr double kGravity = 1900.0;      // units a second, squared
    static constexpr double kJumpSpeed = 720.0;     // units a second, upward
    static constexpr double kAirTime = 2.0 * kJumpSpeed / kGravity;
    // A duck begun on ice lasts this share of a jump past the release.
    static constexpr double kIceDuckShare = 0.32;
    static constexpr double kIceDuckSeconds = kIceDuckShare * kAirTime;
    // Ducking in the air falls this many times faster.
    static constexpr double kFastFall = 2.6;
    // A jump pressed this soon before landing happens on landing.
    static constexpr double kJumpBuffer = 0.14;

    // The pace, in units a second: gentle at the start, rising quickly to a
    // cruise, then more slowly to a cap (GHUB-0486), so the faster the run,
    // the slower it speeds up. At the cap an obstacle is still in view for
    // over a second before it reaches the runner.
    static constexpr double kStartSpeed = 170.0;
    static constexpr double kCruiseSpeed = 340.0;
    static constexpr double kMaxSpeed = 390.0;
    static constexpr double kSpeedGain = 1.4;       // per second of running, to the cruise
    static constexpr double kLateSpeedGain = 0.25;  // and past it
    // The Relaxed pace (GHUB-0424) rises the same way to a cruise and a cap
    // three quarters of the full ones, for more time to read the path.
    static constexpr double kRelaxedCruiseSpeed = 255.0;
    static constexpr double kRelaxedMaxSpeed = 292.5;

    static constexpr int kHearts = 3;
    // After a hit nothing can hurt the runner for this long.
    static constexpr double kHurtSeconds = 1.6;

    static constexpr double kUnitsPerMetre = 30.0;
    static constexpr int kCoinPoints = 5;
    static constexpr double kCoinRadius = 9.0;
    static constexpr int kMilestoneMetres = 100;

    // Pick-ups (GHUB-0419) are laid in place of a row of ground coins, where
    // the runner is on the ground between one jump and the next, so taking
    // one asks for no move the spacing above does not already allow. The
    // first comes once the run is this far in, and each after the last by
    // kPickupEveryMetres and up to kPickupSpreadMetres more.
    static constexpr double kPickupRadius = 13.0;
    static constexpr int kPickupFromMetres = 80;
    static constexpr double kPickupEveryMetres = 180.0;
    static constexpr double kPickupSpreadMetres = 200.0;
    // A magnet catches coins up to this far ahead of the runner, at any height.
    static constexpr double kMagnetReach = 170.0;

    // A near miss (GHUB-0420): the runner came within kNearX before or kNearY
    // above or below an obstacle's hit box and never touched it. Nothing
    // behind it counts, so standing up the moment a lintel is past is not
    // one. A pit's is a
    // jump begun within kNearX of its near edge, or a landing within kNearX
    // past its far edge. Each obstacle pays at most once, as it goes by.
    static constexpr double kNearX = 12.0;
    static constexpr double kNearY = 8.0;

    // Gems (GHUB-0425): now and then a root or a stone carries one, just
    // before its near edge and above a standing runner's reach, where only a
    // jump begun late passes: a risky line. It is found only if the runner
    // then clears that obstacle untouched; a gem taken into a knock is lost.
    // Each is one of kGemShapes, told apart by shape. The first comes once
    // the run is kGemFromMetres in, each after the last by kGemEveryMetres
    // and up to kGemSpreadMetres more.
    static constexpr int kGemShapes = 3;
    static constexpr double kGemRadius = 9.0;
    static constexpr double kGemHeight = 70.0;   // its middle, above the ground
    static constexpr double kGemBefore = 6.0;    // its middle, before the obstacle's left edge
    static constexpr int kGemFromMetres = 150;
    static constexpr double kGemEveryMetres = 300.0;
    static constexpr double kGemSpreadMetres = 300.0;

    // Ledges (GHUB-0491): stone shelves floating at kLedgeLow or kLedgeHigh
    // above the ground, over a stretch with no obstacle, each carrying a row
    // of coins. A runner falling onto one from above lands on it; jumping up
    // from below passes through. It drops off the far end, or through the
    // shelf while duck is held. Each ends far enough before the next obstacle
    // that a runner who rides it off has landed and recovered first, so a
    // ledge is a choice and never a danger. None before kLedgeFromMetres; past
    // it, the rest after a chunk holds one kLedgeShare of the time, laid long
    // enough to fit it, and the ledge runs for kLedgeMinSeconds of running to
    // twice that, as in Lanes, shortening to half as the course hardens.
    static constexpr double kLedgeLow = 70.0;
    static constexpr double kLedgeHigh = 104.0;
    static constexpr double kLedgeThick = 14.0;
    static constexpr double kLedgeMinSeconds = 0.5;
    // A jump timed onto a ledge lands this far past its near end.
    static constexpr double kLedgeLanding = 24.0;
    // Time on the ground after a landing before the jump onto a ledge.
    static constexpr double kLedgeSeeSeconds = 0.2;
    static constexpr int kLedgeFromMetres = 150;
    static constexpr double kLedgeShare = 0.5;

    // Obstacle sizes. A gap's width grows with the pace; see gapWidth().
    static constexpr double kRootWidth = 34.0;
    static constexpr double kRootHeight = 22.0;
    static constexpr double kStoneWidth = 40.0;
    static constexpr double kStoneHeight = 40.0;
    static constexpr double kArchWidth = 60.0;
    // The gap under a lintel: room for a ducking runner, not a standing one.
    static constexpr double kArchClearance = 40.0;
    // Every hit box is this much smaller than the obstacle drawn, on each
    // side, so a near miss counts as a miss.
    static constexpr double kForgive = 3.0;

    // Each kind first appears this far into a run, so the run teaches them
    // one at a time.
    static constexpr int kStoneFromMetres = 50;
    static constexpr int kGapFromMetres = 120;
    static constexpr int kArchFromMetres = 200;

    // New kinds later in a run (GHUB-0487), each first met alone, with a rest
    // before and after it, then mixed in with the rest.
    // A boulder rolls at the runner, kRollShare faster than the ground comes,
    // so it must be jumped sooner than it looks. Its `x` is where a still
    // obstacle would be, which keeps the course's spacing and timing;
    // liveX() is where it is.
    static constexpr double kBoulderSize = 38.0;
    static constexpr double kRollShare = 0.3;
    static constexpr int kBoulderFromMetres = 400;
    // A crumbling floor gives way under a runner who stands on it for longer
    // than kCrumbleSeconds, so it is crossed with a hop: see crumbleWidth().
    static constexpr double kCrumbleSeconds = 0.4;
    static constexpr int kCrumbleFromMetres = 650;

    // Obstacles come in rhythm chunks (GHUB-0423), on a ladder from easy to
    // hard: only easy ones until kLadderFromMetres, the ladder's top at
    // kHardestMetres, and harder still past it. See hardness().
    static constexpr int kLadderFromMetres = 150;
    static constexpr int kHardestMetres = 1200;

    // After landing from one obstacle, at least this long before the next
    // must be acted on, but for a follow-up duck (Obstacle::followUp).
    static constexpr double kRecoverSeconds = 0.55;
    // And up to this much longer, at random.
    static constexpr double kSpreadSeconds = 1.4;

    enum class Phase { Ready, Running, Over };
    // A log lands as low as a root. A vine swings under its anchor,
    // with the same clearance as a lintel.
    enum class Kind { Root, Stone, Gap, Arch, Boulder, Crumble, Log, Vine };

    // PickedUp, PowerEnded and ShieldBroke carry the RunPerks::Power in
    // value. A knock a shield takes is ShieldBroke, not Hit or Fell.
    enum class EventKind {
        Started, Jumped, Landed, Coin, Hit, Fell, Milestone, GameOver, PickedUp, PowerEnded, ShieldBroke,
        NearMiss, Multiplier, GemTaken, GemFound, GemLost, HeartTaken
    };
    // HeartTaken carries the coins paid instead of healing, zero if healed.
    // GemTaken, GemFound and GemLost carry the gem's shape in value.
    struct Event {
        EventKind kind = EventKind::Started;
        QPointF at;
        // The metres, for Milestone; the points, for Coin and NearMiss; the
        // new multiplier, for Multiplier.
        int value = 0;
    };

    struct Obstacle {
        Kind kind = Kind::Root;
        double x = 0.0;       // left edge
        double width = 0.0;
        bool spent = false;   // already cost a heart, so it can hurt no more
        int look = 0;         // which of a few drawings; no effect on play
        // The rhythm chunk that laid it (GHUB-0423): its place in
        // Rhythm::chunks(), and a number counting the run's chunks from 1.
        int pattern = 0;
        int chunk = 0;
        // A lintel laid straight after its chunk's last jump, outside the
        // rhythm (GHUB-0491): a duck held from the landing, or begun in the air
        // after a late jump.
        bool followUp = false;
        // The gem it carries (GHUB-0425): its shape, or -1 for none; and
        // whether the runner has taken it, which counts once the obstacle
        // is judged.
        int gem = -1;
        bool gemTaken = false;
        // For the near miss: the runner came close, it touched (in the safe
        // moment after a hit), and the obstacle has been judged.
        bool close = false;
        bool touched = false;
        bool judged = false;
        bool overhead() const { return kind == Kind::Arch || kind == Kind::Vine; }
        double right() const { return x + width; }
        double centre() const { return x + width / 2.0; }
    };
    struct Ledge {
        double x = 0.0;       // left edge
        double width = 0.0;
        double top = 0.0;     // its walking surface, in course y
        int look = 0;         // which of a few drawings; no effect on play
        // High route: the first two carry a root at the far lip.
        bool highRoute = false;
        bool root = false;
        bool rootSpent = false;
        bool heart = false;
        double heartX() const { return x + width * RunPerks::kHeartPosition; }
        double rootCentre() const { return right() - kRootWidth / 2.0; }
        double right() const { return x + width; }
    };
    struct Coin {
        QPointF at;
        bool taken = false;
        // 0 to 1: how far a magnet has drawn it from `at` to the runner.
        double pull = 0.0;
        // Gone by untaken, which broke the row of coins.
        bool missed = false;
        bool highRoute = false; // larger, brighter gold
    };
    struct Pickup {
        RunPerks::Power power = RunPerks::Power::Shield;
        QPointF at;
        bool taken = false;
    };
    // What a player does this instant: press jump, hold duck.
    struct Input {
        bool jump = false;
        bool duck = false;
    };

    RunnerCourse() { newGame(); }

    void newGame();
    // Starts a Ready run. Returns whether it did.
    bool start();
    // Jumps if the runner is on the ground; in the air, remembers the press
    // for kJumpBuffer. A Ready run starts instead of jumping.
    bool jump();
    // Held: ducks on the ground, falls faster in the air. Ice extends the duck.
    void setDuck(bool held);

    // Chooses the Relaxed pace or the full one. A run keeps the pace it began
    // with, so its score belongs in that pace's table: the choice reaches a
    // Ready run at once, and a running or ended one at the next newGame().
    void setRelaxed(bool relaxed);
    bool relaxed() const { return m_relaxed; }
    // This run's top pace, and the pace past which it rises more slowly.
    double maxSpeed() const { return m_relaxed ? kRelaxedMaxSpeed : kMaxSpeed; }
    double cruiseSpeed() const { return m_relaxed ? kRelaxedCruiseSpeed : kCruiseSpeed; }
    // The pace the runner will have reached `ahead` units on from here: the
    // pace the spacing of anything laid there has to suit.
    double paceAhead(double ahead) const;

    // Moves the run on by `seconds`, in small fixed steps so a slow frame
    // plays the same as two quick ones.
    void advance(double seconds);

    // What happened since the last call, oldest first.
    std::vector<Event> takeEvents();

    Phase phase() const { return m_phase; }
    bool over() const { return m_phase == Phase::Over; }
    int hearts() const { return m_hearts; }
    int metres() const { return int(m_distance / kUnitsPerMetre); }
    int coinsTaken() const { return m_coinsTaken; }
    // What else the run has done, for its goals (GHUB-0421): jumps made,
    // pick-ups taken, near misses paid, and the highest the multiplier rose.
    int jumps() const { return m_jumps; }
    int pickupsTaken() const { return m_pickupsTaken; }
    int nearMisses() const { return m_nearMisses; }
    int topMultiplier() const { return m_topMultiplier; }
    int gemsFound() const { return m_gemsFound; }
    // The metres plus every point paid for coins, which a Double doubles.
    int score() const { return metres() + m_points; }
    double speed() const { return m_speed; }
    // Units the course has scrolled; the view's parallax and stride read it.
    double distance() const { return m_distance; }
    double runSeconds() const { return m_runSeconds; }
    int hits() const { return m_hits; }

    double feetY() const { return m_feetY; }
    // Standing on a ledge rather than the ground.
    bool onLedge() const { return m_onLedge; }
    // The surface under the runner: the top of the ledge it is over and above,
    // or the ground. The view puts the runner's shadow there.
    double floorBelow() const;
    bool airborne() const { return m_airborne; }
    bool ducking() const { return m_duck; }
    // Seconds of safety left after a hit; 0 when the runner can be hurt.
    double hurtLeft() const { return m_hurtLeft; }
    // How long the runner has stood on a crumbling floor since landing on it,
    // so the view can shake it.
    double crumbleStand() const { return m_crumbleStand; }

    const std::vector<Obstacle>& obstacles() const { return m_obstacles; }
    const std::vector<Coin>& coins() const { return m_coins; }
    const std::vector<Pickup>& pickups() const { return m_pickups; }
    const std::vector<Ledge>& ledges() const { return m_ledges; }
    const RunPerks& perks() const { return m_perks; }
    // All three goals met: lift the base for the rest of this run.
    void completedGoals();

    // Test seam: swaps what is laid for the things given, so a check can put
    // a chosen obstacle or pick-up in the runner's way. What the course lays
    // ahead afterwards still comes, far off.
    void layForTest(std::vector<Obstacle> obstacles, std::vector<Coin> coins = {}, std::vector<Pickup> pickups = {})
    {
        m_obstacles = std::move(obstacles);
        m_coins = std::move(coins);
        m_pickups = std::move(pickups);
    }
    // Test seam: swaps the laid ledges for the ones given.
    void setLedgesForTest(std::vector<Ledge> ledges) { m_ledges = std::move(ledges); }
    // Test seam: the pace, so a check can try a move at any of them.
    void setSpeedForTest(double speed) { m_speed = speed; }

    QRectF runnerBox() const;
    // Where an obstacle's gem sits, in course units.
    static QPointF gemAt(const Obstacle& o) { return { o.x - kGemBefore, kGroundY - kGemHeight }; }
    // The middle of the runner standing, where its knocks and pick-ups show.
    QPointF middle() const { return { kRunnerX, m_feetY - kStandHeight / 2.0 }; }
    // The box that hurts. Empty for a gap, which is a hole rather than a box,
    // and for a crumbling floor, which is ground until it gives way.
    static QRectF hitBox(const Obstacle& o);
    // A boulder rolls and a vine swings. Both meet the runner over the
    // centre of the still obstacle used to space the course.
    static double liveX(const Obstacle& o);
    // A crumbling floor's length at a pace: one jump begun on it within
    // kCrumbleSeconds, or just before it, lands past its far end or near
    // enough to run off it in time.
    static double crumbleWidth(double speed) { return speed * (kAirTime + 0.6 * kCrumbleSeconds); }
    // A gap's width at a given pace and hardness: about half a jump up the
    // ladder, widening past its top to Pacing::kWidestShare of one jump,
    // never more (GHUB-0491).
    static double gapWidth(double speed, double hardness = 0.0);
    // How hard the course is laid `metres` into a run: 0 until
    // kLadderFromMetres, rising evenly to 1 at kHardestMetres, then on for
    // the whole run, in waves with breathers (Pacing::hardness).
    static double hardness(double metres);
    // The random room between obstacles there, in seconds: kSpreadSeconds
    // up to the ladder's top, then less as the hardness goes on rising.
    static double spreadAt(double metres);
    // The rest after a hard chunk begun there, in seconds: Rhythm::kRestSeconds
    // up to the ladder's top, then shorter, never under half.
    static double restAt(double metres);
    // How far ahead of the runner an obstacle's centre is when a jump
    // should start, so the top of the jump comes over its middle.
    static double jumpLead(double speed) { return speed * kJumpSpeed / kGravity; }
    // Seconds from leaving the ground until a jump comes down to `height`
    // above it, and from stepping off a ledge `height` up to the ground.
    static double secondsOnto(double height);
    static double secondsOff(double height);

    // A player who follows the rules above exactly. The self-test runs it to
    // prove every course is fair, and --shot flies it.
    Input pilot() const;

    // The runner's middle is over a gap that has not yet cost a heart, with
    // the same margin the fall itself allows. The view hides the runner's
    // shadow by it.
    bool overOpenGap() const;

private:
    void step(double dt);
    void spawnAhead();
    Kind pickKind(double metres);
    // The new kind (GHUB-0487) whose first meeting is due `metres` into the
    // run, if one is.
    std::optional<Kind> introDue(double metres) const;
    // The unspent crumbling floor under the runner's feet, or none.
    Obstacle* crumbleUnderFeet();
    // Starts the next rhythm chunk, chosen for how hard the course is at
    // course x `x`.
    void startChunk(double x);
    void addCoinRow(double from, double to, double y = kGroundY - 20.0);
    // The ledge to lay over clear ground beginning at `from`, at pace `v`,
    // if one is due there; the stretch is then laid long enough to hold it.
    std::optional<Ledge> planLedge(double from, double v);
    // Fit a chain in place of a single ledge without moving the next obstacle.
    bool layHighRoute(const Ledge& ledge, const Obstacle& end, double next, double v);
    // The ledge whose span holds the runner's middle and whose top is at
    // the runner's feet, or none.
    const Ledge* ledgeUnderFeet() const;
    void addCoinArc(const Obstacle& o, double speed);
    // Whether a pick-up is due at course x `x`; if so, lays it there.
    bool layPickup(double x);
    void payCoin(QPointF at);
    // Marks what the runner came close to, and pays for each obstacle gone
    // by close and untouched.
    void judgeNearMisses(const QRectF& box);
    void payNearMiss();
    // A taken gem counts once its obstacle is judged: found if it was
    // cleared untouched, lost otherwise.
    void settleGem(const Obstacle& o);
    // Whether a gem is due on an obstacle at course x `x`; if so, its shape.
    int layGem(double x);
    void takeHit(bool& spent, EventKind kind);
    void record(EventKind kind, QPointF at, int value = 0);
    double randomFraction();

    std::mt19937 m_rng { dealSeed() };
    // Pick-ups draw from their own sequence, so laying them leaves every
    // seed's obstacles where they were.
    std::mt19937 m_pickRng { dealSeed() };
    // Gems draw from theirs, for the same reason.
    std::mt19937 m_gemRng { dealSeed() + 7U };
    // How far into the run, in course units, the next gem may be laid.
    double m_nextGemAt = 0.0;
    // Ledges draw from theirs, so the course's own draws are the same
    // whether a ledge is laid or not. A ledge's longer rest still moves
    // what comes after it further on.
    // Separate streams from one seed keep later deals unchanged.
    unsigned m_ledgeSeed = dealSeed();
    std::mt19937 m_ledgeRng { m_ledgeSeed + 11U };
    std::mt19937 m_routeRng { m_ledgeSeed + 13U };
    std::mt19937 m_heartRng { m_ledgeSeed + 17U };
    double m_nextRouteMetres = kHardestMetres;
    int m_routeLandings = 0; // consecutive landings without returning to the ground
    bool m_onLedge = false;
    std::vector<Ledge> m_ledges;

    Phase m_phase = Phase::Ready;
    // This run's pace, and the one chosen for the next.
    bool m_relaxed = false;
    bool m_relaxedNext = false;
    int m_hearts = kHearts;
    int m_hits = 0;
    // Time given to advance() that is not yet a whole step.
    double m_stepCarry = 0.0;
    int m_coinsTaken = 0;
    int m_jumps = 0;
    int m_pickupsTaken = 0;
    int m_nearMisses = 0;
    int m_topMultiplier = 1;
    int m_gemsFound = 0;
    // What score() adds to the metres: every point paid for coins.
    int m_points = 0;
    RunPerks m_perks;
    double m_speed = kStartSpeed;
    double m_distance = 0.0;
    double m_runSeconds = 0.0;
    int m_nextMilestone = kMilestoneMetres;

    double m_feetY = kGroundY;
    double m_rise = 0.0;      // vertical speed, units a second, up negative
    bool m_airborne = false;
    bool m_duck = false;
    bool m_duckHeld = false;
    double m_iceLeft = 0.0;
    double m_jumpQueued = 0.0;
    double m_hurtLeft = 0.0;

    std::vector<Obstacle> m_obstacles;
    std::vector<Coin> m_coins;
    std::vector<Pickup> m_pickups;
    // How far into the run, in course units, the next pick-up may be laid.
    double m_nextPickupAt = 0.0;
    // Where the next obstacle's left edge goes; scrolls with the course.
    double m_nextX = 0.0;
    // The rhythm chunk being laid (GHUB-0423): its place in Rhythm::chunks(),
    // its number, how many of it are laid, and the kind a chunk of one kind
    // keeps to.
    int m_pattern = 0;
    int m_chunks = 0;
    int m_beat = 0;
    Kind m_chunkKind = Kind::Root;
    // The chunk's random room and the rest after it, if it is hard: spreadAt()
    // and restAt() where it starts, so a chunk keeps its beats throughout.
    double m_chunkSpread = kSpreadSeconds;
    double m_chunkRest = 0.0;
    // The new kinds met so far, and the one the chunk being laid introduces.
    bool m_boulderMet = false;
    bool m_crumbleMet = false;
    Biomes::Look m_season = Biomes::Look::Jungle;
    std::optional<Kind> m_intro;
    // Seconds stood on a crumbling floor since the runner last landed on it.
    double m_crumbleStand = 0.0;
    std::vector<Event> m_events;
};
