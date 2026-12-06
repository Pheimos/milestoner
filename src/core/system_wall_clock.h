#ifndef MILESTONER_CORE_SYSTEM_WALL_CLOCK_H
#define MILESTONER_CORE_SYSTEM_WALL_CLOCK_H

#include "core/wall_clock.h"

#include <QDateTime>

namespace milestoner::core {

// The application's wall clock: the system's current time.
class SystemWallClock : public WallClock
{
public:
    qint64 secondsSinceEpoch() const override { return QDateTime::currentSecsSinceEpoch(); }
};

} // namespace milestoner::core

#endif // MILESTONER_CORE_SYSTEM_WALL_CLOCK_H
