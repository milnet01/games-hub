#include "scores.h"

#include <QSettings>

#include <iterator>

namespace {
// One settings object for the process. QSettings resolves its file from the
// application and organisation names set in main(), so the test binary — which
// uses a different application name — never touches real scores.
QSettings& settings()
{
    static QSettings store;
    return store;
}
}

Scores& Scores::instance()
{
    static Scores scores;
    return scores;
}

// Both of these used to clamp an unrecognised level onto the last name, which
// makes it SHARE that level's stored record -- so adding a fourth difficulty
// and forgetting to add its name here would have the new level quietly
// overwrite the third's best, with nothing to say so. An unknown level now gets
// a key of its own: wrong in name only, and unable to corrupt a real record.
QString Scores::reversiBest(int difficulty)
{
    static const char* names[] = {
        "easy",     // untranslated: settings key
        "medium",   // untranslated: settings key
        "hard",     // untranslated: settings key
    };
    constexpr int kCount = int(std::size(names));
    if (difficulty < 0 || difficulty >= kCount)
        return QStringLiteral("reversi/best_discs_level_%1").arg(difficulty); // untranslated: settings key
    return QStringLiteral("reversi/best_discs_%1") // untranslated: settings key
        .arg(QString::fromUtf8(names[difficulty]));
}

QString Scores::minesweeperBestTime(int level, bool noGuess)
{
    if (noGuess)
        return minesweeperBestTime(level) + QStringLiteral("_no_guess"); // untranslated: settings key
    static const char* names[] = {
        "beginner",     // untranslated: settings key
        "intermediate", // untranslated: settings key
        "expert",       // untranslated: settings key
    };
    constexpr int kCount = int(std::size(names));
    if (level < 0 || level >= kCount)
        return QStringLiteral("minesweeper/best_time_level_%1").arg(level); // untranslated: settings key
    return QStringLiteral("minesweeper/best_time_%1") // untranslated: settings key
        .arg(QString::fromUtf8(names[level]));
}

QString Scores::spiderBestMoves(int suits)
{
    return QStringLiteral("spider/best_moves_%1_suit").arg(suits); // untranslated: settings key
}

bool Scores::has(const QString& key) const
{
    // A key holding something that is not a number counts as no record at all.
    // QVariant::toInt() answers 0 for one, and for the recordLow games — times
    // and move counts, where smaller is better — a best of 0 is a score nobody
    // can beat, so every future result would be refused. Reading it as absent
    // means the next result simply replaces it.
    if (!settings().contains(key))
        return false;
    bool ok = false;
    settings().value(key).toInt(&ok);
    return ok;
}

int Scores::best(const QString& key, int fallback) const
{
    bool ok = false;
    const int value = settings().value(key, fallback).toInt(&ok);
    return ok ? value : fallback;
}

bool Scores::recordHigh(const QString& key, int value)
{
    // Re-read the file first: another copy of the hub may have stored a
    // better score since this one last looked, and writing over it loses it.
    settings().sync();
    if (has(key) && value <= best(key))
        return false;
    return store(key, value);
}

bool Scores::recordLow(const QString& key, int value)
{
    settings().sync(); // as recordHigh: never write over a newer best
    if (has(key) && value >= best(key))
        return false;
    return store(key, value);
}

bool Scores::store(const QString& key, const QVariant& value)
{
    // setValue() returns nothing; a full disk or a read-only folder shows only
    // in status() after the flush. A best that was not kept is no best.
    // Written through a QSettings of its own, because status() never goes
    // back to NoError: one refusal on the shared object would refuse every
    // best after it, even once the folder is writable again.
    QSettings write;
    write.setValue(key, value);
    write.sync();
    settings().sync();
    if (write.status() == QSettings::NoError)
        return true;
    m_writeFailed = true;
    return false;
}

bool Scores::takeWriteFailed()
{
    const bool failed = m_writeFailed;
    m_writeFailed = false;
    return failed;
}

void Scores::clear()
{
    // Scores only. QSettings::clear() on this scope takes the whole store with
    // it — the legibility switch, the mute, the donate counter, every saved
    // game and every remembered window size — none of which this class owns.
    // Nothing calls it in the app today, but GHUB-0068 anticipates a
    // reset-everything button, and this is the name someone reaches for.
    //
    // Matched by shape rather than by a list, because the keys are declared
    // partly here and partly as constants inside the views: a list here would
    // be a second copy, and the game whose key it missed would keep its record
    // through a reset with nothing to say so.
    QSettings& s = settings();
    const QStringList keys = s.allKeys();
    for (const QString& key : keys) {
        const QString leaf = key.section(QLatin1Char('/'), -1);
        if (leaf.startsWith(QLatin1String("best_"))   // untranslated: settings key
            || leaf.startsWith(QLatin1String("stats_")) // untranslated: settings key; SolitaireRecord
            || leaf == QLatin1String("wins"))         // untranslated: settings key
            s.remove(key);
    }
    s.sync();
}
