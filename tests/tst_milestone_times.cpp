#include "core/wall_clock.h"
#include "storage/database.h"
#include "storage/migrations.h"
#include "storage/milestone_times.h"
#include "storage/milestones.h"
#include "storage/sessions.h"
#include "storage/templates.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTest>

#include <optional>

using namespace milestoner::storage;

namespace {

// The tests' clock: returns the value the test sets.
class TestClock : public milestoner::core::WallClock
{
public:
    qint64 secondsSinceEpoch() const override { return now; }

    qint64 now = 0;
};

const QString countTemplates = QStringLiteral("SELECT count(*) FROM template");
const QString countMilestones = QStringLiteral("SELECT count(*) FROM milestone");
const QString countSessions = QStringLiteral("SELECT count(*) FROM session");
const QString countTimes = QStringLiteral("SELECT count(*) FROM milestone_time");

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

// The single number a count statement returns, or -1 if it cannot be read.
int count(const QSqlDatabase &db, const QString &statement)
{
    QSqlQuery query(db);
    if (!query.exec(statement) || !query.next()) {
        return -1;
    }
    return query.value(0).toInt();
}

// One milestone of a loaded session as text, "<name>:<time>:<difference>", with "-"
// for a value that is absent; so that a whole session compares in one line.
QStringList loadedTimes(const QSqlDatabase &db, qint64 sessionId)
{
    const std::optional<LoadedSession> loaded = loadSession(db, sessionId);
    if (!loaded) {
        return {QStringLiteral("<loadSession failed>")};
    }
    QStringList lines;
    for (const SessionMilestone &milestone : loaded->milestones) {
        lines.append(QStringLiteral("%1:%2:%3")
                         .arg(milestone.name,
                              milestone.time ? QString::number(*milestone.time)
                                             : QStringLiteral("-"),
                              milestone.difference ? QString::number(*milestone.difference)
                                                   : QStringLiteral("-")));
    }
    return lines;
}

// One template with the milestones M1, M2 and the sessions "Run 1" (created at 100),
// "Run 2" (at 200); a second template with the milestone N1 and the session "Run X".
// The ids are 0 until create() has filled them.
struct Rows
{
    qint64 templateId = 0;
    qint64 m1 = 0;
    qint64 m2 = 0;
    qint64 run1 = 0;
    qint64 run2 = 0;
    qint64 otherTemplateId = 0;
    qint64 n1 = 0;
    qint64 runX = 0;

    bool create(const QSqlDatabase &db)
    {
        TestClock clock;
        templateId = createTemplate(db, QStringLiteral("Any%")).id;
        m1 = addMilestone(db, templateId, QStringLiteral("M1")).id;
        m2 = addMilestone(db, templateId, QStringLiteral("M2")).id;
        clock.now = 100;
        run1 = createSession(db, clock, templateId, QStringLiteral("Run 1")).id;
        clock.now = 200;
        run2 = createSession(db, clock, templateId, QStringLiteral("Run 2")).id;
        otherTemplateId = createTemplate(db, QStringLiteral("Glitchless")).id;
        n1 = addMilestone(db, otherTemplateId, QStringLiteral("N1")).id;
        clock.now = 50;
        runX = createSession(db, clock, otherTemplateId, QStringLiteral("Run X")).id;
        // A refused or failed write returns the id 0.
        return templateId != 0 && m1 != 0 && m2 != 0 && run1 != 0 && run2 != 0
               && otherTemplateId != 0 && n1 != 0 && runX != 0;
    }

    // A time for every milestone in every session: five rows.
    bool setAllTimes(const QSqlDatabase &db) const
    {
        return setMilestoneTime(db, run1, m1, 10, std::nullopt)
               && setMilestoneTime(db, run1, m2, 20, 1)
               && setMilestoneTime(db, run2, m1, 11, -1)
               && setMilestoneTime(db, run2, m2, 21, 0)
               && setMilestoneTime(db, runX, n1, 30, std::nullopt);
    }
};

// The sessions of the best earlier session tests: A to E of one template, created at
// 100 to 500, and X of a second template, created at 50.
struct BestRows
{
    qint64 templateId = 0;
    qint64 m1 = 0;
    qint64 m2 = 0;
    qint64 a = 0;
    qint64 b = 0;
    qint64 c = 0;
    qint64 d = 0;
    qint64 e = 0;
    qint64 x = 0;

    bool create(const QSqlDatabase &db)
    {
        TestClock clock;
        templateId = createTemplate(db, QStringLiteral("Any%")).id;
        m1 = addMilestone(db, templateId, QStringLiteral("M1")).id;
        m2 = addMilestone(db, templateId, QStringLiteral("M2")).id;
        clock.now = 100;
        a = createSession(db, clock, templateId, QStringLiteral("A")).id;
        clock.now = 200;
        b = createSession(db, clock, templateId, QStringLiteral("B")).id;
        clock.now = 300;
        c = createSession(db, clock, templateId, QStringLiteral("C")).id;
        clock.now = 400;
        d = createSession(db, clock, templateId, QStringLiteral("D")).id;
        clock.now = 500;
        e = createSession(db, clock, templateId, QStringLiteral("E")).id;

        const qint64 otherTemplateId = createTemplate(db, QStringLiteral("Glitchless")).id;
        const qint64 n1 = addMilestone(db, otherTemplateId, QStringLiteral("N1")).id;
        clock.now = 50;
        x = createSession(db, clock, otherTemplateId, QStringLiteral("X")).id;

        return templateId != 0 && m1 != 0 && m2 != 0 && a != 0 && b != 0 && c != 0 && d != 0
               && e != 0 && otherTemplateId != 0 && n1 != 0 && x != 0
               && setMilestoneTime(db, a, m2, 50, std::nullopt)
               && setMilestoneTime(db, b, m2, 40, std::nullopt)
               && setMilestoneTime(db, d, m2, 60, std::nullopt)
               && setMilestoneTime(db, e, m2, 10, std::nullopt)
               && setMilestoneTime(db, c, m1, 5, std::nullopt)
               && setMilestoneTime(db, x, n1, 1, std::nullopt);
    }
};

} // namespace

class TstMilestoneTimes : public QObject
{
    Q_OBJECT

private slots:
    void setStoresAndReplaces();
    void clearRemovesThatTimeOnly();
    void resetClearsTheSessionOnly();
    void movingAMilestoneKeepsTheTimes();
    void deletingAMilestoneRemovesItsTimesOnly();
    void deletingASessionRemovesItsTimesOnly();
    void deletingATemplateRemovesEverythingOfIt();
    void bestEarlierSession();
    void bestEarlierSessionWithEqualTimes();
    void bestEarlierSessionFollowsTheLastMilestone();
};

void TstMilestoneTimes::setStoresAndReplaces()
{
    const QString connection = QStringLiteral("set");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        Rows rows;
        QVERIFY(rows.create(db));

        QVERIFY(setMilestoneTime(db, rows.run1, rows.m1, 754, -12));
        QVERIFY(setMilestoneTime(db, rows.run1, rows.m2, 900, std::nullopt));
        QCOMPARE(loadedTimes(db, rows.run1),
                 QStringList({QStringLiteral("M1:754:-12"), QStringLiteral("M2:900:-")}));
        QCOMPARE(count(db, countTimes), 2);

        // A difference of 0 is a value, not absent.
        QVERIFY(setMilestoneTime(db, rows.run1, rows.m1, 800, 0));
        QCOMPARE(loadedTimes(db, rows.run1),
                 QStringList({QStringLiteral("M1:800:0"), QStringLiteral("M2:900:-")}));
        QCOMPARE(count(db, countTimes), 2);

        // The other session has no times.
        QCOMPARE(loadedTimes(db, rows.run2),
                 QStringList({QStringLiteral("M1:-:-"), QStringLiteral("M2:-:-")}));
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::clearRemovesThatTimeOnly()
{
    const QString connection = QStringLiteral("clear");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        Rows rows;
        QVERIFY(rows.create(db));
        QVERIFY(setMilestoneTime(db, rows.run1, rows.m1, 754, -12));
        QVERIFY(setMilestoneTime(db, rows.run1, rows.m2, 900, 3));

        QVERIFY(clearMilestoneTime(db, rows.run1, rows.m1));
        QCOMPARE(loadedTimes(db, rows.run1),
                 QStringList({QStringLiteral("M1:-:-"), QStringLiteral("M2:900:3")}));

        // Clearing a time that is not set succeeds and changes nothing.
        QVERIFY(clearMilestoneTime(db, rows.run1, rows.m1));
        QCOMPARE(loadedTimes(db, rows.run1),
                 QStringList({QStringLiteral("M1:-:-"), QStringLiteral("M2:900:3")}));
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::resetClearsTheSessionOnly()
{
    const QString connection = QStringLiteral("reset");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        Rows rows;
        QVERIFY(rows.create(db));
        QVERIFY(storeElapsed(db, rows.run1, 500));
        QVERIFY(setMilestoneTime(db, rows.run1, rows.m1, 100, std::nullopt));
        QVERIFY(setMilestoneTime(db, rows.run1, rows.m2, 400, -5));
        QVERIFY(storeElapsed(db, rows.run2, 77));
        QVERIFY(setMilestoneTime(db, rows.run2, rows.m1, 70, 2));

        QVERIFY(resetSession(db, rows.run1));

        const std::optional<LoadedSession> first = loadSession(db, rows.run1);
        QVERIFY(first.has_value());
        QCOMPARE(first->session.elapsed, qint64(0));
        QCOMPARE(loadedTimes(db, rows.run1),
                 QStringList({QStringLiteral("M1:-:-"), QStringLiteral("M2:-:-")}));

        const std::optional<LoadedSession> second = loadSession(db, rows.run2);
        QVERIFY(second.has_value());
        QCOMPARE(second->session.elapsed, qint64(77));
        QCOMPARE(loadedTimes(db, rows.run2),
                 QStringList({QStringLiteral("M1:70:2"), QStringLiteral("M2:-:-")}));

        QVERIFY(!resetSession(db, 999));
        QCOMPARE(count(db, countTimes), 1);
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::movingAMilestoneKeepsTheTimes()
{
    const QString connection = QStringLiteral("move");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        Rows rows;
        QVERIFY(rows.create(db));
        QVERIFY(setMilestoneTime(db, rows.run1, rows.m1, 754, -12));
        QVERIFY(setMilestoneTime(db, rows.run1, rows.m2, 900, std::nullopt));

        QVERIFY(moveMilestone(db, rows.m2, 0));

        QCOMPARE(loadedTimes(db, rows.run1),
                 QStringList({QStringLiteral("M2:900:-"), QStringLiteral("M1:754:-12")}));
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::deletingAMilestoneRemovesItsTimesOnly()
{
    const QString connection = QStringLiteral("delete-milestone");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        Rows rows;
        QVERIFY(rows.create(db));
        QVERIFY(rows.setAllTimes(db));
        QCOMPARE(count(db, countTimes), 5);

        QVERIFY(deleteMilestone(db, rows.m1));

        QCOMPARE(loadedTimes(db, rows.run1), QStringList({QStringLiteral("M2:20:1")}));
        QCOMPARE(loadedTimes(db, rows.run2), QStringList({QStringLiteral("M2:21:0")}));
        QCOMPARE(loadedTimes(db, rows.runX), QStringList({QStringLiteral("N1:30:-")}));
        QCOMPARE(count(db, countTimes), 3);
        QCOMPARE(count(db, countSessions), 3);
        QCOMPARE(count(db, countMilestones), 2);
        QCOMPARE(count(db, countTemplates), 2);
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::deletingASessionRemovesItsTimesOnly()
{
    const QString connection = QStringLiteral("delete-session");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        Rows rows;
        QVERIFY(rows.create(db));
        QVERIFY(rows.setAllTimes(db));

        QVERIFY(deleteSession(db, rows.run1));

        QVERIFY(!loadSession(db, rows.run1).has_value());
        QCOMPARE(loadedTimes(db, rows.run2),
                 QStringList({QStringLiteral("M1:11:-1"), QStringLiteral("M2:21:0")}));
        QCOMPARE(loadedTimes(db, rows.runX), QStringList({QStringLiteral("N1:30:-")}));
        QCOMPARE(count(db, countTimes), 3);
        QCOMPARE(count(db, countSessions), 2);
        QCOMPARE(count(db, countMilestones), 3);
        QCOMPARE(count(db, countTemplates), 2);
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::deletingATemplateRemovesEverythingOfIt()
{
    const QString connection = QStringLiteral("delete-template");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        Rows rows;
        QVERIFY(rows.create(db));
        QVERIFY(rows.setAllTimes(db));

        QVERIFY(deleteTemplate(db, rows.templateId));

        QCOMPARE(count(db, countTemplates), 1);
        QCOMPARE(count(db, countMilestones), 1);
        QCOMPARE(count(db, countSessions), 1);
        QCOMPARE(count(db, countTimes), 1);
        const std::optional<QList<Template>> templates = listTemplates(db);
        QVERIFY(templates.has_value());
        QCOMPARE(templates->size(), 1);
        QCOMPARE(templates->at(0).id, rows.otherTemplateId);
        QCOMPARE(loadedTimes(db, rows.runX), QStringList({QStringLiteral("N1:30:-")}));
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::bestEarlierSession()
{
    const QString connection = QStringLiteral("best");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        BestRows rows;
        QVERIFY(rows.create(db));

        // E is later, C has no time on M2, X is another template.
        const BestEarlierSession ofD = findBestEarlierSession(db, rows.d);
        QVERIFY(ofD.ok);
        QCOMPARE(ofD.sessionId, std::optional<qint64>(rows.b));

        const BestEarlierSession ofB = findBestEarlierSession(db, rows.b);
        QVERIFY(ofB.ok);
        QCOMPARE(ofB.sessionId, std::optional<qint64>(rows.a));

        // The template's first session has none.
        const BestEarlierSession ofA = findBestEarlierSession(db, rows.a);
        QVERIFY(ofA.ok);
        QCOMPARE(ofA.sessionId, std::optional<qint64>());

        const BestEarlierSession ofE = findBestEarlierSession(db, rows.e);
        QVERIFY(ofE.ok);
        QCOMPARE(ofE.sessionId, std::optional<qint64>(rows.b));

        const BestEarlierSession ofNone = findBestEarlierSession(db, 999);
        QVERIFY(ofNone.ok);
        QCOMPARE(ofNone.sessionId, std::optional<qint64>());
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::bestEarlierSessionWithEqualTimes()
{
    const QString connection = QStringLiteral("best-equal");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        BestRows rows;
        QVERIFY(rows.create(db));
        QVERIFY(setMilestoneTime(db, rows.a, rows.m2, 40, std::nullopt));

        // A and B both have 40: the earliest created wins.
        const BestEarlierSession ofD = findBestEarlierSession(db, rows.d);
        QVERIFY(ofD.ok);
        QCOMPARE(ofD.sessionId, std::optional<qint64>(rows.a));
    }
    closeDatabase(connection);
}

void TstMilestoneTimes::bestEarlierSessionFollowsTheLastMilestone()
{
    const QString connection = QStringLiteral("best-moved");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        BestRows rows;
        QVERIFY(rows.create(db));
        QVERIFY(moveMilestone(db, rows.m1, 1));

        // M1 is the last milestone now, and only C has a time on it.
        const BestEarlierSession ofD = findBestEarlierSession(db, rows.d);
        QVERIFY(ofD.ok);
        QCOMPARE(ofD.sessionId, std::optional<qint64>(rows.c));
    }
    closeDatabase(connection);
}

QTEST_GUILESS_MAIN(TstMilestoneTimes)
#include "tst_milestone_times.moc"
