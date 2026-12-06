#ifndef MILESTONER_CORE_WALL_CLOCK_H
#define MILESTONER_CORE_WALL_CLOCK_H

#include <QtTypes>

namespace milestoner::core {

// The current point in time, behind an interface so that tests control it.
class WallClock
{
public:
    virtual ~WallClock() = default;
    virtual qint64 secondsSinceEpoch() const = 0;   // UTC
};

} // namespace milestoner::core

#endif // MILESTONER_CORE_WALL_CLOCK_H
