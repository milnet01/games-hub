#include "rungoals.h"

#include <algorithm>

void RunGoals::pick(int level, std::mt19937& rng)
{
    m_level = level;
    m_start = {};
    draw(rng, true);
}

void RunGoals::draw(std::mt19937& rng, bool includeMultiplier)
{
    // Three different kinds: the first of a shuffle of the eligible kinds, drawn
    // by hand (see shuffleCards) so every compiler picks the same.
    std::array<Kind, kKinds> kinds {};
    int count = 0;
    for (int i = 0; i < kKinds; ++i)
        if (includeMultiplier || Kind(i) != Kind::Multiplier)
            kinds[size_t(count++)] = Kind(i);
    for (int i = count - 1; i > 0; --i)
        std::swap(kinds[size_t(i)], kinds[size_t(rng() % unsigned(i + 1))]);
    for (int i = 0; i < kGoals; ++i) {
        Goal g;
        g.kind = kinds[size_t(i)];
        g.target = target(g.kind, m_level);
        m_goals[size_t(i)] = g;
    }
}

bool RunGoals::renew(const Tally& tally, std::mt19937& rng)
{
    if (metCount() != kGoals)
        return false;
    m_start = tally;
    draw(rng, false);
    return true;
}

unsigned RunGoals::update(const Tally& tally)
{
    unsigned metNow = 0;
    for (int i = 0; i < kGoals; ++i) {
        Goal& g = m_goals[size_t(i)];
        int done = 0;
        switch (g.kind) {
        case Kind::Coins: done = tally.coins - m_start.coins; break;
        case Kind::Metres: done = tally.metres - m_start.metres; break;
        case Kind::NearMisses: done = tally.nearMisses - m_start.nearMisses; break;
        case Kind::Pickups: done = tally.pickups - m_start.pickups; break;
        case Kind::Multiplier: done = tally.multiplier; break;
        case Kind::Jumps: done = tally.jumps - m_start.jumps; break;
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
    // Reachable even at the starting base.
    case Kind::Multiplier: return std::min(5, 2 + l / 3);
    case Kind::Jumps: return 15 + 5 * l;
    }
    return 1;
}

int RunGoals::levelFor(int goalsMet)
{
    return std::clamp(goalsMet / kMetPerLevel, 0, kTopLevel);
}
