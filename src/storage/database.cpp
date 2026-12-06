#include "storage/database.h"

#include "storage/logging.h"

#include <QSqlError>
#include <QSqlQuery>

namespace milestoner::storage {

namespace {

// Switches foreign keys on for the connection and reads the setting back: SQLite
// ignores an unknown pragma silently, so success of the first statement proves nothing.
bool enableForeignKeys(const QSqlDatabase &db, const QString &path)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("PRAGMA foreign_keys = ON"))) {
        qCWarning(lcStorage).noquote()
            << "switching foreign keys on failed for database" << path << ":"
            << query.lastError().text();
        return false;
    }
    if (!query.exec(QStringLiteral("PRAGMA foreign_keys"))) {
        qCWarning(lcStorage).noquote()
            << "reading the foreign key setting failed for database" << path << ":"
            << query.lastError().text();
        return false;
    }
    if (!query.next() || query.value(0).toInt() != 1) {
        qCWarning(lcStorage).noquote()
            << "foreign keys are not switched on for database" << path
            << ": this SQLite does not support them";
        return false;
    }
    return true;
}

} // namespace

QSqlDatabase openDatabase(const QString &path, const QString &connectionName)
{
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        db.setDatabaseName(path);
        if (!db.open()) {
            qCWarning(lcStorage).noquote()
                << "opening database" << path << "failed:" << db.lastError().text();
        } else if (enableForeignKeys(db, path)) {
            qCDebug(lcStorage).noquote()
                << "opened database" << path << "as connection" << connectionName;
            return db;
        } else {
            db.close();
        }
    }
    // Every handle and query of the failed connection is released by now.
    QSqlDatabase::removeDatabase(connectionName);
    return QSqlDatabase();
}

void closeDatabase(const QString &connectionName)
{
    {
        QSqlDatabase db = QSqlDatabase::database(connectionName, false);
        if (db.isValid()) {
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connectionName);
    qCDebug(lcStorage).noquote() << "closed connection" << connectionName;
}

} // namespace milestoner::storage
