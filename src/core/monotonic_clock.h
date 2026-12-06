#ifndef MILESTONER_CORE_MONOTONIC_CLOCK_H
#define MILESTONER_CORE_MONOTONIC_CLOCK_H

#include <QtTypes>

namespace milestoner::core {

// A clock for measuring elapsed time, behind an interface so that tests control it.
class MonotonicClock
{
public:
    virtual ~MonotonicClock() = default;
    virtual qint64 milliseconds() const = 0;   // since a fixed, arbitrary start; never goes back
};

} // namespace milestoner::core

#endif // MILESTONER_CORE_MONOTONIC_CLOCK_H
