#include "rhythm.h"

#include "runner/seasons.h"

#include <algorithm>

namespace Rhythm {

namespace {
// The ladder. Easy: one obstacle, or two well apart. Middling: a steady
// three, a quick pair, long-short and short-long. Hard: three on the beat,
// a run of four, two quick pairs with a breath between.
constexpr std::array<Chunk, 11> kChunks { {
    { Tier::Easy, 1, { 0.0, 0.0, 0.0 }, false },
    { Tier::Easy, 2, { 0.7, 0.0, 0.0 }, true },
    { Tier::Easy, 2, { 0.55, 0.0, 0.0 }, false },
    { Tier::Middling, 3, { 0.4, 0.4, 0.0 }, true },
    { Tier::Middling, 2, { 0.12, 0.0, 0.0 }, true },
    { Tier::Middling, 3, { 0.65, 0.12, 0.0 }, false },
    { Tier::Middling, 3, { 0.12, 0.65, 0.0 }, false },
    { Tier::Hard, 3, { 0.0, 0.0, 0.0 }, true },
    { Tier::Hard, 4, { 0.08, 0.08, 0.08 }, false },
    { Tier::Hard, 4, { 0.0, 0.5, 0.0 }, true },
    { Tier::Hard, 3, { 0.05, 0.05, 0.0 }, false },
} };

double fraction(std::mt19937& rng)
{
    return double(rng()) / (double(std::mt19937::max()) + 1.0);
}
}

std::span<const Chunk> chunks()
{
    return kChunks;
}

int pick(double hardness, std::mt19937& rng)
{
    const double h = std::max(hardness, 0.0);
    // How likely each tier is: easy fades, the others grow from where they
    // begin, until at the ladder's top a hard chunk is the likeliest. Past it
    // (GHUB-0486) a hard chunk grows likelier still.
    const double easy = std::max(0.15, 1.0 - h);
    const double middling = h < kMiddlingFrom ? 0.0 : std::min(0.6, (h - kMiddlingFrom) * 1.5);
    const double hard = h < kHardFrom ? 0.0 : (h - kHardFrom) * 1.6;
    const double total = easy + middling + hard;
    const double roll = fraction(rng) * total;
    Tier tier = Tier::Hard;
    if (roll < easy)
        tier = Tier::Easy;
    else if (roll < easy + middling)
        tier = Tier::Middling;
    // One of that tier's chunks, evenly.
    int first = -1;
    int count = 0;
    for (int i = 0; i < int(kChunks.size()); ++i) {
        if (kChunks[size_t(i)].tier != tier)
            continue;
        if (first < 0)
            first = i;
        ++count;
    }
    return first + int(rng() % unsigned(count));
}

int pickAt(double hardness, std::mt19937& rng, double metres, double longestBase, double spread)
{
    const int pattern = pick(hardness, rng);
    const Chunk& chunk = kChunks[size_t(pattern)];
    const auto start = Biomes::at(metres);
    if (chunk.same || start.stretch < Biomes::kLooks) {
        double last = metres;
        for (int i = 0; i < chunk.count - 1; ++i)
            last += longestBase + chunk.beats[size_t(i)] * spread;
        if (start.stretch != Biomes::at(last).stretch)
            return 0;
    }
    return pattern;
}

} // namespace Rhythm
