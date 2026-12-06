#ifndef MILESTONER_STORAGE_MILESTONES_H
#define MILESTONER_STORAGE_MILESTONES_H

#include "storage/write_result.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>

#include <optional>

namespace milestoner::storage {

struct Milestone
{
    qint64 id;
    QString name;
};

// Adds a milestone at the end of the template's order. The name is checked and trimmed
// first (core::checkName). A template that does not exist is Failed.
WriteResult addMilestone(QSqlDatabase db, qint64 templateId, const QString &name);

// Renames a milestone. A milestone that does not exist is Failed.
WriteResult renameMilestone(QSqlDatabase db, qint64 milestoneId, const QString &name);

// Moves a milestone so that it stands at `index` (from 0) of listMilestones; the others
// keep their order among themselves. false (and a WARN) if the milestone does not
// exist, the index is outside the list, or a statement fails; nothing changes then.
bool moveMilestone(QSqlDatabase db, qint64 milestoneId, int index);

// Deletes a milestone with the times recorded for it in every session.
// false (and a WARN) if the statement fails or the milestone does not exist.
bool deleteMilestone(QSqlDatabase db, qint64 milestoneId);

// The milestones of a template in order; empty for a template that has none or does
// not exist. std::nullopt (and a WARN) on failure.
std::optional<QList<Milestone>> listMilestones(QSqlDatabase db, qint64 templateId);

} // namespace milestoner::storage

#endif // MILESTONER_STORAGE_MILESTONES_H
