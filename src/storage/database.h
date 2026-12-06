#ifndef MILESTONER_STORAGE_DATABASE_H
#define MILESTONER_STORAGE_DATABASE_H

#include <QSqlDatabase>
#include <QString>

namespace milestoner::storage {

// Opens the SQLite file at `path` (or ":memory:") as the connection `connectionName`
// and switches foreign keys on. Returns an open handle; on failure returns a handle
// for which isOpen() is false, after logging the reason at WARN and removing the connection.
QSqlDatabase openDatabase(const QString &path, const QString &connectionName);

// Closes and removes the connection. The caller must have released every QSqlDatabase
// and QSqlQuery that refers to it beforehand.
void closeDatabase(const QString &connectionName);

} // namespace milestoner::storage

#endif // MILESTONER_STORAGE_DATABASE_H
