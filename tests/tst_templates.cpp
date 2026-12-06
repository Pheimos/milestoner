#include "storage/database.h"
#include "storage/migrations.h"
#include "storage/templates.h"

#include <QSqlDatabase>
#include <QStringList>
#include <QTest>

#include <optional>

using namespace milestoner::storage;

namespace {

// Opens a fresh in-memory database with every migration applied. The handle is not
// open if that fails.
QSqlDatabase openMigrated(const QString &connection)
{
    QSqlDatabase db = openDatabase(QStringLiteral(":memory:"), connection);
    if (db.isOpen() && applyMigrations(db) != std::optional<int>(2)) {
        db.close();
    }
    return db;
}

// The names of the templates as listTemplates returns them; a failed read is one
// entry that no test expects.
QStringList templateNames(const QSqlDatabase &db)
{
    const std::optional<QList<Template>> templates = listTemplates(db);
    if (!templates) {
        return {QStringLiteral("<listTemplates failed>")};
    }
    QStringList names;
    for (const Template &t : *templates) {
        names.append(t.name);
    }
    return names;
}

} // namespace

class TstTemplates : public QObject
{
    Q_OBJECT

private slots:
    void createStoresTheTrimmedName();
    void refusedNamesChangeNothing();
    void rename();
    void listIsOrderedByName();
    void deleteRemovesThatTemplateOnly();
};

void TstTemplates::createStoresTheTrimmedName()
{
    const QString connection = QStringLiteral("create");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());

        const WriteResult created = createTemplate(db, QStringLiteral("  Any%  "));
        QCOMPARE(created.status, WriteStatus::Ok);

        const std::optional<QList<Template>> templates = listTemplates(db);
        QVERIFY(templates.has_value());
        QCOMPARE(templates->size(), 1);
        QCOMPARE(templates->at(0).id, created.id);
        QCOMPARE(templates->at(0).name, QStringLiteral("Any%"));
    }
    closeDatabase(connection);
}

void TstTemplates::refusedNamesChangeNothing()
{
    const QString connection = QStringLiteral("refused");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        QCOMPARE(createTemplate(db, QStringLiteral("Any%")).status, WriteStatus::Ok);
        const QStringList before({QStringLiteral("Any%")});

        const WriteResult invalid = createTemplate(db, QStringLiteral("a_b"));
        QCOMPARE(invalid.status, WriteStatus::NameInvalid);
        QCOMPARE(invalid.id, qint64(0));
        QCOMPARE(templateNames(db), before);

        QCOMPARE(createTemplate(db, QStringLiteral("   ")).status, WriteStatus::NameEmpty);
        QCOMPARE(templateNames(db), before);

        QCOMPARE(createTemplate(db, QStringLiteral("Any%")).status, WriteStatus::NameTaken);
        QCOMPARE(templateNames(db), before);
    }
    closeDatabase(connection);
}

void TstTemplates::rename()
{
    const QString connection = QStringLiteral("rename");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const WriteResult first = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(first.status, WriteStatus::Ok);
        const WriteResult other = createTemplate(db, QStringLiteral("Glitchless"));
        QCOMPARE(other.status, WriteStatus::Ok);

        const WriteResult renamed = renameTemplate(db, first.id, QStringLiteral("100%"));
        QCOMPARE(renamed.status, WriteStatus::Ok);
        QCOMPARE(renamed.id, first.id);
        const std::optional<QList<Template>> templates = listTemplates(db);
        QVERIFY(templates.has_value());
        QCOMPARE(templates->size(), 2);
        QCOMPARE(templates->at(0).id, first.id);
        QCOMPARE(templates->at(0).name, QStringLiteral("100%"));
        QCOMPARE(templates->at(1).id, other.id);
        QCOMPARE(templates->at(1).name, QStringLiteral("Glitchless"));

        const QStringList before({QStringLiteral("100%"), QStringLiteral("Glitchless")});
        QCOMPARE(renameTemplate(db, first.id, QStringLiteral("Glitchless")).status,
                 WriteStatus::NameTaken);
        QCOMPARE(templateNames(db), before);
        QCOMPARE(renameTemplate(db, first.id, QStringLiteral("a_b")).status,
                 WriteStatus::NameInvalid);
        QCOMPARE(templateNames(db), before);
        QCOMPARE(renameTemplate(db, 999, QStringLiteral("Other")).status, WriteStatus::Failed);
        QCOMPARE(templateNames(db), before);
    }
    closeDatabase(connection);
}

void TstTemplates::listIsOrderedByName()
{
    const QString connection = QStringLiteral("order");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        for (const QString &name : {QStringLiteral("Zelda"), QStringLiteral("any%"),
                                    QStringLiteral("Any%"), QStringLiteral("100%")}) {
            QCOMPARE(createTemplate(db, name).status, WriteStatus::Ok);
        }

        QCOMPARE(templateNames(db),
                 QStringList({QStringLiteral("100%"), QStringLiteral("Any%"),
                              QStringLiteral("any%"), QStringLiteral("Zelda")}));
    }
    closeDatabase(connection);
}

void TstTemplates::deleteRemovesThatTemplateOnly()
{
    const QString connection = QStringLiteral("delete");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const WriteResult first = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(first.status, WriteStatus::Ok);
        QCOMPARE(createTemplate(db, QStringLiteral("Glitchless")).status, WriteStatus::Ok);

        QVERIFY(deleteTemplate(db, first.id));
        QCOMPARE(templateNames(db), QStringList({QStringLiteral("Glitchless")}));

        QVERIFY(!deleteTemplate(db, 999));
        QCOMPARE(templateNames(db), QStringList({QStringLiteral("Glitchless")}));
    }
    closeDatabase(connection);
}

QTEST_GUILESS_MAIN(TstTemplates)
#include "tst_templates.moc"
