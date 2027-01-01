#include "runperks.h"

#include "fixedstep.h"

#include <algorithm>

void RunPerks::reset()
{
    m_left = {};
    m_base = 1;
    m_bonus = 0;
    m_chain = 0;
    m_guardianStep = 0;
    m_calm = 0.0;
    m_nextHeartMetres = 0.0;
}

bool RunPerks::layHeart(double metres, bool highRoute, std::mt19937& rng)
{
    // Once due, always take a high route, but only one single shelf in three.
    if (metres < m_nextHeartMetres || (!highRoute && rng() % 3 != 0))
        return false;
    m_nextHeartMetres = metres + kHeartGapMetres;
    return true;
}

void RunPerks::grant(Power power)
{
    m_left[std::size_t(power)] = kSeconds[std::size_t(power)];
}

unsigned RunPerks::advance(double dt)
{
    if (m_guardianStep > 0 && !caught())
        advanceFixed(m_calm, dt, kGuardianCalmSeconds, [this](double) {
            m_guardianStep = std::max(0, m_guardianStep - 1);
        });
    unsigned ended = 0;
    for (std::size_t i = 0; i < m_left.size(); ++i) {
        if (m_left[i] <= 0.0)
            continue;
        m_left[i] = std::max(0.0, m_left[i] - dt);
        if (m_left[i] == 0.0)
            ended |= 1U << i;
    }
    return ended;
}

bool RunPerks::absorbKnock()
{
    ++m_guardianStep;
    m_calm = 0.0;
    if (!active(Power::Shield)) {
        m_bonus = 0;
        m_chain = 0;
        return false;
    }
    m_left[std::size_t(Power::Shield)] = 0.0;
    return true;
}

int RunPerks::pays(int base) const
{
    return base * multiplier() * (active(Power::Double) ? 2 : 1);
}

bool RunPerks::raise()
{
    if (m_bonus >= kMaxMultiplier - 1)
        return false;
    ++m_bonus;
    return true;
}

int RunPerks::coin(int base, bool& rose)
{
    const int points = pays(base);
    ++m_chain;
    rose = m_chain % kChainCoins == 0 && raise();
    return points;
}

int RunPerks::nearMiss(bool& rose)
{
    const int points = kNearMissPoints * multiplier();
    rose = raise();
    return points;
}
