#include "pinballtable.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace {

constexpr double kMaxSpeed = 1700.0;
// Physics runs in small fixed slices; one big step per frame lets a fast ball
// tunnel straight through a wall.
constexpr double kSubStep = 1.0 / 480.0;
// How fast a blade sweeps, in radians per second. Named because collideFlipper's
// kick is read straight off it and the two have to be thought about together --
// see the swing assist there (GHUB-0165).
constexpr double kFlipperRate = 18.0;
// A ball landing on a still blade keeps this share of its speed along the
// blade: friction turns the rest into spin, and a solid ball that starts
// rolling keeps five sevenths (Gustafsson 2016, GHUB-0432).
constexpr double kRollingShare = 5.0 / 7.0;
// How hard a ball must meet a blade for that to count as a landing. Resting
// contact re-reports about 2 a slice under gravity, far below this.
constexpr double kLandingSpeed = 40.0;

// What a full plunger adds to the weakest launch, and how fast it fills.
constexpr double kPlungerRange = 380.0;
constexpr double kPlungerRate = 1.2;
// The soft half of the stroke adds only this much, evenly, so the drop
// point moves steadily across the top lanes as the meter fills; the rest of
// the range comes in the upper half.
constexpr double kSoftShare = 0.5;
constexpr double kSoftRange = 60.0;

// The top lanes' rollovers: the line they sit on, each one's centre, and how
// far either side of it the ball still counts as in that lane. Each centre is
// where the launch from kSkillCharge's matching charge first comes down
// through the line, measured by the self-test's pinballSkillShot().
constexpr double kRolloverY = 150.0;
constexpr double kRolloverX[PinballTable::kTopLanes] = { 115.0, 160.0, 205.0 };
constexpr double kSkillCharge[PinballTable::kTopLanes] = { 0.39, 0.24, 0.09 };
// Half the lane spacing, so the lanes meet and every soft launch is in one.
constexpr double kRolloverHalfWidth = 22.5;
// A launched ball below this line, in the play field, has missed the lanes.
constexpr double kSkillMissY = 260.0;
constexpr size_t kMaxEvents = 64;
// The sideways speed a ball balanced on a post's tip is given to roll off.
constexpr double kBalanceNudge = 10.0;

// The drop bank: a line from top to bottom, tilted so its face looks up and
// left, split into targets with a small gap between each.
constexpr int kDropTargets = 3;
constexpr QPointF kBankTop { 332.0, 380.0 };
constexpr QPointF kBankBottom { 316.0, 446.0 };
constexpr double kDropTargetGap = 0.04;
constexpr double kDropTargetRadius = 4.0;
constexpr double kDropTargetBounce = 0.5;

// The spinner's wire, and how it takes up and loses speed: radians a second
// per unit of the ball's speed across it, then a fixed drag and a share of
// its own speed lost each second.
constexpr double kSpinnerY = 250.0;
constexpr double kSpinPerSpeed = 0.06;
constexpr double kSpinnerDrag = 6.0;
constexpr double kSpinnerDamping = 0.8;

// The saucer: how long it holds a ball before kicking it out, the pause
// between two balls it kicks out, and the kick, down and left into the play
// field. Multiball's third ball goes up the lane at this plunger charge.
constexpr double kSaucerHold = 0.8;
constexpr double kSaucerGap = 0.6;
constexpr QPointF kSaucerKick { -260.0, 140.0 };
constexpr double kMultiballLaunch = 1.0;

// The kickback: how low in the outlane it fires, and the kick it gives.
constexpr double kKickbackY = 640.0;
constexpr QPointF kKickbackVelocity { 60.0, -1050.0 };

double lengthOf(QPointF v) { return std::hypot(v.x(), v.y()); }

double dot(QPointF a, QPointF b) { return a.x() * b.x() + a.y() * b.y(); }

// Closest point to p on the segment ab.
QPointF closestOnSegment(QPointF a, QPointF b, QPointF p)
{
    const QPointF ab = b - a;
    const double denom = dot(ab, ab);
    if (denom < 1e-9)
        return a;
    const double t = std::clamp(dot(p - a, ab) / denom, 0.0, 1.0);
    return a + ab * t;
}

} // namespace

PinballTable::PinballTable()
{
    buildTable();
    newGame();
}

// The slowest launch speed that gets the ball round the table: it has to rise
// to the dome's underside directly above the launch lane, and the plunger is
// calibrated from that.
double PinballTable::minimumLaunchSpeed()
{
    const double dx = kLaneCentre - kDomeCentreX;
    const double domeY = kDomeCentreY - std::sqrt(std::max(0.0, kDomeRadius * kDomeRadius - dx * dx));
    // A 6% margin so the weakest launch clears the dome rather than stalling
    // just under it.
    return std::sqrt(2.0 * kGravity * (kBallPark - domeY)) * 1.06;
}

void PinballTable::buildTable()
{
    m_walls.clear();
    m_bumpers.clear();

    auto wall = [this](QPointF a, QPointF b, double bounce = 0.62) {
        Wall w;
        w.a = a;
        w.b = b;
        w.bounce = bounce;
        m_walls.push_back(w);
    };

    // Outer boundary. The launch lane runs the full height on the right and is
    // walled off from the table all the way down, so a launch that falls short
    // returns to the plunger instead of dropping out of the drain.
    wall({ 14, kDomeCentreY }, { 14, 700 });
    wall({ kLaneX, kDomeCentreY }, { kLaneX, 700 });
    wall({ kLaneOuterX, 120 }, { kLaneOuterX, 700 });

    // Domed top, a fan of short segments. It spans the whole table including
    // the lane, so a launched ball meets its underside and is turned left into
    // the play field — that curve is the ball's way in.
    QPointF previous;
    for (int i = 0; i <= 20; ++i) {
        const double a = std::numbers::pi + i * (std::numbers::pi / 20.0);
        const QPointF pt(kDomeCentreX + std::cos(a) * kDomeRadius,
                         kDomeCentreY + std::sin(a) * kDomeRadius);
        if (i > 0)
            wall(previous, pt, 0.66);
        previous = pt;
    }

    // One-way gate across the mouth of the lane, just under the dome: the ball
    // rides up through it and cannot drop back down the lane afterwards.
    Wall gate;
    gate.a = { kLaneX, 196 };
    gate.b = { kLaneOuterX, 196 };
    gate.bounce = 0.3;
    gate.oneWayUp = true;
    m_walls.push_back(gate);

    // Inlane walls funnelling towards the flippers. On the left a post splits
    // off an outlane down the outer wall, where the kickback waits.
    wall({ kOutlaneX, 532 }, { kOutlaneX, 578 });
    wall({ kOutlaneX, 578 }, { 104, 636 });
    wall({ kLaneX, 540 }, { 296, 636 });

    // Slingshots: the angled kickers just above each flipper. `towards` says
    // which way the play field lies, and the kick is aimed that way and fires
    // on that side alone -- see collideWall.
    auto sling = [this](QPointF a, QPointF b, double towards) {
        const QPointF d = b - a;
        const double len = lengthOf(d);
        QPointF face(d.y() / len, -d.x() / len);
        if ((face.x() < 0.0) != (towards < 0.0))
            face = -face;
        Wall w;
        w.a = a;
        w.b = b;
        w.radius = 5.0;
        w.bounce = 0.7;
        w.kick = 240.0;
        w.score = 50;
        w.kickFace = face;
        m_walls.push_back(w);
    };
    sling({ 62, 486 }, { 108, 574 }, 1.0);
    sling({ 334, 486 }, { 292, 574 }, -1.0);

    const auto bumper = [](double x, double y) {
        PinballTable::Bumper b;
        b.centre = { x, y };
        return b;
    };
    m_bumpers.push_back(bumper(142, 292));
    m_bumpers.push_back(bumper(258, 292));
    m_bumpers.push_back(bumper(kDomeCentreX, 372));

    // The top lanes, one rollover each. Each sits where a soft launch of one
    // strength first falls through, so the plunger can aim at it -- see
    // skillCharge().
    m_rollovers.clear();
    for (const double x : kRolloverX)
        m_rollovers.push_back({ QPointF(x, kRolloverY) });

    // The drop bank, three targets in a line on the right, tilted so a ball
    // bounces off them upwards rather than down towards the drain.
    m_targets.clear();
    for (int i = 0; i < kDropTargets; ++i) {
        const double from = i / double(kDropTargets);
        const double to = (i + 1) / double(kDropTargets) - kDropTargetGap;
        m_targets.push_back({ kBankTop + (kBankBottom - kBankTop) * from,
                              kBankTop + (kBankBottom - kBankTop) * to });
    }

    // The spinner, across the left orbit a ball rides up or down.
    m_spinner = Spinner();
    m_spinner.a = { 16, kSpinnerY };
    m_spinner.b = { 76, kSpinnerY };

    m_left = Flipper();
    m_left.pivot = { 108, 640 };
    m_right = Flipper();
    m_right.pivot = { 292, 640 };
    m_right.facingRight = false;
}

void PinballTable::placeBall(QPointF at, QPointF velocity)
{
    if (m_balls.empty())
        m_balls.push_back(Ball());
    m_balls.front() = { at, velocity, false };
}

void PinballTable::placeBall(size_t index, QPointF at, QPointF velocity)
{
    if (index < m_balls.size())
        m_balls[index] = { at, velocity, false };
}

bool PinballTable::ballInLane() const
{
    return std::any_of(m_balls.begin(), m_balls.end(), [](const Ball& b) { return b.inLane; });
}

bool PinballTable::ballInPlayfield() const
{
    return std::any_of(m_balls.begin(), m_balls.end(),
                       [](const Ball& b) { return !b.inLane && b.at.x() < kLaneX; });
}

bool PinballTable::ballRolling() const
{
    return std::any_of(m_balls.begin(), m_balls.end(), [](const Ball& b) { return !b.inLane; });
}

PinballTable::Ball* PinballTable::laneBall()
{
    for (Ball& b : m_balls)
        if (b.inLane)
            return &b;
    return nullptr;
}

void PinballTable::newGame()
{
    m_score = 0;
    m_ballsLeft = 3;
    m_gameOver = false;
    m_ballLost = false;
    m_events.clear();
    m_kickbackLit = true;
    m_bankClock = -1.0;
    for (DropTarget& t : m_targets)
        t = { t.a, t.b };
    for (Rollover& r : m_rollovers)
        r.lit = false;
    m_spinner.rate = 0.0;
    m_mission = 0;
    m_missionCount = 0;
    m_finaleLeft = 0.0;
    m_round = 1;
    m_locked = 0;
    m_multiball = false;
    m_saucerQueue = 0;
    m_saucerClock = 0.0;
    newBall();
}

// A fresh ball: parked in the lane with a full ball saver.
void PinballTable::newBall()
{
    resetBall();
    m_saveLeft = kBallSaveSeconds;
    m_saveCounting = false;
    m_multiplier = 1;
    m_bonus = 0;
    m_tilted = false;
    m_tiltLevel = 0.0;
    m_nudgeClock = 0.0;
}

// One ball, parked on the plunger. A saved ball comes back through here
// too, so it does not re-arm the saver.
void PinballTable::resetBall()
{
    m_balls.assign(1, Ball());
    parkBall(m_balls.front());
}

// Parks a ball on the plunger: a new one, or a short launch rolled back.
void PinballTable::parkBall(Ball& b)
{
    b = { QPointF(kLaneCentre, kBallPark), QPointF(0, 0), true };
    m_plunger = 0.0;
    m_skillLive = false;
}

double PinballTable::launchSpeedFor(double charge)
{
    const double c = std::clamp(charge, 0.0, 1.0);
    if (c <= kSoftShare)
        return minimumLaunchSpeed() + kSoftRange * c / kSoftShare;
    const double hard = (c - kSoftShare) / (1.0 - kSoftShare);
    return minimumLaunchSpeed() + kSoftRange + (kPlungerRange - kSoftRange) * hard * hard;
}

double PinballTable::skillCharge(int lane)
{
    return kSkillCharge[std::clamp(lane, 0, kTopLanes - 1)];
}

void PinballTable::award(Event::Kind kind, QPointF at, int points, int bumper)
{
    using Kind = Event::Kind;
    const bool hit = kind == Kind::Bumper || kind == Kind::Sling || kind == Kind::DropTarget
                     || kind == Kind::Rollover;
    if (finaleRunning() && hit)
        points += kFinaleHitPoints;
    switch (kind) {
    case Kind::Rollover:
        m_bonus += kBonusPerLane;
        break;
    case Kind::DropTarget:
        m_bonus += kBonusPerTarget;
        break;
    case Kind::Bumper:
        m_bonus += kBonusPerBumper;
        break;
    case Kind::MissionComplete:
        m_bonus += kBonusPerMission;
        break;
    default:
        break;
    }
    // A tilted ball's bonus is lost, and gathers nothing more.
    if (m_tilted)
        m_bonus = 0;
    m_score += points;
    Event e { kind, at, points };
    if (kind == Kind::Lock)
        e.locked = m_locked;
    report(e);
    progressMission(kind, at, bumper);
}

void PinballTable::report(const Event& e)
{
    // A check that never drains the list must not grow it without end.
    if (m_events.size() >= kMaxEvents)
        m_events.erase(m_events.begin());
    m_events.push_back(e);
}

int PinballTable::missionProgress() const
{
    if (finaleRunning())
        return 0;
    switch (Mission(m_mission)) {
    case Mission::Lanes:
        return int(std::count_if(m_rollovers.begin(), m_rollovers.end(), [](const Rollover& r) { return r.lit; }));
    case Mission::Bank:
        if (m_bankClock >= 0.0)
            return 0;
        return int(std::count_if(m_targets.begin(), m_targets.end(), [](const DropTarget& t) { return t.down; }));
    case Mission::Spinner:
        return m_missionCount;
    case Mission::Bumpers:
        return std::popcount(unsigned(m_missionCount));
    }
    return 0;
}

int PinballTable::missionGoal() const
{
    if (finaleRunning())
        return 0;
    switch (Mission(m_mission)) {
    case Mission::Lanes:
        return int(m_rollovers.size());
    case Mission::Bank:
        return int(m_targets.size());
    case Mission::Spinner:
        return kSpinnerMissionHalves;
    case Mission::Bumpers:
        return int(m_bumpers.size());
    }
    return 0;
}

// Moves the mission on offer along when what just happened finishes it.
void PinballTable::progressMission(Event::Kind kind, QPointF at, int bumper)
{
    using Kind = Event::Kind;
    if (finaleRunning())
        return;
    bool done = false;
    switch (Mission(m_mission)) {
    case Mission::Lanes:
        done = kind == Kind::LanesComplete;
        break;
    case Mission::Bank:
        done = kind == Kind::DropBank;
        break;
    case Mission::Spinner:
        if (kind == Kind::Spinner)
            done = ++m_missionCount >= kSpinnerMissionHalves;
        break;
    case Mission::Bumpers:
        if (kind == Kind::Bumper && bumper >= 0) {
            m_missionCount |= 1 << bumper;
            done = missionProgress() == missionGoal();
        }
        break;
    }
    if (done)
        completeMission(at);
}

// Scores the mission and offers the next; the last one opens the finale.
void PinballTable::completeMission(QPointF at)
{
    m_missionCount = 0;
    ++m_mission;
    award(Event::Kind::MissionComplete, at, kMissionPoints * m_round);
    if (finaleRunning()) {
        m_finaleLeft = kFinaleSeconds;
        award(Event::Kind::FinaleStart, at, 0);
    }
}

// The finale is over, run out or lost with the ball: the missions start
// again from the first, worth more this lap.
void PinballTable::endFinale()
{
    m_finaleLeft = 0.0;
    m_mission = 0;
    m_missionCount = 0;
    ++m_round;
    award(Event::Kind::FinaleEnd, QPointF(kDomeCentreX, 300), 0);
}

void PinballTable::setFlipper(bool left, bool pressed)
{
    Flipper& f = left ? m_left : m_right;
    // A tilted table's flippers are dead.
    pressed = pressed && !m_tilted;
    if (pressed && !f.pressed && ballRolling() && !m_gameOver)
        shiftLanes(left);
    f.pressed = pressed;
}

void PinballTable::nudge()
{
    if (m_gameOver || m_tilted || !ballRolling())
        return;
    m_tiltLevel += 1.0;
    if (m_nudgeClock <= 0.0) {
        for (Ball& b : m_balls) {
            if (b.inLane)
                continue;
            const double side = b.at.x() < kDomeCentreX ? kNudgeSide : -kNudgeSide;
            b.velocity += QPointF(side, -kNudgeLift);
        }
        m_nudgeClock = kNudgeCooldown;
        report({ Event::Kind::Nudge, QPointF(kDomeCentreX, 400), 0 });
    }
    if (m_tiltLevel >= kTiltAt) {
        // The tilt: the flippers drop and stay down, and the bonus is gone.
        m_tilted = true;
        m_bonus = 0;
        m_left.pressed = false;
        m_right.pressed = false;
        report({ Event::Kind::Tilt, QPointF(kDomeCentreX, 400), 0 });
    } else if (m_tiltLevel >= kTiltWarnAt) {
        report({ Event::Kind::TiltWarning, QPointF(kDomeCentreX, 400), 0 });
    }
}

void PinballTable::shiftLanes(bool left)
{
    std::vector<bool> lit;
    for (const Rollover& r : m_rollovers)
        lit.push_back(r.lit);
    const int n = int(lit.size());
    for (int i = 0; i < n; ++i)
        m_rollovers[size_t(i)].lit = lit[size_t((i + (left ? 1 : n - 1)) % n)];
}

double PinballTable::bankSweep() const
{
    if (m_bankClock < kBankPause)
        return -1.0;
    return std::min(1.0, (m_bankClock - kBankPause) / kBankSweepSeconds);
}

void PinballTable::chargePlunger(double seconds)
{
    if (ballInLane())
        m_plunger = std::min(1.0, m_plunger + seconds * kPlungerRate);
}

void PinballTable::launch()
{
    Ball* b = laneBall();
    if (!b || m_gameOver)
        return;
    b->velocity = QPointF(0, -launchSpeedFor(m_plunger));
    b->inLane = false;
    m_plunger = 0.0;
    m_skillLive = true;
}

QPointF PinballTable::flipperTip(const Flipper& f) const
{
    const double dx = std::cos(f.angle) * (f.facingRight ? 1.0 : -1.0);
    return f.pivot + QPointF(dx, std::sin(f.angle)) * f.length;
}

void PinballTable::advance(double seconds)
{
    if (m_gameOver)
        return;

    // The skill shot moves along the lanes while the ball waits.
    if (ballInLane()) {
        m_skillClock += seconds;
        m_skillLane = int(m_skillClock / kSkillLaneSeconds) % kTopLanes;
    }
    if (m_saveCounting)
        m_saveLeft = std::max(0.0, m_saveLeft - seconds);
    m_nudgeClock = std::max(0.0, m_nudgeClock - seconds);
    m_tiltLevel = std::max(0.0, m_tiltLevel - seconds * kTiltSettle);
    if (finaleRunning() && ballRolling()) {
        m_finaleLeft = std::max(0.0, m_finaleLeft - seconds);
        if (m_finaleLeft <= 0.0)
            endFinale();
    }

    double remaining = seconds;
    while (remaining > 0.0 && !m_gameOver) {
        const double dt = std::min(kSubStep, remaining);
        // Flippers move towards their target angle at a fixed rate, and the
        // angular speed is what gives the ball its kick. They step WITH the
        // ball: collideFlipper reads (angle - previousAngle) / dt, so advancing
        // a whole frame's travel here and dividing it by a substep overstated
        // the blade's speed by the ratio between the two -- about 7.7x at a
        // 16 ms frame, and more on the short final slice, so an identical swing
        // delivered a different kick depending on which slice contact landed
        // in. It also moved the tip further in one instant than the contact
        // band is wide, which put a resting ball on the FAR side of the blade
        // and then pushed it toward the drain.
        for (Flipper* f : { &m_left, &m_right }) {
            f->previousAngle = f->angle;
            const double target = f->pressed ? f->activeAngle : f->restAngle;
            const double rate = kFlipperRate * dt;
            if (std::abs(target - f->angle) <= rate)
                f->angle = target;
            else
                f->angle += (target > f->angle) ? rate : -rate;
        }
        stepPhysics(dt);
        remaining -= dt;
    }

    for (Wall& w : m_walls)
        w.flash = std::max(0.0, w.flash - seconds * 3.0);
    for (Bumper& b : m_bumpers)
        b.flash = std::max(0.0, b.flash - seconds * 3.0);
    for (Rollover& r : m_rollovers)
        r.flash = std::max(0.0, r.flash - seconds * 1.5);
    for (DropTarget& t : m_targets)
        t.flash = std::max(0.0, t.flash - seconds * 2.0);
    advanceDropBank(seconds);
    advanceSaucer(seconds);

    // The spinner coasts down; every half turn it scores.
    if (m_spinner.rate > 0.0) {
        const int before = int(m_spinner.angle / std::numbers::pi);
        m_spinner.angle += m_spinner.rate * seconds;
        const int after = int(m_spinner.angle / std::numbers::pi);
        for (int i = before; i < after; ++i)
            award(Event::Kind::Spinner, (m_spinner.a + m_spinner.b) / 2.0, kSpinnerPoints);
        m_spinner.rate = std::max(0.0, m_spinner.rate - (kSpinnerDrag + m_spinner.rate * kSpinnerDamping) * seconds);
        // Keep the angle small; the half turns are counted already.
        m_spinner.angle = std::fmod(m_spinner.angle, 2.0 * std::numbers::pi);
    }
}

void PinballTable::stepPhysics(double dt)
{
    // Each ball in turn; one that drains or drops into the saucer leaves the
    // table once every ball has moved, so none is skipped.
    int drained = 0;
    int caught = 0;
    for (size_t i = 0; i < m_balls.size();) {
        const Fate fate = stepBall(m_balls[i], dt);
        if (fate == Fate::Rolling) {
            ++i;
            continue;
        }
        m_balls.erase(m_balls.begin() + std::ptrdiff_t(i));
        (fate == Fate::Drained ? drained : caught) += 1;
    }
    collideBalls();
    for (int i = 0; i < caught; ++i)
        catchInSaucer();
    if (drained == 0)
        return;
    // A ball still out, or one on its way out of the saucer, plays on.
    const int left = int(m_balls.size()) + m_saucerQueue;
    if (m_multiball && left <= 1) {
        m_multiball = false;
        award(Event::Kind::MultiballEnd, QPointF(kDomeCentreX, 400), 0);
    }
    if (left == 0)
        loseBall();
}

PinballTable::Fate PinballTable::stepBall(Ball& b, double dt)
{
    if (b.inLane)
        return Fate::Rolling; // held by the plunger; nothing to simulate yet

    b.velocity.setY(b.velocity.y() + kGravity * dt);

    const double speed = lengthOf(b.velocity);
    if (speed > kMaxSpeed)
        b.velocity *= kMaxSpeed / speed;

    const QPointF from = b.at;
    b.at += b.velocity * dt;

    for (Wall& w : m_walls)
        collideWall(b, w);
    for (Bumper& bumper : m_bumpers)
        collideBumper(b, bumper);
    for (DropTarget& t : m_targets)
        collideDropTarget(b, t);
    collideFlipper(b, m_left, dt);
    collideFlipper(b, m_right, dt);
    checkRollovers(b, from);
    checkSpinner(b, from);
    checkKickback(b);

    if (b.at.x() < kLaneX) {
        // The saver's clock starts when the ball reaches the play field, so a
        // slow launch does not spend it.
        if (m_saveLeft > 0.0)
            m_saveCounting = true;
        // Below the lanes and still no skill shot: the launch missed it.
        if (b.at.y() > kSkillMissY)
            m_skillLive = false;
    }

    // A launch that did not make it round the dome slides back down the lane.
    // That is a fumbled shot, not a lost ball: re-park it for another go.
    if (b.at.x() > kLaneX && b.at.y() > 600 && b.velocity.y() > 0) {
        parkBall(b);
        return Fate::Rolling;
    }

    if (lengthOf(b.at - kSaucer) >= kSaucerCatch)
        b.leavingSaucer = false;
    else if (!b.leavingSaucer && lengthOf(b.velocity) < kSaucerMaxSpeed)
        return Fate::Caught;
    if (b.at.y() - m_ballRadius > kDrainY)
        return Fate::Drained;
    return Fate::Rolling;
}

// Two balls meeting bounce off each other as equal weights: each is pushed
// out half the overlap and they swap their speeds along the line between them.
void PinballTable::collideBalls()
{
    constexpr double kBallBounce = 0.9;
    for (size_t i = 0; i < m_balls.size(); ++i) {
        for (size_t j = i + 1; j < m_balls.size(); ++j) {
            Ball& a = m_balls[i];
            Ball& b = m_balls[j];
            if (a.inLane || b.inLane)
                continue;
            const QPointF delta = b.at - a.at;
            const double distance = lengthOf(delta);
            if (distance >= 2.0 * m_ballRadius || distance < 1e-6)
                continue;
            const QPointF normal = delta / distance;
            const double overlap = 2.0 * m_ballRadius - distance;
            a.at -= normal * (overlap / 2.0);
            b.at += normal * (overlap / 2.0);
            const double closing = dot(a.velocity - b.velocity, normal);
            if (closing <= 0.0)
                continue;
            const QPointF exchange = normal * (closing * (1.0 + kBallBounce) / 2.0);
            a.velocity -= exchange;
            b.velocity += exchange;
        }
    }
}

// A ball has dropped into the saucer. Outside multiball it is locked: the
// first lock serves a new ball to the plunger, the last starts multiball,
// kicking every locked ball out and launching one more. In multiball the
// saucer scores the jackpot and kicks the ball straight back out.
void PinballTable::catchInSaucer()
{
    if (m_saucerQueue == 0)
        m_saucerClock = kSaucerHold;
    if (m_multiball) {
        award(Event::Kind::Jackpot, kSaucer, kJackpotPoints);
        ++m_saucerQueue;
        return;
    }
    ++m_locked;
    award(Event::Kind::Lock, kSaucer, kLockPoints);
    if (m_locked < kLocksForMultiball) {
        if (!laneBall()) {
            m_balls.push_back(Ball());
            parkBall(m_balls.back());
            m_saveLeft = kBallSaveSeconds;
            m_saveCounting = false;
        }
        return;
    }
    m_saucerQueue += m_locked;
    m_locked = 0;
    m_multiball = true;
    award(Event::Kind::MultiballStart, kSaucer, 0);
    if (!laneBall()) {
        m_balls.push_back(Ball());
        parkBall(m_balls.back());
    }
    m_plunger = kMultiballLaunch;
    launch();
}

// Kicks the saucer's balls out one at a time, down and to the left into the
// play field.
void PinballTable::advanceSaucer(double seconds)
{
    if (m_saucerQueue == 0)
        return;
    m_saucerClock -= seconds;
    if (m_saucerClock > 0.0)
        return;
    m_balls.push_back({ kSaucer + QPointF(-4, 6), kSaucerKick, false, true });
    --m_saucerQueue;
    m_saucerClock = kSaucerGap;
}

// A rollover counts the ball's centre crossing its line, either way, within
// the lane's width.
void PinballTable::checkRollovers(const Ball& b, QPointF from)
{
    for (int i = 0; i < int(m_rollovers.size()); ++i) {
        Rollover& r = m_rollovers[size_t(i)];
        const double before = from.y() - r.at.y();
        const double after = b.at.y() - r.at.y();
        if ((before < 0.0) == (after < 0.0) || std::abs(b.at.x() - r.at.x()) > kRolloverHalfWidth)
            continue;
        r.flash = 1.0;
        r.lit = true;
        award(Event::Kind::Rollover, r.at, kRolloverPoints);
        if (m_skillLive) {
            m_skillLive = false;
            if (i == m_skillLane)
                award(Event::Kind::SkillShot, r.at, kSkillShotPoints);
        }
        if (std::all_of(m_rollovers.begin(), m_rollovers.end(), [](const Rollover& o) { return o.lit; })) {
            award(Event::Kind::LanesComplete, r.at, kLanesPoints);
            m_multiplier = std::min(kMaxMultiplier, m_multiplier + 1);
            for (Rollover& o : m_rollovers)
                o.lit = false;
        }
    }
}

// The spinner turns when the ball's centre crosses its wire, faster the
// faster the ball; it never stops the ball.
void PinballTable::checkSpinner(const Ball& b, QPointF from)
{
    const double y = m_spinner.a.y();
    if ((from.y() < y) == (b.at.y() < y) || b.at.x() < m_spinner.a.x() || b.at.x() > m_spinner.b.x())
        return;
    m_spinner.rate = std::max(m_spinner.rate, std::abs(b.velocity.y()) * kSpinPerSpeed);
}

void PinballTable::collideDropTarget(Ball& b, DropTarget& t)
{
    if (t.down)
        return;
    const QPointF closest = closestOnSegment(t.a, t.b, b.at);
    QPointF normal;
    if (!touch(b, closest, m_ballRadius + kDropTargetRadius, normal))
        return;
    bounce(b, normal, 1.0 + kDropTargetBounce);
    t.down = true;
    t.flash = 1.0;
    award(Event::Kind::DropTarget, closest, kDropTargetPoints);
    if (std::all_of(m_targets.begin(), m_targets.end(), [](const DropTarget& o) { return o.down; })) {
        award(Event::Kind::DropBank, (m_targets.front().a + m_targets.back().b) / 2.0, kDropBankPoints);
        m_kickbackLit = true;
        m_bankClock = 0.0;
    }
}

// Once the bank is down it pauses, then a sweep runs along it and raises each
// target as it passes -- unless the ball is lying against that target, which
// then waits for it to move rather than rising through it.
void PinballTable::advanceDropBank(double seconds)
{
    if (m_bankClock < 0.0)
        return;
    m_bankClock += seconds;
    const double sweep = bankSweep();
    if (sweep < 0.0)
        return;
    const int n = int(m_targets.size());
    bool allUp = true;
    for (int i = 0; i < n; ++i) {
        DropTarget& t = m_targets[size_t(i)];
        if (t.down && sweep >= (i + 0.5) / n) {
            const bool clear = std::all_of(m_balls.begin(), m_balls.end(), [this, &t](const Ball& b) {
                return lengthOf(b.at - closestOnSegment(t.a, t.b, b.at)) > m_ballRadius + kDropTargetRadius + 2.0;
            });
            if (clear) {
                t.down = false;
                t.flash = 1.0;
            }
        }
        allUp = allUp && !t.down;
    }
    if (sweep >= 1.0 && allUp)
        m_bankClock = -1.0;
}

// A ball at the foot of the left outlane, with the kickback lit, is fired back
// up the outlane and into play; the kickback then waits for the drop bank.
void PinballTable::checkKickback(Ball& b)
{
    if (!m_kickbackLit || m_tilted || b.at.x() > kOutlaneX - 4.0 || b.at.y() < kKickbackY || b.velocity.y() < 0.0)
        return;
    b.velocity = kKickbackVelocity;
    m_kickbackLit = false;
    award(Event::Kind::Kickback, b.at, 0);
}

void PinballTable::loseBall()
{
    // The saver gives the ball back once: to the plunger, with the skill shot
    // on offer again but no second save. Never a tilted ball.
    if (m_saveLeft > 0.0 && !m_tilted) {
        award(Event::Kind::BallSaved, QPointF(kDomeCentreX, kDrainY), 0);
        m_saveLeft = 0.0;
        m_saveCounting = false;
        resetBall();
        return;
    }
    // Report the bonus last so the finale callout cannot push it off the table.
    if (finaleRunning())
        endFinale();
    if (m_bonus > 0) {
        const int total = m_bonus * m_multiplier;
        m_score += total;
        report({ Event::Kind::Bonus, QPointF(kDomeCentreX, 440), total, m_multiplier });
        m_bonus = 0;
    }
    --m_ballsLeft;
    m_ballLost = true;
    if (m_ballsLeft <= 0) {
        m_gameOver = true;
        m_saveLeft = 0.0;
    } else {
        newBall();
    }
}

// The step the three routines share. touch: is the ball within `reach` of the
// closest point on the obstacle? If so, push it out to exactly `reach` and
// hand back the contact normal. A ball dead on the point has no direction, so
// it is sent straight up.
bool PinballTable::touch(Ball& b, QPointF closest, double reach, QPointF& normal)
{
    QPointF delta = b.at - closest;
    double distance = lengthOf(delta);
    if (distance >= reach)
        return false;
    if (distance < 1e-6) {
        delta = QPointF(0, -1);
        distance = 1.0;
    }
    normal = delta / distance;
    b.at = closest + normal * reach;
    return true;
}

// Removes the ball's approach speed along `normal` times `removed`: 1 + the
// restitution, so a wall's 0.62 is 1.62 here, a bumper's 1.5 is the whole
// figure, a flipper's 1.55 likewise. `surface` is the obstacle's own velocity
// at the contact (a swinging flipper), so the bounce is relative to it.
void PinballTable::bounce(Ball& b, QPointF normal, double removed, QPointF surface)
{
    const double along = dot(b.velocity - surface, normal);
    if (along < 0)
        b.velocity -= normal * removed * along;
}

void PinballTable::collideWall(Ball& b, Wall& w)
{
    const QPointF closest = closestOnSegment(w.a, w.b, b.at);

    // A one-way gate ignores a ball travelling upward through it.
    if (w.oneWayUp && b.velocity.y() < 0)
        return;

    QPointF normal;
    if (!touch(b, closest, m_ballRadius + w.radius, normal))
        return;
    bounce(b, normal, 1.0 + w.bounce);

    // A ball come to rest dead on top of a post's tip would balance there for
    // ever, as no real ball can; it rolls off, towards the play field.
    const bool tip = closest == w.a || closest == w.b;
    if (tip && normal.y() < -0.999 && std::abs(b.velocity.x()) < kBalanceNudge)
        b.velocity.setX(normal.x() < 0.0 ? -kBalanceNudge : kBalanceNudge);

    // The kick fires on the wall's own face only. Firing from the back too
    // traps a ball behind a slingshot: there the sling's outward normal and
    // the inlane wall's are within a few degrees of opposite, and the kick
    // replaces exactly what the two restitutions take, so the bounce settles
    // into a limit cycle instead of dying away (GHUB-0173).
    if (w.kick > 0.0 && dot(normal, w.kickFace) > 0.0) {
        b.velocity += normal * w.kick;
        w.flash = 1.0;
        award(Event::Kind::Sling, closest, w.score);
        ++m_slingHits;
    }
}

void PinballTable::collideBumper(Ball& b, Bumper& bumper)
{
    QPointF normal;
    if (!touch(b, bumper.centre, m_ballRadius + bumper.radius, normal))
        return;
    bounce(b, normal, 1.5);
    b.velocity += normal * bumper.kick;

    bumper.flash = 1.0;
    award(Event::Kind::Bumper, bumper.centre + normal * bumper.radius, bumper.score,
          int(&bumper - m_bumpers.data()));
    ++m_bumperHits;
}

void PinballTable::collideFlipper(Ball& b, Flipper& f, double dt)
{
    const QPointF tip = flipperTip(f);
    const QPointF closest = closestOnSegment(f.pivot, tip, b.at);
    QPointF normal;
    if (!touch(b, closest, m_ballRadius + 7.0, normal))
        return;

    // Surface velocity at the contact point: this is what actually launches the
    // ball when the flipper is mid-swing.
    const double angularSpeed = (f.angle - f.previousAngle) / std::max(dt, 1e-6);
    const QPointF arm = closest - f.pivot;
    const double sign = f.facingRight ? 1.0 : -1.0;
    const QPointF surface(-arm.y() * angularSpeed * sign, arm.x() * angularSpeed * sign);
    const double impact = -dot(b.velocity - surface, normal);
    bounce(b, normal, 1.55, surface);

    // A still blade is rubber the ball lands on, not glass it skates along.
    // Without this a fast ball from the inlane slid up a held flipper and off
    // its tip, so it could not be caught. Landings only: applied to resting
    // contact it would stop a ball rolling down a blade at all.
    const double swing = std::abs(angularSpeed);
    if (swing <= 0.5 && impact > kLandingSpeed) {
        const QPointF along(-normal.y(), normal.x());
        const double slide = dot(b.velocity - surface, along);
        b.velocity -= along * slide * (1.0 - kRollingShare);
    }

    // The assist on top of the bounce. The blade's rate is fixed, so this is
    // the same 468 on every forward contact, and the cap cannot bind at that
    // rate: it guards a rate someone raises later. Do not inflate angularSpeed
    // or the surface term above to get more kick (GHUB-0165).
    if (swing > 0.5 && dot(surface, normal) > 0.0)
        b.velocity += normal * std::min(swing * 26.0, 520.0);
}
