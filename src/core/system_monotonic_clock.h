#ifndef MILESTONER_CORE_SYSTEM_MONOTONIC_CLOCK_H
#define MILESTONER_CORE_SYSTEM_MONOTONIC_CLOCK_H

#include "core/monotonic_clock.h"

#include <QElapsedTimer>

namespace milestoner::core {

// The application's monotonic clock: the milliseconds since it was constructed.
class SystemMonotonicClock : public MonotonicClock
{
public:
    SystemMonotonicClock() { m_timer.start(); }

    qint64 milliseconds() const override { return m_timer.elapsed(); }

private:
    QElapsedTimer m_timer;
};

} // namespace milestoner::core

#endif // MILESTONER_CORE_SYSTEM_MONOTONIC_CLOCK_H
