#pragma once

#include "dealseed.h"

#include <array>
#include <random>
#include <vector>

// Positions are metres across the forest and metres ahead of the bike.
class CanopyField
{
public:
    static constexpr int kLives = 3;
    static constexpr int kFastestWave = 7;
    static constexpr int kDensestWave = 17;
    static constexpr int kPoints = 100;
    static constexpr int kBonus = 50;
    static constexpr int kRiders = 2;
    static constexpr int kEscape = 25; // seconds
    static constexpr double kEdge = 14.0;
    static constexpr double kTopSpeed = 30.0;
    static constexpr double kSight = 72.0;

    struct Input {
        int steer = 0;
        int throttle = 0;
        bool fire = false;
    };
    struct Position {
        double x;
        double z;
    };
    struct Rider : Position {
        double age;
        double phase;
        double sprintStart;
        double previousZ;
    };
    enum class Kind { Pine, Oak, Birch };
    struct Tree : Position {
        double radius;
        Kind kind;
    };

    CanopyField();
    void advance(double seconds, Input input);
    Input pilot() const;
    std::vector<Position> takeHits();

    int lives() const { return m_lives; }
    int score() const { return m_score; }
    int caught() const { return m_shot; }
    int wave() const { return m_wave; }
    bool isNight() const { return m_wave % 2 == 0; }
    double sight() const { return isNight() ? 42.0 : kSight; }
    bool over() const { return m_lives == 0; }
    double x() const { return m_x; }
    double distance() const { return m_distance; }
    double safety() const { return m_safety; }
    double speed() const;
    double density() const; // trees per metre of forward travel
    const Rider& nearest() const; // closest free fugitive, even beyond sight
    const auto& trees() const { return m_trees; }
    const auto& riders() const { return m_riders; }
    const auto& bolts() const { return m_bolts; }

    void placeTreeForTest(double x, double z) { m_trees.push_back({ { x, z }, 0.5, Kind::Oak }); }

private:
    double randomUnit();
    double nextWaypoint(double from);
    double centre(double z) const;
    void extendForest();
    void launchRiders();
    void step(double dt, Input input);

    std::mt19937 m_rng { dealSeed() };
    static constexpr double kSegment = 30;
    static constexpr double kSprintLead = kSight + 16;
    std::array<double, int(kSprintLead / kSegment) + 3> m_waypoints {};
    double m_progress = 0;
    double m_nextTree = 4;
    std::vector<Tree> m_trees;
    std::vector<Rider> m_riders;
    std::vector<Position> m_bolts;
    std::vector<Position> m_hits;
    int m_lives = kLives;
    int m_score = 0;
    int m_wave = 1;
    int m_shot = 0;
    int m_waveSteps = 0;
    double m_distance = 0.0;
    double m_x = 0.0;
    double m_velocity = 0.0;
    double m_throttle = 0.0;
    double m_safety = 0.0;
    double m_reload = 0.0;
    double m_carry = 0.0;
};
