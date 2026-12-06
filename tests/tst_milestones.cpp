#include "storage/database.h"
#include "storage/migrations.h"
#include "storage/milestones.h"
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

// The names of a template's milestones as listMilestones returns them; a failed read
// is one entry that no test expects.
QStringList milestoneNames(const QSqlDatabase &db, qint64 templateId)
{
    const std::optional<QList<Milestone>> milestones = listMilestones(db, templateId);
    if (!milestones) {
        return {QStringLiteral("<listMilestones failed>")};
    }
    QStringList names;
    for (const Milestone &milestone : *milestones) {
        names.append(milestone.name);
    }
    return names;
}

// The id of the milestone with this name in the template, or 0.
qint64 milestoneId(const QSqlDatabase &db, qint64 templateId, const QString &name)
{
    const std::optional<QList<Milestone>> milestones = listMilestones(db, templateId);
    if (milestones) {
        for (const Milestone &milestone : *milestones) {
            if (milestone.name == name) {
                return milestone.id;
            }
        }
    }
    return 0;
}

// Adds the milestones in the order given; false if one is not accepted.
bool addMilestones(const QSqlDatabase &db, qint64 templateId, const QStringList &names)
{
    for (const QString &name : names) {
        if (addMilestone(db, templateId, name).status != WriteStatus::Ok) {
            return false;
        }
    }
    return true;
}

} // namespace

class TstMilestones : public QObject
{
    Q_OBJECT

private slots:
    void addAppendsAtTheEnd();
    void names();
    void rename();
    void move_data();
    void move();
    void deleteKeepsTheOrderOfTheOthers();
};

void TstMilestones::addAppendsAtTheEnd()
{
    const QString connection = QStringLiteral("add");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        QCOMPARE(milestoneNames(db, t.id), QStringList());

        // The first milestone of a template (design check C3).
        const WriteResult start = addMilestone(db, t.id, QStringLiteral("  Start  "));
        QCOMPARE(start.status, WriteStatus::Ok);
        const std::optional<QList<Milestone>> first = listMilestones(db, t.id);
        QVERIFY(first.has_value());
        QCOMPARE(first->size(), 1);
        QCOMPARE(first->at(0).id, start.id);
        QCOMPARE(first->at(0).name, QStringLiteral("Start"));

        QCOMPARE(addMilestone(db, t.id, QStringLiteral("Boss")).status, WriteStatus::Ok);
        QCOMPARE(addMilestone(db, t.id, QStringLiteral("End")).status, WriteStatus::Ok);
        QCOMPARE(milestoneNames(db, t.id),
                 QStringList({QStringLiteral("Start"), QStringLiteral("Boss"),
                              QStringLiteral("End")}));
    }
    closeDatabase(connection);
}

void TstMilestones::names()
{
    const QString connection = QStringLiteral("names");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const WriteResult first = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(first.status, WriteStatus::Ok);
        const WriteResult second = createTemplate(db, QStringLiteral("Glitchless"));
        QCOMPARE(second.status, WriteStatus::Ok);
        QCOMPARE(addMilestone(db, first.id, QStringLiteral("Boss")).status, WriteStatus::Ok);
        const QStringList before({QStringLiteral("Boss")});

        QCOMPARE(addMilestone(db, first.id, QStringLiteral("a_b")).status,
                 WriteStatus::NameInvalid);
        QCOMPARE(milestoneNames(db, first.id), before);

        QCOMPARE(addMilestone(db, first.id, QStringLiteral("Boss")).status,
                 WriteStatus::NameTaken);
        QCOMPARE(milestoneNames(db, first.id), before);

        QCOMPARE(addMilestone(db, second.id, QStringLiteral("Boss")).status, WriteStatus::Ok);
        QCOMPARE(milestoneNames(db, second.id), before);
        QCOMPARE(milestoneNames(db, first.id), before);

        QCOMPARE(addMilestone(db, 999, QStringLiteral("Boss")).status, WriteStatus::Failed);
        QCOMPARE(milestoneNames(db, 999), QStringList());
    }
    closeDatabase(connection);
}

void TstMilestones::rename()
{
    const QString connection = QStringLiteral("rename");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        QVERIFY(addMilestones(db, t.id, {QStringLiteral("Start"), QStringLiteral("Boss"),
                                         QStringLiteral("End")}));
        const qint64 boss = milestoneId(db, t.id, QStringLiteral("Boss"));

        const WriteResult renamed = renameMilestone(db, boss, QStringLiteral("Final boss"));
        QCOMPARE(renamed.status, WriteStatus::Ok);
        QCOMPARE(renamed.id, boss);
        const std::optional<QList<Milestone>> milestones = listMilestones(db, t.id);
        QVERIFY(milestones.has_value());
        QCOMPARE(milestones->size(), 3);
        QCOMPARE(milestones->at(0).name, QStringLiteral("Start"));
        QCOMPARE(milestones->at(1).id, boss);
        QCOMPARE(milestones->at(1).name, QStringLiteral("Final boss"));
        QCOMPARE(milestones->at(2).name, QStringLiteral("End"));

        QCOMPARE(renameMilestone(db, boss, QStringLiteral("Start")).status,
                 WriteStatus::NameTaken);
        QCOMPARE(milestoneNames(db, t.id),
                 QStringList({QStringLiteral("Start"), QStringLiteral("Final boss"),
                              QStringLiteral("End")}));
    }
    closeDatabase(connection);
}

void TstMilestones::move_data()
{
    QTest::addColumn<QString>("milestone");   // empty: the id 999, which does not exist
    QTest::addColumn<int>("index");
    QTest::addColumn<bool>("moved");
    QTest::addColumn<QStringList>("order");

    const QStringList unchanged({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"),
                                 QStringLiteral("D")});

    QTest::newRow("D to 0") << QStringLiteral("D") << 0 << true
                            << QStringList({QStringLiteral("D"), QStringLiteral("A"),
                                            QStringLiteral("B"), QStringLiteral("C")});
    QTest::newRow("A to 3") << QStringLiteral("A") << 3 << true
                            << QStringList({QStringLiteral("B"), QStringLiteral("C"),
                                            QStringLiteral("D"), QStringLiteral("A")});
    QTest::newRow("B to 2") << QStringLiteral("B") << 2 << true
                            << QStringList({QStringLiteral("A"), QStringLiteral("C"),
                                            QStringLiteral("B"), QStringLiteral("D")});
    QTest::newRow("B to 1, where it stands") << QStringLiteral("B") << 1 << true << unchanged;
    QTest::newRow("to 4, past the end") << QStringLiteral("B") << 4 << false << unchanged;
    QTest::newRow("to -1") << QStringLiteral("B") << -1 << false << unchanged;
    QTest::newRow("id 999") << QString() << 0 << false << unchanged;
}

void TstMilestones::move()
{
    QFETCH(QString, milestone);
    QFETCH(int, index);
    QFETCH(bool, moved);
    QFETCH(QStringList, order);

    const QString connection = QStringLiteral("move");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        const WriteResult other = createTemplate(db, QStringLiteral("Glitchless"));
        QCOMPARE(other.status, WriteStatus::Ok);
        // Added in turns, so that the two templates' rows lie between each other.
        QVERIFY(addMilestones(db, t.id, {QStringLiteral("A"), QStringLiteral("B")}));
        QVERIFY(addMilestones(db, other.id, {QStringLiteral("X"), QStringLiteral("Y")}));
        QVERIFY(addMilestones(db, t.id, {QStringLiteral("C"), QStringLiteral("D")}));
        QVERIFY(addMilestones(db, other.id, {QStringLiteral("Z")}));

        const qint64 id = milestone.isEmpty() ? 999 : milestoneId(db, t.id, milestone);
        QVERIFY(id != 0);
        QCOMPARE(moveMilestone(db, id, index), moved);

        QCOMPARE(milestoneNames(db, t.id), order);
        QCOMPARE(milestoneNames(db, other.id),
                 QStringList({QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")}));
    }
    closeDatabase(connection);
}

void TstMilestones::deleteKeepsTheOrderOfTheOthers()
{
    const QString connection = QStringLiteral("delete");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        QVERIFY(addMilestones(db, t.id, {QStringLiteral("A"), QStringLiteral("B"),
                                         QStringLiteral("C"), QStringLiteral("D")}));

        QVERIFY(deleteMilestone(db, milestoneId(db, t.id, QStringLiteral("B"))));
        QCOMPARE(milestoneNames(db, t.id),
                 QStringList({QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("D")}));

        QCOMPARE(addMilestone(db, t.id, QStringLiteral("E")).status, WriteStatus::Ok);
        QCOMPARE(milestoneNames(db, t.id),
                 QStringList({QStringLiteral("A"), QStringLiteral("C"), QStringLiteral("D"),
                              QStringLiteral("E")}));

        QVERIFY(moveMilestone(db, milestoneId(db, t.id, QStringLiteral("D")), 0));
        QCOMPARE(milestoneNames(db, t.id),
                 QStringList({QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("C"),
                              QStringLiteral("E")}));

        QVERIFY(!deleteMilestone(db, 999));
        QCOMPARE(milestoneNames(db, t.id),
                 QStringList({QStringLiteral("D"), QStringLiteral("A"), QStringLiteral("C"),
                              QStringLiteral("E")}));
    }
    closeDatabase(connection);
}

QTEST_GUILESS_MAIN(TstMilestones)
#include "tst_milestones.moc"
