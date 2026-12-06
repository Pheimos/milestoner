#ifndef MILESTONER_STORAGE_TEMPLATES_H
#define MILESTONER_STORAGE_TEMPLATES_H

#include "storage/write_result.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>

#include <optional>

namespace milestoner::storage {

struct Template
{
    qint64 id;
    QString name;
};

struct TemplateUsage
{
    qint64 id;
    QString name;
    std::optional<qint64> lastUsed;   // seconds since the epoch, UTC; no value: never used
};

// Creates a template. The name is checked and trimmed first (core::checkName).
WriteResult createTemplate(QSqlDatabase db, const QString &name);

// Renames a template. A template that does not exist is Failed.
WriteResult renameTemplate(QSqlDatabase db, qint64 templateId, const QString &name);

// Deletes a template with its milestones, its sessions and all their times.
// false (and a WARN) if the statement fails or the template does not exist.
bool deleteTemplate(QSqlDatabase db, qint64 templateId);

// Every template by name, ASCII case ignored. std::nullopt (and a WARN) on failure.
std::optional<QList<Template>> listTemplates(QSqlDatabase db);

// The template list of Templates and sessions: the templates whose name contains
// `search` ignoring case (all when `search` is empty), the most recently used first,
// then the never used ones by id. `lastUsed` is the newest of the template's sessions.
// std::nullopt (and a WARN) on failure.
std::optional<QList<TemplateUsage>> listTemplatesByUse(QSqlDatabase db, const QString &search);

} // namespace milestoner::storage

#endif // MILESTONER_STORAGE_TEMPLATES_H
