#include "storage/database.h"
#include "storage/migrations.h"

#include <QMetaType>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QTest>
#include <QVariant>
#include <QVariantList>

#include <optional>

using milestoner::storage::applyMigrations;
using milestoner::storage::closeDatabase;
using milestoner::storage::openDatabase;

namespace {

const QString insertTemplate = QStringLiteral("INSERT INTO template (id, name) VALUES (?, ?)");
const QString insertMilestone = QStringLiteral(
    "INSERT INTO milestone (id, template_id, name, position) VALUES (?, ?, ?, ?)");
const QString insertSession = QStringLiteral(
    "INSERT INTO session (id, template_id, name, created, last_used, elapsed)"
    " VALUES (?, ?, ?, ?, ?, ?)");
const QString insertTime = QStringLiteral(
    "INSERT INTO milestone_time (session_id, milestone_id, time, difference)"
    " VALUES (?, ?, ?, ?)");

const QString countTemplates = QStringLiteral("SELECT count(*) FROM template");
const QString countMilestones = QStringLiteral("SELECT count(*) FROM milestone");
const QString countSessions = QStringLiteral("SELECT count(*) FROM session");
const QString countTimes = QStringLiteral("SELECT count(*) FROM milestone_time");

struct ExecResult
{
    bool accepted;
    QString databaseText;   // empty when the statement was accepted
    int rowsAffected;       // as the driver reports it; -1 when the statement was refused
};

// Runs one statement with bound values.
ExecResult run(const QSqlDatabase &db, const QString &statement, const QVariantList &values)
{
    QSqlQuery query(db);
    if (!query.prepare(statement)) {
        return {false, QStringLiteral("prepare failed: ") + query.lastError().text(), -1};
    }
    for (const QVariant &value : values) {
        query.addBindValue(value);
    }
    const bool accepted = query.exec();
    return {accepted, query.lastError().databaseText(),
            accepted ? query.numRowsAffected() : -1};
}

// The single number a count statement returns, or -1 if it cannot be read.
int count(const QSqlDatabase &db, const QString &statement)
{
    QSqlQuery query(db);
    if (!query.exec(statement) || !query.next()) {
        return -1;
    }
    return query.value(0).toInt();
}

// The values of the first column of a statement, in the order returned.
QStringList column(const QSqlDatabase &db, const QString &statement)
{
    QSqlQuery query(db);
    if (!query.exec(statement)) {
        return {QStringLiteral("statement failed: ") + query.lastError().text()};
    }
    QStringList values;
    while (query.next()) {
        values.append(query.value(0).toString());
    }
    return values;
}

QStringList columnNames(const QSqlDatabase &db, const QString &tableInfoStatement)
{
    QSqlQuery query(db);
    if (!query.exec(tableInfoStatement)) {
        return {QStringLiteral("statement failed: ") + query.lastError().text()};
    }
    QStringList names;
    while (query.next()) {
        names.append(query.value(QStringLiteral("name")).toString());
    }
    return names;
}

// Every milestone time as "<session name>/<milestone name>", ordered.
QStringList timePairs(const QSqlDatabase &db)
{
    return column(db, QStringLiteral(
        "SELECT s.name || '/' || m.name FROM milestone_time mt"
        " JOIN session s ON s.id = mt.session_id"
        " JOIN milestone m ON m.id = mt.milestone_id"
        " ORDER BY s.id, m.id"));
}

QVariant nullOf(QMetaType type)
{
    return QVariant(type);
}

// Template A (1) with milestones a1 (1), a2 (2) and sessions s1 (1), s2 (2) and a time
// for each of the four pairs; template B (2) with milestone b1 (3), session sB (3) and
// one time. Returns the first error text, empty when every insert was accepted.
QString createDeletionRows(const QSqlDatabase &db)
{
    const QList<std::pair<QString, QVariantList>> inserts = {
        {insertTemplate, {1, QStringLiteral("A")}},
        {insertTemplate, {2, QStringLiteral("B")}},
        {insertMilestone, {1, 1, QStringLiteral("a1"), 1}},
        {insertMilestone, {2, 1, QStringLiteral("a2"), 2}},
        {insertMilestone, {3, 2, QStringLiteral("b1"), 1}},
        {insertSession, {1, 1, QStringLiteral("s1"), 100, 100, 0}},
        {insertSession, {2, 1, QStringLiteral("s2"), 200, 200, 0}},
        {insertSession, {3, 2, QStringLiteral("sB"), 300, 300, 0}},
        {insertTime, {1, 1, 10, nullOf(QMetaType::fromType<qint64>())}},
        {insertTime, {1, 2, 20, 1}},
        {insertTime, {2, 1, 11, -1}},
        {insertTime, {2, 2, 21, 0}},
        {insertTime, {3, 3, 30, nullOf(QMetaType::fromType<qint64>())}},
    };
    for (const auto &[statement, values] : inserts) {
        const ExecResult result = run(db, statement, values);
        if (!result.accepted) {
            return statement + QStringLiteral(": ") + result.databaseText;
        }
    }
    return QString();
}

} // namespace

class TstStorageSchema : public QObject
{
    Q_OBJECT

private slots:
    void tablesHaveTheirColumns();
    void milestoneNameRules();
    void sessionNameRules();
    void milestoneTimeRules();
    void deletingMilestoneRemovesItsTimesOnly();
    void deletingSessionRemovesItsTimesOnly();
    void deletingTemplateRemovesEverythingOfIt();
};

void TstStorageSchema::tablesHaveTheirColumns()
{
    const QString connection = QStringLiteral("columns");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));

        QCOMPARE(columnNames(db, QStringLiteral("PRAGMA table_info(milestone)")),
                 QStringList({QStringLiteral("id"), QStringLiteral("template_id"),
                              QStringLiteral("name"), QStringLiteral("position")}));
        QCOMPARE(columnNames(db, QStringLiteral("PRAGMA table_info(session)")),
                 QStringList({QStringLiteral("id"), QStringLiteral("template_id"),
                              QStringLiteral("name"), QStringLiteral("created"),
                              QStringLiteral("last_used"), QStringLiteral("elapsed")}));
        QCOMPARE(columnNames(db, QStringLiteral("PRAGMA table_info(milestone_time)")),
                 QStringList({QStringLiteral("id"), QStringLiteral("session_id"),
                              QStringLiteral("milestone_id"), QStringLiteral("time"),
                              QStringLiteral("difference")}));
    }
    closeDatabase(connection);
}

void TstStorageSchema::milestoneNameRules()
{
    const QString connection = QStringLiteral("milestone-names");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));
        QVERIFY(run(db, insertTemplate, {1, QStringLiteral("A")}).accepted);
        QVERIFY(run(db, insertTemplate, {2, QStringLiteral("B")}).accepted);

        const ExecResult nullName =
            run(db, insertMilestone, {1, 1, nullOf(QMetaType::fromType<QString>()), 1});
        QVERIFY(!nullName.accepted);
        QVERIFY2(nullName.databaseText.contains(QStringLiteral("NOT NULL constraint failed")),
                 qPrintable(nullName.databaseText));
        QCOMPARE(count(db, countMilestones), 0);

        const ExecResult first = run(db, insertMilestone, {1, 1, QStringLiteral("Boss"), 1});
        QVERIFY2(first.accepted, qPrintable(first.databaseText));
        QCOMPARE(count(db, countMilestones), 1);

        const ExecResult duplicate = run(db, insertMilestone, {2, 1, QStringLiteral("Boss"), 2});
        QVERIFY(!duplicate.accepted);
        QVERIFY2(duplicate.databaseText.contains(QStringLiteral("UNIQUE constraint failed")),
                 qPrintable(duplicate.databaseText));
        qInfo().noquote() << "database text of the refusal:" << duplicate.databaseText;
        QCOMPARE(count(db, countMilestones), 1);

        const ExecResult otherTemplate =
            run(db, insertMilestone, {2, 2, QStringLiteral("Boss"), 1});
        QVERIFY2(otherTemplate.accepted, qPrintable(otherTemplate.databaseText));
        QCOMPARE(count(db, countMilestones), 2);

        const ExecResult noTemplate =
            run(db, insertMilestone, {3, 999, QStringLiteral("End"), 1});
        QVERIFY(!noTemplate.accepted);
        QVERIFY2(noTemplate.databaseText.contains(QStringLiteral("FOREIGN KEY constraint failed")),
                 qPrintable(noTemplate.databaseText));
        QCOMPARE(count(db, countMilestones), 2);
    }
    closeDatabase(connection);
}

void TstStorageSchema::sessionNameRules()
{
    const QString connection = QStringLiteral("session-names");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));
        QVERIFY(run(db, insertTemplate, {1, QStringLiteral("A")}).accepted);
        QVERIFY(run(db, insertTemplate, {2, QStringLiteral("B")}).accepted);

        const ExecResult nullName = run(
            db, insertSession, {1, 1, nullOf(QMetaType::fromType<QString>()), 100, 100, 0});
        QVERIFY(!nullName.accepted);
        QVERIFY2(nullName.databaseText.contains(QStringLiteral("NOT NULL constraint failed")),
                 qPrintable(nullName.databaseText));
        QCOMPARE(count(db, countSessions), 0);

        const ExecResult first =
            run(db, insertSession, {1, 1, QStringLiteral("Run 1"), 100, 100, 0});
        QVERIFY2(first.accepted, qPrintable(first.databaseText));
        QCOMPARE(count(db, countSessions), 1);

        const ExecResult duplicate =
            run(db, insertSession, {2, 1, QStringLiteral("Run 1"), 200, 200, 0});
        QVERIFY(!duplicate.accepted);
        QVERIFY2(duplicate.databaseText.contains(QStringLiteral("UNIQUE constraint failed")),
                 qPrintable(duplicate.databaseText));
        qInfo().noquote() << "database text of the refusal:" << duplicate.databaseText;
        QCOMPARE(count(db, countSessions), 1);

        const ExecResult otherTemplate =
            run(db, insertSession, {2, 2, QStringLiteral("Run 1"), 200, 200, 0});
        QVERIFY2(otherTemplate.accepted, qPrintable(otherTemplate.databaseText));
        QCOMPARE(count(db, countSessions), 2);

        const ExecResult noTemplate =
            run(db, insertSession, {3, 999, QStringLiteral("Run 2"), 300, 300, 0});
        QVERIFY(!noTemplate.accepted);
        QVERIFY2(noTemplate.databaseText.contains(QStringLiteral("FOREIGN KEY constraint failed")),
                 qPrintable(noTemplate.databaseText));
        QCOMPARE(count(db, countSessions), 2);
    }
    closeDatabase(connection);
}

void TstStorageSchema::milestoneTimeRules()
{
    const QString connection = QStringLiteral("time-rules");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));
        QVERIFY(run(db, insertTemplate, {1, QStringLiteral("A")}).accepted);
        QVERIFY(run(db, insertMilestone, {1, 1, QStringLiteral("a1"), 1}).accepted);
        QVERIFY(run(db, insertMilestone, {2, 1, QStringLiteral("a2"), 2}).accepted);
        QVERIFY(run(db, insertSession, {1, 1, QStringLiteral("s1"), 100, 100, 0}).accepted);

        const ExecResult nullDifference =
            run(db, insertTime, {1, 1, 10, nullOf(QMetaType::fromType<qint64>())});
        QVERIFY2(nullDifference.accepted, qPrintable(nullDifference.databaseText));
        QCOMPARE(count(db, countTimes), 1);

        const ExecResult nullTime =
            run(db, insertTime, {1, 2, nullOf(QMetaType::fromType<qint64>()), 5});
        QVERIFY(!nullTime.accepted);
        QVERIFY2(nullTime.databaseText.contains(QStringLiteral("NOT NULL constraint failed")),
                 qPrintable(nullTime.databaseText));
        QCOMPARE(count(db, countTimes), 1);

        const ExecResult samePair = run(db, insertTime, {1, 1, 12, 2});
        QVERIFY(!samePair.accepted);
        QVERIFY2(samePair.databaseText.contains(QStringLiteral("UNIQUE constraint failed")),
                 qPrintable(samePair.databaseText));
        qInfo().noquote() << "database text of the refusal:" << samePair.databaseText;
        QCOMPARE(count(db, countTimes), 1);
    }
    closeDatabase(connection);
}

void TstStorageSchema::deletingMilestoneRemovesItsTimesOnly()
{
    const QString connection = QStringLiteral("delete-milestone");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));
        QCOMPARE(createDeletionRows(db), QString());
        QCOMPARE(count(db, countTimes), 5);

        const ExecResult deleted =
            run(db, QStringLiteral("DELETE FROM milestone WHERE id = ?"), {1});
        QVERIFY2(deleted.accepted, qPrintable(deleted.databaseText));
        qInfo() << "rows affected by deleting one milestone with cascaded rows:"
                << deleted.rowsAffected;

        QCOMPARE(timePairs(db), QStringList({QStringLiteral("s1/a2"), QStringLiteral("s2/a2"),
                                             QStringLiteral("sB/b1")}));
        QCOMPARE(column(db, QStringLiteral("SELECT name FROM session ORDER BY id")),
                 QStringList({QStringLiteral("s1"), QStringLiteral("s2"), QStringLiteral("sB")}));
        QCOMPARE(column(db, QStringLiteral("SELECT name FROM milestone ORDER BY id")),
                 QStringList({QStringLiteral("a2"), QStringLiteral("b1")}));
        QCOMPARE(count(db, countTemplates), 2);
    }
    closeDatabase(connection);
}

void TstStorageSchema::deletingSessionRemovesItsTimesOnly()
{
    const QString connection = QStringLiteral("delete-session");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));
        QCOMPARE(createDeletionRows(db), QString());

        const ExecResult deleted =
            run(db, QStringLiteral("DELETE FROM session WHERE id = ?"), {1});
        QVERIFY2(deleted.accepted, qPrintable(deleted.databaseText));
        qInfo() << "rows affected by deleting one session with cascaded rows:"
                << deleted.rowsAffected;

        QCOMPARE(timePairs(db), QStringList({QStringLiteral("s2/a1"), QStringLiteral("s2/a2"),
                                             QStringLiteral("sB/b1")}));
        QCOMPARE(column(db, QStringLiteral("SELECT name FROM milestone ORDER BY id")),
                 QStringList({QStringLiteral("a1"), QStringLiteral("a2"), QStringLiteral("b1")}));
        QCOMPARE(column(db, QStringLiteral("SELECT name FROM session ORDER BY id")),
                 QStringList({QStringLiteral("s2"), QStringLiteral("sB")}));
        QCOMPARE(count(db, countTemplates), 2);
    }
    closeDatabase(connection);
}

void TstStorageSchema::deletingTemplateRemovesEverythingOfIt()
{
    const QString connection = QStringLiteral("delete-template");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));
        QCOMPARE(createDeletionRows(db), QString());

        const ExecResult deleted =
            run(db, QStringLiteral("DELETE FROM template WHERE id = ?"), {1});
        QVERIFY2(deleted.accepted, qPrintable(deleted.databaseText));
        qInfo() << "rows affected by deleting one template with cascaded rows:"
                << deleted.rowsAffected;

        QCOMPARE(column(db, QStringLiteral("SELECT name FROM template ORDER BY id")),
                 QStringList({QStringLiteral("B")}));
        QCOMPARE(column(db, QStringLiteral("SELECT name FROM milestone ORDER BY id")),
                 QStringList({QStringLiteral("b1")}));
        QCOMPARE(column(db, QStringLiteral("SELECT name FROM session ORDER BY id")),
                 QStringList({QStringLiteral("sB")}));
        QCOMPARE(timePairs(db), QStringList({QStringLiteral("sB/b1")}));
    }
    closeDatabase(connection);
}

QTEST_GUILESS_MAIN(TstStorageSchema)
#include "tst_storage_schema.moc"
