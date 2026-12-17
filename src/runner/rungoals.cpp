#include "rungoals.h"

#include <algorithm>

void RunGoals::pick(int level, std::mt19937& rng)
{
    // Three different kinds: the first of a shuffle of all of them, drawn
    // by hand (see shuffleCards) so every compiler picks the same.
    std::array<int, kKinds> kinds {};
    for (int i = 0; i < kKinds; ++i)
        kinds[size_t(i)] = i;
    for (int i = kKinds - 1; i > 0; --i)
        std::swap(kinds[size_t(i)], kinds[size_t(rng() % unsigned(i + 1))]);
    for (int i = 0; i < kGoals; ++i) {
        Goal g;
        g.kind = Kind(kinds[size_t(i)]);
        g.target = target(g.kind, level);
        m_goals[size_t(i)] = g;
    }
}

unsigned RunGoals::update(const Tally& tally)
{
    unsigned metNow = 0;
    for (int i = 0; i < kGoals; ++i) {
        Goal& g = m_goals[size_t(i)];
        int done = 0;
        switch (g.kind) {
        case Kind::Coins: done = tally.coins; break;
        case Kind::Metres: done = tally.metres; break;
        case Kind::NearMisses: done = tally.nearMisses; break;
        case Kind::Pickups: done = tally.pickups; break;
        case Kind::Multiplier: done = tally.multiplier; break;
        case Kind::Jumps: done = tally.jumps; break;
        }
        g.progress = std::max(g.progress, std::min(done, g.target));
        if (!g.met && g.progress >= g.target) {
            g.met = true;
            metNow |= 1U << unsigned(i);
        }
    }
    return metNow;
}

int RunGoals::metCount() const
{
    return int(std::count_if(m_goals.begin(), m_goals.end(), [](const Goal& g) { return g.met; }));
}

int RunGoals::target(Kind kind, int level)
{
    const int l = std::clamp(level, 0, kTopLevel);
    switch (kind) {
    case Kind::Coins: return 20 + 10 * l;
    case Kind::Metres: return 300 + 150 * l;
    case Kind::NearMisses: return 2 + l;
    case Kind::Pickups: return 1 + l / 3;
    // The multiplier tops out at RunPerks::kMaxMultiplier, five.
    case Kind::Multiplier: return std::min(5, 2 + l / 3);
    case Kind::Jumps: return 15 + 5 * l;
    }
    return 1;
}

int RunGoals::levelFor(int goalsMet)
{
    return std::clamp(goalsMet / kMetPerLevel, 0, kTopLevel);
}
