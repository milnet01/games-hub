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
// A high route has three landings. Run briefly on each before jumping
// again or stepping off the last. The jump key can be buffered on approach.
constexpr double kRouteRunSeconds = 0.10;
constexpr double kRouteLandingSeconds = 0.18;
constexpr double kRouteExitSeconds = 0.12;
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

// Late in a run (GHUB-0491) the jumps ask for timing. A ditch widens from
// about half a jump at the ladder's top to kWidestShare of one at a hardness
// of 2, never more, so a jump timed well always clears it.
constexpr double kWidestShare = 0.68;
// And a chunk that ends on a jump may end on a duck straight after it: a
// lintel kDuckAfterLanding seconds past where a jump timed over the middle
// of the obstacle lands: a duck held from the landing, or begun in the air
// after a late jump. None up the ladder; at a hardness of 2 and past it,
// kDuckAfterMost of such chunks.
constexpr double kDuckAfterLanding = 0.3;
constexpr double kDuckAfterMost = 0.35;

// How far a ditch has widened towards kWidestShare at a hardness: 0 up to 1,
// rising evenly to 1 at 2.
double widening(double hardness);
// How likely a chunk ending on a jump is to end on a duck too.
double duckAfterShare(double hardness);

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
