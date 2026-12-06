#include "storage/migrations.h"

#include "storage/logging.h"

#include <QDir>
#include <QFile>
#include <QList>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QTextStream>

namespace milestoner::storage {

namespace {

const QString migrationDirectory = QStringLiteral(":/migrations");

struct Migration
{
    int number;
    QString fileName;
};

// Lists the compiled-in migrations in order. The names must be NNNN-<name>.sql and the
// numbers 1, 2, ... without gap or duplicate; std::nullopt (and a WARN) otherwise.
std::optional<QList<Migration>> listMigrations()
{
    static const QRegularExpression pattern(QStringLiteral("^(\\d{4})-.+\\.sql$"));

    const QStringList fileNames = QDir(migrationDirectory)
                                      .entryList({QStringLiteral("*.sql")}, QDir::Files, QDir::Name);
    QList<Migration> migrations;
    for (const QString &fileName : fileNames) {
        const QRegularExpressionMatch match = pattern.match(fileName);
        if (!match.hasMatch()) {
            qCWarning(lcStorage).noquote()
                << "listing the migrations failed: the file name" << fileName
                << "is not of the form NNNN-<name>.sql";
            return std::nullopt;
        }
        const int number = match.captured(1).toInt();
        const int expected = static_cast<int>(migrations.size()) + 1;
        if (number != expected) {
            qCWarning(lcStorage).noquote()
                << "listing the migrations failed:" << fileName << "has the number" << number
                << "where" << expected << "was expected";
            return std::nullopt;
        }
        migrations.append({number, fileName});
    }
    return migrations;
}

// Splits a migration file into statements. A line that is empty or starts with "--"
// after trimming is dropped; a line whose last non-space character is ";" ends the
// statement. Text left after the last terminator is a failure.
std::optional<QStringList> readStatements(const QString &fileName)
{
    QFile file(migrationDirectory + QLatin1Char('/') + fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcStorage).noquote()
            << "reading migration" << fileName << "failed:" << file.errorString();
        return std::nullopt;
    }

    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);

    QStringList statements;
    QStringList current;
    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("--"))) {
            continue;
        }
        current.append(line);
        if (trimmed.endsWith(QLatin1Char(';'))) {
            statements.append(current.join(QLatin1Char('\n')));
            current.clear();
        }
    }
    if (!current.isEmpty()) {
        qCWarning(lcStorage).noquote()
            << "reading migration" << fileName
            << "failed: text is left after the last statement terminator:"
            << current.join(QLatin1Char('\n'));
        return std::nullopt;
    }
    return statements;
}

// Executes the statements of one migration and sets the schema version. The queries
// live only inside this function, so none is alive when the caller commits.
bool executeMigration(const QSqlDatabase &db, const Migration &migration,
                      const QStringList &statements)
{
    for (const QString &statement : statements) {
        QSqlQuery query(db);
        if (!query.exec(statement)) {
            qCWarning(lcStorage).noquote()
                << "applying migration" << migration.fileName << "failed at the statement"
                << statement << ":" << query.lastError().text();
            return false;
        }
    }

    // A pragma takes no bound parameter. The number comes from the name of a
    // compiled-in file; no input reaches this statement.
    const QString setVersion =
        QStringLiteral("PRAGMA user_version = ") + QString::number(migration.number);
    QSqlQuery query(db);
    if (!query.exec(setVersion)) {
        qCWarning(lcStorage).noquote()
            << "applying migration" << migration.fileName << "failed at the statement"
            << setVersion << ":" << query.lastError().text();
        return false;
    }
    return true;
}

bool applyMigration(QSqlDatabase &db, const Migration &migration)
{
    const std::optional<QStringList> statements = readStatements(migration.fileName);
    if (!statements) {
        return false;
    }

    if (!db.transaction()) {
        qCWarning(lcStorage).noquote()
            << "applying migration" << migration.fileName
            << "failed: the transaction could not be started:" << db.lastError().text();
        return false;
    }

    if (!executeMigration(db, migration, *statements)) {
        if (!db.rollback()) {
            qCWarning(lcStorage).noquote()
                << "rolling back migration" << migration.fileName
                << "failed:" << db.lastError().text();
        }
        return false;
    }

    if (!db.commit()) {
        qCWarning(lcStorage).noquote()
            << "applying migration" << migration.fileName
            << "failed: the transaction could not be committed:" << db.lastError().text();
        if (!db.rollback()) {
            qCWarning(lcStorage).noquote()
                << "rolling back migration" << migration.fileName
                << "failed:" << db.lastError().text();
        }
        return false;
    }

    qCInfo(lcStorage).noquote() << "applied migration" << migration.fileName;
    return true;
}

} // namespace

std::optional<int> schemaVersion(const QSqlDatabase &db)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("PRAGMA user_version"))) {
        qCWarning(lcStorage).noquote()
            << "reading the schema version failed:" << query.lastError().text();
        return std::nullopt;
    }
    if (!query.next()) {
        qCWarning(lcStorage).noquote()
            << "reading the schema version failed: the statement returned no row";
        return std::nullopt;
    }
    return query.value(0).toInt();
}

std::optional<int> applyMigrations(QSqlDatabase db)
{
    const std::optional<int> version = schemaVersion(db);
    if (!version) {
        return std::nullopt;
    }

    const std::optional<QList<Migration>> migrations = listMigrations();
    if (!migrations) {
        return std::nullopt;
    }

    const int highest = static_cast<int>(migrations->size());
    if (*version > highest) {
        qCWarning(lcStorage).noquote()
            << "applying the migrations refused: the database has schema version" << *version
            << "but this executable knows migrations only up to" << highest;
        return std::nullopt;
    }

    int applied = 0;
    for (const Migration &migration : *migrations) {
        if (migration.number <= *version) {
            continue;
        }
        if (!applyMigration(db, migration)) {
            return std::nullopt;
        }
        ++applied;
    }
    return applied;
}

} // namespace milestoner::storage
