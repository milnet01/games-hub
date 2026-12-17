#pragma once

// How lively the games' effects are, for the whole collection (GHUB-0418):
// the screen shake, flashes and bursts of particles a game plays over what
// happened. Off, Gentle or Full; Full is each game's own look.
//
// A game keeps its full-strength figures and passes each one through here as
// it uses it, so one setting reaches every game and a change shows on the next
// frame. Off keeps a fainter flash: the shake and the burst it stills carried
// the news that something happened, and the flash still says so without
// moving anything.
namespace effects {

// In the order the Preferences list shows them; stored by name, not number.
enum class Level { Off, Gentle, Full };

// The player's choice, read from the settings once. Full until they pick
// another, so a new install looks as it always has.
Level level();
// Stores the choice; every game follows it from its next frame.
void setLevel(Level chosen);

// A shake of `amount` pixels, cut to what the setting allows. Zero when Off.
double shake(double amount);
// A flash at `strength` (0 to 1), softened by the setting but never put out.
double flash(double strength);
// A movement the picture makes to carry what happened, `amount` at full
// strength: a squash, a lean, a freeze on a hit, speed streaks
// (GHUB-0422). Zero when Off, half when Gentle.
double motion(double amount);
// How many of a burst's `count` particles to throw. Zero when Off; Gentle
// halves it but keeps at least one, so no burst vanishes.
int particles(int count);

} // namespace effects
