#include "canopyfield.h"

#include "fixedstep.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr double kSteer = 9.0;
constexpr double kClosest = 27.0;
constexpr double kBoltSpeed = 88.0;
constexpr double kEscape = 10.0;
constexpr double kPlantRadius = 0.91;
constexpr double kRiderRadius = 0.78;
}

CanopyField::CanopyField()
{
    layRows();
    launchRiders();
}

double CanopyField::speed() const
{
    return kTopSpeed - 1.5 * std::max(0, kFastestWave - m_wave) - 5.0 * (1.0 - m_throttle);
}

double CanopyField::spacing() const
{
    return kClosest + 2.0 * std::max(0, kFastestWave - m_wave);
}

void CanopyField::layRows()
{
    while (m_rows.empty() || m_rows.back().z < kSight) {
        const double z = m_rows.empty() ? spacing() : m_rows.back().z + spacing();
        const int gap = m_rows.empty() ? (m_rng() % 2 ? 1 : -1) : int(m_rng() % 3) - 1;
        m_rows.push_back({ z, gap, { Plant(m_rng() % 3), Plant(m_rng() % 3) } });
    }
}

CanopyField::Input CanopyField::pilot() const
{
    // At full throttle the closest rows are 0.9 seconds apart. Crossing
    // edge to edge takes 2/3 second, even if chasing a rider until here.
    static_assert(kClosest / kTopSpeed > 0.8 && 2 * kEdge / kSteer + 1.0 / 60 < 0.8);
    const Row& next = m_rows.front();
    const double target = next.z < 0.8 * kTopSpeed ? next.gap * kEdge : m_riders.front().x;
    const double dx = target - m_x;
    return { std::abs(dx) < kSteer / 120 ? 0 : (dx > 0 ? 1 : -1), 1, true };
}

void CanopyField::launchRiders()
{
    while (m_launched < kRiders && m_riders.size() < 2) {
        const double phase = double(m_rng() % 628) * 0.01;
        const double z = m_launched == 0 ? 13.0 : 26.0;
        m_riders.push_back({ { kEdge * std::sin(phase), z }, 0, phase });
        ++m_launched;
    }
}

void CanopyField::advance(double seconds, Input input)
{
    advanceFixed(m_carry, seconds, 1.0 / 120, [&](double dt) {
        if (!over())
            step(dt, input);
    });
}

void CanopyField::step(double dt, Input input)
{
    m_throttle = std::clamp(m_throttle + input.throttle * dt * 2, -1.0, 1.0);
    m_x = std::clamp(m_x + input.steer * kSteer * dt, -kEdge, kEdge);
    const double travel = speed() * dt;
    m_distance += travel;
    m_safety = std::max(0.0, m_safety - dt);
    for (Row& row : m_rows)
        row.z -= travel;
    if (m_rows.front().z <= 0) {
        const Row& row = m_rows.front();
        for (int lane = -1; lane <= 1; ++lane) {
            if (lane != row.gap && std::abs(m_x - row.plantX(lane)) < kPlantRadius && m_safety == 0) {
                --m_lives;
                m_safety = 2.5;
            }
        }
        m_rows.erase(m_rows.begin());
        layRows();
        if (over())
            return;
    }

    m_reload -= dt;
    if (input.fire && m_reload <= 0) {
        m_bolts.push_back({ m_x, 0.0 });
        m_reload = 0.21;
    }
    for (Position& bolt : m_bolts)
        bolt.z += kBoltSpeed * dt;
    for (Rider& rider : m_riders) {
        const double before = rider.z;
        rider.age += dt;
        rider.x = kEdge * std::sin(rider.phase + rider.age * 1.45);
        // Close on the leader, then watch it pull away for the last seconds.
        const double lead = &rider == &m_riders.front() ? 11.0 : 19.0;
        rider.z += (lead + 14.0 * std::max(0.0, rider.age - 7.0) - rider.z) * dt;
        for (auto it = m_bolts.begin(); it != m_bolts.end(); ++it) {
            if (it->z - kBoltSpeed * dt < before && it->z >= rider.z && std::abs(it->x - rider.x) < kRiderRadius) {
                m_hits.push_back(rider);
                m_bolts.erase(it);
                m_score += kPoints;
                ++m_shot;
                rider.age = kEscape;
                break;
            }
        }
    }
    std::erase_if(m_riders, [](const Rider& rider) { return rider.age >= kEscape; });
    std::erase_if(m_bolts, [](const Position& bolt) { return bolt.z > kSight; });
    if (m_riders.empty() && m_launched == kRiders) {
        m_score += kBonus * m_shot;
        ++m_wave;
        m_launched = m_shot = 0;
    }
    launchRiders();
}

std::vector<CanopyField::Position> CanopyField::takeHits()
{
    return std::exchange(m_hits, {});
}
