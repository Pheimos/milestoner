#include "storage/database.h"
#include "storage/migrations.h"

#include <QMetaType>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QTest>
#include <QVariant>

#include <optional>

using milestoner::storage::applyMigrations;
using milestoner::storage::closeDatabase;
using milestoner::storage::openDatabase;

namespace {

const QString insertStatement = QStringLiteral("INSERT INTO template (name) VALUES (?)");

// Inserts one template with a bound name. Returns the database's error text,
// which is empty when the insert was accepted.
struct InsertResult
{
    bool accepted;
    QString databaseText;
};

InsertResult insertTemplate(const QSqlDatabase &db, const QVariant &name)
{
    QSqlQuery query(db);
    if (!query.prepare(insertStatement)) {
        return {false, QStringLiteral("prepare failed: ") + query.lastError().text()};
    }
    query.addBindValue(name);
    const bool accepted = query.exec();
    return {accepted, query.lastError().databaseText()};
}

// The number of rows in `template`, or -1 if it cannot be read.
int templateCount(const QSqlDatabase &db)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT count(*) FROM template")) || !query.next()) {
        return -1;
    }
    return query.value(0).toInt();
}

} // namespace

class TstTemplateSchema : public QObject
{
    Q_OBJECT

private slots:
    void duplicateNameIsRefused();
    void nameDifferingOnlyInCaseIsAccepted();
    void nullNameIsRefused();
};

void TstTemplateSchema::duplicateNameIsRefused()
{
    const QString connection = QStringLiteral("duplicate");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));

        const InsertResult first = insertTemplate(db, QStringLiteral("Any%"));
        QVERIFY2(first.accepted, qPrintable(first.databaseText));
        QCOMPARE(templateCount(db), 1);

        const InsertResult second = insertTemplate(db, QStringLiteral("Any%"));
        QVERIFY(!second.accepted);
        QVERIFY2(second.databaseText.contains(QStringLiteral("UNIQUE constraint failed")),
                 qPrintable(second.databaseText));
        qInfo().noquote() << "database text of the refusal:" << second.databaseText;
        QCOMPARE(templateCount(db), 1);
    }
    closeDatabase(connection);
}

void TstTemplateSchema::nameDifferingOnlyInCaseIsAccepted()
{
    const QString connection = QStringLiteral("case");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));

        const InsertResult upper = insertTemplate(db, QStringLiteral("Any%"));
        QVERIFY2(upper.accepted, qPrintable(upper.databaseText));
        const InsertResult lower = insertTemplate(db, QStringLiteral("any%"));
        QVERIFY2(lower.accepted, qPrintable(lower.databaseText));

        QSqlQuery query(db);
        QVERIFY2(query.exec(QStringLiteral("SELECT name FROM template ORDER BY id")),
                 qPrintable(query.lastError().text()));
        QStringList names;
        while (query.next()) {
            names.append(query.value(0).toString());
        }
        QCOMPARE(names, QStringList({QStringLiteral("Any%"), QStringLiteral("any%")}));
    }
    closeDatabase(connection);
}

void TstTemplateSchema::nullNameIsRefused()
{
    const QString connection = QStringLiteral("null");
    {
        QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
        QVERIFY(db.isOpen());
        QCOMPARE(applyMigrations(db), std::optional<int>(2));

        const InsertResult result = insertTemplate(db, QVariant(QMetaType::fromType<QString>()));
        QVERIFY(!result.accepted);
        QVERIFY2(result.databaseText.contains(QStringLiteral("NOT NULL constraint failed")),
                 qPrintable(result.databaseText));
        qInfo().noquote() << "database text of the refusal:" << result.databaseText;
        QCOMPARE(templateCount(db), 0);
    }
    closeDatabase(connection);
}

QTEST_GUILESS_MAIN(TstTemplateSchema)
#include "tst_template_schema.moc"
