#include "core/time_format.h"

namespace milestoner::core {

QString formatTime(qint64 seconds)
{
    if (seconds < 0) {
        seconds = 0;
    }
    const qint64 days = seconds / 86400;
    const qint64 hours = seconds % 86400 / 3600;
    const qint64 minutes = seconds % 3600 / 60;
    const QChar zero = QLatin1Char('0');

    const QString time = QStringLiteral("%1:%2:%3")
                             .arg(hours, 2, 10, zero)
                             .arg(minutes, 2, 10, zero)
                             .arg(seconds % 60, 2, 10, zero);
    if (days == 0) {
        return time;
    }
    return QStringLiteral("%1 %2").arg(days).arg(time);
}

QString formatDifference(qint64 seconds)
{
    if (seconds < 0) {
        return QLatin1Char('-') + formatTime(-seconds);
    }
    if (seconds > 0) {
        return QLatin1Char('+') + formatTime(seconds);
    }
    return formatTime(0);
}

} // namespace milestoner::core
