#include "runperks.h"

#include <algorithm>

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
    if (!active(Power::Shield))
        return false;
    m_left[std::size_t(Power::Shield)] = 0.0;
    return true;
}
