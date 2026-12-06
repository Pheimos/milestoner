#include "core/session_timer.h"

namespace milestoner::core {

SessionTimer::SessionTimer(const MonotonicClock &clock)
    : m_clock(clock)
{
}

void SessionTimer::start()
{
    if (m_running) {
        return;
    }
    m_startedAt = m_clock.milliseconds();
    m_running = true;
}

void SessionTimer::stop()
{
    if (!m_running) {
        return;
    }
    m_gathered += m_clock.milliseconds() - m_startedAt;
    m_running = false;
}

void SessionTimer::setElapsedSeconds(qint64 seconds)
{
    m_running = false;
    m_gathered = seconds * 1000;
}

bool SessionTimer::isRunning() const
{
    return m_running;
}

qint64 SessionTimer::elapsedSeconds() const
{
    qint64 milliseconds = m_gathered;
    if (m_running) {
        milliseconds += m_clock.milliseconds() - m_startedAt;
    }
    return milliseconds / 1000;
}

} // namespace milestoner::core
