#ifndef MILESTONER_CORE_SESSION_RULES_H
#define MILESTONER_CORE_SESSION_RULES_H

#include <QList>

#include <optional>

namespace milestoner::core {

// The row Set writes to: `clickedRow` when it is a row of the list, otherwise the first
// row without a time; -1 when there is none.
int targetRow(const QList<std::optional<qint64>> &times, int clickedRow);

// time - bestTime; no value when there is no best time.
std::optional<qint64> differenceTo(qint64 time, std::optional<qint64> bestTime);

} // namespace milestoner::core

#endif // MILESTONER_CORE_SESSION_RULES_H
