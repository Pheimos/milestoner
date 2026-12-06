#include "storage/milestone_times.h"
#include "storage/milestones.h"
#include "storage/sessions.h"
#include "storage/templates.h"
#include "test_helpers.h"
#include "ui/session_controller.h"

#include <QSignalSpy>
#include <QSqlQuery>
#include <QTest>

using namespace milestoner::storage;
using milestoner::ui::SessionController;

namespace {

using Time = std::optional<qint64>;
const Time none;

// What every function starts from: the template "T" with the milestones M1, M2, M3.
struct Fixture
{
    qint64 templateId = 0;
    qint64 m1 = 0;
    qint64 m2 = 0;
    qint64 m3 = 0;
    bool ok = false;
};

Fixture createFixture(QSqlDatabase db)
{
    Fixture fixture;
    const WriteResult t = createTemplate(db, QStringLiteral("T"));
    const WriteResult m1 = addMilestone(db, t.id, QStringLiteral("M1"));
    const WriteResult m2 = addMilestone(db, t.id, QStringLiteral("M2"));
    const WriteResult m3 = addMilestone(db, t.id, QStringLiteral("M3"));
    fixture.templateId = t.id;
    fixture.m1 = m1.id;
    fixture.m2 = m2.id;
    fixture.m3 = m3.id;
    fixture.ok = t.status == WriteStatus::Ok && m1.status == WriteStatus::Ok
                 && m2.status == WriteStatus::Ok && m3.status == WriteStatus::Ok;
    return fixture;
}

// Creates a session of the fixture's template at the given wall clock time; 0 on failure.
qint64 createSessionAt(QSqlDatabase db, const Fixture &fixture, const QString &name, qint64 created)
{
    TestWallClock clock;
    clock.now = created;
    return createSession(db, clock, fixture.templateId, name).id;
}

// What is stored for a session. A session that cannot be read gives values no test expects.
qint64 storedElapsed(const QSqlDatabase &db, qint64 sessionId)
{
    const std::optional<LoadedSession> loaded = loadSession(db, sessionId);
    return loaded ? loaded->session.elapsed : -1;
}

QList<Time> storedTimes(const QSqlDatabase &db, qint64 sessionId)
{
    QList<Time> times;
    const std::optional<LoadedSession> loaded = loadSession(db, sessionId);
    if (!loaded) {
        return {Time(-1)};
    }
    for (const SessionMilestone &milestone : loaded->milestones) {
        times.append(milestone.time);
    }
    return times;
}

QList<Time> storedDifferences(const QSqlDatabase &db, qint64 sessionId)
{
    QList<Time> differences;
    const std::optional<LoadedSession> loaded = loadSession(db, sessionId);
    if (!loaded) {
        return {Time(-1)};
    }
    for (const SessionMilestone &milestone : loaded->milestones) {
        differences.append(milestone.difference);
    }
    return differences;
}

// What the controller shows.
QList<Time> shownTimes(const SessionController &controller)
{
    QList<Time> times;
    for (const SessionMilestone &milestone : controller.milestones()) {
        times.append(milestone.time);
    }
    return times;
}

QList<Time> shownDifferences(const SessionController &controller)
{
    QList<Time> differences;
    for (const SessionMilestone &milestone : controller.milestones()) {
        differences.append(milestone.difference);
    }
    return differences;
}

QStringList shownNames(const SessionController &controller)
{
    QStringList names;
    for (const SessionMilestone &milestone : controller.milestones()) {
        names.append(milestone.name);
    }
    return names;
}

// The number of rows of a table; -1 when the statement fails.
int rowCount(QSqlDatabase db, const char *table)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM %1").arg(QLatin1String(table)))
        || !query.next()) {
        return -1;
    }
    return query.value(0).toInt();
}

} // namespace

class TstSessionController : public QObject
{
    Q_OBJECT

private slots:
    void timerWithoutASession();
    void startSessionLoadsIt();
    void setWritesTheTimeToTheTarget();
    void setWorksOutTheDifference();
    void clearAndUndo();
    void resetClearsTheSession();
    void elapsedIsStoredEveryTenSeconds();
    void loadingAnotherSessionStoresTheFirst();
    void refreshShowsChangedMilestones();
    void refreshDetachesADeletedSession();
    void refreshDetachesASessionOfADeletedTemplate();
};

void TstSessionController::timerWithoutASession()
{
    const QString connection = QStringLiteral("alone");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        QVERIFY(createFixture(db).ok);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(!controller.hasSession());
        QVERIFY(controller.milestones().isEmpty());
        QCOMPARE(controller.targetRow(), -1);
        QVERIFY(!controller.isRunning());

        QVERIFY(controller.startStop());
        QVERIFY(controller.isRunning());
        clock.now = 5000;
        QCOMPARE(controller.elapsed(), qint64(5));

        QVERIFY(!controller.set());
        QVERIFY(!controller.undo());
        QVERIFY(controller.tick());
        QCOMPARE(rowCount(db, "milestone_time"), 0);
        QCOMPARE(rowCount(db, "session"), 0);

        QVERIFY(controller.reset());
        QCOMPARE(controller.elapsed(), qint64(0));
        QVERIFY(!controller.isRunning());
        clock.now = 9000;
        QCOMPARE(controller.elapsed(), qint64(0));
    }
    closeDatabase(connection);
}

void TstSessionController::startSessionLoadsIt()
{
    const QString connection = QStringLiteral("start");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        QVERIFY(s1 != 0);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QSignalSpy sessionChanged(&controller, &SessionController::sessionChanged);
        QVERIFY(controller.startSession(s1));
        QCOMPARE(sessionChanged.count(), 1);
        QVERIFY(controller.hasSession());
        QCOMPARE(controller.templateName(), QStringLiteral("T"));
        QCOMPARE(controller.sessionName(), QStringLiteral("S1"));
        QCOMPARE(shownNames(controller), QStringList({"M1", "M2", "M3"}));
        QCOMPARE(shownTimes(controller), QList<Time>({none, none, none}));
        QCOMPARE(controller.targetRow(), 0);
        QVERIFY(!controller.targetHasTime());
        QCOMPARE(controller.elapsed(), qint64(0));
        QVERIFY(!controller.isRunning());
        QVERIFY(!controller.canUndo());

        // A session that does not exist leaves the state as it is.
        QVERIFY(!controller.startSession(999));
        QVERIFY(controller.hasSession());
        QCOMPARE(controller.templateName(), QStringLiteral("T"));
        QCOMPARE(controller.sessionName(), QStringLiteral("S1"));
        QCOMPARE(shownNames(controller), QStringList({"M1", "M2", "M3"}));
        QCOMPARE(controller.targetRow(), 0);
        QCOMPARE(controller.elapsed(), qint64(0));
        QVERIFY(!controller.isRunning());
    }
    closeDatabase(connection);
}

void TstSessionController::setWritesTheTimeToTheTarget()
{
    const QString connection = QStringLiteral("set");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s1));
        QVERIFY(controller.startStop());
        QVERIFY(controller.isRunning());

        // The first milestone without a time.
        QSignalSpy sessionChanged(&controller, &SessionController::sessionChanged);
        QSignalSpy targetChanged(&controller, &SessionController::targetChanged);
        clock.now = 60000;
        QVERIFY(controller.set());
        QCOMPARE(sessionChanged.count(), 1);
        QCOMPARE(storedTimes(db, s1), QList<Time>({60, none, none}));
        QCOMPARE(storedDifferences(db, s1), QList<Time>({none, none, none}));
        QCOMPARE(storedElapsed(db, s1), qint64(60));
        QCOMPARE(shownTimes(controller), QList<Time>({60, none, none}));
        QCOMPARE(controller.targetRow(), 1);
        QVERIFY(controller.canUndo());

        // The row the user clicked; afterwards the first one without a time again.
        controller.selectTarget(2);
        QCOMPARE(targetChanged.count(), 1);
        QCOMPARE(sessionChanged.count(), 1);
        QCOMPARE(controller.targetRow(), 2);
        clock.now = 150000;
        QVERIFY(controller.set());
        QCOMPARE(storedTimes(db, s1), QList<Time>({60, none, 150}));
        QCOMPARE(storedElapsed(db, s1), qint64(150));
        QCOMPARE(controller.targetRow(), 1);

        // Set works while the timer is stopped.
        clock.now = 170000;
        QVERIFY(controller.startStop());
        QVERIFY(!controller.isRunning());
        clock.now = 200000;
        QVERIFY(controller.set());
        QCOMPARE(storedTimes(db, s1), QList<Time>({60, 170, 150}));
        QCOMPARE(storedElapsed(db, s1), qint64(170));

        // Every milestone has a time: no target, until a row is clicked.
        QCOMPARE(controller.targetRow(), -1);
        QVERIFY(!controller.set());
        controller.selectTarget(0);
        QCOMPARE(controller.targetRow(), 0);
        QVERIFY(controller.targetHasTime());
    }
    closeDatabase(connection);
}

void TstSessionController::setWorksOutTheDifference()
{
    const QString connection = QStringLiteral("difference");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        QVERIFY(setMilestoneTime(db, s1, fixture.m1, 100, std::nullopt));
        QVERIFY(setMilestoneTime(db, s1, fixture.m2, 200, std::nullopt));
        QVERIFY(setMilestoneTime(db, s1, fixture.m3, 300, std::nullopt));
        const qint64 s2 = createSessionAt(db, fixture, QStringLiteral("S2"), 200);
        TestWallClock wallClock;
        wallClock.now = 300;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s2));
        QVERIFY(controller.startStop());
        clock.now = 88000;
        QVERIFY(controller.set());
        clock.now = 225000;
        QVERIFY(controller.set());
        clock.now = 300000;
        QVERIFY(controller.set());
        QCOMPARE(storedTimes(db, s2), QList<Time>({88, 225, 300}));
        QCOMPARE(storedDifferences(db, s2), QList<Time>({-12, 25, 0}));
        QCOMPARE(shownDifferences(controller), QList<Time>({-12, 25, 0}));

        // A difference is stored: it does not follow a later change of the best session.
        QVERIFY(setMilestoneTime(db, s1, fixture.m1, 50, std::nullopt));
        QVERIFY(controller.continueSession(s2));
        QCOMPARE(shownTimes(controller), QList<Time>({88, 225, 300}));
        QCOMPARE(shownDifferences(controller), QList<Time>({-12, 25, 0}));

        // Set again, it is worked out anew.
        QCOMPARE(controller.elapsed(), qint64(300));
        QVERIFY(controller.startStop());
        clock.now = 400000;
        QCOMPARE(controller.elapsed(), qint64(400));
        controller.selectTarget(0);
        QVERIFY(controller.targetHasTime());
        QVERIFY(controller.set());
        QCOMPARE(storedTimes(db, s2), QList<Time>({400, 225, 300}));
        QCOMPARE(storedDifferences(db, s2), QList<Time>({350, 25, 0}));
        QCOMPARE(shownDifferences(controller), QList<Time>({350, 25, 0}));
    }
    closeDatabase(connection);
}

void TstSessionController::clearAndUndo()
{
    const QString connection = QStringLiteral("clear-undo");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        // The best earlier session: M1 at 70, so that 60 gives -10 and 90 gives 20.
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        QVERIFY(setMilestoneTime(db, s1, fixture.m1, 70, std::nullopt));
        QVERIFY(setMilestoneTime(db, s1, fixture.m3, 300, std::nullopt));
        const qint64 s2 = createSessionAt(db, fixture, QStringLiteral("S2"), 200);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s2));
        QVERIFY(controller.startStop());

        // A row without a time: nothing to clear, no Undo step.
        QVERIFY(controller.clear(1));
        QVERIFY(!controller.canUndo());

        clock.now = 60000;
        QVERIFY(controller.set());
        QCOMPARE(storedTimes(db, s2), QList<Time>({60, none, none}));
        QCOMPARE(storedDifferences(db, s2), QList<Time>({-10, none, none}));

        // A Set over 60 at 90; Undo gives 60 with its old difference.
        controller.selectTarget(0);
        clock.now = 90000;
        QVERIFY(controller.set());
        QCOMPARE(storedTimes(db, s2), QList<Time>({90, none, none}));
        QCOMPARE(storedDifferences(db, s2), QList<Time>({20, none, none}));
        QVERIFY(controller.undo());
        QCOMPARE(storedTimes(db, s2), QList<Time>({60, none, none}));
        QCOMPARE(storedDifferences(db, s2), QList<Time>({-10, none, none}));
        QCOMPARE(shownTimes(controller), QList<Time>({60, none, none}));
        QCOMPARE(shownDifferences(controller), QList<Time>({-10, none, none}));

        // Clear removes the time and stores the elapsed time.
        clock.now = 95000;
        QVERIFY(controller.clear(0));
        QCOMPARE(storedTimes(db, s2), QList<Time>({none, none, none}));
        QCOMPARE(shownTimes(controller), QList<Time>({none, none, none}));
        QCOMPARE(storedElapsed(db, s2), qint64(95));
        QCOMPARE(controller.targetRow(), 0);

        // Undo of the Clear: 60 with the same difference.
        QVERIFY(controller.undo());
        QCOMPARE(storedTimes(db, s2), QList<Time>({60, none, none}));
        QCOMPARE(storedDifferences(db, s2), QList<Time>({-10, none, none}));
        QCOMPARE(shownDifferences(controller), QList<Time>({-10, none, none}));

        // Undo of the first Set: no time.
        QVERIFY(controller.canUndo());
        QVERIFY(controller.undo());
        QCOMPARE(storedTimes(db, s2), QList<Time>({none, none, none}));
        QCOMPARE(shownTimes(controller), QList<Time>({none, none, none}));

        // Nothing is left.
        QVERIFY(!controller.canUndo());
        QVERIFY(!controller.undo());
    }
    closeDatabase(connection);
}

void TstSessionController::resetClearsTheSession()
{
    const QString connection = QStringLiteral("reset");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s1));
        QVERIFY(controller.startStop());
        clock.now = 200000;
        QVERIFY(controller.set());
        clock.now = 500000;
        QVERIFY(controller.set());
        QCOMPARE(storedTimes(db, s1), QList<Time>({200, 500, none}));
        QCOMPARE(storedElapsed(db, s1), qint64(500));
        QVERIFY(controller.canUndo());

        QVERIFY(controller.reset());
        QCOMPARE(storedElapsed(db, s1), qint64(0));
        QCOMPARE(storedTimes(db, s1), QList<Time>({none, none, none}));
        QCOMPARE(shownTimes(controller), QList<Time>({none, none, none}));
        QVERIFY(!controller.isRunning());
        QCOMPARE(controller.elapsed(), qint64(0));
        QVERIFY(!controller.canUndo());
        QVERIFY(controller.hasSession());
        QCOMPARE(controller.targetRow(), 0);
        clock.now = 600000;
        QCOMPARE(controller.elapsed(), qint64(0));
    }
    closeDatabase(connection);
}

void TstSessionController::elapsedIsStoredEveryTenSeconds()
{
    const QString connection = QStringLiteral("ten-seconds");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s1));
        QVERIFY(controller.startStop());

        clock.now = 9999;
        QVERIFY(controller.tick());
        QCOMPARE(storedElapsed(db, s1), qint64(0));

        clock.now = 10000;
        QVERIFY(controller.tick());
        QCOMPARE(storedElapsed(db, s1), qint64(10));

        clock.now = 15000;
        QVERIFY(controller.tick());
        QCOMPARE(storedElapsed(db, s1), qint64(10));

        // Stop stores the time.
        QVERIFY(controller.startStop());
        QCOMPARE(storedElapsed(db, s1), qint64(15));

        // Stopped, nothing is stored. The stored value is changed behind the
        // controller's back so that a write would show.
        QVERIFY(storeElapsed(db, s1, 7));
        clock.now = 60000;
        QVERIFY(controller.tick());
        QCOMPARE(storedElapsed(db, s1), qint64(7));
    }
    closeDatabase(connection);
}

void TstSessionController::loadingAnotherSessionStoresTheFirst()
{
    const QString connection = QStringLiteral("load-another");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        const qint64 s2 = createSessionAt(db, fixture, QStringLiteral("S2"), 200);
        QVERIFY(storeElapsed(db, s2, 500));
        TestWallClock wallClock;
        wallClock.now = 5000;
        TestMonotonicClock clock;

        // A session just created is not marked as used again.
        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s1));
        std::optional<LoadedSession> first = loadSession(db, s1);
        QVERIFY(first.has_value());
        QCOMPARE(first->session.lastUsed, qint64(100));

        QVERIFY(controller.startStop());
        clock.now = 30000;
        QVERIFY(controller.set());
        QVERIFY(controller.canUndo());
        QCOMPARE(storedElapsed(db, s1), qint64(30));

        // Use of the second one while the first runs.
        clock.now = 42000;
        wallClock.now = 9000;
        QVERIFY(controller.continueSession(s2));
        QCOMPARE(storedElapsed(db, s1), qint64(42));
        const std::optional<LoadedSession> second = loadSession(db, s2);
        QVERIFY(second.has_value());
        QCOMPARE(second->session.lastUsed, qint64(9000));
        QCOMPARE(controller.sessionName(), QStringLiteral("S2"));
        QCOMPARE(controller.elapsed(), qint64(500));
        QVERIFY(!controller.isRunning());
        QVERIFY(!controller.canUndo());
        QCOMPARE(shownTimes(controller), QList<Time>({none, none, none}));
        clock.now = 50000;
        QCOMPARE(controller.elapsed(), qint64(500));

        // The first one starts from its stored time when it is used again.
        QVERIFY(controller.continueSession(s1));
        QCOMPARE(controller.elapsed(), qint64(42));
        QCOMPARE(shownTimes(controller), QList<Time>({30, none, none}));
        QCOMPARE(storedElapsed(db, s2), qint64(500));
    }
    closeDatabase(connection);
}

void TstSessionController::refreshShowsChangedMilestones()
{
    const QString connection = QStringLiteral("refresh");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s1));
        QVERIFY(controller.startStop());
        clock.now = 10000;
        QVERIFY(controller.set());
        clock.now = 20000;
        QVERIFY(controller.set());
        QCOMPARE(shownTimes(controller), QList<Time>({10, 20, none}));

        // A milestone added, renamed and moved in the editor.
        const WriteResult m4 = addMilestone(db, fixture.templateId, QStringLiteral("M4"));
        QCOMPARE(m4.status, WriteStatus::Ok);
        QCOMPARE(renameMilestone(db, fixture.m3, QStringLiteral("Final")).status, WriteStatus::Ok);
        QVERIFY(moveMilestone(db, m4.id, 0));
        QCOMPARE(renameTemplate(db, fixture.templateId, QStringLiteral("T2")).status,
                 WriteStatus::Ok);
        QSignalSpy sessionChanged(&controller, &SessionController::sessionChanged);
        controller.refreshFromStorage();
        QCOMPARE(sessionChanged.count(), 1);
        QCOMPARE(controller.templateName(), QStringLiteral("T2"));
        QCOMPARE(shownNames(controller), QStringList({"M4", "M1", "M2", "Final"}));
        QCOMPARE(shownTimes(controller), QList<Time>({none, 10, 20, none}));
        QCOMPARE(controller.targetRow(), 0);
        QVERIFY(controller.isRunning());
        clock.now = 25000;
        QCOMPARE(controller.elapsed(), qint64(25));

        // The Undo step of a deleted milestone is skipped: Undo takes back M1.
        QVERIFY(deleteMilestone(db, fixture.m2));
        controller.refreshFromStorage();
        QCOMPARE(shownNames(controller), QStringList({"M4", "M1", "Final"}));
        QCOMPARE(shownTimes(controller), QList<Time>({none, 10, none}));
        QVERIFY(controller.canUndo());
        QVERIFY(controller.undo());
        QCOMPARE(shownTimes(controller), QList<Time>({none, none, none}));
        QCOMPARE(storedTimes(db, s1), QList<Time>({none, none, none}));
        QVERIFY(!controller.canUndo());
        QVERIFY(!controller.undo());
    }
    closeDatabase(connection);
}

void TstSessionController::refreshDetachesADeletedSession()
{
    const QString connection = QStringLiteral("refresh-session");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s1));
        QVERIFY(controller.startStop());
        clock.now = 5000;
        QVERIFY(controller.set());

        QVERIFY(deleteSession(db, s1));
        controller.refreshFromStorage();
        QVERIFY(!controller.hasSession());
        QVERIFY(controller.milestones().isEmpty());
        QVERIFY(controller.sessionName().isEmpty());
        QVERIFY(controller.templateName().isEmpty());
        QCOMPARE(controller.targetRow(), -1);
        QVERIFY(!controller.canUndo());

        // The timer continues alone and nothing more is stored.
        QVERIFY(controller.isRunning());
        clock.now = 30000;
        QCOMPARE(controller.elapsed(), qint64(30));
        QVERIFY(controller.tick());
        QVERIFY(controller.startStop());
        QCOMPARE(controller.elapsed(), qint64(30));
        QCOMPARE(rowCount(db, "session"), 0);
        QCOMPARE(rowCount(db, "milestone_time"), 0);
    }
    closeDatabase(connection);
}

void TstSessionController::refreshDetachesASessionOfADeletedTemplate()
{
    const QString connection = QStringLiteral("refresh-template");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const qint64 s1 = createSessionAt(db, fixture, QStringLiteral("S1"), 100);
        TestWallClock wallClock;
        TestMonotonicClock clock;

        SessionController controller(db, wallClock, clock);
        QVERIFY(controller.startSession(s1));
        QVERIFY(controller.startStop());
        clock.now = 5000;

        QVERIFY(deleteTemplate(db, fixture.templateId));
        controller.refreshFromStorage();
        QVERIFY(!controller.hasSession());
        QVERIFY(controller.milestones().isEmpty());
        QVERIFY(controller.isRunning());
        clock.now = 30000;
        QCOMPARE(controller.elapsed(), qint64(30));
        QVERIFY(controller.tick());
        QCOMPARE(rowCount(db, "session"), 0);
    }
    closeDatabase(connection);
}

QTEST_GUILESS_MAIN(TstSessionController)
#include "tst_session_controller.moc"
