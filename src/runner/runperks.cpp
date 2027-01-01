#include "runperks.h"

#include <algorithm>

void RunPerks::reset()
{
    m_left = {};
    m_base = 1;
    m_bonus = 0;
    m_chain = 0;
}

void RunPerks::grant(Power power)
{
    m_left[std::size_t(power)] = kSeconds[std::size_t(power)];
}

unsigned RunPerks::advance(double dt)
{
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
    const int points = pays(kNearMissPoints);
    rose = raise();
    return points;
}
