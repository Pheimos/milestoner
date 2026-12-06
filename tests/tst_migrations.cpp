#include "storage/database.h"
#include "storage/migrations.h"

#include <QDir>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>

#include <optional>

using milestoner::storage::applyMigrations;
using milestoner::storage::closeDatabase;
using milestoner::storage::openDatabase;
using milestoner::storage::schemaVersion;

class TstMigrations : public QObject
{
    Q_OBJECT

private slots:
    void freshDatabaseGetsAllMigrations();
    void sameFileAgainAppliesNothingAndKeepsData();
    void versionOneWithTemplateIsMigrated();
    void newerDatabaseIsRefused();
};

void TstMigrations::freshDatabaseGetsAllMigrations()
{
    const QString connection = QStringLiteral("fresh");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());

        QCOMPARE(schemaVersion(db), std::optional<int>(0));
        QCOMPARE(applyMigrations(db), std::optional<int>(2));
        QCOMPARE(schemaVersion(db), std::optional<int>(2));

        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral("PRAGMA table_info(template)")),
                 qPrintable(query.lastError().text()));
        QStringList columns;
        while (query.next()) {
            columns.append(query.value(QStringLiteral("name")).toString());
        }
        QCOMPARE(columns, QStringList({QStringLiteral("id"), QStringLiteral("name")}));

        QVERIFY2(query.exec(QStringLiteral(
                     "SELECT count(*) FROM sqlite_master WHERE type = 'table'")),
                 qPrintable(query.lastError().text()));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 4);
    }
    closeDatabase(connection);
}

void TstMigrations::sameFileAgainAppliesNothingAndKeepsData()
{
    QVERIFY(QDir().mkpath(QStringLiteral(MILESTONER_TEST_DATA_DIR)));
    QTemporaryDir dir(QStringLiteral(MILESTONER_TEST_DATA_DIR "/tst_migrations-XXXXXX"));
    QVERIFY2(dir.isValid(), qPrintable(dir.errorString()));
    const QString path = dir.filePath(QStringLiteral("again.sqlite"));

    const QString first = QStringLiteral("again-first");
    {
        QSqlDatabase db = openDatabase(path, first);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));

        QSqlQuery query(db);
        QVERIFY(query.prepare(QStringLiteral("INSERT INTO template (name) VALUES (?)")));
        query.addBindValue(QStringLiteral("Any%"));
        QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
    }
    closeDatabase(first);

    const QString second = QStringLiteral("again-second");
    {
        QSqlDatabase db = openDatabase(path, second);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(0));
        QCOMPARE(schemaVersion(db), std::optional<int>(2));

        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral("SELECT name FROM template")),
                 qPrintable(query.lastError().text()));
        QStringList names;
        while (query.next()) {
            names.append(query.value(0).toString());
        }
        QCOMPARE(names, QStringList({QStringLiteral("Any%")}));
    }
    closeDatabase(second);
}

void TstMigrations::versionOneWithTemplateIsMigrated()
{
    QVERIFY(QDir().mkpath(QStringLiteral(MILESTONER_TEST_DATA_DIR)));
    QTemporaryDir dir(QStringLiteral(MILESTONER_TEST_DATA_DIR "/tst_migrations-XXXXXX"));
    QVERIFY2(dir.isValid(), qPrintable(dir.errorString()));
    const QString path = dir.filePath(QStringLiteral("version-one.sqlite"));

    // Version 1 built by hand: the statement of migration 0001, one template.
    const QString first = QStringLiteral("version-one-first");
    {
        QSqlDatabase db = openDatabase(path, first);
        QVERIFY(db.isOpen());

        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral(
                     "CREATE TABLE template (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE)")),
                 qPrintable(query.lastError().text()));
        QVERIFY(query.prepare(QStringLiteral("INSERT INTO template (name) VALUES (?)")));
        query.addBindValue(QStringLiteral("Any%"));
        QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
        QVERIFY2(query.exec(QStringLiteral("PRAGMA user_version = 1")),
                 qPrintable(query.lastError().text()));
    }
    closeDatabase(first);

    const QString second = QStringLiteral("version-one-second");
    {
        QSqlDatabase db = openDatabase(path, second);
        QVERIFY(db.isOpen());
        QCOMPARE(schemaVersion(db), std::optional<int>(1));
        QCOMPARE(applyMigrations(db), std::optional<int>(1));
        QCOMPARE(schemaVersion(db), std::optional<int>(2));

        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral("SELECT id, name FROM template")),
                 qPrintable(query.lastError().text()));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toLongLong(), qint64(1));
        QCOMPARE(query.value(1).toString(), QStringLiteral("Any%"));
        QVERIFY(!query.next());

        QVERIFY2(query.exec(QStringLiteral(
                     "SELECT name FROM sqlite_master WHERE type = 'table' ORDER BY name")),
                 qPrintable(query.lastError().text()));
        QStringList tables;
        while (query.next()) {
            tables.append(query.value(0).toString());
        }
        QCOMPARE(tables, QStringList({QStringLiteral("milestone"),
                                      QStringLiteral("milestone_time"),
                                      QStringLiteral("session"),
                                      QStringLiteral("template")}));

        QVERIFY(query.prepare(QStringLiteral(
            "INSERT INTO milestone (template_id, name, position) VALUES (?, ?, ?)")));
        query.addBindValue(qint64(1));
        query.addBindValue(QStringLiteral("Start"));
        query.addBindValue(qint64(1));
        QVERIFY2(query.exec(), qPrintable(query.lastError().text()));
    }
    closeDatabase(second);
}

void TstMigrations::newerDatabaseIsRefused()
{
    const QString connection = QStringLiteral("newer");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        {
            QSqlQuery query(db);
            QVERIFY2(query.exec(QStringLiteral("PRAGMA user_version = 99")),
                     qPrintable(query.lastError().text()));
        }

        QCOMPARE(applyMigrations(db), std::optional<int>());
        QCOMPARE(schemaVersion(db), std::optional<int>(99));

        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral(
                     "SELECT count(*) FROM sqlite_master WHERE type = 'table'")),
                 qPrintable(query.lastError().text()));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 0);
    }
    closeDatabase(connection);
}

QTEST_GUILESS_MAIN(TstMigrations)
#include "tst_migrations.moc"
