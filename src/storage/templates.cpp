#include "storage/templates.h"

#include "storage/logging.h"

#include <QSqlQuery>

namespace milestoner::storage {

WriteResult createTemplate(QSqlDatabase db, const QString &name)
{
    const QString action = QStringLiteral("creating template \"%1\"").arg(name);
    const core::CheckedName checked = core::checkName(name);
    if (checked.problem != core::NameProblem::None) {
        return nameRefused(action, checked.problem);
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("INSERT INTO template (name) VALUES (?)"))) {
        return writeFailed(action, query.lastError());
    }
    query.addBindValue(checked.name);
    if (!query.exec()) {
        return writeFailed(action, query.lastError());
    }

    const qint64 id = query.lastInsertId().toLongLong();
    qCDebug(lcStorage) << "created template" << id << "with the name" << checked.name;
    return {WriteStatus::Ok, id};
}

WriteResult renameTemplate(QSqlDatabase db, qint64 templateId, const QString &name)
{
    const QString action =
        QStringLiteral("renaming template %1 to \"%2\"").arg(templateId).arg(name);
    const core::CheckedName checked = core::checkName(name);
    if (checked.problem != core::NameProblem::None) {
        return nameRefused(action, checked.problem);
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("UPDATE template SET name = ? WHERE id = ?"))) {
        return writeFailed(action, query.lastError());
    }
    query.addBindValue(checked.name);
    query.addBindValue(templateId);
    if (!query.exec()) {
        return writeFailed(action, query.lastError());
    }
    if (query.numRowsAffected() == 0) {
        qCWarning(lcStorage).noquote() << action << "failed: there is no such template";
        return {WriteStatus::Failed, 0};
    }

    qCDebug(lcStorage) << "renamed template" << templateId << "to" << checked.name;
    return {WriteStatus::Ok, templateId};
}

bool deleteTemplate(QSqlDatabase db, qint64 templateId)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM template WHERE id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "deleting template" << templateId << "failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(templateId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "deleting template" << templateId << "failed:" << query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        qCWarning(lcStorage).noquote()
            << "deleting template" << templateId << "failed: there is no such template";
        return false;
    }

    qCDebug(lcStorage).noquote()
        << "deleted template" << templateId << "with its milestones, sessions and times";
    return true;
}

std::optional<QList<Template>> listTemplates(QSqlDatabase db)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT id, name FROM template ORDER BY name COLLATE NOCASE, name"))) {
        qCWarning(lcStorage).noquote()
            << "listing the templates failed:" << query.lastError().text();
        return std::nullopt;
    }

    QList<Template> templates;
    while (query.next()) {
        templates.append({query.value(0).toLongLong(), query.value(1).toString()});
    }
    return templates;
}

std::optional<QList<TemplateUsage>> listTemplatesByUse(QSqlDatabase db, const QString &search)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT t.id, t.name, MAX(s.last_used)"
            " FROM template t LEFT JOIN session s ON s.template_id = t.id"
            " GROUP BY t.id, t.name"
            " ORDER BY MAX(s.last_used) IS NULL, MAX(s.last_used) DESC, t.id"))) {
        qCWarning(lcStorage).noquote()
            << "listing the templates by use failed:" << query.lastError().text();
        return std::nullopt;
    }

    // The filter runs here and not in the statement: SQLite ignores case for ASCII
    // letters only, and names may hold other letters.
    QList<TemplateUsage> templates;
    while (query.next()) {
        const QString name = query.value(1).toString();
        if (!search.isEmpty() && !name.contains(search, Qt::CaseInsensitive)) {
            continue;
        }
        std::optional<qint64> lastUsed;
        if (!query.isNull(2)) {
            lastUsed = query.value(2).toLongLong();
        }
        templates.append({query.value(0).toLongLong(), name, lastUsed});
    }
    return templates;
}

} // namespace milestoner::storage
