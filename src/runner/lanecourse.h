#pragma once

#include "dealseed.h"
#include "runner/runperks.h"
#include "runner/seasons.h"

#include <algorithm>
#include <array>
#include <optional>
#include <random>
#include <utility>
#include <vector>

// Ruin Runner seen from behind (GHUB-0241): the runner heads into the screen
// along three lanes, switching lane, jumping and sliding past what comes.
// Scored like the side-on game (RunnerCourse): a point a metre and
// RunnerCourse::kCoinPoints a coin, into the same table.
//
// The rules only, in metres. A lane is a whole number 0..2, left to right;
// `z` is how far ahead of the runner something is, so the course comes
// towards the runner at speed() and z falls. No widget, no timer, no sound
// and no drawing: the view owns the clock and the look, and reads what
// happened from takeEvents().
//
// Every course is fair by construction: obstacles come in rows, every row
// leaves a way through, and rows are spaced so a runner who has just got
// past one has time to cross two lanes and act on the next, but for a full
// row of lintels laid straight after a jump late in a run, which needs no
// lane change. pilot() is a
// player that follows those rules exactly, and the self-test runs it for
// minutes on several seeds without a single hit.
class LaneCourse
{
public:
    static constexpr int kLanes = 3;
    // A lane switch takes this long, start to finish.
    static constexpr double kSwitchSeconds = 0.16;
    // Ice adds this share to a change, and two such shares to the gap.
    static constexpr double kIceSwitchShare = 0.25;
    static constexpr double kIceSwitchExtra = kSwitchSeconds * kIceSwitchShare;

    // The runner, from the feet: standing and sliding heights, and half its
    // width across, in lanes.
    static constexpr double kStandHeight = 1.7;
    static constexpr double kSlideHeight = 0.7;
    static constexpr double kRunnerHalfLane = 0.22;
    // The runner's depth along the path, centred on z = 0.
    static constexpr double kRunnerDepth = 0.5;

    // One jump, always the same height and the same time in the air, so its
    // timing can be learned. The air time is the side-on game's.
    static constexpr double kJumpHeight = 1.25;
    static constexpr double kAirTime = 0.76;
    static constexpr double kGravity = 8.0 * kJumpHeight / (kAirTime * kAirTime);
    static constexpr double kJumpSpeed = kGravity * kAirTime / 2.0;
    // Sliding in the air falls this many times faster.
    static constexpr double kFastFall = 2.6;
    // A jump pressed this soon before landing happens on landing.
    static constexpr double kJumpBuffer = 0.14;

    // The pace, in metres a second: gentle at the start, rising quickly to a
    // cruise, then more slowly to a cap (GHUB-0486), as side-on.
    static constexpr double kStartSpeed = 7.0;
    static constexpr double kCruiseSpeed = 14.0;
    static constexpr double kMaxSpeed = 16.0;
    static constexpr double kSpeedGain = 0.05;      // per second of running, to the cruise
    static constexpr double kLateSpeedGain = 0.01;  // and past it
    // The Relaxed pace (GHUB-0424) rises the same way to a cruise and a cap
    // three quarters of the full ones, for more time to read the path.
    static constexpr double kRelaxedCruiseSpeed = 10.5;
    static constexpr double kRelaxedMaxSpeed = 12.0;

    static constexpr int kHearts = 3;
    // After a hit nothing can hurt the runner for this long.
    static constexpr double kHurtSeconds = 1.6;
    static constexpr int kMilestoneMetres = 100;

    // Obstacle sizes, in metres. A pit's depth grows with the pace.
    static constexpr double kRootHeight = 0.55;
    static constexpr double kRootDepth = 0.6;
    static constexpr double kBlockHeight = 2.6;
    static constexpr double kBlockDepth = 1.4;
    static constexpr double kLintelDepth = 0.8;
    // The gap under a lintel: room for a sliding runner, not a standing one.
    static constexpr double kLintelClearance = 1.05;
    // Every hit box is this much shorter than the obstacle drawn, front and
    // back, and this many lanes narrower each side, so a near miss is a miss.
    static constexpr double kForgive = 0.12;
    static constexpr double kForgiveLane = 0.08;

    // Each kind is first laid once the runner has come this far, so the run
    // teaches them one at a time. Rows are laid up to kSightDepth ahead, so
    // the runner first meets a kind up to that much further on. Blocks come
    // first: they teach the lanes.
    static constexpr int kRootFromMetres = 60;
    static constexpr int kLintelFromMetres = 150;
    static constexpr int kPitFromMetres = 250;
    // From here a row may fill two lanes.
    static constexpr int kTwoWideFromMetres = 350;

    // New kinds later in a run (GHUB-0487), each first met alone, in a row of
    // one with a rest before and after it, then mixed in with the rest.
    // A boulder rests until it is kRollFromZ ahead, then rolls down its lane
    // at the runner, kRollShare faster than the path comes, so it must be
    // jumped sooner than it looks. Its `z` is where a still obstacle would
    // be, which keeps the course's spacing and timing; liveNear() is where it
    // is. Resting until then keeps it from being seen far off beyond the row
    // laid after it.
    static constexpr double kBoulderSize = 0.85;
    static constexpr double kRollShare = 0.3;
    static constexpr double kRollFromZ = 20.0;
    static constexpr int kBoulderFromMetres = 450;
    // A sliding block starts in a lane its row leaves open beside its own and
    // slides across into its own between kSlideStartZ and kSlideEndZ ahead,
    // so it has settled well before the runner must choose a lane.
    static constexpr double kSlideStartZ = 34.0;
    static constexpr double kSlideEndZ = 20.0;
    static constexpr int kSliderFromMetres = 650;
    // Metres for a hanging vine to cross from one lane to the other.
    static constexpr double kVineHalfSwing = 20.0;

    // How far ahead the course is laid, and so how far the view can see.
    static constexpr double kSightDepth = 80.0;

    // After getting past one row, at least this long before the next reaches
    // the runner: room to cross two lanes and look. A follow-up row of
    // lintels (Obstacle::followUp) comes sooner.
    static constexpr double kRecoverSeconds = 0.9;
    // And up to this much longer, at random.
    static constexpr double kSpreadSeconds = 1.2;

    // The run gets harder from where wide rows begin up the ladder to this
    // far in (GHUB-0259): rows come closer together in time and more fill two
    // or three lanes. At the ladder's top, a row is at least
    // kHardRecoverSeconds after the last and up to kHardSpreadSeconds longer;
    // a row fills two lanes kHardTwoWide of the time and all three kHardFull
    // of it, against a third and a sixth where wide rows begin. Past it only
    // the random room and the rests go on shrinking (spreadAt(), restAt()).
    static constexpr int kHardestMetres = 1500;
    static constexpr double kHardRecoverSeconds = 0.7;
    static constexpr double kHardSpreadSeconds = 0.25;
    static constexpr double kHardTwoWide = 0.45;
    static constexpr double kHardFull = 0.3;

    static constexpr double kCoinPitch = 2.4;
    static constexpr double kCoinHeight = 0.8;

    // Pick-ups (GHUB-0419) are laid at the end of a line of coins leading
    // into a lane the next row leaves open, so taking one is the move that
    // row asks for anyway. The first comes once the run is this far in, and
    // each after the last by kPickupEveryMetres and up to kPickupSpreadMetres
    // more.
    static constexpr int kPickupFromMetres = 120;
    static constexpr double kPickupEveryMetres = 180.0;
    static constexpr double kPickupSpreadMetres = 200.0;
    // A magnet catches coins in any lane up to this far ahead.
    static constexpr double kMagnetReach = 10.0;

    // A near miss (GHUB-0420): the runner came within kNearLanes across,
    // kNearDepth before or kNearHeight above or below what would hurt it, and
    // never touched it. Nothing behind it counts, so stepping across the
    // moment a block is past is not one. A pit's is a jump begun within kNearPit of its near
    // edge, or a landing within kNearPit past its far edge. Each obstacle
    // pays at most once, as it goes by.
    static constexpr double kNearLanes = 0.3;
    static constexpr double kNearDepth = 1.0;
    static constexpr double kNearHeight = 0.3;
    static constexpr double kNearPit = 0.5;

    // Gems (GHUB-0425): now and then a root carries one, low and just before
    // its near face, where a runner who jumps on time passes over it and one
    // who runs in is knocked: only a jump begun late takes it and clears.
    // It is found only if the runner then clears that root untouched; a gem
    // taken into a knock is lost. Each is one of kGemShapes, told apart by
    // shape. The first comes once the run is kGemFromMetres in, each after
    // the last by kGemEveryMetres and up to kGemSpreadMetres more.
    static constexpr int kGemShapes = 3;
    static constexpr double kGemHeight = 0.6;    // its middle, above the path
    static constexpr double kGemBefore = 0.4;    // its middle, before the root's near face
    static constexpr int kGemFromMetres = 150;
    static constexpr double kGemEveryMetres = 300.0;
    static constexpr double kGemSpreadMetres = 300.0;

    // Ledges (GHUB-0491): a raised stone dais filling one lane for a stretch,
    // its top kLedgeLow or kLedgeHigh above the path, laid in the rest after
    // a chunk and carrying a line of coins. A jump onto it lands on top; its
    // face or side knocks a runner who meets it lower down, as a block's
    // does, so the other two lanes stay the way round. The runner drops off its far
    // end, or off its side by changing lane. Each ends far enough before the
    // next row that a runner who rides it off has landed and recovered first.
    // None before kLedgeFromMetres; past it, the rest after a chunk holds one
    // kLedgeShare of the time, lengthened to fit, and the dais runs for
    // kLedgeMinSeconds of running to twice that, shortening to half as the
    // course hardens.
    static constexpr double kLedgeLow = 0.6;
    static constexpr double kLedgeHigh = 0.95;
    // A jump timed onto a ledge lands this far past its near face.
    static constexpr double kLedgeLanding = 1.0;
    // Time on the ground, after landing past a row and changing lane, before
    // the jump onto a ledge.
    static constexpr double kLedgeSeeSeconds = 0.3;
    static constexpr double kLedgeMinSeconds = 0.6;
    static constexpr int kLedgeFromMetres = 200;
    static constexpr double kLedgeShare = 0.5;

    enum class Phase { Ready, Running, Over };
    // Root: jump. Lintel: slide. Block: change lane. Pit: jump. Boulder:
    // jump. Slider and vine: change lane. Log: jump. Cracked tile: hop
    // or change lane before it gives way.
    enum class Kind { Root, Lintel, Block, Pit, Boulder, Slider, Log, Vine, Crumble };

    // PickedUp, PowerEnded and ShieldBroke carry the RunPerks::Power in
    // value. A knock a shield takes is ShieldBroke, not Hit or Fell.
    enum class EventKind {
        Started, Jumped, Landed, Switched, Coin, Hit, Fell, Milestone, GameOver, PickedUp, PowerEnded, ShieldBroke,
        NearMiss, Multiplier, GemTaken, GemFound, GemLost, HeartTaken
    };
    // HeartTaken carries the coins paid instead of healing, zero if healed.
    // GemTaken, GemFound and GemLost carry the gem's shape in value.
    struct Event {
        EventKind kind = EventKind::Started;
        double lane = 0.0;   // across the path, where it happened
        double height = 0.0; // above the path
        // The metres, for Milestone; the points, for Coin and NearMiss; the
        // new multiplier, for Multiplier.
        int value = 0;
    };

    struct Obstacle {
        Kind kind = Kind::Root;
        int lane = 0;
        double z = 0.0;       // the near face
        double depth = 0.0;
        bool spent = false;   // already cost a heart, so it can hurt no more
        int look = 0;         // which of a few drawings; no effect on play
        int row = 0;          // obstacles laid together share a row
        // The rhythm chunk that laid its row (GHUB-0423): its place in
        // Rhythm::chunks(), and a number counting the run's chunks from 1.
        int pattern = 0;
        int chunk = 0;
        // In a row of lintels laid straight after its chunk's last row,
        // outside the rhythm (GHUB-0491): a slide held from the landing, or
        // begun in the air after a late jump.
        bool followUp = false;
        // A sliding block's starting lane, or the other end of a vine's swing.
        int from = -1;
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
        double stand = 0.0;   // seconds standing on this cracked tile
        double far() const { return z + depth; }
        double middle() const { return z + depth / 2.0; }
    };
    // Where an obstacle's near face really is: `z`, but for a rolling
    // boulder, which closes kRollShare faster and reaches the runner when a
    // still obstacle at `z` would.
    static double liveNear(const Obstacle& o)
    {
        return o.kind == Kind::Boulder ? o.z + std::min(o.middle(), kRollFromZ) * kRollShare : o.z;
    }
    static double liveFar(const Obstacle& o) { return liveNear(o) + o.depth; }
    // Which lane an obstacle is in as a block slides or a vine swings.
    static double laneNow(const Obstacle& o);
    // The lane a sliding block in `lane` of `row` starts in: beside it,
    // `side` first, one the row leaves open and no other sliding block has
    // `claimed`, which it then claims; or -1 for none.
    static int slideFrom(const std::array<int, kLanes>& row, int lane, int side, std::array<bool, kLanes>& claimed);
    struct Ledge {
        int lane = 0;
        double z = 0.0;       // the near face
        double depth = 0.0;
        double top = 0.0;     // its walking surface, above the path
        bool spent = false;   // already cost a heart, so its face can hurt no more
        int look = 0;         // which of a few drawings; no effect on play
        // High route: the first two carry a trunk at the far lip.
        bool highRoute = false;
        bool root = false;
        bool rootSpent = false;
        bool heart = false;
        double heartZ() const { return z + depth * RunPerks::kHeartPosition; }
        double rootCentre() const { return far() - kRootDepth / 2.0; }
        double far() const { return z + depth; }
    };
    struct Coin {
        int lane = 0;
        double z = 0.0;
        double height = kCoinHeight;
        bool taken = false;
        // 0 to 1: how far a magnet has drawn it to the runner.
        double pull = 0.0;
        // Gone by untaken, which broke the row of coins.
        bool missed = false;
        bool highRoute = false; // larger, brighter gold
    };
    struct Pickup {
        RunPerks::Power power = RunPerks::Power::Shield;
        int lane = 0;
        double z = 0.0;
        double height = kCoinHeight;
        bool taken = false;
    };
    // What a player does this instant: a lane step (-1 left, +1 right),
    // press jump, hold slide.
    struct Input {
        int steer = 0;
        bool jump = false;
        bool slide = false;
    };

    LaneCourse() { newGame(); }

    void newGame();
    // Starts a Ready run. Returns whether it did.
    bool start();
    // Moves the lane the runner heads for one step; a Ready run starts
    // instead. Returns whether the target moved.
    bool steer(int direction);
    // Jumps if on the ground; in the air, remembers the press for
    // kJumpBuffer. A Ready run starts instead of jumping.
    bool jump();
    // Held: slides on the ground, falls faster in the air.
    void setSlide(bool held);

    // Chooses the Relaxed pace or the full one. A run keeps the pace it began
    // with, so its score belongs in that pace's table: the choice reaches a
    // Ready run at once, and a running or ended one at the next newGame().
    void setRelaxed(bool relaxed);
    bool relaxed() const { return m_relaxed; }
    // This run's top pace, and the pace past which it rises more slowly.
    double maxSpeed() const { return m_relaxed ? kRelaxedMaxSpeed : kMaxSpeed; }
    double cruiseSpeed() const { return m_relaxed ? kRelaxedCruiseSpeed : kCruiseSpeed; }
    // The pace the runner will have reached `ahead` metres on from here: the
    // pace the spacing of a row laid there has to suit.
    double paceAhead(double ahead) const;

    // Moves the run on by `seconds`, in small fixed steps so a slow frame
    // plays the same as two quick ones.
    void advance(double seconds);

    // What happened since the last call, oldest first.
    std::vector<Event> takeEvents();

    Phase phase() const { return m_phase; }
    bool over() const { return m_phase == Phase::Over; }
    int hearts() const { return m_hearts; }
    int metres() const { return int(m_distance); }
    int coinsTaken() const { return m_coinsTaken; }
    // What else the run has done, for its goals (GHUB-0421): jumps made,
    // pick-ups taken, near misses paid, and the highest the multiplier rose.
    int jumps() const { return m_jumps; }
    int pickupsTaken() const { return m_pickupsTaken; }
    int nearMisses() const { return m_nearMisses; }
    int topMultiplier() const { return m_topMultiplier; }
    int gemsFound() const { return m_gemsFound; }
    int score() const;
    double speed() const { return m_speed; }
    // Metres the course has come; the view's scenery and stride read it.
    double distance() const { return m_distance; }
    double runSeconds() const { return m_runSeconds; }
    int hits() const { return m_hits; }

    // Where the runner is across the path, in lanes: between two during a
    // switch.
    double lane() const { return m_lane; }
    int targetLane() const { return m_target; }
    double height() const { return m_height; }
    // Standing on a ledge rather than the path.
    bool onLedge() const { return m_onLedge; }
    // The surface under the runner: the top of the ledge it is over and above,
    // or the path (0). The view puts the runner's shadow there.
    double floorBelow() const;
    bool airborne() const { return m_airborne; }
    bool sliding() const { return m_slide; }
    // Seconds of safety left after a hit; 0 when the runner can be hurt.
    double hurtLeft() const { return m_hurtLeft; }

    // Kept in the order they were laid, which is nearest first.
    const std::vector<Obstacle>& obstacles() const { return m_obstacles; }
    const std::vector<Coin>& coins() const { return m_coins; }
    const std::vector<Pickup>& pickups() const { return m_pickups; }
    const std::vector<Ledge>& ledges() const { return m_ledges; }
    const RunPerks& perks() const { return m_perks; }
    // All three goals met: lift the base for the rest of this run.
    void completedGoals();

    // A pit's depth at a given pace and hardness: about a third of a jump up
    // the ladder, deepening past its top to Pacing::kWidestShare of one jump,
    // never more (GHUB-0491).
    static double pitDepth(double speed, double hardness = 0.0);
    // How hard the course is laid `metres` into a run: 0 until wide rows
    // begin, rising evenly to 1 at kHardestMetres, then on for the whole
    // run, in waves with breathers (Pacing::hardness).
    static double hardness(double metres);
    // After a row there, the least time before the next, and the random room
    // on top: both shorter up the ladder, and the room shorter still as the
    // hardness goes on rising past it.
    static double recoverAt(double metres);
    static double spreadAt(double metres);
    // The rest after a hard chunk's last row there: Rhythm::kRestSeconds up
    // to the ladder's top, then shorter, never under half.
    static double restAt(double metres);
    // How far ahead an obstacle's middle is when a jump should start, so the
    // top of the jump comes over it.
    static double jumpLead(double speed) { return speed * kAirTime / 2.0; }

    // Test seam: swaps the laid obstacles and coins for the ones given, so a
    // check can put a chosen row in the runner's way (GHUB-0318). Rows the
    // course lays ahead afterwards still come, far off.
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

    // Seconds from leaving the path until a jump comes down to `height`
    // above it, and from stepping off a ledge `height` up to the path.
    static double secondsOnto(double height);
    static double secondsOff(double height);

    // A player who follows the rules above exactly. The self-test runs it to
    // prove every course is fair, and --shot flies it.
    Input pilot() const;

private:
    void step(double dt);
    void spawnAhead();
    Kind pickKind(bool allowBlock);
    // The new kind (GHUB-0487) whose first meeting is due `metres` into the
    // run, if one is.
    std::optional<Kind> introDue(double metres) const;
    // What a new row holds, lane by lane: a Kind, or -1 for an open lane.
    std::array<int, kLanes> layRow(double hard, double metres);
    // A pit or a tile that has just given way underfoot.
    Obstacle* fallingThrough(double dt);
    // The runner is across the ledge's lane and level with it along the path.
    bool overLedge(const Ledge& l) const;
    // The ledge to lay in the rest beginning at `from`, at pace `v`, if one
    // is due there.
    std::optional<Ledge> planLedge(double from, double v);
    // Fit a chain in place of a single ledge without moving the next row.
    bool layHighRoute(const Ledge& ledge, double rowFar, double v);
    // Whether row `row` holds a root or a pit.
    bool rowHasJump(int row) const;
    bool touches(const Obstacle& o) const;
    // As touches(), with what would hurt grown by `lanes` across, `depth`
    // towards the runner and `height` up and down.
    bool within(const Obstacle& o, double lanes, double depth, double height) const;
    void judgeNearMisses();
    void payNearMiss();
    // A taken gem counts once its obstacle is judged: found if it was
    // cleared untouched, lost otherwise.
    void settleGem(const Obstacle& o);
    // Whether a gem is due on a root `z` ahead; if so, its shape.
    int layGem(double z);
    void takeHit(Obstacle& o, EventKind kind);
    // A knock from anything that can be spent: an obstacle or a ledge's face.
    void knock(bool& spent, EventKind kind);
    void payCoin(double height);
    // Whether a pick-up is due `z` ahead; if so, lays it there in `lane`.
    bool layPickup(int lane, double z);
    void record(EventKind kind, double height, int value = 0);
    double randomFraction();

    std::mt19937 m_rng { dealSeed() };
    // Pick-ups draw from their own sequence, so laying them leaves every
    // seed's rows where they were.
    std::mt19937 m_pickRng { dealSeed() };
    // Gems draw from theirs, for the same reason.
    std::mt19937 m_gemRng { dealSeed() + 7U };
    // How far into the run, in metres, the next gem may be laid.
    double m_nextGemAt = 0.0;
    // Ledges draw from theirs, so the course's own draws are the same
    // whether a ledge is laid or not. A ledge's longer rest still moves the
    // rows after it further on.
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

    double m_lane = 1.0;
    int m_target = 1;
    double m_switchSeconds = kSwitchSeconds;
    double m_height = 0.0;
    double m_rise = 0.0;      // metres a second, up positive
    bool m_airborne = false;
    bool m_slide = false;
    double m_jumpQueued = 0.0;
    double m_hurtLeft = 0.0;

    std::vector<Obstacle> m_obstacles;
    std::vector<Coin> m_coins;
    std::vector<Pickup> m_pickups;
    // How far into the run, in metres, the next pick-up may be laid.
    double m_nextPickupAt = 0.0;
    // Where the next row's near face goes; comes towards the runner.
    double m_nextZ = 0.0;
    int m_rows = 0;
    // The rhythm chunk being laid (GHUB-0423): its place in Rhythm::chunks(),
    // its number, how many rows of it are laid, and its first row, which a
    // chunk of one shape repeats.
    int m_pattern = 0;
    int m_chunks = 0;
    int m_beat = 0;
    std::array<int, kLanes> m_chunkRow { -1, -1, -1 };
    // The new kinds met so far, and the one the chunk being laid introduces.
    bool m_boulderMet = false;
    bool m_sliderMet = false;
    Biomes::Look m_season = Biomes::Look::Jungle;
    std::optional<Kind> m_intro;
    std::vector<Event> m_events;
};
