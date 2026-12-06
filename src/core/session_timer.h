#ifndef MILESTONER_CORE_SESSION_TIMER_H
#define MILESTONER_CORE_SESSION_TIMER_H

#include "core/monotonic_clock.h"

namespace milestoner::core {

// The timer of a session: it can be started, stopped and set. The elapsed time is
// worked out from the clock, never by counting ticks. The clock must outlive the timer.
class SessionTimer
{
public:
    explicit SessionTimer(const MonotonicClock &clock);

    void start();                            // no effect while running
    void stop();                             // no effect while stopped
    void setElapsedSeconds(qint64 seconds);  // stops and sets the time (load, Reset)
    bool isRunning() const;
    qint64 elapsedSeconds() const;           // whole seconds, rounded down

private:
    const MonotonicClock &m_clock;
    qint64 m_gathered = 0;    // milliseconds gathered before the last stop
    qint64 m_startedAt = 0;   // the clock's value at the last start; used while running
    bool m_running = false;
};

} // namespace milestoner::core

#endif // MILESTONER_CORE_SESSION_TIMER_H
