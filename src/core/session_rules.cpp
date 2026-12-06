#include "core/session_rules.h"

namespace milestoner::core {

int targetRow(const QList<std::optional<qint64>> &times, int clickedRow)
{
    if (clickedRow >= 0 && clickedRow < times.size()) {
        return clickedRow;
    }
    for (qsizetype row = 0; row < times.size(); ++row) {
        if (!times.at(row).has_value()) {
            return int(row);
        }
    }
    return -1;
}

std::optional<qint64> differenceTo(qint64 time, std::optional<qint64> bestTime)
{
    if (!bestTime.has_value()) {
        return std::nullopt;
    }
    return time - *bestTime;
}

} // namespace milestoner::core
