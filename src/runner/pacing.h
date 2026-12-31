#pragma once

// How hard a runner's course is laid as a run goes on (GHUB-0486), for both
// runners. The hardness climbs a ladder from 0 to 1, then goes on rising for
// the whole run, ever more slowly, so a long run never levels off. On top of
// that it comes in waves: the end of each wave is a breather, laid at a share
// of the hardness, before the next wave climbs again.
//
// A hardness above 1 asks only for more hard chunks (Rhythm::pick), less
// random room between obstacles (spreadShare()) and shorter rests after a
// hard chunk (restShare()). The shortest fair gap never shrinks with it, so pilot()
// stays the proof that every course is fair.
namespace Pacing {

// Each wave is this long, counted from where the ladder starts; its last
// kBreatherMetres are a breather.
constexpr double kWaveMetres = 400.0;
constexpr double kBreatherMetres = 80.0;
// A breather is laid at this share of the hardness, and never harder than
// kBreatherMost, so far into a run it is still below the ladder's top.
constexpr double kBreatherShare = 0.4;
constexpr double kBreatherMost = 0.6;
// How fast the random room shrinks past the ladder's top: spreadShare() is
// 1 / (1 + kSqueeze x the hardness past 1).
constexpr double kSqueeze = 1.5;
// Past the ladder's top the hardness rises by the square root of the metres
// past it, over this many.
constexpr double kLateMetres = 1500.0;

// 0 before `from`, rising evenly to 1 at `top`, then on and on, ever more
// slowly. Breathers left out.
double rise(double metres, double from, double top);
// Whether `metres` lies in a breather.
bool breather(double metres, double from);
// rise(), with the breathers in.
double hardness(double metres, double from, double top);
// The share of Rhythm::kRestSeconds left after a hard chunk: all of it up to
// 1, then less as the hardness rises, never under half.
double restShare(double hardness);
// A runner's pace `seconds` on from `pace`: rising by `gain` a second up to
// `cruise`, by the smaller `lateGain` past it, and never past `cap`.
double paceAfter(double pace, double seconds, double cruise, double cap, double gain, double lateGain);
// The share of a course's random spread left at a hardness: all of it up to
// 1, then less and less as the hardness rises, never quite none.
double spreadShare(double hardness);

} // namespace Pacing
