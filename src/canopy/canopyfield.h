#pragma once

#include "dealseed.h"

#include <array>
#include <random>
#include <vector>

// Positions are metres across the course and metres ahead of the bike.
// The bike follows the bends. Steering changes its offset from the centre.
class CanopyField
{
public:
    static constexpr int kLives = 3;
    static constexpr int kFastestWave = 7;
    static constexpr int kPoints = 100;
    static constexpr int kBonus = 50;
    static constexpr int kRiders = 5;
    static constexpr double kEdge = 3.0;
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
    };
    enum class Plant { Stalk, Trunk, Pod };
    struct Row {
        double z;
        int gap; // -1, 0 or 1, in steps of kEdge
        std::array<Plant, 2> plants;

        // Stagger the plants towards the opening. Otherwise the line
        // halfway between two columns is safe for the entire run.
        double plantX(int column) const { return column * kEdge + gap * 0.72; }
    };

    CanopyField();
    void advance(double seconds, Input input);
    Input pilot() const;
    std::vector<Position> takeHits();

    int lives() const { return m_lives; }
    int score() const { return m_score; }
    int wave() const { return m_wave; }
    bool over() const { return m_lives == 0; }
    double x() const { return m_x; }
    double distance() const { return m_distance; }
    double safety() const { return m_safety; }
    double speed() const;
    double spacing() const;
    const auto& rows() const { return m_rows; }
    const auto& riders() const { return m_riders; }
    const auto& bolts() const { return m_bolts; }

private:
    void layRows();
    void launchRiders();
    void step(double dt, Input input);

    std::mt19937 m_rng { dealSeed() };
    std::vector<Row> m_rows;
    std::vector<Rider> m_riders;
    std::vector<Position> m_bolts;
    std::vector<Position> m_hits;
    int m_lives = kLives;
    int m_score = 0;
    int m_wave = 1;
    int m_shot = 0;
    int m_launched = 0;
    double m_distance = 0.0;
    double m_x = 0.0;
    double m_throttle = 0.0;
    double m_safety = 0.0;
    double m_reload = 0.0;
    double m_carry = 0.0;
};
