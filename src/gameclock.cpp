#include "gameclock.h"

#include <algorithm>
#include <chrono>

namespace {
qint64 steadyMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
} // namespace

GameClock::GameClock(TimeSource now)
    : m_now(now ? std::move(now) : TimeSource(steadyMs))
{
}

// Fold the current run into the bank and anchor the next one at now. Called
// before any change that alters whether the clock is running.
void GameClock::bank()
{
    const qint64 now = m_now();
    if (running())
        m_banked += now - m_since;
    m_since = now;
}

void GameClock::reset()
{
    m_banked = 0;
    m_since = m_now();
    m_started = false;
    m_paused = false;
    m_suspended = false;
    m_stopped = false;
}

void GameClock::start()
{
    m_banked = 0;
    m_since = m_now();
    m_started = true;
    m_stopped = false;
}

void GameClock::restore(qint64 bankedMs)
{
    reset();
    m_banked = bankedMs;
    m_started = true;
    m_suspended = true;
}

void GameClock::setPaused(bool paused)
{
    bank();
    m_paused = paused;
}

void GameClock::suspend()
{
    bank();
    m_suspended = true;
}

void GameClock::resume()
{
    bank();
    m_suspended = false;
}

void GameClock::stop()
{
    bank();
    m_stopped = true;
}

qint64 GameClock::elapsedMs() const
{
    qint64 ms = m_banked + (running() ? m_now() - m_since : 0);
    if (m_cap > 0)
        ms = std::min(ms, m_cap);
    return ms;
}
