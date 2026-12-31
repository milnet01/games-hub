#include "runner/pacing.h"

#include <algorithm>
#include <cmath>

namespace Pacing {

double rise(double metres, double from, double top)
{
    const double ladder = std::clamp((metres - from) / (top - from), 0.0, 1.0);
    return ladder + std::sqrt(std::max(0.0, metres - top) / kLateMetres);
}

bool breather(double metres, double from)
{
    if (metres < from)
        return false;
    return std::fmod(metres - from, kWaveMetres) >= kWaveMetres - kBreatherMetres;
}

double hardness(double metres, double from, double top)
{
    const double h = rise(metres, from, top);
    return breather(metres, from) ? std::min(h * kBreatherShare, kBreatherMost) : h;
}

double restShare(double hardness)
{
    return 0.5 + 0.5 * spreadShare(hardness);
}

double paceAfter(double pace, double seconds, double cruise, double cap, double gain, double lateGain)
{
    double v = pace;
    if (v < cruise) {
        v += gain * seconds;
        // A rise that crosses the cruise goes on past it at the smaller gain.
        if (v > cruise)
            v = cruise + (v - cruise) / gain * lateGain;
    } else {
        v += lateGain * seconds;
    }
    return std::min(cap, v);
}

double widening(double hardness)
{
    return std::clamp(hardness - 1.0, 0.0, 1.0);
}

double duckAfterShare(double hardness)
{
    return kDuckAfterMost * widening(hardness);
}

double spreadShare(double hardness)
{
    return hardness <= 1.0 ? 1.0 : 1.0 / (1.0 + kSqueeze * (hardness - 1.0));
}

} // namespace Pacing
