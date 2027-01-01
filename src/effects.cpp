#include "effects.h"

#include "preferencewrite.h"

namespace effects {

namespace {
// Beside display/legibility: an app-wide display choice, not one game's.
QString settingsKey() { return QStringLiteral("display/effects"); } // untranslated: settings key

// Stored as words, so a reordered enum cannot change what a player chose.
QString nameOf(Level l)
{
    switch (l) {
    case Level::Off:
        return QStringLiteral("off"); // untranslated: settings value
    case Level::Gentle:
        return QStringLiteral("gentle"); // untranslated: settings value
    case Level::Full:
        break;
    }
    return QStringLiteral("full"); // untranslated: settings value
}

Level& current()
{
    static Level chosen = [] {
        const QString stored = QSettings().value(settingsKey()).toString();
        for (const Level l : { Level::Off, Level::Gentle })
            if (stored == nameOf(l))
                return l;
        return Level::Full;
    }();
    return chosen;
}
} // namespace

Level level()
{
    return current();
}

void setLevel(Level chosen)
{
    current() = chosen;
    PreferenceWrite::save(settingsKey(), nameOf(chosen));
}

// Gentle's share of each game's own figure. A third of a shake is a nudge
// rather than a jolt; a flash keeps more, being the cue that stays when Off.
constexpr double kGentleShake = 0.35;
constexpr double kGentleFlash = 0.6;
// Off's flash: faint enough to be calm, strong enough to see that a hit
// landed, which is what the shake and the burst said before.
constexpr double kOffFlash = 0.35;

double shake(double amount)
{
    switch (current()) {
    case Level::Off:
        return 0.0;
    case Level::Gentle:
        return amount * kGentleShake;
    case Level::Full:
        break;
    }
    return amount;
}

double flash(double strength)
{
    switch (current()) {
    case Level::Off:
        return strength * kOffFlash;
    case Level::Gentle:
        return strength * kGentleFlash;
    case Level::Full:
        break;
    }
    return strength;
}

// Gentle's share of a movement: enough to feel, half of Full.
constexpr double kGentleMotion = 0.5;

double motion(double amount)
{
    switch (current()) {
    case Level::Off:
        return 0.0;
    case Level::Gentle:
        return amount * kGentleMotion;
    case Level::Full:
        break;
    }
    return amount;
}

int particles(int count)
{
    switch (current()) {
    case Level::Off:
        return 0;
    case Level::Gentle:
        return (count + 1) / 2; // rounded up, so a burst of one survives
    case Level::Full:
        break;
    }
    return count;
}

} // namespace effects
