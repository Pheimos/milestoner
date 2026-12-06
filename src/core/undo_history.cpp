#include "core/undo_history.h"

namespace milestoner::core {

void UndoHistory::record(const TimeChange &change)
{
    m_changes.append(change);
}

std::optional<TimeChange> UndoHistory::takeLast()
{
    if (m_changes.isEmpty()) {
        return std::nullopt;
    }
    return m_changes.takeLast();
}

bool UndoHistory::isEmpty() const
{
    return m_changes.isEmpty();
}

void UndoHistory::clear()
{
    m_changes.clear();
}

void UndoHistory::keepOnly(const QList<qint64> &milestoneIds)
{
    m_changes.removeIf([&milestoneIds](const TimeChange &change) {
        return !milestoneIds.contains(change.milestoneId);
    });
}

} // namespace milestoner::core
