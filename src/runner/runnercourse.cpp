#include "runnercourse.h"

#include "fixedstep.h"
#include "runner/pacing.h"
#include "runner/rhythm.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
// The physics step: small enough that at the top pace the course moves less
// than three and a half units a step, far less than the thinnest obstacle.
constexpr double kStep = 1.0 / 120.0;
// Coins in a row sit this far apart.
constexpr double kCoinPitch = 26.0;
// A runner whose feet sink this far into a pit has fallen in.
constexpr double kFallDepth = 26.0;
// Obstacles are laid this far past the screen's edge, which reaches the
// first one newGame() places, so a Ready course already holds it.
constexpr double kSpawnMargin = 300.0;
// An obstacle is dropped once its right edge is this far behind the left
// edge of the screen. (A coin goes at 30 units behind.)
constexpr double kDropBehind = 60.0;
// A pit whose right edge is no more than this far behind the runner still
// counts as one it has fallen into while the course scrolls it away, so the
// climb-out hop starts from it.
constexpr double kPitBehind = 60.0;
}

void RunnerCourse::completedGoals()
{
    m_perks.raiseBase();
    m_topMultiplier = std::max(m_topMultiplier, m_perks.multiplier());
}

void RunnerCourse::newGame()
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
    m_nextGemAt = kGemFromMetres * kUnitsPerMetre;
    m_points = 0;
    m_perks.reset();
    m_speed = kStartSpeed;
    m_distance = 0.0;
    m_runSeconds = 0.0;
    m_nextMilestone = kMilestoneMetres;
    m_feetY = kGroundY;
    m_rise = 0.0;
    m_airborne = false;
    m_onLedge = false;
    m_ledges.clear();
    m_routeLandings = 0;
    m_nextRouteMetres = kHardestMetres;
    m_duck = m_duckHeld = false;
    m_iceLeft = 0.0;
    m_jumpQueued = 0.0;
    m_hurtLeft = 0.0;
    m_obstacles.clear();
    m_coins.clear();
    m_pickups.clear();
    m_nextPickupAt = kPickupFromMetres * kUnitsPerMetre;
    m_events.clear();
    m_chunks = 0;
    // As if a chunk had just ended, so the first obstacle starts one.
    m_pattern = 0;
    m_beat = int(Rhythm::chunks()[0].count);
    m_chunkSpread = kSpreadSeconds;
    m_chunkRest = Rhythm::kRestSeconds;
    m_boulderMet = false;
    m_crumbleMet = false;
    m_season = Biomes::Look::Jungle;
    m_intro.reset();
    m_crumbleStand = 0.0;

    // A row of coins to run through first, and the first obstacle a good
    // few seconds off, so the run opens on something easy.
    addCoinRow(kRunnerX + 120.0, kRunnerX + 120.0 + 5.0 * kCoinPitch);
    m_nextX = kWidth + kStartSpeed * 1.5;
    spawnAhead();
}

bool RunnerCourse::start()
{
    if (m_phase != Phase::Ready)
        return false;
    m_phase = Phase::Running;
    record(EventKind::Started, QPointF(kRunnerX, m_feetY));
    return true;
}

bool RunnerCourse::jump()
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
    m_rise = -kJumpSpeed;
    m_jumpQueued = 0.0;
    ++m_jumps;
    // A jump begun at a pit's very edge is close; it pays if it clears.
    for (Obstacle& o : m_obstacles) {
        const double edge = o.x + kForgive - kRunnerX;
        if (o.kind == Kind::Gap && !o.spent && edge > 0.0 && edge <= kNearX)
            o.close = true;
    }
    record(EventKind::Jumped, QPointF(kRunnerX, m_feetY));
    return true;
}

void RunnerCourse::setDuck(bool held)
{
    if (held && !m_duckHeld) {
        const bool ice = Biomes::at(m_distance / kUnitsPerMetre).main() == Biomes::Look::Winter;
        m_iceLeft = ice ? kIceDuckSeconds : 0.0;
    }
    m_duckHeld = held;
    m_duck = (held || m_iceLeft > 0.0) && m_phase != Phase::Over;
}

void RunnerCourse::setRelaxed(bool relaxed)
{
    m_relaxedNext = relaxed;
    if (m_phase == Phase::Ready)
        m_relaxed = relaxed;
}

void RunnerCourse::advance(double seconds)
{
    advanceFixed(m_stepCarry, seconds, kStep, [this](double dt) { step(dt); });
}

std::vector<RunnerCourse::Event> RunnerCourse::takeEvents()
{
    std::vector<Event> out;
    out.swap(m_events);
    return out;
}

QRectF RunnerCourse::runnerBox() const
{
    const double h = m_duck ? kDuckHeight : kStandHeight;
    return { kRunnerX - kRunnerHalfWidth, m_feetY - h, 2.0 * kRunnerHalfWidth, h };
}

double RunnerCourse::liveX(const Obstacle& o)
{
    const double ahead = o.centre() - kRunnerX;
    if (o.kind == Kind::Boulder)
        return o.x + ahead * kRollShare;
    if (o.kind == Kind::Vine) {
        // Half a swing in the visible course, even at the top pace.
        constexpr double halfSwing = kWidth - kRunnerX;
        return o.x - kArchWidth * std::sin(std::numbers::pi * ahead / halfSwing);
    }
    return o.x;
}

QRectF RunnerCourse::hitBox(const Obstacle& o)
{
    const double left = liveX(o) + kForgive;
    const double width = o.width - 2.0 * kForgive;
    switch (o.kind) {
    case Kind::Log:
    case Kind::Root:
        return { left, kGroundY - kRootHeight + kForgive, width, kRootHeight - kForgive };
    case Kind::Stone:
        return { left, kGroundY - kStoneHeight + kForgive, width, kStoneHeight - kForgive };
    case Kind::Vine:
    case Kind::Arch:
        // From well above the screen down to the lintel's underside, so it
        // cannot be jumped over.
        return { left, -kHeight, width, kHeight + kGroundY - kArchClearance };
    case Kind::Boulder:
        return { left, kGroundY - kBoulderSize + kForgive, width, kBoulderSize - kForgive };
    case Kind::Gap:
    case Kind::Crumble:
        break;
    }
    return {};
}

double RunnerCourse::hardness(double metres)
{
    return Pacing::hardness(metres, kLadderFromMetres, kHardestMetres);
}

double RunnerCourse::spreadAt(double metres)
{
    return kSpreadSeconds * Pacing::spreadShare(hardness(metres));
}

double RunnerCourse::restAt(double metres)
{
    return Rhythm::kRestSeconds * Pacing::restShare(hardness(metres));
}

double RunnerCourse::paceAhead(double ahead) const
{
    // Reached in about ahead / speed seconds.
    return Pacing::paceAfter(m_speed, std::max(0.0, ahead) / m_speed, cruiseSpeed(), maxSpeed(), kSpeedGain,
                             kLateSpeedGain);
}

double RunnerCourse::gapWidth(double speed, double hardness)
{
    // Up the ladder, at most about half of what one jump carries the runner
    // across at that pace (speed * kAirTime), so the timing has room either
    // side. Past it the room narrows until the jump must be timed.
    const double easy = std::clamp(0.28 * speed + 20.0, 64.0, 116.0);
    const double widest = Pacing::kWidestShare * speed * kAirTime;
    return easy + std::max(0.0, widest - easy) * Pacing::widening(hardness);
}

double RunnerCourse::secondsOnto(double height)
{
    // Up and back down to `height`: the later root of the rise.
    const double rest = kJumpSpeed * kJumpSpeed - 2.0 * kGravity * height;
    return (kJumpSpeed + std::sqrt(std::max(0.0, rest))) / kGravity;
}

double RunnerCourse::secondsOff(double height)
{
    return std::sqrt(2.0 * height / kGravity);
}

double RunnerCourse::floorBelow() const
{
    for (const Ledge& l : m_ledges)
        if (kRunnerX >= l.x && kRunnerX <= l.right() && m_feetY <= l.top + 0.01)
            return l.top;
    return kGroundY;
}

const RunnerCourse::Ledge* RunnerCourse::ledgeUnderFeet() const
{
    for (const Ledge& l : m_ledges)
        if (kRunnerX >= l.x && kRunnerX <= l.right() && std::abs(m_feetY - l.top) < 0.01)
            return &l;
    return nullptr;
}

RunnerCourse::Input RunnerCourse::pilot() const
{
    Input in;
    if (m_phase != Phase::Running)
        return in;
    const double back = kRunnerX - kRunnerHalfWidth;
    const double front = kRunnerX + kRunnerHalfWidth;
    if (m_onLedge) {
        const Ledge* shelf = ledgeUnderFeet();
        in.jump = shelf && shelf->root && shelf->rootCentre() - kRunnerX <= jumpLead(m_speed);
        return in;
    }
    // The nearest obstacle not yet behind the runner. They are kept in the
    // order they were laid, which is left to right.
    const auto next = std::find_if(m_obstacles.begin(), m_obstacles.end(), [&](const Obstacle& o) {
        return !o.spent && liveX(o) + o.width > back;
    });
    // A ledge before the next obstacle is taken: jumped onto so the jump
    // lands kLedgeLanding past its near end.
    if (!m_airborne && !m_onLedge) {
        for (const Ledge& l : m_ledges) {
            if (next != m_obstacles.end() && next->x < l.x)
                break;
            const double ahead = l.x + kLedgeLanding - kRunnerX;
            if (ahead > 0.0 && ahead <= m_speed * secondsOnto(kGroundY - l.top)) {
                in.jump = true;
                return in;
            }
        }
    }
    if (next == m_obstacles.end())
        return in;
    if (next->overhead()) {
        in.duck = liveX(*next) - front < m_speed * 0.15 + 8.0;
    } else if (next->kind == Kind::Crumble) {
        // Hops as soon as it stands on it. That hop can land back on the
        // floor, and the next one carries it off.
        in.jump = !m_airborne && !m_onLedge && kRunnerX > next->x + kForgive;
    } else {
        // A boulder's `x` is where a still obstacle would be, so the same
        // timing clears it.
        const double ahead = next->centre() - kRunnerX;
        in.jump = !m_airborne && ahead > 0.0 && ahead <= jumpLead(m_speed);
    }
    return in;
}

void RunnerCourse::step(double dt)
{
    if (m_phase != Phase::Running)
        return;

    m_runSeconds += dt;
    m_speed = Pacing::paceAfter(m_speed, dt, cruiseSpeed(), maxSpeed(), kSpeedGain, kLateSpeedGain);
    const double dx = m_speed * dt;
    for (Obstacle& o : m_obstacles)
        o.x -= dx;
    for (Coin& c : m_coins)
        c.at.rx() -= dx;
    for (Pickup& u : m_pickups)
        u.at.rx() -= dx;
    for (Ledge& l : m_ledges)
        l.x -= dx;
    m_nextX -= dx;
    m_distance += dx;
    std::erase_if(m_obstacles, [](const Obstacle& o) { return o.right() < -kDropBehind; });
    std::erase_if(m_coins, [](const Coin& c) { return c.at.x() < -30.0; });
    std::erase_if(m_pickups, [](const Pickup& u) { return u.at.x() < -30.0; });
    std::erase_if(m_ledges, [](const Ledge& l) { return l.right() < -kDropBehind; });
    spawnAhead();

    while (metres() >= m_nextMilestone) {
        record(EventKind::Milestone, QPointF(kRunnerX, m_feetY), m_nextMilestone);
        m_nextMilestone += kMilestoneMetres;
    }

    const unsigned ended = m_perks.advance(dt);
    for (unsigned i = 0; i < unsigned(RunPerks::kPowers); ++i)
        if ((ended & (1U << i)) != 0U)
            record(EventKind::PowerEnded, middle(), int(i));

    m_hurtLeft = std::max(0.0, m_hurtLeft - dt);
    m_jumpQueued = std::max(0.0, m_jumpQueued - dt);

    if (!m_duckHeld && m_duck) {
        m_iceLeft = std::max(0.0, m_iceLeft - dt);
        m_duck = m_iceLeft > 0.0;
    }

    // Off the end of a ledge, or through it with duck held, or off the edge
    // of a pit, the runner starts to fall.
    if (!m_airborne && m_onLedge && (m_duck || ledgeUnderFeet() == nullptr)) {
        m_onLedge = false;
        m_airborne = true;
        m_rise = 0.0;
    }
    if (!m_airborne && !m_onLedge && overOpenGap()) {
        m_airborne = true;
        m_rise = 0.0;
    }
    if (m_airborne) {
        const double before = m_feetY;
        m_rise += kGravity * (m_duck ? kFastFall : 1.0) * dt;
        m_feetY += m_rise * dt;
        // Coming down onto a ledge from above it, unless ducking through.
        const Ledge* shelf = nullptr;
        if (m_rise > 0.0 && !m_duck)
            for (const Ledge& l : m_ledges)
                if (kRunnerX >= l.x && kRunnerX <= l.right() && before <= l.top + 0.01 && m_feetY >= l.top)
                    shelf = &l;
        if (shelf != nullptr) {
            m_feetY = shelf->top;
            m_rise = 0.0;
            m_airborne = false;
            m_onLedge = true;
            m_routeLandings = shelf->highRoute ? m_routeLandings + 1 : 0;
            record(EventKind::Landed, QPointF(kRunnerX, m_feetY));
        } else if (m_feetY >= kGroundY) {
            // Below the ground with nothing under the runner's middle: in a
            // pit, or landed short against its far wall.
            const bool inPit = before > kGroundY + 0.01 || overOpenGap();
            if (!inPit) {
                m_feetY = kGroundY;
                m_routeLandings = 0;
                m_rise = 0.0;
                m_airborne = false;
                // So is a landing just past a pit's far edge.
                for (Obstacle& o : m_obstacles) {
                    const double past = kRunnerX - (o.right() - kForgive);
                    if (o.kind == Kind::Gap && !o.spent && past >= 0.0 && past <= kNearX)
                        o.close = true;
                }
                record(EventKind::Landed, QPointF(kRunnerX, m_feetY));
            } else if (m_feetY > kGroundY + kFallDepth || !overOpenGap()) {
                // The pit nearest the runner's middle is the one fallen into.
                Obstacle* pit = nullptr;
                for (Obstacle& o : m_obstacles)
                    if (o.kind == Kind::Gap && !o.spent && o.x < kRunnerX + kRunnerHalfWidth
                        && o.right() > kRunnerX - kPitBehind)
                        pit = &o;
                // Climbs out with a hop, onto ground the spent pit no longer
                // takes away.
                m_feetY = kGroundY;
                m_rise = -kJumpSpeed * 0.7;
                if (pit != nullptr) {
                    if (m_hurtLeft > 0.0)
                        pit->spent = true;
                    else
                        takeHit(pit->spent, EventKind::Fell);
                    if (over())
                        return;
                }
            }
        }
    }

    if (m_jumpQueued > 0.0 && !m_airborne)
        jump();

    // A crumbling floor gives way under a runner who stands on it too long
    // (GHUB-0487): a heart, and a hop up out of the rubble, which is ground
    // from then on. In the safe moment after a hit it gives way for nothing.
    Obstacle* floor = m_airborne || m_onLedge ? nullptr : crumbleUnderFeet();
    m_crumbleStand = floor == nullptr ? 0.0 : m_crumbleStand + dt;
    if (floor != nullptr && m_crumbleStand > kCrumbleSeconds) {
        m_crumbleStand = 0.0;
        if (m_hurtLeft > 0.0)
            floor->spent = true;
        else
            takeHit(floor->spent, EventKind::Fell);
        if (over())
            return;
        m_airborne = true;
        m_rise = -kJumpSpeed * 0.7;
    }

    const QRectF box = runnerBox();
    if (m_hurtLeft <= 0.0) {
        for (Obstacle& o : m_obstacles) {
            if (o.spent || o.kind == Kind::Gap || !hitBox(o).intersects(box))
                continue;
            takeHit(o.spent, EventKind::Hit);
            if (over())
                return;
            break;
        }
        for (Ledge& l : m_ledges) {
            if (!l.root || l.rootSpent || m_feetY > l.top)
                continue;
            const Obstacle root { Kind::Root, l.right() - kRootWidth, kRootWidth };
            if (hitBox(root).translated(0, l.top - kGroundY).intersects(box)) {
                takeHit(l.rootSpent, EventKind::Hit);
                if (over())
                    return;
                break;
            }
        }
    }

    judgeNearMisses(box);

    if (m_onLedge) {
        for (Ledge& l : m_ledges) {
            if (!l.heart || (l.highRoute && m_routeLandings != 3)
                || std::abs(l.heartX() - kRunnerX) > kRunnerHalfWidth)
                continue;
            l.heart = false;
            const int coins = m_hearts == kHearts ? RunPerks::kHeartCoins : 0;
            if (coins == 0)
                ++m_hearts;
            for (int i = 0; i < coins; ++i)
                payCoin(middle());
            record(EventKind::HeartTaken, middle(), coins);
        }
    }
    const QRectF reach = box.adjusted(-kCoinRadius, -kCoinRadius, kCoinRadius, kCoinRadius);
    const bool magnet = m_perks.active(RunPerks::Power::Magnet);
    for (Coin& c : m_coins) {
        if (c.taken)
            continue;
        // A magnet catches a coin ahead at any height. Once caught, it comes
        // in over kPullSeconds, even if the magnet runs out meanwhile.
        const double ahead = c.at.x() - kRunnerX;
        if (c.pull > 0.0 || (magnet && ahead > -kRunnerHalfWidth && ahead < kMagnetReach))
            c.pull = std::min(1.0, c.pull + dt / RunPerks::kPullSeconds);
        if (c.pull >= 1.0 || reach.contains(c.at)) {
            c.taken = true;
            payCoin(c.pull >= 1.0 ? middle() : c.at);
        } else if (!c.missed && c.pull == 0.0 && c.at.x() < kRunnerX - kRunnerHalfWidth - kCoinRadius) {
            c.missed = true;
            m_perks.coinMissed();
        }
    }

    // A gem is taken by touching it; whether it is found waits for its
    // obstacle to be judged.
    const QRectF gemReach = box.adjusted(-kGemRadius, -kGemRadius, kGemRadius, kGemRadius);
    for (Obstacle& o : m_obstacles) {
        if (o.gem < 0 || o.gemTaken || o.judged || !gemReach.contains(gemAt(o)))
            continue;
        o.gemTaken = true;
        record(EventKind::GemTaken, gemAt(o), o.gem);
    }

    const QRectF grab = box.adjusted(-kPickupRadius, -kPickupRadius, kPickupRadius, kPickupRadius);
    for (Pickup& u : m_pickups) {
        if (u.taken || !grab.contains(u.at))
            continue;
        u.taken = true;
        ++m_pickupsTaken;
        m_perks.grant(u.power);
        record(EventKind::PickedUp, u.at, int(u.power));
    }
}

void RunnerCourse::payCoin(QPointF at)
{
    ++m_coinsTaken;
    bool rose = false;
    const int points = m_perks.coin(kCoinPoints, rose);
    m_points += points;
    record(EventKind::Coin, at, points);
    if (rose) {
        m_topMultiplier = std::max(m_topMultiplier, m_perks.multiplier());
        record(EventKind::Multiplier, middle(), m_perks.multiplier());
    }
}

void RunnerCourse::judgeNearMisses(const QRectF& box)
{
    for (Obstacle& o : m_obstacles) {
        if (o.judged)
            continue;
        if (o.spent) {
            o.judged = true;
            settleGem(o);
            continue;
        }
        // A pit is marked close by jump() and the landing instead; a
        // crumbling floor has no box to come close to.
        if (o.kind != Kind::Gap && o.kind != Kind::Crumble) {
            const QRectF hurts = hitBox(o);
            if (hurts.intersects(box))
                o.touched = true;   // in the safe moment after a hit
            else if (hurts.adjusted(-kNearX, -kNearY, 0.0, kNearY).intersects(box))
                o.close = true;
        }
        // Judged once its close zone is behind the runner.
        if (liveX(o) + o.width - kForgive + kNearX < box.left()) {
            o.judged = true;
            if (o.close && !o.touched)
                payNearMiss();
            settleGem(o);
        }
    }
}

void RunnerCourse::payNearMiss()
{
    bool rose = false;
    const int points = m_perks.nearMiss(rose);
    m_points += points;
    ++m_nearMisses;
    record(EventKind::NearMiss, middle(), points);
    if (rose) {
        m_topMultiplier = std::max(m_topMultiplier, m_perks.multiplier());
        record(EventKind::Multiplier, middle(), m_perks.multiplier());
    }
}

void RunnerCourse::settleGem(const Obstacle& o)
{
    if (!o.gemTaken)
        return;
    if (o.spent || o.touched) {
        record(EventKind::GemLost, middle(), o.gem);
        return;
    }
    ++m_gemsFound;
    record(EventKind::GemFound, middle(), o.gem);
}

int RunnerCourse::layGem(double x)
{
    // How far into the run the runner will have come on reaching x.
    const double at = m_distance + x - kRunnerX;
    if (at < m_nextGemAt)
        return -1;
    const double spread = double(m_gemRng()) / (double(std::mt19937::max()) + 1.0);
    m_nextGemAt = at + (kGemEveryMetres + spread * kGemSpreadMetres) * kUnitsPerMetre;
    return int(m_gemRng() % unsigned(kGemShapes));
}

bool RunnerCourse::layPickup(double x)
{
    // How far into the run the runner will have come on reaching x.
    const double at = m_distance + x - kRunnerX;
    if (at < m_nextPickupAt)
        return false;
    Pickup u;
    u.power = RunPerks::Power(m_pickRng() % unsigned(RunPerks::kPowers));
    u.at = QPointF(x, kGroundY - 26.0);
    m_pickups.push_back(u);
    const double spread = double(m_pickRng()) / (double(std::mt19937::max()) + 1.0);
    m_nextPickupAt = at + (kPickupEveryMetres + spread * kPickupSpreadMetres) * kUnitsPerMetre;
    return true;
}

void RunnerCourse::takeHit(bool& spent, EventKind kind)
{
    spent = true;
    if (m_perks.absorbKnock()) {
        record(EventKind::ShieldBroke, middle(), int(RunPerks::Power::Shield));
    } else {
        ++m_hits;
        --m_hearts;
        m_hurtLeft = kHurtSeconds;
        record(kind, middle());
    }
    if (m_hearts == 0 || m_perks.caught()) {
        m_phase = Phase::Over;
        m_duck = false;
        m_jumpQueued = 0.0;
        record(EventKind::GameOver, middle());
    }
}

bool RunnerCourse::overOpenGap() const
{
    return std::any_of(m_obstacles.begin(), m_obstacles.end(), [](const Obstacle& o) {
        return o.kind == Kind::Gap && !o.spent && kRunnerX > o.x + kForgive
               && kRunnerX < o.right() - kForgive;
    });
}

RunnerCourse::Kind RunnerCourse::pickKind(double at)
{
    const auto place = Biomes::at(at);
    const auto season = place.main();
    constexpr double seasonalShare = 0.3;
    if (season != Biomes::Look::Winter && place.stretch > 0
        && randomFraction() < seasonalShare) {
        if (season == Biomes::Look::Dry)
            return Kind::Crumble;
        return season == Biomes::Look::Autumn ? Kind::Log : Kind::Vine;
    }
    // Drawn from rng() directly rather than a distribution, so one seed lays
    // the same course on every compiler (see shuffleCards).
    std::vector<Kind> open { Kind::Root };
    if (metres() >= kStoneFromMetres)
        open.push_back(Kind::Stone);
    if (metres() >= kGapFromMetres)
        open.push_back(Kind::Gap);
    if (metres() >= kArchFromMetres)
        open.push_back(Kind::Arch);
    if (m_boulderMet)
        open.push_back(Kind::Boulder);
    if (m_crumbleMet)
        open.push_back(Kind::Crumble);
    return open[m_rng() % open.size()];
}

std::optional<RunnerCourse::Kind> RunnerCourse::introDue(double metres) const
{
    const auto place = Biomes::at(metres);
    if (place.main() != m_season && place.stretch <= Biomes::kLooks) {
        switch (place.main()) {
        case Biomes::Look::Autumn: return Kind::Log;
        case Biomes::Look::Winter: return Kind::Arch;
        case Biomes::Look::Dry: return Kind::Crumble;
        case Biomes::Look::Jungle: return Kind::Vine;
        }
    }
    if (!m_boulderMet && metres >= kBoulderFromMetres)
        return Kind::Boulder;
    if (!m_crumbleMet && metres >= kCrumbleFromMetres)
        return Kind::Crumble;
    return std::nullopt;
}

RunnerCourse::Obstacle* RunnerCourse::crumbleUnderFeet()
{
    for (Obstacle& o : m_obstacles)
        if (o.kind == Kind::Crumble && !o.spent && kRunnerX > o.x + kForgive && kRunnerX < o.right() - kForgive)
            return &o;
    return nullptr;
}

void RunnerCourse::startChunk(double x)
{
    const double metresThere = (m_distance + x - kRunnerX) / kUnitsPerMetre;
    m_chunkSpread = spreadAt(metresThere);
    const double longest = crumbleWidth(maxSpeed()) + maxSpeed() * (kAirTime + kRecoverSeconds);
    m_pattern = Rhythm::pickAt(hardness(metresThere), m_rng, metresThere, longest / kUnitsPerMetre,
                               maxSpeed() * m_chunkSpread / kUnitsPerMetre);
    m_chunkRest = restAt(metresThere);
    ++m_chunks;
    m_beat = 0;
}

void RunnerCourse::spawnAhead()
{
    while (m_nextX < kWidth + kSpawnMargin) {
        // Rhythm first, obstacles second (GHUB-0423): the chunk sets the
        // beats, and each beat gets an obstacle. A new kind is first met
        // alone (GHUB-0487): a chunk of one, a rest before it and after it.
        if (m_beat >= Rhythm::chunks()[size_t(m_pattern)].count) {
            const double at = (m_distance + m_nextX - kRunnerX) / kUnitsPerMetre;
            m_intro = introDue(at);
            m_season = Biomes::at(at).main();
            if (m_intro) {
                m_nextX += paceAhead(m_nextX - kRunnerX) * Rhythm::kRestSeconds;
                m_chunkSpread = spreadAt((m_distance + m_nextX - kRunnerX) / kUnitsPerMetre);
                m_pattern = 0;
                ++m_chunks;
                m_beat = 0;
                if (*m_intro == Kind::Boulder)
                    m_boulderMet = true;
                if (*m_intro == Kind::Crumble)
                    m_crumbleMet = true;
            } else {
                startChunk(m_nextX);
            }
        }
        // The pace when the runner reaches it, which is a little more than
        // now; the spacing has to suit that pace, not this one.
        const double v = paceAhead(m_nextX - kRunnerX);
        const Rhythm::Chunk& chunk = Rhythm::chunks()[size_t(m_pattern)];
        Obstacle o;
        const double at = (m_distance + m_nextX - kRunnerX) / kUnitsPerMetre;
        o.kind = m_intro ? *m_intro : chunk.same && m_beat > 0 ? m_chunkKind : pickKind(at);
        if (m_beat == 0)
            m_chunkKind = o.kind;
        o.pattern = m_pattern;
        o.chunk = m_chunks;
        o.x = m_nextX;
        const double hard = hardness(at);
        switch (o.kind) {
        case Kind::Log: o.width = kStoneWidth; break;
        case Kind::Vine: o.width = kArchWidth; break;
        case Kind::Root: o.width = kRootWidth; break;
        case Kind::Stone: o.width = kStoneWidth; break;
        case Kind::Gap: o.width = gapWidth(v, hard); break;
        case Kind::Arch: o.width = kArchWidth; break;
        case Kind::Boulder: o.width = kBoulderSize; break;
        case Kind::Crumble: o.width = crumbleWidth(v); break;
        }
        o.look = int(m_rng() % 4);
        if (o.kind == Kind::Root || o.kind == Kind::Stone)
            o.gem = layGem(o.x);
        m_obstacles.push_back(o);
        // Half the things to jump carry a line of coins along the jump that
        // clears them: a hint at the timing as well as a prize.
        const bool arc = !o.overhead() && o.kind != Kind::Crumble && m_rng() % 2 == 0;

        // Landed, recovered, and then a while longer: by the chunk's beat
        // within it, at random between chunks, and with a rest after a hard
        // one.
        const bool last = ++m_beat >= chunk.count;
        // Late in a run a chunk ending on a jump may end on a duck straight
        // after it (GHUB-0491). The roll is made only then, so a seed lays
        // what it always did up the ladder.
        Obstacle end = o;
        if (last && !m_intro && !o.overhead() && o.kind != Kind::Crumble && hard > 1.0
            && randomFraction() < Pacing::duckAfterShare(hard)) {
            end = Obstacle {};
            end.kind = Kind::Arch;
            end.width = kArchWidth;
            end.x = o.centre() + jumpLead(v) + Pacing::kDuckAfterLanding * v;
            end.look = int(m_rng() % 4);
            end.pattern = m_pattern;
            end.chunk = m_chunks;
            end.followUp = true;
            m_obstacles.push_back(end);
        }
        double extra = (last ? randomFraction() : chunk.beats[size_t(m_beat - 1)]) * m_chunkSpread;
        if (last && chunk.tier == Rhythm::Tier::Hard)
            extra += m_chunkRest;
        if (last && m_intro)
            extra += Rhythm::kRestSeconds;
        const bool ice = end.kind == Kind::Arch
                         && Biomes::at((m_distance + end.x - kRunnerX) / kUnitsPerMetre).main() == Biomes::Look::Winter;
        if (ice)
            extra += kIceDuckSeconds;
        double next = end.right() + v * (kAirTime + kRecoverSeconds + extra);
        // Coins on the ground between the two, clear of both jumps.
        const double rowFrom = (end.overhead()              ? end.right()
                                : end.kind == Kind::Crumble ? end.right() + v * kAirTime
                                                            : end.centre() + jumpLead(v))
                               + 24.0;
        // A ledge due over it (GHUB-0491) lengthens the stretch to hold it:
        // off its end, time to come down and recover before the next jump.
        // Only between chunks, so a chunk keeps its beats.
        const std::optional<Ledge> ledge = last && !m_intro
                                               ? planLedge(rowFrom + (ice ? v * kIceDuckSeconds : 0.0), v)
                                               : std::nullopt;
        if (ledge)
            next = std::max(next, ledge->right() + v * (secondsOff(kGroundY - ledge->top) + kRecoverSeconds)
                                      + jumpLead(v));
        const bool route = ledge && layHighRoute(*ledge, end, next, v);
        if (arc && !route)
            addCoinArc(o, v);
        const double rowTo = next - jumpLead(v) - 24.0;
        // Now and then a pick-up stands in the middle of it instead; under a
        // ledge, a rider passes over it, so it is the ground's prize against
        // the ledge's coins.
        const bool rolled = rowTo - rowFrom > 3.0 * kCoinPitch && m_rng() % 2 == 0;
        if ((last && chunk.tier == Rhythm::Tier::Hard) || (rolled && !layPickup((rowFrom + rowTo) / 2.0)))
            addCoinRow(rowFrom, rowTo);
        if (ledge && !route) {
            m_ledges.push_back(*ledge);
            addCoinRow(ledge->x + kLedgeLanding, ledge->right() - 10.0, ledge->top - 20.0);
        }
        if (ledge) {
            Ledge& lastLedge = m_ledges.back();
            const double heartAt = (m_distance + lastLedge.heartX() - kRunnerX) / kUnitsPerMetre;
            lastLedge.heart = lastLedge.top == kGroundY - kLedgeHigh && hardness(heartAt) > 1.0
                              && m_perks.layHeart(heartAt, lastLedge.highRoute, m_heartRng);
        }
        m_nextX = next;
        if (last)
            m_intro.reset();
    }
}

bool RunnerCourse::layHighRoute(const Ledge& ledge, const Obstacle& end, double next, double v)
{
    // The jump over a low obstacle already comes down at shelf height
    // beyond its far edge. An earlier jump misses the shelf and stays low.
    if (end.overhead() || end.kind == Kind::Gap)
        return false;
    // On crumbling ground the second hop is the way up.
    const double takeOff = end.kind == Kind::Crumble ? end.x + v * kAirTime : end.centre() - jumpLead(v);
    const double landing = takeOff + v * secondsOnto(kLedgeHigh);
    const double stride = v * (kAirTime + Pacing::kRouteRunSeconds);
    const double finish = landing + 2 * stride + v * Pacing::kRouteExitSeconds;
    const double from = (m_distance + takeOff - kRunnerX) / kUnitsPerMetre;
    const double to = (m_distance + next - kRunnerX) / kUnitsPerMetre;
    if (from < m_nextRouteMetres || hardness(from) <= 1.0 || hardness(to) <= 1.0 || introDue(to)
        || finish + v * (secondsOff(kLedgeHigh) + 0.05) + jumpLead(v) > next || m_routeRng() % 4 == 0)
        return false;
    m_nextRouteMetres = from + Pacing::kWaveMetres;
    const double top = kGroundY - kLedgeHigh;
    const auto coin = [&](double x, double y) {
        m_coins.push_back({ .at = { x, y }, .highRoute = true });
    };
    for (int i = 0; i < 6; ++i) {
        const double t = i * 0.09;
        coin(takeOff + v * t, kGroundY - 24.0 - (kJumpSpeed - kGravity * t / 2) * t);
    }
    for (int i = 0; i < 3; ++i) {
        const double at = landing + i * stride;
        const double x = at - (i == 0 ? kLedgeLanding : v * Pacing::kRouteLandingSeconds);
        const double jump = at + v * Pacing::kRouteRunSeconds;
        const double right = i == 2 ? finish : jump + jumpLead(v) + kRootWidth / 2;
        m_ledges.push_back({ x, right - x, top, ledge.look, true, i != 2 });
        for (double c = at - kLedgeLanding; c < jump; c += kCoinPitch)
            coin(c, top - 24.0);
        if (i != 2) {
            // At foot height the arc stays below the score strip.
            for (int k = 1; k < 7; ++k) {
                const double t = kAirTime * k / 7;
                coin(jump + v * t, top + 8.0 - (kJumpSpeed - kGravity * t / 2) * t);
            }
        }
    }
    return true;
}

void RunnerCourse::addCoinRow(double from, double to, double y)
{
    const int count = std::min(5, int((to - from) / kCoinPitch) + 1);
    for (int i = 0; i < count; ++i)
        m_coins.push_back({ QPointF(from + i * kCoinPitch, y), false });
}

std::optional<RunnerCourse::Ledge> RunnerCourse::planLedge(double from, double v)
{
    if ((m_distance + from - kRunnerX) / kUnitsPerMetre < kLedgeFromMetres)
        return std::nullopt;
    // Every draw is made whether a ledge is laid or not, so the next one
    // never depends on this one.
    const auto fraction = [this] { return double(m_ledgeRng()) / (double(std::mt19937::max()) + 1.0); };
    const bool due = fraction() < kLedgeShare;
    const double height = fraction() < 0.5 ? kLedgeLow : kLedgeHigh;
    // Shorter as the course hardens, down to half, so the rest holding it
    // tightens with the rest of the run.
    const double hard = hardness((m_distance + from - kRunnerX) / kUnitsPerMetre);
    const double width = v * kLedgeMinSeconds * (1.0 + fraction()) * std::max(0.5, Pacing::spreadShare(hard));
    const int look = int(m_ledgeRng() % 4);
    if (!due)
        return std::nullopt;
    // A moment on the ground to see it, then a jump that lands
    // kLedgeLanding in.
    const double x = from + v * (kLedgeSeeSeconds + secondsOnto(height)) - kLedgeLanding;
    return Ledge { x, width, kGroundY - height, look };
}

void RunnerCourse::addCoinArc(const Obstacle& o, double speed)
{
    // Where the runner's middle passes on a jump whose top is over the
    // obstacle's middle, at five moments around that top.
    const double apex = kJumpSpeed * kJumpSpeed / (2.0 * kGravity);
    for (int i = -2; i <= 2; ++i) {
        const double t = i * 0.11;
        const double height = apex - kGravity * t * t / 2.0;
        m_coins.push_back({ QPointF(o.centre() + speed * t, kGroundY - height - kStandHeight / 2.0), false });
    }
}

void RunnerCourse::record(EventKind kind, QPointF at, int value)
{
    // A caller that never reads them (a test, a --shot run) must not grow the
    // list for ever; the oldest go first, since only the newest are drawn.
    if (m_events.size() >= 256)
        m_events.erase(m_events.begin());
    m_events.push_back({ kind, at, value });
}

double RunnerCourse::randomFraction()
{
    return double(m_rng()) / (double(std::mt19937::max()) + 1.0);
}
