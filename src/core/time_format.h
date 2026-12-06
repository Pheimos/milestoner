#ifndef MILESTONER_CORE_TIME_FORMAT_H
#define MILESTONER_CORE_TIME_FORMAT_H

#include <QString>

namespace milestoner::core {

// A duration in whole seconds as "HH:mm:ss", or "d HH:mm:ss" from one day on.
// A negative duration is shown as zero.
QString formatTime(qint64 seconds);

// A difference in whole seconds: "-" or "+" and formatTime of the amount; zero is
// "00:00:00" without a sign.
QString formatDifference(qint64 seconds);

} // namespace milestoner::core

#endif // MILESTONER_CORE_TIME_FORMAT_H
