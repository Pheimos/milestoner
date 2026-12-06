#include "storage/milestones.h"

#include "storage/logging.h"

#include <QSqlQuery>

namespace milestoner::storage {

namespace {

// The statements of moveMilestone, inside its transaction. The queries live only
// inside this function, so none is alive when the caller commits or rolls back.
bool writeMovedPositions(const QSqlDatabase &db, qint64 milestoneId, int index)
{
    QList<qint64> ids;
    {
        QSqlQuery query(db);
        if (!query.prepare(QStringLiteral(
                "SELECT id FROM milestone"
                " WHERE template_id = (SELECT template_id FROM milestone WHERE id = ?)"
                " ORDER BY position, id"))) {
            qCWarning(lcStorage).noquote()
                << "moving milestone" << milestoneId << "failed:" << query.lastError().text();
            return false;
        }
        query.addBindValue(milestoneId);
        if (!query.exec()) {
            qCWarning(lcStorage).noquote()
                << "moving milestone" << milestoneId << "failed:" << query.lastError().text();
            return false;
        }
        while (query.next()) {
            ids.append(query.value(0).toLongLong());
        }
    }

    if (ids.isEmpty()) {
        qCWarning(lcStorage).noquote()
            << "moving milestone" << milestoneId << "failed: there is no such milestone";
        return false;
    }
    if (index < 0 || index >= ids.size()) {
        qCWarning(lcStorage).noquote()
            << "moving milestone" << milestoneId << "to index" << index
            << "refused: the template has" << ids.size() << "milestones";
        return false;
    }
    ids.move(ids.indexOf(milestoneId), index);

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("UPDATE milestone SET position = ? WHERE id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "moving milestone" << milestoneId << "failed:" << query.lastError().text();
        return false;
    }
    for (qsizetype i = 0; i < ids.size(); ++i) {
        query.bindValue(0, qint64(i + 1));
        query.bindValue(1, ids.at(i));
        if (!query.exec()) {
            qCWarning(lcStorage).noquote()
                << "moving milestone" << milestoneId << "failed:" << query.lastError().text();
            return false;
        }
    }
    return true;
}

} // namespace

WriteResult addMilestone(QSqlDatabase db, qint64 templateId, const QString &name)
{
    const QString action =
        QStringLiteral("adding milestone \"%1\" to template %2")
            .arg(name, QString::number(templateId));
    const core::CheckedName checked = core::checkName(name);
    if (checked.problem != core::NameProblem::None) {
        return nameRefused(action, checked.problem);
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "INSERT INTO milestone (template_id, name, position) VALUES (?, ?,"
            " (SELECT COALESCE(MAX(position), 0) + 1 FROM milestone WHERE template_id = ?))"))) {
        return writeFailed(action, query.lastError());
    }
    query.addBindValue(templateId);
    query.addBindValue(checked.name);
    query.addBindValue(templateId);
    if (!query.exec()) {
        return writeFailed(action, query.lastError());
    }

    const qint64 id = query.lastInsertId().toLongLong();
    qCDebug(lcStorage) << "added milestone" << id << "with the name" << checked.name
                       << "to template" << templateId;
    return {WriteStatus::Ok, id};
}

WriteResult renameMilestone(QSqlDatabase db, qint64 milestoneId, const QString &name)
{
    const QString action =
        QStringLiteral("renaming milestone %1 to \"%2\"").arg(milestoneId).arg(name);
    const core::CheckedName checked = core::checkName(name);
    if (checked.problem != core::NameProblem::None) {
        return nameRefused(action, checked.problem);
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("UPDATE milestone SET name = ? WHERE id = ?"))) {
        return writeFailed(action, query.lastError());
    }
    query.addBindValue(checked.name);
    query.addBindValue(milestoneId);
    if (!query.exec()) {
        return writeFailed(action, query.lastError());
    }
    if (query.numRowsAffected() == 0) {
        qCWarning(lcStorage).noquote() << action << "failed: there is no such milestone";
        return {WriteStatus::Failed, 0};
    }

    qCDebug(lcStorage) << "renamed milestone" << milestoneId << "to" << checked.name;
    return {WriteStatus::Ok, milestoneId};
}

bool moveMilestone(QSqlDatabase db, qint64 milestoneId, int index)
{
    if (!db.transaction()) {
        qCWarning(lcStorage).noquote()
            << "moving milestone" << milestoneId
            << "failed: the transaction could not be started:" << db.lastError().text();
        return false;
    }

    if (!writeMovedPositions(db, milestoneId, index)) {
        if (!db.rollback()) {
            qCWarning(lcStorage).noquote()
                << "rolling back the move of milestone" << milestoneId
                << "failed:" << db.lastError().text();
        }
        return false;
    }

    if (!db.commit()) {
        qCWarning(lcStorage).noquote()
            << "moving milestone" << milestoneId
            << "failed: the transaction could not be committed:" << db.lastError().text();
        if (!db.rollback()) {
            qCWarning(lcStorage).noquote()
                << "rolling back the move of milestone" << milestoneId
                << "failed:" << db.lastError().text();
        }
        return false;
    }

    qCDebug(lcStorage) << "moved milestone" << milestoneId << "to index" << index;
    return true;
}

bool deleteMilestone(QSqlDatabase db, qint64 milestoneId)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM milestone WHERE id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "deleting milestone" << milestoneId << "failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(milestoneId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "deleting milestone" << milestoneId << "failed:" << query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        qCWarning(lcStorage).noquote()
            << "deleting milestone" << milestoneId << "failed: there is no such milestone";
        return false;
    }

    qCDebug(lcStorage) << "deleted milestone" << milestoneId << "with its times";
    return true;
}

std::optional<QList<Milestone>> listMilestones(QSqlDatabase db, qint64 templateId)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "SELECT id, name FROM milestone WHERE template_id = ? ORDER BY position, id"))) {
        qCWarning(lcStorage).noquote()
            << "listing the milestones of template" << templateId
            << "failed:" << query.lastError().text();
        return std::nullopt;
    }
    query.addBindValue(templateId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "listing the milestones of template" << templateId
            << "failed:" << query.lastError().text();
        return std::nullopt;
    }

    QList<Milestone> milestones;
    while (query.next()) {
        milestones.append({query.value(0).toLongLong(), query.value(1).toString()});
    }
    return milestones;
}

} // namespace milestoner::storage
