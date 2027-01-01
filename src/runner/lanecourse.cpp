#include "lanecourse.h"

#include "fixedstep.h"
#include "runner/pacing.h"
#include "runner/rhythm.h"

#include "runner/runnercourse.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
// The physics step: small enough that at the top pace the course comes less
// than 0.14 metres a step, well under the shallowest obstacle.
constexpr double kStep = 1.0 / 120.0;
// The first row is this far off, so the run opens on a few easy seconds.
constexpr double kFirstRow = 34.0;
// Anything this far behind the runner is gone from view and is dropped.
constexpr double kBehind = 4.0;
}

void LaneCourse::completedGoals()
{
    m_perks.raiseBase();
    m_topMultiplier = std::max(m_topMultiplier, m_perks.multiplier());
}

void LaneCourse::newGame()
{
    m_phase = Phase::Ready;
    m_relaxed = m_relaxedNext;
    m_stepCarry = 0.0;
    m_hearts = kHearts;
    m_hits = 0;
    m_coinsTaken = 0;
    m_jumps = 0;
    m_pickupsTaken = 0;
    m_nearMisses = 0;
    m_topMultiplier = 1;
    m_gemsFound = 0;
    m_nextGemAt = kGemFromMetres;
    m_points = 0;
    m_perks.reset();
    m_speed = kStartSpeed;
    m_distance = 0.0;
    m_runSeconds = 0.0;
    m_nextMilestone = kMilestoneMetres;
    m_lane = 1.0;
    m_target = 1;
    m_switchSeconds = kSwitchSeconds;
    m_height = 0.0;
    m_rise = 0.0;
    m_airborne = false;
    m_onLedge = false;
    m_ledges.clear();
    m_routeLandings = 0;
    m_nextRouteMetres = kHardestMetres;
    m_slide = false;
    m_jumpQueued = 0.0;
    m_hurtLeft = 0.0;
    m_obstacles.clear();
    m_coins.clear();
    m_pickups.clear();
    m_nextPickupAt = kPickupFromMetres;
    m_events.clear();
    m_rows = 0;
    m_chunks = 0;
    // As if a chunk had just ended, so the first row starts one.
    m_pattern = 0;
    m_beat = Rhythm::chunks()[0].count;
    m_boulderMet = false;
    m_sliderMet = false;
    m_season = Biomes::Look::Jungle;
    m_intro.reset();

    // A line of coins down the middle lane to run through first.
    for (int i = 0; i < 5; ++i)
        m_coins.push_back({ 1, 6.0 + i * kCoinPitch, kCoinHeight, false });
    m_nextZ = kFirstRow;
    spawnAhead();
}

bool LaneCourse::start()
{
    if (m_phase != Phase::Ready)
        return false;
    m_phase = Phase::Running;
    record(EventKind::Started, 0.0);
    return true;
}

bool LaneCourse::steer(int direction)
{
    if (m_phase == Phase::Ready) {
        start();
        return false;
    }
    if (m_phase != Phase::Running || direction == 0)
        return false;
    const int to = std::clamp(m_target + (direction < 0 ? -1 : 1), 0, kLanes - 1);
    if (to == m_target)
        return false;
    m_target = to;
    const bool ice = Biomes::at(m_distance).main() == Biomes::Look::Winter;
    m_switchSeconds = kSwitchSeconds + (ice ? kIceSwitchExtra : 0.0);
    record(EventKind::Switched, m_height);
    return true;
}

bool LaneCourse::jump()
{
    if (m_phase == Phase::Ready) {
        start();
        return false;
    }
    if (m_phase != Phase::Running)
        return false;
    if (m_airborne) {
        m_jumpQueued = kJumpBuffer;
        return false;
    }
    m_airborne = true;
    m_onLedge = false;
    m_rise = kJumpSpeed;
    m_jumpQueued = 0.0;
    ++m_jumps;
    // A jump begun at a pit's very edge is close; it pays if it clears.
    for (Obstacle& o : m_obstacles) {
        const double edge = o.z + kForgive;
        if (o.kind == Kind::Pit && !o.spent && std::abs(o.lane - m_lane) < 0.5 && edge > 0.0 && edge <= kNearPit)
            o.close = true;
    }
    record(EventKind::Jumped, 0.0);
    return true;
}

void LaneCourse::setSlide(bool held)
{
    m_slide = held && m_phase != Phase::Over;
}

void LaneCourse::setRelaxed(bool relaxed)
{
    m_relaxedNext = relaxed;
    if (m_phase == Phase::Ready)
        m_relaxed = relaxed;
}

void LaneCourse::advance(double seconds)
{
    advanceFixed(m_stepCarry, seconds, kStep, [this](double dt) { step(dt); });
}

std::vector<LaneCourse::Event> LaneCourse::takeEvents()
{
    std::vector<Event> out;
    out.swap(m_events);
    return out;
}

int LaneCourse::score() const
{
    return metres() + m_points;
}

double LaneCourse::pitDepth(double speed, double hardness)
{
    // Up the ladder, about a third of what one jump carries the runner across
    // at that pace (speed * kAirTime), so the timing has room either side.
    // Past it the room narrows until the jump must be timed.
    const double easy = std::clamp(0.3 * speed * kAirTime + 0.4, 1.6, 3.6);
    const double deepest = Pacing::kWidestShare * speed * kAirTime;
    return easy + std::max(0.0, deepest - easy) * Pacing::widening(hardness);
}

double LaneCourse::secondsOnto(double height)
{
    // Up and back down to `height`: the later root of the rise.
    const double rest = kJumpSpeed * kJumpSpeed - 2.0 * kGravity * height;
    return (kJumpSpeed + std::sqrt(std::max(0.0, rest))) / kGravity;
}

double LaneCourse::secondsOff(double height)
{
    return std::sqrt(2.0 * height / kGravity);
}

bool LaneCourse::overLedge(const Ledge& l) const
{
    return std::abs(l.lane - m_lane) < 0.5 && l.z <= 0.0 && l.far() >= 0.0;
}

double LaneCourse::floorBelow() const
{
    for (const Ledge& l : m_ledges)
        if (overLedge(l) && m_height >= l.top - 0.01)
            return l.top;
    return 0.0;
}

LaneCourse::Input LaneCourse::pilot() const
{
    Input in;
    if (m_phase != Phase::Running)
        return in;
    // The nearest row not yet behind the runner. Obstacles are kept nearest
    // first, so its first obstacle is the first one found.
    const auto next = std::find_if(m_obstacles.begin(), m_obstacles.end(), [](const Obstacle& o) {
        return o.far() > -kRunnerDepth / 2.0;
    });
    // A ledge before the next row is taken (GHUB-0491): into its lane, a jump
    // timed to land kLedgeLanding in, and a ride to its end.
    if (m_onLedge) {
        for (const Ledge& l : m_ledges)
            if (l.root && overLedge(l))
                in.jump = l.rootCentre() <= jumpLead(m_speed);
        return in;
    }
    for (const Ledge& l : m_ledges) {
        if (l.far() <= 0.0 || (next != m_obstacles.end() && next->z < l.z))
            continue;
        if (m_airborne && (!l.highRoute || l.lane == m_target))
            return in;
        if (l.z < kRunnerDepth)
            continue;   // missed it; go on as if it were not there
        in.steer = l.lane > m_target ? 1 : l.lane < m_target ? -1 : 0;
        const double ahead = l.z + kLedgeLanding;
        // On the high route the lane change can finish during the jump.
        in.jump = !m_airborne && (l.highRoute || (l.lane == m_target && std::abs(m_lane - l.lane) < 0.05))
                  && ahead <= m_speed * secondsOnto(l.top);
        return in;
    }
    if (next == m_obstacles.end())
        return in;
    const int row = next->row;

    // What is in each lane of that row: nothing, something to jump or slide,
    // or a block to go round.
    const Obstacle* inLane[kLanes] = {};
    // Read a sliding block where it is now, but a vine where its sign
    // says it will sweep when the row reaches the runner.
    for (const Obstacle& o : m_obstacles)
        if (o.row == row)
            inLane[o.kind == Kind::Vine ? o.lane : std::lround(laneNow(o))] = &o;
    const auto cost = [&](int lane) {
        if (inLane[lane] == nullptr)
            return 0;
        const Kind kind = inLane[lane]->kind;
        return kind == Kind::Block || kind == Kind::Slider || kind == Kind::Vine ? 9 : 1;
    };

    // Go round only before the row arrives; while it is passing, hold on.
    const bool passing = next->z < kRunnerDepth;
    int want = m_target;
    if (!passing) {
        for (int lane = 0; lane < kLanes; ++lane)
            if (cost(lane) < cost(want)
                || (cost(lane) == cost(want) && std::abs(lane - m_target) < std::abs(want - m_target)))
                want = lane;
    }
    in.steer = want > m_target ? 1 : want < m_target ? -1 : 0;

    const Obstacle* mine = inLane[m_target];
    if (mine == nullptr || mine->spent)
        return in;
    switch (mine->kind) {
    case Kind::Root:
    case Kind::Log:
    case Kind::Pit:
    case Kind::Boulder: {
        // A boulder's `z` is where a still obstacle would be, so the same
        // timing clears it.
        const double ahead = mine->middle();
        in.jump = !m_airborne && ahead > 0.0 && ahead <= jumpLead(m_speed);
        break;
    }
    case Kind::Lintel:
        in.slide = mine->z < m_speed * 0.15 + kRunnerDepth;
        break;
    case Kind::Block:
    case Kind::Slider:
    case Kind::Vine:
    case Kind::Crumble:
        break;
    }
    return in;
}

int LaneCourse::slideFrom(const std::array<int, kLanes>& row, int lane, int side, std::array<bool, kLanes>& claimed)
{
    for (const int from : { lane + side, lane - side }) {
        if (from >= 0 && from < kLanes && row[size_t(from)] < 0 && !claimed[size_t(from)]) {
            claimed[size_t(from)] = true;
            return from;
        }
    }
    return -1;
}

double LaneCourse::laneNow(const Obstacle& o)
{
    if (o.kind == Kind::Vine) {
        // The signed lane is the turning point of the swing, so the whole
        // sweep through the runner's depth stays in that lane.
        const int beside = o.from;
        const double swing = std::cos(std::numbers::pi * o.middle() / kVineHalfSwing);
        return o.lane + (beside - o.lane) * (1.0 - swing) / 2.0;
    }
    if (o.kind != Kind::Slider || o.from < 0)
        return o.lane;
    const double t = std::clamp((o.z - kSlideEndZ) / (kSlideStartZ - kSlideEndZ), 0.0, 1.0);
    return o.lane + (o.from - o.lane) * t * t * (3.0 - 2.0 * t);
}

void LaneCourse::step(double dt)
{
    if (m_phase != Phase::Running)
        return;

    m_runSeconds += dt;
    m_speed = Pacing::paceAfter(m_speed, dt, cruiseSpeed(), maxSpeed(), kSpeedGain, kLateSpeedGain);
    const double dz = m_speed * dt;
    for (Obstacle& o : m_obstacles)
        o.z -= dz;
    for (Coin& c : m_coins)
        c.z -= dz;
    for (Pickup& u : m_pickups)
        u.z -= dz;
    for (Ledge& l : m_ledges)
        l.z -= dz;
    m_nextZ -= dz;
    m_distance += dz;
    std::erase_if(m_obstacles, [](const Obstacle& o) { return o.far() < -kBehind; });
    std::erase_if(m_coins, [](const Coin& c) { return c.z < -kBehind; });
    std::erase_if(m_pickups, [](const Pickup& u) { return u.z < -kBehind; });
    std::erase_if(m_ledges, [](const Ledge& l) { return l.far() < -kBehind; });
    spawnAhead();

    while (metres() >= m_nextMilestone) {
        record(EventKind::Milestone, m_height, m_nextMilestone);
        m_nextMilestone += kMilestoneMetres;
    }

    const unsigned ended = m_perks.advance(dt);
    for (unsigned i = 0; i < unsigned(RunPerks::kPowers); ++i)
        if ((ended & (1U << i)) != 0U)
            record(EventKind::PowerEnded, m_height + kStandHeight / 2.0, int(i));

    m_hurtLeft = std::max(0.0, m_hurtLeft - dt);
    m_jumpQueued = std::max(0.0, m_jumpQueued - dt);

    // Across to the lane the runner is heading for, at a steady rate.
    const double across = dt / m_switchSeconds;
    m_lane = m_lane < m_target ? std::min(double(m_target), m_lane + across)
                               : std::max(double(m_target), m_lane - across);

    // Off a ledge's far end, or off its side, the runner starts to fall.
    if (m_onLedge
        && std::none_of(m_ledges.begin(), m_ledges.end(), [this](const Ledge& l) { return overLedge(l); })) {
        m_onLedge = false;
        m_airborne = true;
        m_rise = 0.0;
    }
    if (m_airborne) {
        const double before = m_height;
        m_rise -= kGravity * (m_slide ? kFastFall : 1.0) * dt;
        m_height += m_rise * dt;
        // Coming down onto a ledge from above its top.
        const Ledge* shelf = nullptr;
        if (m_rise < 0.0)
            for (const Ledge& l : m_ledges)
                if (overLedge(l) && before >= l.top - 0.01 && m_height <= l.top)
                    shelf = &l;
        if (shelf != nullptr) {
            m_height = shelf->top;
            m_rise = 0.0;
            m_airborne = false;
            m_onLedge = true;
            m_routeLandings = shelf->highRoute ? m_routeLandings + 1 : 0;
            record(EventKind::Landed, m_height);
        } else if (m_height <= 0.0) {
            m_height = 0.0;
            m_routeLandings = 0;
            m_rise = 0.0;
            m_airborne = false;
            // So is a landing just past a pit's far edge.
            for (Obstacle& o : m_obstacles) {
                const double past = -(o.far() - kForgive);
                if (o.kind == Kind::Pit && !o.spent && std::abs(o.lane - m_lane) < 0.5 && past >= 0.0
                    && past <= kNearPit)
                    o.close = true;
            }
            record(EventKind::Landed, 0.0);
        }
    }

    // Over a pit or a tile giving way the runner falls in, costs a heart, and
    // scrambles out with a hop onto the far side, which the spent pit no
    // longer takes away. In the safe moment after a hit the fall costs
    // nothing, but the pit is spent and the hop out is the same.
    if (Obstacle* floor = fallingThrough(dt)) {
        if (m_hurtLeft > 0.0)
            floor->spent = true;
        else
            takeHit(*floor, EventKind::Fell);
        if (over())
            return;
        m_airborne = true;
        m_rise = kJumpSpeed * 0.6;
    }

    if (m_jumpQueued > 0.0 && !m_airborne)
        jump();

    if (m_hurtLeft <= 0.0) {
        for (Obstacle& o : m_obstacles) {
            if (o.spent || o.kind == Kind::Pit || o.kind == Kind::Crumble || !touches(o))
                continue;
            takeHit(o, EventKind::Hit);
            if (over())
                return;
            break;
        }
    }
    // A ledge's face or side, met below its top, as a block's. In the safe
    // moment after a hit it costs nothing, but is spent, so the runner is not
    // knocked inside it.
    for (Ledge& l : m_ledges) {
        if (l.root && !l.rootSpent && m_hurtLeft <= 0.0 && m_height >= l.top - kForgive
            && m_height < l.top + kRootHeight - kForgive
            && std::abs(l.lane - m_lane) < 0.5 - kForgiveLane + kRunnerHalfLane
            && std::abs(l.rootCentre()) < (kRunnerDepth + kRootDepth) / 2 - kForgive) {
            knock(l.rootSpent, EventKind::Hit);
            if (over())
                return;
            break;
        }
        if (l.spent || m_onLedge || m_height >= l.top - kForgive
            || std::abs(l.lane - m_lane) >= 0.5 - kForgiveLane + kRunnerHalfLane
            || l.z + kForgive >= kRunnerDepth / 2.0 || l.far() - kForgive <= -kRunnerDepth / 2.0)
            continue;
        if (m_hurtLeft > 0.0) {
            l.spent = true;
            continue;
        }
        knock(l.spent, EventKind::Hit);
        if (over())
            return;
        break;
    }

    const double top = m_height + (m_slide ? kSlideHeight : kStandHeight);
    judgeNearMisses();

    // Within reach: in the runner's lane, beside it, from its feet to just
    // over its head.
    const auto reached = [&](double lane, double z, double height) {
        return std::abs(lane - m_lane) <= 0.5 && std::abs(z) <= 0.6 && height >= m_height - 0.3 && height <= top + 0.3;
    };
    if (m_onLedge) {
        for (Ledge& l : m_ledges) {
            if (!l.heart || (l.highRoute && m_routeLandings != 3)
                || !overLedge(l) || std::abs(l.heartZ()) > kRunnerDepth / 2)
                continue;
            l.heart = false;
            const int coins = m_hearts == kHearts ? RunPerks::kHeartCoins : 0;
            if (coins == 0)
                ++m_hearts;
            for (int i = 0; i < coins; ++i)
                payCoin(m_height + kStandHeight / 2.0);
            record(EventKind::HeartTaken, m_height + kStandHeight / 2.0, coins);
        }
    }
    const bool magnet = m_perks.active(RunPerks::Power::Magnet);
    for (Coin& c : m_coins) {
        if (c.taken)
            continue;
        // A magnet catches a coin ahead in any lane. Once caught, it comes in
        // over kPullSeconds, even if the magnet runs out meanwhile.
        if (c.pull > 0.0 || (magnet && c.z > -kRunnerDepth / 2.0 && c.z < kMagnetReach))
            c.pull = std::min(1.0, c.pull + dt / RunPerks::kPullSeconds);
        if (c.pull >= 1.0 || reached(c.lane, c.z, c.height)) {
            c.taken = true;
            payCoin(c.pull >= 1.0 ? m_height + kStandHeight / 2.0 : c.height);
        } else if (!c.missed && c.pull == 0.0 && c.z < -0.6) {
            c.missed = true;
            m_perks.coinMissed();
        }
    }
    // Only a jump takes a gem. Clearing its root decides whether it is kept.
    for (Obstacle& o : m_obstacles) {
        if (!m_airborne || o.gem < 0 || o.gemTaken || o.judged || !reached(o.lane, o.z - kGemBefore, kGemHeight))
            continue;
        o.gemTaken = true;
        record(EventKind::GemTaken, kGemHeight, o.gem);
    }
    for (Pickup& u : m_pickups) {
        if (u.taken || !reached(u.lane, u.z, u.height))
            continue;
        u.taken = true;
        ++m_pickupsTaken;
        m_perks.grant(u.power);
        record(EventKind::PickedUp, u.height, int(u.power));
    }
}

void LaneCourse::payCoin(double height)
{
    ++m_coinsTaken;
    bool rose = false;
    const int points = m_perks.coin(RunnerCourse::kCoinPoints, rose);
    m_points += points;
    record(EventKind::Coin, height, points);
    if (rose) {
        m_topMultiplier = std::max(m_topMultiplier, m_perks.multiplier());
        record(EventKind::Multiplier, m_height + kStandHeight / 2.0, m_perks.multiplier());
    }
}

void LaneCourse::settleGem(const Obstacle& o)
{
    if (!o.gemTaken)
        return;
    if (o.spent || o.touched) {
        record(EventKind::GemLost, m_height + kStandHeight / 2.0, o.gem);
        return;
    }
    ++m_gemsFound;
    record(EventKind::GemFound, m_height + kStandHeight / 2.0, o.gem);
}

int LaneCourse::layGem(double z)
{
    // How far into the run the runner will have come on reaching it.
    const double at = m_distance + z;
    if (at < m_nextGemAt)
        return -1;
    const double spread = double(m_gemRng()) / (double(std::mt19937::max()) + 1.0);
    m_nextGemAt = at + kGemEveryMetres + spread * kGemSpreadMetres;
    return int(m_gemRng() % unsigned(kGemShapes));
}

bool LaneCourse::layPickup(int lane, double z)
{
    // How far into the run the runner will have come on reaching it.
    const double at = m_distance + z;
    if (at < m_nextPickupAt)
        return false;
    Pickup u;
    u.power = RunPerks::Power(m_pickRng() % unsigned(RunPerks::kPowers));
    u.lane = lane;
    u.z = z;
    m_pickups.push_back(u);
    const double spread = double(m_pickRng()) / (double(std::mt19937::max()) + 1.0);
    m_nextPickupAt = at + kPickupEveryMetres + spread * kPickupSpreadMetres;
    return true;
}

bool LaneCourse::touches(const Obstacle& o) const
{
    return within(o, 0.0, 0.0, 0.0);
}

bool LaneCourse::within(const Obstacle& o, double lanes, double depth, double height) const
{
    if (std::abs(laneNow(o) - m_lane) >= 0.5 - kForgiveLane + kRunnerHalfLane + lanes)
        return false;
    if (liveNear(o) + kForgive - depth >= kRunnerDepth / 2.0 || liveFar(o) - kForgive <= -kRunnerDepth / 2.0)
        return false;
    const double top = m_height + (m_slide ? kSlideHeight : kStandHeight);
    switch (o.kind) {
    case Kind::Log:
    case Kind::Root:
        return m_height < kRootHeight - kForgive + height;
    case Kind::Boulder:
        return m_height < kBoulderSize - kForgive + height;
    case Kind::Vine:
    case Kind::Block:
    case Kind::Slider:
        return m_height < kBlockHeight + height;
    case Kind::Lintel:
        // Down from well above any jump to the underside, so it cannot be
        // jumped over.
        return top > kLintelClearance + kForgive - height;
    case Kind::Crumble:
    case Kind::Pit:
        // Only the runner's middle over the hole or tile counts.
        return std::abs(o.lane - m_lane) < 0.5 + lanes && o.z + kForgive - depth < 0.0 && o.far() - kForgive > 0.0;
    }
    return false;
}

void LaneCourse::judgeNearMisses()
{
    for (Obstacle& o : m_obstacles) {
        if (o.judged)
            continue;
        if (o.spent) {
            o.judged = true;
            settleGem(o);
            continue;
        }
        // A pit is marked close by jump() and the landing instead.
        if (o.kind != Kind::Pit && o.kind != Kind::Crumble) {
            if (touches(o))
                o.touched = true;   // in the safe moment after a hit
            else if (within(o, kNearLanes, kNearDepth, kNearHeight))
                o.close = true;
        }
        // Judged once its close zone is behind the runner.
        if (liveFar(o) - kForgive + std::max(kNearDepth, kNearPit) <= -kRunnerDepth / 2.0) {
            o.judged = true;
            if (o.close && !o.touched)
                payNearMiss();
            settleGem(o);
        }
    }
}

void LaneCourse::payNearMiss()
{
    bool rose = false;
    const int points = m_perks.nearMiss(rose);
    m_points += points;
    ++m_nearMisses;
    record(EventKind::NearMiss, m_height + kStandHeight / 2.0, points);
    if (rose) {
        m_topMultiplier = std::max(m_topMultiplier, m_perks.multiplier());
        record(EventKind::Multiplier, m_height + kStandHeight / 2.0, m_perks.multiplier());
    }
}

bool LaneCourse::rowHasJump(int row) const
{
    return std::any_of(m_obstacles.begin(), m_obstacles.end(), [row](const Obstacle& o) {
        return o.row == row && (o.kind == Kind::Root || o.kind == Kind::Pit || o.kind == Kind::Boulder);
    });
}

LaneCourse::Obstacle* LaneCourse::fallingThrough(double dt)
{
    for (Obstacle& o : m_obstacles) {
        if (o.spent || (o.kind != Kind::Pit && o.kind != Kind::Crumble))
            continue;
        if (m_airborne || m_onLedge || !touches(o)) {
            o.stand = 0.0;
            continue;
        }
        o.stand += dt;
        if (o.kind == Kind::Pit || o.stand > RunnerCourse::kCrumbleSeconds)
            return &o;
    }
    return nullptr;
}

void LaneCourse::takeHit(Obstacle& o, EventKind kind)
{
    knock(o.spent, kind);
}

void LaneCourse::knock(bool& spent, EventKind kind)
{
    spent = true;
    if (m_perks.absorbKnock()) {
        record(EventKind::ShieldBroke, m_height + kStandHeight / 2.0, int(RunPerks::Power::Shield));
    } else {
        ++m_hits;
        --m_hearts;
        m_hurtLeft = kHurtSeconds;
        record(kind, m_height + kStandHeight / 2.0);
    }
    if (m_hearts == 0 || m_perks.caught()) {
        m_phase = Phase::Over;
        m_slide = false;
        m_jumpQueued = 0.0;
        record(EventKind::GameOver, m_height + kStandHeight / 2.0);
    }
}

LaneCourse::Kind LaneCourse::pickKind(bool allowBlock)
{
    // Drawn from rng() directly rather than a distribution, so one seed lays
    // the same course on every compiler (see shuffleCards).
    std::vector<Kind> open;
    if (allowBlock)
        open.push_back(Kind::Block);
    if (metres() >= kRootFromMetres)
        open.push_back(Kind::Root);
    if (metres() >= kLintelFromMetres)
        open.push_back(Kind::Lintel);
    if (metres() >= kPitFromMetres)
        open.push_back(Kind::Pit);
    if (m_boulderMet)
        open.push_back(Kind::Boulder);
    if (allowBlock && m_sliderMet)
        open.push_back(Kind::Slider);
    if (open.empty())
        return Kind::Root;
    return open[m_rng() % open.size()];
}

std::optional<LaneCourse::Kind> LaneCourse::introDue(double metres) const
{
    const auto place = Biomes::at(metres);
    if (place.main() != m_season && place.stretch <= Biomes::kLooks) {
        switch (place.main()) {
        case Biomes::Look::Autumn: return Kind::Log;
        case Biomes::Look::Winter: return Kind::Block;
        case Biomes::Look::Dry: return Kind::Crumble;
        case Biomes::Look::Jungle: return Kind::Vine;
        }
    }
    if (!m_boulderMet && metres >= kBoulderFromMetres)
        return Kind::Boulder;
    if (!m_sliderMet && metres >= kSliderFromMetres)
        return Kind::Slider;
    return std::nullopt;
}

std::array<int, LaneCourse::kLanes> LaneCourse::layRow(double hard, double at)
{
    // How many lanes the row fills, more often two or three the harder the
    // course (GHUB-0259). A full row is never a block, so every row leaves a
    // way through.
    int count = 1;
    if (metres() >= kTwoWideFromMetres) {
        const double full = 1.0 / 6.0 + (kHardFull - 1.0 / 6.0) * hard;
        const double two = 1.0 / 3.0 + (kHardTwoWide - 1.0 / 3.0) * hard;
        const double roll = randomFraction();
        count = roll < full ? 3 : roll < full + two ? 2 : 1;
    }
    std::array<int, kLanes> fills { -1, -1, -1 };
    const auto place = Biomes::at(at);
    const auto season = place.main();
    constexpr double seasonalShare = 0.4;
    if (count < kLanes && season != Biomes::Look::Winter && place.stretch > 0
        && randomFraction() < seasonalShare) {
        const Kind kind = season == Biomes::Look::Jungle ? Kind::Vine
                          : season == Biomes::Look::Autumn ? Kind::Log : Kind::Crumble;
        const bool pair = count >= 2 && (kind != Kind::Log || at >= kHardestMetres);
        const int lane = int(m_rng() % (pair ? kLanes - 1 : kLanes));
        fills[size_t(lane)] = int(kind);
        if (pair)
            fills[size_t(lane + 1)] = int(kind);
        return fills;
    }
    const int first = int(m_rng() % kLanes);
    const Kind fullKind = count == kLanes ? pickKind(false) : Kind::Root;
    for (int i = 0; i < count; ++i)
        fills[size_t((first + i) % kLanes)] = int(count == kLanes ? fullKind : pickKind(true));
    return fills;
}

double LaneCourse::hardness(double metres)
{
    return Pacing::hardness(metres, kTwoWideFromMetres, kHardestMetres);
}

double LaneCourse::recoverAt(double metres)
{
    const double ice = Biomes::at(metres).main() == Biomes::Look::Winter ? 2.0 * kIceSwitchExtra : 0.0;
    return kRecoverSeconds + (kHardRecoverSeconds - kRecoverSeconds) * std::min(1.0, hardness(metres)) + ice;
}

double LaneCourse::spreadAt(double metres)
{
    const double hard = hardness(metres);
    return (kSpreadSeconds + (kHardSpreadSeconds - kSpreadSeconds) * std::min(1.0, hard)) * Pacing::spreadShare(hard);
}

double LaneCourse::restAt(double metres)
{
    return Rhythm::kRestSeconds * Pacing::restShare(hardness(metres));
}

double LaneCourse::paceAhead(double ahead) const
{
    // Reached in about ahead / speed seconds.
    return Pacing::paceAfter(m_speed, std::max(0.0, ahead) / m_speed, cruiseSpeed(), maxSpeed(), kSpeedGain,
                             kLateSpeedGain);
}

void LaneCourse::spawnAhead()
{
    while (m_nextZ < kSightDepth) {
        // Rhythm first, obstacles second (GHUB-0423): the chunk sets the
        // beats, and each beat gets a row. A new kind is first met alone
        // (GHUB-0487): a row of one, a rest before it and after it.
        const auto& previous = Rhythm::chunks()[size_t(m_pattern)];
        const bool hardRest = m_beat >= previous.count && previous.tier == Rhythm::Tier::Hard;
        if (m_beat >= previous.count) {
            const double at = m_distance + m_nextZ;
            m_intro = introDue(at);
            m_season = Biomes::at(at).main();
            if (m_intro) {
                m_nextZ += paceAhead(m_nextZ) * Rhythm::kRestSeconds;
                m_pattern = 0;
                if (*m_intro == Kind::Boulder)
                    m_boulderMet = true;
                if (*m_intro == Kind::Slider)
                    m_sliderMet = true;
            } else {
                const double longest = kAirTime + kAirTime / 2.0 + kRecoverSeconds + 2.0 * kIceSwitchExtra;
                m_pattern = Rhythm::pickAt(hardness(at), m_rng, at, maxSpeed() * longest, maxSpeed() * kSpreadSeconds);
            }
            ++m_chunks;
            m_beat = 0;
        }
        // The pace when the runner reaches this row, which is a little more
        // than now; the spacing has to suit that pace, not this one.
        const double v = paceAhead(m_nextZ);
        const double z = m_nextZ;
        const int row = ++m_rows;

        // How hard the course is where this row lies (GHUB-0259). Past the
        // ladder's top it asks only for more hard chunks, less room between
        // rows and shorter rests, all worked out row by row.
        const double at = m_distance + z;
        const double hard = std::min(1.0, hardness(at));
        // A chunk of one shape repeats its first row, lane for lane.
        const Rhythm::Chunk& chunk = Rhythm::chunks()[size_t(m_pattern)];
        if (m_intro) {
            m_chunkRow = { -1, -1, -1 };
            m_chunkRow[m_rng() % kLanes] = int(*m_intro);
        } else if (!chunk.same || m_beat == 0) {
            m_chunkRow = layRow(hard, at);
        }
        bool taken[kLanes] = {};
        std::array<bool, kLanes> claimed {};   // open lanes a sliding block starts in
        double rowFar = z;
        for (int lane = 0; lane < kLanes; ++lane) {
            if (m_chunkRow[size_t(lane)] < 0)
                continue;
            taken[lane] = true;
            Obstacle o;
            o.kind = Kind(m_chunkRow[size_t(lane)]);
            o.lane = lane;
            o.z = z;
            o.row = row;
            o.pattern = m_pattern;
            o.chunk = m_chunks;
            switch (o.kind) {
            case Kind::Crumble: o.depth = v * kAirTime; break;
            case Kind::Vine:
                o.depth = kBlockDepth;
                // Paired vines swing together, never through one another.
                o.from = lane + (m_chunkRow.back() < 0 ? 1 : -1);
                break;
            case Kind::Log:
            case Kind::Root: o.depth = kRootDepth; break;
            case Kind::Lintel: o.depth = kLintelDepth; break;
            case Kind::Block: o.depth = kBlockDepth; break;
            case Kind::Pit: o.depth = pitDepth(v, hardness(at)); break;
            case Kind::Boulder: o.depth = kBoulderSize; break;
            case Kind::Slider: o.depth = kBlockDepth; break;
            }
            // A sliding block starts beside its lane, in one its row leaves
            // open and no other sliding block has claimed; with none, it
            // stands still, as a block.
            if (o.kind == Kind::Slider) {
                o.from = slideFrom(m_chunkRow, lane, m_rng() % 2 == 0 ? -1 : 1, claimed);
                if (o.from < 0)
                    o.kind = Kind::Block;
            }
            o.look = int(m_rng() % 4);
            if (o.kind == Kind::Root)
                o.gem = layGem(z);
            m_obstacles.push_back(o);
            rowFar = std::max(rowFar, o.far());

            // Half the things to jump carry coins along the jump that clears
            // them: a hint at the timing as well as a prize.
            if ((o.kind == Kind::Root || o.kind == Kind::Pit || o.kind == Kind::Boulder || o.kind == Kind::Log)
                && m_rng() % 2 == 0) {
                for (int k = -2; k <= 2; ++k) {
                    const double t = k * 0.1;
                    const double h = kJumpHeight - kGravity * t * t / 2.0 + kStandHeight * 0.4;
                    m_coins.push_back({ lane, o.middle() + v * t, h, false });
                }
            }
        }

        // A line of coins leading into a lane this row leaves open: a hint
        // at the way through. Laid in the second before the row, which the
        // spacing keeps clear of the row before.
        const int count = int(std::count(std::begin(taken), std::end(taken), true));
        // Keep the same obstacle rolls. A hard rest always pays, even
        // before a full row, where the coins lead down the middle.
        const bool rolled = count < kLanes && m_rng() % 2 == 0;
        if (rolled || hardRest) {
            int open = rolled ? int(m_rng() % kLanes) : kLanes / 2;
            while (count < kLanes && taken[open])
                open = (open + 1) % kLanes;
            const double from = z - v * 1.0;
            const int coins = int((v * 1.0 - 1.5) / kCoinPitch) + 1;
            // Now and then a pick-up stands in for the coin nearest the row.
            const bool pickup = rolled && layPickup(open, from + (coins - 1) * kCoinPitch);
            for (int i = 0; i < coins - (pickup ? 1 : 0); ++i)
                m_coins.push_back({ open, from + i * kCoinPitch, kCoinHeight, false });
        }

        // Past this row, landed, recovered, and then a while longer at random:
        // both shorter the harder the course is here.
        const double recover = recoverAt(at);
        const double spread = spreadAt(at);
        // Within a chunk the beat sets the share of the spread; between
        // chunks it is at random, with a rest after a hard one.
        const bool last = ++m_beat >= chunk.count;
        // Late in a run a chunk ending on a row to jump may end on a slide
        // straight after it (GHUB-0491): a full row of lintels, so there is
        // no lane to choose, kDuckAfterLanding past where a jump timed over
        // the row lands. The roll is made only then, so a seed lays what it
        // always did up the ladder.
        const double hardHere = hardness(at);   // unlike `hard`, not held at 1
        if (last && !m_intro && hardHere > 1.0 && rowHasJump(row)
            && randomFraction() < Pacing::duckAfterShare(hardHere)) {
            // Never short of the row's far side, whatever it holds.
            double landing = rowFar;
            for (const Obstacle& o : m_obstacles)
                if (o.row == row && (o.kind == Kind::Root || o.kind == Kind::Pit || o.kind == Kind::Boulder))
                    landing = std::max(landing, o.middle() + jumpLead(v));
            const int lintelRow = ++m_rows;
            for (int lane = 0; lane < kLanes; ++lane) {
                Obstacle o;
                o.kind = Kind::Lintel;
                o.lane = lane;
                o.z = landing + Pacing::kDuckAfterLanding * v;
                o.depth = kLintelDepth;
                o.row = lintelRow;
                o.pattern = m_pattern;
                o.chunk = m_chunks;
                o.followUp = true;
                o.look = int(m_rng() % 4);
                m_obstacles.push_back(o);
                rowFar = o.far();
            }
        }
        double extra = (last ? randomFraction() : chunk.beats[size_t(m_beat - 1)]) * spread;
        if (last && chunk.tier == Rhythm::Tier::Hard)
            extra += restAt(at);
        if (last && m_intro)
            extra += Rhythm::kRestSeconds;
        m_nextZ = rowFar + v * (kAirTime / 2.0 + recover + extra);
        // In the rest after a chunk, now and then a ledge, the rest
        // lengthened to hold it: off its end, time to come down and recover,
        // and a little more, so the next row's line of coins starts past it.
        if (last) {
            if (const auto l = m_intro ? std::nullopt : planLedge(rowFar + v * (kAirTime / 2.0 + recover), v)) {
                m_nextZ = std::max(m_nextZ, l->far() + v * (secondsOff(l->top) + recover + 0.1));
                if (count == kLanes || m_obstacles.back().followUp || !layHighRoute(*l, rowFar, v)) {
                    m_ledges.push_back(*l);
                    for (double c = l->z + kLedgeLanding; c < l->far() - 0.5; c += kCoinPitch)
                        m_coins.push_back({ l->lane, c, l->top + kCoinHeight, false });
                }
                Ledge& lastLedge = m_ledges.back();
                const double heartAt = m_distance + lastLedge.heartZ();
                lastLedge.heart = lastLedge.top == kLedgeHigh && hardness(heartAt) > 1.0
                                  && m_perks.layHeart(heartAt, lastLedge.highRoute, m_heartRng);
            }
            m_intro.reset();
        }
    }
}

bool LaneCourse::layHighRoute(const Ledge& ledge, double rowFar, double v)
{
    // An open lane through the row lets the runner take off just past it.
    const double takeOff = rowFar + v * Pacing::kRouteRunSeconds;
    const double landing = takeOff + v * secondsOnto(kLedgeHigh);
    const double stride = v * (kAirTime + Pacing::kRouteRunSeconds);
    const double finish = landing + 2 * stride + v * Pacing::kRouteExitSeconds;
    const double from = m_distance + takeOff;
    const double to = m_distance + m_nextZ;
    if (from < m_nextRouteMetres || hardness(from) <= 1.0 || hardness(to) <= 1.0 || introDue(to)
        || finish + v * (secondsOff(kLedgeHigh) + kAirTime / 2) > m_nextZ || m_routeRng() % 4 == 0)
        return false;
    m_nextRouteMetres = from + Pacing::kWaveMetres;
    int lane = ledge.lane;
    while (m_chunkRow[size_t(lane)] >= 0)
        lane = (lane + 1) % kLanes;
    const auto coin = [&](double z, double h) {
        m_coins.push_back({ .lane = lane, .z = z, .height = h + kCoinHeight, .highRoute = true });
    };
    for (int i = 0; i < 5; ++i)
        coin(takeOff + v * i * 0.10, kLedgeHigh * i / 5);
    for (int i = 0; i < 3; ++i) {
        const double at = landing + i * stride;
        const double z = at - (i == 0 ? kLedgeLanding : v * Pacing::kRouteLandingSeconds);
        const double jump = at + v * Pacing::kRouteRunSeconds;
        const double far = i == 2 ? finish : jump + jumpLead(v) + kRootDepth / 2;
        m_ledges.push_back({ lane, z, far - z, kLedgeHigh, false, ledge.look, true, i != 2 });
        for (double c = at - kLedgeLanding; c < jump; c += kCoinPitch / 2)
            coin(c, kLedgeHigh);
        if (i != 2) {
            for (int k = 1; k < 8; ++k) {
                const double t = kAirTime * k / 8;
                coin(jump + v * t, kLedgeHigh + (kJumpSpeed - kGravity * t / 2) * t);
            }
        }
    }
    return true;
}

std::optional<LaneCourse::Ledge> LaneCourse::planLedge(double from, double v)
{
    if (m_distance + from < kLedgeFromMetres)
        return std::nullopt;
    // Every draw is made whether a ledge is laid or not, so the next one
    // never depends on this one.
    const auto fraction = [this] { return double(m_ledgeRng()) / (double(std::mt19937::max()) + 1.0); };
    const bool due = fraction() < kLedgeShare;
    Ledge l;
    l.lane = int(m_ledgeRng() % unsigned(kLanes));
    l.top = fraction() < 0.5 ? kLedgeLow : kLedgeHigh;
    // Shorter as the course hardens, down to half, so the rest holding it
    // tightens with the rest of the run.
    l.depth = v * kLedgeMinSeconds * (1.0 + fraction()) * std::max(0.5, Pacing::spreadShare(hardness(m_distance + from)));
    l.look = int(m_ledgeRng() % 4);
    if (!due)
        return std::nullopt;
    // A moment on the path to see it, then a jump that lands kLedgeLanding in.
    l.z = from + v * (kLedgeSeeSeconds + secondsOnto(l.top)) - kLedgeLanding;
    return l;
}

void LaneCourse::record(EventKind kind, double height, int value)
{
    // A caller that never reads them (a test, a --shot run) must not grow the
    // list for ever; the oldest go first, since only the newest are drawn.
    if (m_events.size() >= 256)
        m_events.erase(m_events.begin());
    m_events.push_back({ kind, m_lane, height, value });
}

double LaneCourse::randomFraction()
{
    return double(m_rng()) / (double(std::mt19937::max()) + 1.0);
}
