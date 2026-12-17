#pragma once

#include "gameclock.h"

#include <QString>

// A solitaire's statistics, kept across restarts (GHUB-0440): games played and
// won, the win rate, the current and best run of wins, and the best time.
//
// A deal counts as played from its first move, so dealing again and again
// without playing is not a run of losses. A deal given up -- a new deal, or
// one left unwon and replaced next time -- breaks the run of wins. A game
// taken up from a save is not timed, since its earlier play is not known, so
// it can win but cannot set a best time.
//
// View half: it reads the settings store, as scores.cpp does. The keys sit in
// the game's own group with a stats_ or best_ leaf, which is what
// Scores::clear() matches, so clearing the scores clears these too.
class SolitaireRecord
{
public:
    struct Stats {
        int played = 0;
        int won = 0;
        int streak = 0;      // wins in a row, up to the last game
        int bestStreak = 0;
        int bestSeconds = -1; // -1 for no timed win yet
        // Whole per cent, rounded; 0 before any game.
        int winPercent() const { return played > 0 ? int((won * 100.0) / played + 0.5) : 0; }
    };

    // `group` is the game's settings group ("klondike"); `variant` is added
    // to every key, for a game whose kinds keep apart ("_1_suit").
    explicit SolitaireRecord(const QString& group, GameClock::TimeSource now = {});
    void setVariant(const QString& variant);

    Stats stats() const;

    // The first move of a deal counts it as played and starts its clock.
    void moved();
    // A new deal: the one before it, if played and not won, is given up.
    void newDeal();
    // A saved game taken up again: played, but its time is unknown.
    void restored();
    // The game is won. Says whether its time or its run of wins is a new best.
    struct Win {
        bool bestTime = false;
        bool bestStreak = false;
        int seconds = -1;
    };
    Win won();

    // Leaving and coming back to the game, as GameClock.
    void suspend() { m_clock.suspend(); }
    void resume() { m_clock.resume(); }

    bool counted() const { return m_counted; }

private:
    QString key(const char* leaf) const;
    int read(const char* leaf, int fallback = 0) const;
    void write(const char* leaf, int value) const;

    QString m_group;
    QString m_variant;
    GameClock m_clock;
    bool m_counted = false; // this deal is in played
    bool m_timed = true;    // this deal's clock has run from its first move
    bool m_finished = false;
};
