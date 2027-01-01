#pragma once

#include <algorithm>
#include <cmath>

namespace Biomes {

enum class Look { Jungle, Autumn, Winter, Dry };
inline constexpr int kLooks = 4;

// Metres of each stretch, and of the change from one to the next.
inline constexpr double kMetresEach = 400.0;
inline constexpr double kChangeMetres = 30.0;

// Where a point of the run is: in `from`, `blend` (0 to 1) of the way into
// `to`. Outside a change, `to` is `from` and `blend` is 0.
struct Place {
    long long stretch = 0;   // zero in the opening jungle, kLooks on its first return
    Look from = Look::Jungle;
    Look to = Look::Jungle;
    double blend = 0.0;
    // The look that has the most of the picture.
    Look main() const { return blend < 0.5 ? from : to; }
};

// The run starts this far into the first stretch, so a change (centred on
// each multiple of kMetresEach, kChangeMetres wide) falls between the
// hundred-metre milestone banners (kMilestoneMetres in the two courses)
// rather than on one.
inline constexpr double kOffset = 50.0;

inline Place at(double metres)
{
    const double m = std::max(0.0, metres) + kOffset;
    const auto stretch = (long long)std::floor(m / kMetresEach);
    const double into = m - double(stretch) * kMetresEach;
    const auto lookOf = [](long long index) { return Look(index % kLooks); };
    Place p;
    p.stretch = stretch;
    p.from = lookOf(stretch);
    p.to = p.from;
    if (into < kChangeMetres / 2.0 && stretch > 0) {
        p.from = lookOf(stretch - 1);
        p.blend = 0.5 + into / kChangeMetres;
    } else if (into > kMetresEach - kChangeMetres / 2.0) {
        p.to = lookOf(stretch + 1);
        p.blend = (into - (kMetresEach - kChangeMetres / 2.0)) / kChangeMetres;
    }
    return p;
}

} // namespace Biomes
