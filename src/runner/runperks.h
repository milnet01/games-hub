#pragma once

#include <array>
#include <cstddef>

// The pick-ups both runners lay on the course (GHUB-0419): what each one does
// and how long it lasts. The rules only, shared by RunnerCourse and
// LaneCourse, which decide where one is laid and when it is taken.
class RunPerks
{
public:
    // Shield: the next knock costs no heart. Magnet: coins near the runner
    // fly to it. Double: every coin pays twice; the metres count once.
    enum class Power { Shield, Magnet, Double };
    static constexpr int kPowers = 3;
    // How long each lasts once taken, in seconds, by Power. Taking one again
    // starts it afresh rather than adding to it.
    static constexpr std::array<double, kPowers> kSeconds { 15.0, 10.0, 10.0 };
    // The last stretch of a power, when the view warns that it is ending.
    static constexpr double kWarnSeconds = 2.5;
    // A coin a magnet has caught reaches the runner this long after.
    static constexpr double kPullSeconds = 0.3;

    void reset() { m_left = {}; }
    // Starts `power`, or starts it afresh.
    void grant(Power power);
    // Runs every timer down by `dt`. Returns the powers that ran out, one
    // bit each, bit 0 for Shield.
    unsigned advance(double dt);
    // Seconds `power` has left; 0 when it is not on.
    double left(Power power) const { return m_left[std::size_t(power)]; }
    bool active(Power power) const { return left(power) > 0.0; }
    // A knock the runner took. True when a shield was up: it takes the knock
    // and is gone, and the course charges no heart.
    bool absorbKnock();

private:
    std::array<double, kPowers> m_left {};
};
