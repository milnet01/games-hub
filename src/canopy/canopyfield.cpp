#include "canopyfield.h"

#include "fixedstep.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace {
constexpr double kStep = 1.0 / 120;
constexpr double kSteer = 12.0;
constexpr double kResponse = 0.11;
constexpr double kBikeRadius = 0.55;
constexpr double kBoltSpeed = 88.0;
constexpr double kReload = 0.70;
constexpr double kSprintPeriod = 12;
constexpr double kSprintDuration = 4.2;
constexpr double kSprintSpeed = 32; // metres per second gained on the patrol
constexpr double kMinRiderSpeed = 2.0;
constexpr double kRiderRadius = 0.78;
constexpr double kTurn = 6.75;
constexpr double kHalfWidth = 2.8;
constexpr double kPursuit = 0.65;
constexpr double kWeave = 1.75;
}

CanopyField::CanopyField()
{
    for (size_t i = 1; i < m_waypoints.size(); ++i)
        m_waypoints[i] = nextWaypoint(m_waypoints[i - 1]);
    extendForest();
    launchRiders();
}

double CanopyField::speed() const
{
    return kTopSpeed - 1.5 * std::max(0, kFastestWave - m_wave) - 5.0 * (1.0 - m_throttle);
}

double CanopyField::density() const
{
    return 1.4 + 0.25 * (std::min(m_wave, kDensestWave) - 1);
}

const CanopyField::Rider& CanopyField::nearest() const
{
    const auto range = [this](const Rider& rider) { return std::hypot(rider.x - m_x, rider.z); };
    return range(m_riders.front()) <= range(m_riders.back()) ? m_riders.front() : m_riders.back();
}

double CanopyField::randomUnit()
{
    return double(m_rng()) / std::mt19937::max();
}

double CanopyField::nextWaypoint(double from)
{
    const double limit = kEdge - kHalfWidth;
    const double turn = (2 * randomUnit() - 1) * kTurn;
    return std::abs(from + turn) > limit ? from - turn : from + turn;
}

double CanopyField::centre(double z) const
{
    const double segment = (m_progress + z) / kSegment;
    const size_t i = size_t(segment);
    const double t = segment - double(i);
    return std::lerp(m_waypoints[i], m_waypoints[i + 1], t * t * (3 - 2 * t));
}

void CanopyField::extendForest()
{
    // The cubic's steepest slope is 1.5. Even two steps between pilot
    // decisions leave room for pursuit, steering lag and the width of the bike.
    constexpr double slope = 1.5 * kTurn / kSegment;
    constexpr double drift = slope * kTopSpeed;
    static_assert(drift < kSteer);
    static_assert(kPursuit + 2 * kStep * (kSteer + drift) + kResponse * drift + kBikeRadius < kHalfWidth);
    static_assert(kWeave + kRiderRadius < kHalfWidth);

    if (m_progress >= kSegment) {
        m_progress -= kSegment;
        std::rotate(m_waypoints.begin(), m_waypoints.begin() + 1, m_waypoints.end());
        m_waypoints.back() = nextWaypoint(m_waypoints[m_waypoints.size() - 2]);
    }
    while (m_nextTree < kSight) {
        const double radius = 0.32 + 0.30 * randomUnit();
        // Allow for the trunk's depth on the steepest part of a bend.
        const double clearance = kHalfWidth + radius * (1 + slope);
        const double edge = kEdge + 5;
        double across = std::lerp(-edge, edge - 2 * clearance, randomUnit());
        if (across > centre(m_nextTree) - clearance)
            across += 2 * clearance;
        m_trees.push_back({ { across, m_nextTree }, radius, Kind(m_rng() % 3) });
        m_nextTree += (0.25 + 1.5 * randomUnit()) / density();
    }
}

CanopyField::Input CanopyField::pilot() const
{
    const double path = centre(0);
    const Rider& rider = nearest();
    const double target = rider.z < sight() ? std::clamp(rider.x, path - kPursuit, path + kPursuit) : path;
    // This stopping position moves by exactly steer * kSteer * dt per step.
    const double stop = m_x + (kResponse - kStep) * m_velocity;
    const double dx = target - stop;
    return { std::abs(dx) < kSteer * kStep ? 0 : (dx > 0 ? 1 : -1), 1, true };
}

void CanopyField::launchRiders()
{
    for (int i = 0; i < kRiders; ++i) {
        const double phase = 2 * std::numbers::pi * randomUnit();
        const double z = i == 0 ? 14 : 26;
        const double sprintStart = i == 0 ? 3.3 : 1.5;
        m_riders.push_back({ { centre(z) + kWeave * std::sin(phase), z }, 0, phase, sprintStart, z });
    }
}

void CanopyField::advance(double seconds, Input input)
{
    advanceFixed(m_carry, seconds, kStep, [&](double dt) {
        if (!over())
            step(dt, input);
    });
}

void CanopyField::step(double dt, Input input)
{
    m_throttle = std::clamp(m_throttle + input.throttle * dt * 2, -1.0, 1.0);
    m_velocity += (input.steer * kSteer - m_velocity) * dt / kResponse;
    m_x = std::clamp(m_x + m_velocity * dt, -kEdge, kEdge);
    if (std::abs(m_x) == kEdge)
        m_velocity = 0;
    const double travel = speed() * dt;
    m_distance += travel;
    m_progress += travel;
    m_nextTree -= travel;
    m_safety = std::max(0.0, m_safety - dt);
    for (Tree& tree : m_trees) {
        tree.z -= travel;
        const double radius = tree.radius + kBikeRadius;
        if (m_safety == 0 && std::abs(tree.z) < radius && std::hypot(tree.x - m_x, tree.z) < radius) {
            --m_lives;
            m_safety = 2.5;
        }
    }
    if (over())
        return;
    std::erase_if(m_trees, [](const Tree& tree) { return tree.z < -tree.radius - kBikeRadius; });
    extendForest();

    m_reload -= dt;
    if (input.fire && m_reload <= 0) {
        m_bolts.push_back({ m_x, 0.0 });
        m_reload = kReload;
    }
    ++m_waveSteps;
    for (Rider& rider : m_riders) {
        rider.previousZ = rider.z;
        rider.age = m_waveSteps * kStep;
        const double elapsed = rider.age - rider.sprintStart;
        const bool sprint = elapsed >= 0 && std::fmod(elapsed, kSprintPeriod) < kSprintDuration;
        const double lead = &rider == &m_riders.front() ? 11.0 : 19.0;
        const double change = sprint ? std::min(kSprintSpeed, kSprintLead - rider.z) : lead - rider.z;
        rider.z += std::max(kMinRiderSpeed * dt - travel, change * dt);
        rider.x = centre(rider.z) + kWeave * std::sin(rider.phase + rider.age * 1.45);
    }
    for (Position& bolt : m_bolts)
        bolt.z += kBoltSpeed * dt;
    std::erase_if(m_bolts, [&](const Position& bolt) {
        const double before = bolt.z - kBoltSpeed * dt;
        Rider* target = nullptr;
        for (Rider& rider : m_riders) {
            if (rider.age < kEscape && before < rider.previousZ && bolt.z >= rider.z
                && std::abs(bolt.x - rider.x) < kRiderRadius && (!target || rider.z < target->z))
                target = &rider;
        }
        // Trunks moved towards the bike during this step. Sweep the whole
        // bolt segment in their new frame, up to the first rider.
        const double start = before - travel;
        const double end = target ? target->z : bolt.z;
        for (const Tree& tree : m_trees) {
            const double dz = tree.z - std::clamp(tree.z, start, end);
            const double dx = tree.x - bolt.x;
            if (dx * dx + dz * dz <= tree.radius * tree.radius)
                return true;
        }
        if (!target)
            return bolt.z > kSight;
        m_hits.push_back(*target);
        m_score += kPoints;
        ++m_shot;
        target->age = kEscape;
        return true;
    });
    std::erase_if(m_riders, [](const Rider& rider) { return rider.age >= kEscape; });
    if (m_riders.empty()) {
        m_score += kBonus * m_shot;
        ++m_wave;
        m_waveSteps = m_shot = 0;
        launchRiders();
    }
}

std::vector<CanopyField::Position> CanopyField::takeHits()
{
    return std::exchange(m_hits, {});
}
