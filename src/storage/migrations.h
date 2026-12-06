#ifndef MILESTONER_STORAGE_MIGRATIONS_H
#define MILESTONER_STORAGE_MIGRATIONS_H

#include <QSqlDatabase>

#include <optional>

namespace milestoner::storage {

// Reads PRAGMA user_version. std::nullopt (and a WARN) if the statement fails.
std::optional<int> schemaVersion(const QSqlDatabase &db);

// Applies every compiled-in migration whose number is greater than the schema version.
// Returns the number of migrations applied (0 when up to date); std::nullopt on failure,
// after logging the reason at WARN. A failed migration is rolled back and nothing after it runs.
std::optional<int> applyMigrations(QSqlDatabase db);

} // namespace milestoner::storage

#endif // MILESTONER_STORAGE_MIGRATIONS_H
