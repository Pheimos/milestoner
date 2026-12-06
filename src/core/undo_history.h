#ifndef MILESTONER_CORE_UNDO_HISTORY_H
#define MILESTONER_CORE_UNDO_HISTORY_H

#include <QList>

#include <optional>

namespace milestoner::core {

// What a milestone held before a Set or a Clear.
struct TimeChange
{
    qint64 milestoneId;
    std::optional<qint64> timeBefore;
    std::optional<qint64> differenceBefore;
};

// The Undo steps of the loaded session, oldest first. Undoing a step puts back what
// the milestone held before.
class UndoHistory
{
public:
    void record(const TimeChange &change);
    std::optional<TimeChange> takeLast();              // removes and returns the newest
    bool isEmpty() const;
    void clear();
    void keepOnly(const QList<qint64> &milestoneIds);  // drops the steps of other milestones

private:
    QList<TimeChange> m_changes;
};

} // namespace milestoner::core

#endif // MILESTONER_CORE_UNDO_HISTORY_H
