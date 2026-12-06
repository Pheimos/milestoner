#include "core/wall_clock.h"
#include "storage/database.h"
#include "storage/migrations.h"
#include "storage/milestones.h"
#include "storage/sessions.h"
#include "storage/templates.h"

#include <QSqlDatabase>
#include <QStringList>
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

// The ids of a template's sessions as listSessions returns them; a failed read is one
// entry that no test expects.
QList<qint64> sessionIds(const QSqlDatabase &db, qint64 templateId)
{
    const std::optional<QList<Session>> sessions = listSessions(db, templateId);
    if (!sessions) {
        return {-1};
    }
    QList<qint64> ids;
    for (const Session &session : *sessions) {
        ids.append(session.id);
    }
    return ids;
}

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

// The ids of the template list by use for a search; a failed read is one entry that no
// test expects.
QList<qint64> templateIdsByUse(const QSqlDatabase &db, const QString &search)
{
    const std::optional<QList<TemplateUsage>> templates = listTemplatesByUse(db, search);
    if (!templates) {
        return {-1};
    }
    QList<qint64> ids;
    for (const TemplateUsage &usage : *templates) {
        ids.append(usage.id);
    }
    return ids;
}

} // namespace

class TstSessions : public QObject
{
    Q_OBJECT

private slots:
    void createStoresTheTrimmedNameAndTheClock();
    void names();
    void listIsNewestFirst();
    void storeElapsedIsReadBack();
    void markSessionUsedChangesLastUsedOnly();
    void loadSessionFollowsTheTemplate();
    void deleteSessionRemovesThatSessionOnly();
    void deleteSessionsOfTemplateRemovesItsSessionsOnly();
    void templatesByUse();
};

void TstSessions::createStoresTheTrimmedNameAndTheClock()
{
    const QString connection = QStringLiteral("create");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);

        clock.now = 1000;
        const WriteResult created = createSession(db, clock, t.id, QStringLiteral("  Run 1  "));
        QCOMPARE(created.status, WriteStatus::Ok);

        const std::optional<QList<Session>> sessions = listSessions(db, t.id);
        QVERIFY(sessions.has_value());
        QCOMPARE(sessions->size(), 1);
        QCOMPARE(sessions->at(0).id, created.id);
        QCOMPARE(sessions->at(0).templateId, t.id);
        QCOMPARE(sessions->at(0).name, QStringLiteral("Run 1"));
        QCOMPARE(sessions->at(0).created, qint64(1000));
        QCOMPARE(sessions->at(0).lastUsed, qint64(1000));
        QCOMPARE(sessions->at(0).elapsed, qint64(0));
    }
    closeDatabase(connection);
}

void TstSessions::names()
{
    const QString connection = QStringLiteral("names");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;
        clock.now = 1000;
        const WriteResult first = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(first.status, WriteStatus::Ok);
        const WriteResult second = createTemplate(db, QStringLiteral("Glitchless"));
        QCOMPARE(second.status, WriteStatus::Ok);
        const WriteResult run = createSession(db, clock, first.id, QStringLiteral("Run 1"));
        QCOMPARE(run.status, WriteStatus::Ok);
        const QList<qint64> before({run.id});

        QCOMPARE(createSession(db, clock, first.id, QStringLiteral("a_b")).status,
                 WriteStatus::NameInvalid);
        QCOMPARE(sessionIds(db, first.id), before);

        QCOMPARE(createSession(db, clock, first.id, QStringLiteral("Run 1")).status,
                 WriteStatus::NameTaken);
        QCOMPARE(sessionIds(db, first.id), before);

        const WriteResult other = createSession(db, clock, second.id, QStringLiteral("Run 1"));
        QCOMPARE(other.status, WriteStatus::Ok);
        QCOMPARE(sessionIds(db, second.id), QList<qint64>({other.id}));
        QCOMPARE(sessionIds(db, first.id), before);

        QCOMPARE(createSession(db, clock, 999, QStringLiteral("Run 1")).status,
                 WriteStatus::Failed);
        QCOMPARE(sessionIds(db, 999), QList<qint64>());
    }
    closeDatabase(connection);
}

void TstSessions::listIsNewestFirst()
{
    const QString connection = QStringLiteral("newest-first");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);

        const QList<qint64> times({100, 300, 300, 200});
        for (qsizetype i = 0; i < times.size(); ++i) {
            clock.now = times.at(i);
            const WriteResult created =
                createSession(db, clock, t.id, QStringLiteral("Run %1").arg(i + 1));
            QCOMPARE(created.status, WriteStatus::Ok);
            QCOMPARE(created.id, qint64(i + 1));
        }

        QCOMPARE(sessionIds(db, t.id), QList<qint64>({3, 2, 4, 1}));
    }
    closeDatabase(connection);
}

void TstSessions::storeElapsedIsReadBack()
{
    const QString connection = QStringLiteral("elapsed");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;
        clock.now = 1000;
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        const WriteResult run = createSession(db, clock, t.id, QStringLiteral("Run 1"));
        QCOMPARE(run.status, WriteStatus::Ok);

        QVERIFY(storeElapsed(db, run.id, 4321));
        const std::optional<LoadedSession> loaded = loadSession(db, run.id);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->session.elapsed, qint64(4321));
        QCOMPARE(loaded->session.created, qint64(1000));
        QCOMPARE(loaded->session.lastUsed, qint64(1000));

        QVERIFY(!storeElapsed(db, 999, 1));
    }
    closeDatabase(connection);
}

void TstSessions::markSessionUsedChangesLastUsedOnly()
{
    const QString connection = QStringLiteral("mark-used");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        clock.now = 1000;
        const WriteResult first = createSession(db, clock, t.id, QStringLiteral("Run 1"));
        QCOMPARE(first.status, WriteStatus::Ok);
        clock.now = 2000;
        const WriteResult second = createSession(db, clock, t.id, QStringLiteral("Run 2"));
        QCOMPARE(second.status, WriteStatus::Ok);

        clock.now = 5000;
        QVERIFY(markSessionUsed(db, clock, first.id));

        const std::optional<LoadedSession> used = loadSession(db, first.id);
        QVERIFY(used.has_value());
        QCOMPARE(used->session.lastUsed, qint64(5000));
        QCOMPARE(used->session.created, qint64(1000));
        QCOMPARE(used->session.elapsed, qint64(0));
        QCOMPARE(used->session.name, QStringLiteral("Run 1"));

        const std::optional<LoadedSession> other = loadSession(db, second.id);
        QVERIFY(other.has_value());
        QCOMPARE(other->session.lastUsed, qint64(2000));
        QCOMPARE(other->session.created, qint64(2000));

        QVERIFY(!markSessionUsed(db, clock, 999));
    }
    closeDatabase(connection);
}

void TstSessions::loadSessionFollowsTheTemplate()
{
    const QString connection = QStringLiteral("load");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;
        clock.now = 1000;
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        const WriteResult start = addMilestone(db, t.id, QStringLiteral("Start"));
        QCOMPARE(start.status, WriteStatus::Ok);
        const WriteResult boss = addMilestone(db, t.id, QStringLiteral("Boss"));
        QCOMPARE(boss.status, WriteStatus::Ok);
        const WriteResult run = createSession(db, clock, t.id, QStringLiteral("Run 1"));
        QCOMPARE(run.status, WriteStatus::Ok);

        // The template's milestones in order, none with a time.
        std::optional<LoadedSession> loaded = loadSession(db, run.id);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->session.id, run.id);
        QCOMPARE(loaded->session.templateId, t.id);
        QCOMPARE(loaded->session.name, QStringLiteral("Run 1"));
        QCOMPARE(loaded->milestones.size(), 2);
        QCOMPARE(loaded->milestones.at(0).milestoneId, start.id);
        QCOMPARE(loaded->milestones.at(0).name, QStringLiteral("Start"));
        QCOMPARE(loaded->milestones.at(1).milestoneId, boss.id);
        QCOMPARE(loaded->milestones.at(1).name, QStringLiteral("Boss"));
        for (const SessionMilestone &milestone : loaded->milestones) {
            QVERIFY(!milestone.time.has_value());
            QVERIFY(!milestone.difference.has_value());
        }

        // A milestone added afterwards appears last, without a time.
        const WriteResult end = addMilestone(db, t.id, QStringLiteral("End"));
        QCOMPARE(end.status, WriteStatus::Ok);
        loaded = loadSession(db, run.id);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->milestones.size(), 3);
        QCOMPARE(loaded->milestones.at(2).milestoneId, end.id);
        QCOMPARE(loaded->milestones.at(2).name, QStringLiteral("End"));
        QVERIFY(!loaded->milestones.at(2).time.has_value());
        QVERIFY(!loaded->milestones.at(2).difference.has_value());

        // A move and a rename show in the session.
        QVERIFY(moveMilestone(db, end.id, 0));
        QCOMPARE(renameMilestone(db, boss.id, QStringLiteral("Final boss")).status,
                 WriteStatus::Ok);
        loaded = loadSession(db, run.id);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->milestones.size(), 3);
        QCOMPARE(loaded->milestones.at(0).milestoneId, end.id);
        QCOMPARE(loaded->milestones.at(0).name, QStringLiteral("End"));
        QCOMPARE(loaded->milestones.at(1).milestoneId, start.id);
        QCOMPARE(loaded->milestones.at(1).name, QStringLiteral("Start"));
        QCOMPARE(loaded->milestones.at(2).milestoneId, boss.id);
        QCOMPARE(loaded->milestones.at(2).name, QStringLiteral("Final boss"));

        QVERIFY(!loadSession(db, 999).has_value());
    }
    closeDatabase(connection);
}

void TstSessions::deleteSessionRemovesThatSessionOnly()
{
    const QString connection = QStringLiteral("delete");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        clock.now = 1000;
        const WriteResult first = createSession(db, clock, t.id, QStringLiteral("Run 1"));
        QCOMPARE(first.status, WriteStatus::Ok);
        clock.now = 2000;
        const WriteResult second = createSession(db, clock, t.id, QStringLiteral("Run 2"));
        QCOMPARE(second.status, WriteStatus::Ok);

        QVERIFY(deleteSession(db, first.id));
        QCOMPARE(sessionIds(db, t.id), QList<qint64>({second.id}));

        QVERIFY(!deleteSession(db, 999));
        QCOMPARE(sessionIds(db, t.id), QList<qint64>({second.id}));
    }
    closeDatabase(connection);
}

void TstSessions::deleteSessionsOfTemplateRemovesItsSessionsOnly()
{
    const QString connection = QStringLiteral("delete-all");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;
        clock.now = 1000;
        const WriteResult first = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(first.status, WriteStatus::Ok);
        const WriteResult second = createTemplate(db, QStringLiteral("Glitchless"));
        QCOMPARE(second.status, WriteStatus::Ok);
        QCOMPARE(addMilestone(db, first.id, QStringLiteral("Start")).status, WriteStatus::Ok);
        QCOMPARE(addMilestone(db, first.id, QStringLiteral("End")).status, WriteStatus::Ok);
        QCOMPARE(createSession(db, clock, first.id, QStringLiteral("Run 1")).status,
                 WriteStatus::Ok);
        QCOMPARE(createSession(db, clock, first.id, QStringLiteral("Run 2")).status,
                 WriteStatus::Ok);
        const WriteResult other = createSession(db, clock, second.id, QStringLiteral("Run 1"));
        QCOMPARE(other.status, WriteStatus::Ok);

        QVERIFY(deleteSessionsOfTemplate(db, first.id));

        QCOMPARE(sessionIds(db, first.id), QList<qint64>());
        QCOMPARE(sessionIds(db, second.id), QList<qint64>({other.id}));
        QCOMPARE(milestoneNames(db, first.id),
                 QStringList({QStringLiteral("Start"), QStringLiteral("End")}));
        const std::optional<QList<Template>> templates = listTemplates(db);
        QVERIFY(templates.has_value());
        QCOMPARE(templates->size(), 2);
        QCOMPARE(templates->at(0).id, first.id);
        QCOMPARE(templates->at(1).id, second.id);

        // None are left: still a success.
        QVERIFY(deleteSessionsOfTemplate(db, first.id));
        QCOMPARE(sessionIds(db, second.id), QList<qint64>({other.id}));
    }
    closeDatabase(connection);
}

void TstSessions::templatesByUse()
{
    const QString connection = QStringLiteral("new-session-list");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestClock clock;

        // Templates with the ids 1 to 16.
        QStringList templateNames({QStringLiteral("Any%"), QStringLiteral("Glitchless"),
                                   QStringLiteral("100%"), QStringLiteral("Low%"),
                                   QStringLiteral(u"ÉCLAIR")});
        for (int i = 6; i <= 16; ++i) {
            templateNames.append(QStringLiteral("Extra %1").arg(i));
        }
        for (qsizetype i = 0; i < templateNames.size(); ++i) {
            const WriteResult created = createTemplate(db, templateNames.at(i));
            QCOMPARE(created.status, WriteStatus::Ok);
            QCOMPARE(created.id, qint64(i + 1));
        }

        clock.now = 1000;
        QCOMPARE(createSession(db, clock, 3, QStringLiteral("Run 1")).status, WriteStatus::Ok);
        clock.now = 800;
        QCOMPARE(createSession(db, clock, 3, QStringLiteral("Run 2")).status, WriteStatus::Ok);
        clock.now = 2000;
        QCOMPARE(createSession(db, clock, 1, QStringLiteral("Run 1")).status, WriteStatus::Ok);
        QCOMPARE(createSession(db, clock, 5, QStringLiteral("Run 1")).status, WriteStatus::Ok);
        clock.now = 500;
        const WriteResult marked = createSession(db, clock, 2, QStringLiteral("Run 1"));
        QCOMPARE(marked.status, WriteStatus::Ok);
        clock.now = 3000;
        QVERIFY(markSessionUsed(db, clock, marked.id));

        // No search: the most recently used first, then the never used by id.
        const std::optional<QList<TemplateUsage>> all = listTemplatesByUse(db, QString());
        QVERIFY(all.has_value());
        QCOMPARE(all->size(), 16);
        const QList<qint64> expectedIds({2, 1, 5, 3, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
        QList<std::optional<qint64>> expectedLastUsed({3000, 2000, 2000, 1000});
        for (int i = 0; i < 12; ++i) {
            expectedLastUsed.append(std::nullopt);
        }
        for (qsizetype i = 0; i < all->size(); ++i) {
            QCOMPARE(all->at(i).id, expectedIds.at(i));
            QCOMPARE(all->at(i).name, templateNames.at(expectedIds.at(i) - 1));
            QCOMPARE(all->at(i).lastUsed, expectedLastUsed.at(i));
        }

        QCOMPARE(templateIdsByUse(db, QStringLiteral("extra")),
                 QList<qint64>({6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}));
        // % and _ are ordinary characters.
        QCOMPARE(templateIdsByUse(db, QStringLiteral("%")), QList<qint64>({1, 3, 4}));
        QCOMPARE(templateIdsByUse(db, QStringLiteral("_")), QList<qint64>());
        QCOMPARE(templateIdsByUse(db, QStringLiteral("ANY")), QList<qint64>({1}));
        // Case is ignored outside ASCII too.
        QCOMPARE(templateIdsByUse(db, QStringLiteral(u"éclair")), QList<qint64>({5}));
    }
    closeDatabase(connection);
}

QTEST_GUILESS_MAIN(TstSessions)
#include "tst_sessions.moc"
