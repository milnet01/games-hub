#pragma once

#include <QtGlobal>

#include <functional>

// The clock a timed puzzle game keeps: bank, pause, suspend, stop. One class
// so Minesweeper, Sudoku and Twisty Cube cannot drift apart (GHUB-0409).
//
// It counts only while started, and not paused, not suspended and not stopped.
// Every change of state banks what has run so far first, so elapsedMs() never
// loses time or counts time nobody played.
//
//   pause:    the player's Pause; the game also covers its board.
//   suspend:  the hub left the game; resume() when it comes back.
//   stop:     the game ended; the time freezes where it was.
//
// The clock never runs on its own after a restore: restore() leaves it
// suspended, and the game's activate() calls resume(), as for any return.
class GameClock
{
public:
    // Milliseconds from some fixed point. Tests pass their own; the default is
    // the steady clock, which cannot run backwards.
    using TimeSource = std::function<qint64()>;

    explicit GameClock(TimeSource now = {});

    // The most elapsedMs() will ever report. 0 (the default) is no cap. A saved
    // figure is bounded on the way in, so a wild one cannot overflow the int
    // the time is narrowed to later.
    void setCap(qint64 ms) { m_cap = ms; }

    // Back to "not started": zero banked, nothing paused, suspended or stopped.
    void reset();
    // Begin counting from zero. The first move calls this, or a new game does.
    void start();
    // Take a saved game up: started, `bankedMs` banked, and suspended.
    void restore(qint64 bankedMs);

    void setPaused(bool paused);
    void suspend();
    void resume();
    // Freeze the time where it is. A new game's reset() or start() clears it.
    void stop();

    bool started() const { return m_started; }
    bool paused() const { return m_paused; }
    bool suspended() const { return m_suspended; }
    bool stopped() const { return m_stopped; }
    bool running() const { return m_started && !m_paused && !m_suspended && !m_stopped; }

    qint64 elapsedMs() const;

private:
    void bank();

    TimeSource m_now;
    qint64 m_cap = 0;
    qint64 m_banked = 0;
    qint64 m_since = 0; // when the current run began; read only while running
    bool m_started = false;
    bool m_paused = false;
    bool m_suspended = false;
    bool m_stopped = false;
};
