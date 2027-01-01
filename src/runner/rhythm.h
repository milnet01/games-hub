#pragma once

#include <array>
#include <random>
#include <span>

// Obstacles come in short patterns a player can learn (GHUB-0423): rhythm
// first, obstacles second, after Smith, Treanor, Whitehead and Mateas,
// "Rhythm-Based Level Generation for 2D Platformers" (FDG 2009). A chunk is
// a few obstacles and the beats between them; the course then fills each
// beat with an obstacle. Chunks come on a ladder from easy to hard, chosen by
// how hard the course is at that point, and a hard chunk is followed by a
// rest.
//
// The rules only, shared by RunnerCourse and LaneCourse. A beat never asks
// for less than the shortest gap each course already calls fair; it says
// how much of the course's own spread the gap adds, from 0 (the shortest
// fair gap) to 1 (the longest), so pilot() stays the proof of fairness.
namespace Rhythm {

enum class Tier { Easy, Middling, Hard };

struct Chunk {
    Tier tier = Tier::Easy;
    // How many obstacles (in Lanes, rows) it lays: 1 to kMostInChunk.
    int count = 1;
    // After each but the last: the share of the spread the gap adds.
    std::array<double, 3> beats {};
    // Every obstacle the same as the first: the same kind, and in Lanes the
    // same lanes, so the pattern is one thing to learn.
    bool same = false;
};

inline constexpr int kMostInChunk = 4;
// After a hard chunk, the next one comes up to this many seconds later still:
// a rest, which the course fills with coins. Past a ladder's top the rest is
// shorter (Pacing::restShare).
inline constexpr double kRestSeconds = 0.9;

// Every chunk, easiest first.
std::span<const Chunk> chunks();

// Picks a chunk for a stretch `hardness` hard (0 up, 1 at a ladder's top).
// At 0 only easy chunks come; middling ones join from kMiddlingFrom, hard
// ones from kHardFrom, each more often as the hardness rises, and past 1 hard
// ones grow likelier still. Draws from rng()
// directly, so one seed picks the same on every compiler.
inline constexpr double kMiddlingFrom = 0.15;
inline constexpr double kHardFrom = 0.45;
int pick(double hardness, std::mt19937& rng);

// Keep a repeated kind in its season, and leave a fresh chunk for the
// first lesson at a change of season. Both bounds are in metres.
int pickAt(double hardness, std::mt19937& rng, double metres, double longestBase, double spread);

} // namespace Rhythm
