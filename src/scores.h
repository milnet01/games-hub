#pragma once

#include <QString>
#include <QVariant>

// Best scores that survive restarts, kept in the platform's normal settings
// location (QSettings). Two kinds of record, because "best" means the highest
// number in some games and the lowest in others.
class Scores
{
public:
    // Keys. Grouped by game so the settings file stays readable by hand.
    static QString reversiBest(int difficulty);
    // A no-guess board is an easier one, so its times are kept apart.
    static QString minesweeperBestTime(int level, bool noGuess = false);
    static QString klondikeBestScore() { return QStringLiteral("klondike/best_score"); } // untranslated: settings key
    static QString spiderBestMoves(int suits);
    static QString heartsBestScore() { return QStringLiteral("hearts/best_score"); }     // untranslated: settings key
    static QString canastaBestScore() { return QStringLiteral("canasta/best_score"); }   // untranslated: settings key
    static QString pinballBestScore() { return QStringLiteral("pinball/best_score"); }   // untranslated: settings key

    static Scores& instance();

    bool has(const QString& key) const;
    // Returns the stored best, or `fallback` when nothing is recorded yet.
    int best(const QString& key, int fallback = 0) const;

    // Records a result. Returns true when it beat the stored best (or when it
    // is the first result for that key) and the store kept it, which is what
    // the games use to say "new best". A write the store refused returns false
    // and raises the flag takeWriteFailed() reads.
    bool recordHigh(const QString& key, int value);
    bool recordLow(const QString& key, int value);

    // Whether a best was refused by the store since the last call, so the hub
    // can show its settings banner. Reading it lowers it.
    bool takeWriteFailed();

    // Forgets every recorded best, and nothing else. It does NOT reset the
    // app: the legibility switch, the mute, saved games and remembered window
    // sizes all live in the same store and are left alone. A reset-everything
    // button belongs in a method named for that.
    void clear();

    // Saves a score table or statistic, reporting refusals through takeWriteFailed().
    bool store(const QString& key, const QVariant& value);

private:
    bool m_writeFailed = false;
};
