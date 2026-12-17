#include "cards/solitairerecord.h"

#include <QSettings>

#include <algorithm>
#include <utility>

namespace {
constexpr const char* kPlayed = "stats_played"; // untranslated: settings key
constexpr const char* kWon = "stats_won"; // untranslated: settings key
constexpr const char* kStreak = "stats_streak"; // untranslated: settings key
// 1 while a counted deal is neither won nor given up, so a deal left open
// when the app closed, and never taken up again, still breaks the run.
constexpr const char* kOpen = "stats_open"; // untranslated: settings key
constexpr const char* kBestStreak = "best_streak"; // untranslated: settings key
constexpr const char* kBestSeconds = "best_seconds"; // untranslated: settings key
}

SolitaireRecord::SolitaireRecord(const QString& group, GameClock::TimeSource now)
    : m_group(group)
    , m_clock(std::move(now))
{
}

void SolitaireRecord::setVariant(const QString& variant)
{
    m_variant = variant;
}

QString SolitaireRecord::key(const char* leaf) const
{
    return m_group + QLatin1Char('/') + QLatin1String(leaf) + m_variant;
}

int SolitaireRecord::read(const char* leaf, int fallback) const
{
    bool ok = false;
    const int value = QSettings().value(key(leaf), fallback).toInt(&ok);
    return ok ? value : fallback;
}

void SolitaireRecord::write(const char* leaf, int value) const
{
    QSettings().setValue(key(leaf), value);
}

SolitaireRecord::Stats SolitaireRecord::stats() const
{
    Stats s;
    s.played = std::max(0, read(kPlayed));
    s.won = std::clamp(read(kWon), 0, s.played);
    s.streak = std::max(0, read(kStreak));
    s.bestStreak = std::max(s.streak, read(kBestStreak));
    s.bestSeconds = read(kBestSeconds, -1);
    if (s.bestSeconds < 0)
        s.bestSeconds = -1;
    return s;
}

void SolitaireRecord::moved()
{
    if (m_counted)
        return;
    if (read(kOpen) != 0)
        write(kStreak, 0);
    write(kPlayed, read(kPlayed) + 1);
    write(kOpen, 1);
    m_counted = true;
    m_timed = true;
    m_finished = false;
    m_clock.start();
}

void SolitaireRecord::newDeal()
{
    if (m_counted && !m_finished) {
        write(kStreak, 0);
        write(kOpen, 0);
    }
    m_counted = false;
    m_timed = true;
    m_finished = false;
    m_clock.reset();
}

void SolitaireRecord::restored()
{
    // A save from before the statistics existed was never counted.
    if (read(kOpen) == 0) {
        write(kPlayed, read(kPlayed) + 1);
        write(kOpen, 1);
    }
    m_counted = true;
    m_timed = false;
    m_finished = false;
    m_clock.reset();
}

SolitaireRecord::Win SolitaireRecord::won()
{
    Win result;
    if (m_finished)
        return result;
    if (!m_counted)
        moved();
    m_finished = true;
    m_clock.stop();
    write(kWon, read(kWon) + 1);
    write(kOpen, 0);
    const int streak = read(kStreak) + 1;
    write(kStreak, streak);
    if (streak > read(kBestStreak)) {
        write(kBestStreak, streak);
        result.bestStreak = streak > 1;
    }
    if (m_timed && m_clock.started()) {
        result.seconds = int(m_clock.elapsedMs() / 1000);
        const int best = read(kBestSeconds, -1);
        if (best < 0 || result.seconds < best) {
            write(kBestSeconds, result.seconds);
            result.bestTime = true;
        }
    }
    return result;
}
