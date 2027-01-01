#pragma once

#include <array>
#include <cstddef>
#include <random>

// The pick-ups both runners lay on the course (GHUB-0419), what each one does
// and how long it lasts, and the score multiplier (GHUB-0420). The rules
// only, shared by RunnerCourse and LaneCourse, which decide where a pick-up
// is laid, when it is taken, and what counts as a near miss.
class RunPerks
{
public:
    // Every knock, even a shield's, brings the guardian a step closer.
    // Each uninterrupted quiet interval buys back one step.
    static constexpr double kGuardianCalmSeconds = 12.0;
    static constexpr int kGuardianCatch = 3;
    int guardianStep() const { return caught() ? kGuardianCatch - 1 : m_guardianStep; }
    bool caught() const { return m_guardianStep == kGuardianCatch; }

    static constexpr double kHeartPosition = 0.75; // fraction along the ledge
    static constexpr double kHeartGapMetres = 1500.0;
    static constexpr int kHeartCoins = 3; // at full health
    // Called for the last ledge of a high route or a single upper ledge.
    bool layHeart(double metres, bool highRoute, std::mt19937& rng);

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

    // The multiplier starts at one. Every kChainCoins coins taken in a row,
    // and every near miss, raise it by one, up to kMaxMultiplier at base one. A coin
    // passed by breaks the row but keeps the multiplier; a knock with no
    // shield up puts it back to the base.
    static constexpr int kMaxMultiplier = 5;
    static constexpr int kChainCoins = 10;
    // A near miss pays this, times the multiplier, before it rises.
    static constexpr int kNearMissPoints = 10;

    void reset();
    // Starts `power`, or starts it afresh.
    void grant(Power power);
    // Runs every timer down by `dt`. Returns the powers that ran out, one
    // bit each, bit 0 for Shield.
    unsigned advance(double dt);
    // Seconds `power` has left; 0 when it is not on.
    double left(Power power) const { return m_left[std::size_t(power)]; }
    bool active(Power power) const { return left(power) > 0.0; }
    // A knock the runner took. True when a shield was up: it takes the knock
    // and is gone, the course charges no heart and the multiplier stays.
    // False otherwise, and the multiplier goes back to the base.
    bool absorbKnock();

    // Each completed set of goals lifts the base, keeping the earned bonus.
    void raiseBase() { ++m_base; }
    int base() const { return m_base; }
    int multiplier() const { return m_base + m_bonus; }
    // Coins taken since the row was last broken.
    int chain() const { return m_chain; }
    // A coin taken, worth `base`: returns what it pays, times the
    // multiplier and twice over under a Double. `rose` says whether the
    // multiplier went up after it.
    int coin(int base, bool& rose);
    // A coin passed by: the row is broken.
    void coinMissed() { m_chain = 0; }
    // A near miss: returns what it pays, as coin() does, and raises the
    // multiplier. `rose` is false only at the top.
    int nearMiss(bool& rose);

private:
    // Points times the multiplier, and doubled under a Double.
    int pays(int base) const;
    // Up one, to the top. Returns whether it moved.
    bool raise();

    std::array<double, kPowers> m_left {};
    int m_base = 1;
    int m_bonus = 0;
    int m_chain = 0;
    int m_guardianStep = 0;
    double m_calm = 0.0;
    double m_nextHeartMetres = 0.0;
};
