#pragma once

#include <array>
#include <random>

// Three goals at a time, for both runners (GHUB-0421): small things a run can do,
// such as collecting so many coins or making so many near misses. Each run
// picks three of different kinds afresh. Goals grow with the level, which
// rises with every kMetPerLevel goals met over all runs; the view keeps that
// count in the settings, so the progress lasts from one run to the next.
//
// The rules only: what a goal asks, how big it is at a level, and when it is
// met. The course counts what the run has done (RunGoals::Tally); the view
// says it in words and keeps the count.
class RunGoals
{
public:
    enum class Kind { Coins, Metres, NearMisses, Pickups, Multiplier, Jumps };
    static constexpr int kKinds = 6;
    static constexpr int kGoals = 3;
    // Every this many goals met raise the level by one, up to kTopLevel.
    static constexpr int kMetPerLevel = 3;
    static constexpr int kTopLevel = 10;

    struct Goal {
        Kind kind = Kind::Coins;
        int target = 1;
        // How far the run has come towards it, never past the target.
        int progress = 0;
        bool met = false;
    };

    // What a run has done so far, as its course counts it.
    struct Tally {
        int coins = 0;
        int metres = 0;
        int nearMisses = 0;
        int pickups = 0;
        // The highest the score multiplier has been this run.
        int multiplier = 1;
        int jumps = 0;
    };

    // Picks three goals of different kinds afresh, sized for `level`. Draws
    // from rng() directly, so one seed picks the same goals on every compiler.
    void pick(int level, std::mt19937& rng);
    // Brings each goal's progress up to `tally`. Returns the goals this call
    // met, one bit each, bit 0 for the first; a goal is met only once.
    unsigned update(const Tally& tally);
    // Once all three are met, start a fresh set at this run's level. Only
    // the first set can ask for the multiplier, since its peak lasts all run.
    bool renew(const Tally& tally, std::mt19937& rng);

    const std::array<Goal, kGoals>& goals() const { return m_goals; }
    int metCount() const;

    // How big a goal of `kind` is at `level`; the level is clamped to 0..kTopLevel.
    static int target(Kind kind, int level);
    // The level reached once `goalsMet` goals have been met over all runs.
    static int levelFor(int goalsMet);

    // Test seam: sets the goals outright.
    void setForTest(const std::array<Goal, kGoals>& goals) { m_goals = goals; }

private:
    void draw(std::mt19937& rng, bool includeMultiplier);

    int m_level = 0;
    Tally m_start;
    std::array<Goal, kGoals> m_goals {};
};

// The tally of a RunnerCourse or a LaneCourse, which count alike.
template <typename Course>
RunGoals::Tally tallyOf(const Course& course)
{
    return { course.coinsTaken(), course.metres(), course.nearMisses(),
             course.pickupsTaken(), course.topMultiplier(), course.jumps() };
}
