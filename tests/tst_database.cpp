#include "storage/database.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

using milestoner::storage::closeDatabase;
using milestoner::storage::openDatabase;

class TstDatabase : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void opensInMemoryWithForeignKeysOn();
    void enforcesForeignKeys();
    void createsMissingFile();
    void failsWhenDirectoryIsMissing();
};

void TstDatabase::initTestCase()
{
    QVERIFY(QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE")));

    const QString connection = QStringLiteral("init");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral("SELECT sqlite_version()")),
                 qPrintable(query.lastError().text()));
        QVERIFY(query.next());
        qInfo().noquote() << "SQLite version reported through QSQLITE:"
                          << query.value(0).toString();
    }
    closeDatabase(connection);
}

void TstDatabase::opensInMemoryWithForeignKeysOn()
{
    const QString connection = QStringLiteral("memory");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral("PRAGMA foreign_keys")),
                 qPrintable(query.lastError().text()));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 1);
    }
    closeDatabase(connection);
    QVERIFY(!QSqlDatabase::contains(connection));
}

void TstDatabase::enforcesForeignKeys()
{
    const QString connection = QStringLiteral("foreign-keys");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral("CREATE TABLE parent (id INTEGER PRIMARY KEY)")),
                 qPrintable(query.lastError().text()));
        QVERIFY2(query.exec(QStringLiteral(
                     "CREATE TABLE child (parent_id INTEGER NOT NULL REFERENCES parent (id))")),
                 qPrintable(query.lastError().text()));

        QVERIFY(query.prepare(QStringLiteral("INSERT INTO child (parent_id) VALUES (?)")));
        query.addBindValue(1);
        QVERIFY(!query.exec());
        QVERIFY2(query.lastError().databaseText().contains(
                     QStringLiteral("FOREIGN KEY constraint failed")),
                 qPrintable(query.lastError().databaseText()));

        QVERIFY2(query.exec(QStringLiteral("SELECT count(*) FROM child")),
                 qPrintable(query.lastError().text()));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 0);
    }
    closeDatabase(connection);
}

void TstDatabase::createsMissingFile()
{
    QVERIFY(QDir().mkpath(QStringLiteral(MILESTONER_TEST_DATA_DIR)));
    QTemporaryDir dir(QStringLiteral(MILESTONER_TEST_DATA_DIR "/tst_database-XXXXXX"));
    QVERIFY2(dir.isValid(), qPrintable(dir.errorString()));

    const QString path = dir.filePath(QStringLiteral("created.sqlite"));
    QVERIFY(!QFileInfo::exists(path));

    const QString connection = QStringLiteral("file");
    {
        QSqlDatabase db = openDatabase(path, connection);
        QVERIFY(db.isOpen());
    }
    closeDatabase(connection);
    QVERIFY(QFileInfo::exists(path));
}

void TstDatabase::failsWhenDirectoryIsMissing()
{
    QVERIFY(QDir().mkpath(QStringLiteral(MILESTONER_TEST_DATA_DIR)));
    QTemporaryDir dir(QStringLiteral(MILESTONER_TEST_DATA_DIR "/tst_database-XXXXXX"));
    QVERIFY2(dir.isValid(), qPrintable(dir.errorString()));

    const QString path = dir.filePath(QStringLiteral("missing/unreachable.sqlite"));
    const QString connection = QStringLiteral("missing-directory");
    {
        QSqlDatabase db = openDatabase(path, connection);
        QVERIFY(!db.isOpen());
    }
    QVERIFY(!QSqlDatabase::contains(connection));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("missing"))));
}

QTEST_GUILESS_MAIN(TstDatabase)
#include "tst_database.moc"
