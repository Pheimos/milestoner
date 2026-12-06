#ifndef MILESTONER_STORAGE_SESSIONS_H
#define MILESTONER_STORAGE_SESSIONS_H

#include "core/wall_clock.h"
#include "storage/write_result.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>

#include <optional>

namespace milestoner::storage {

struct Session
{
    qint64 id;
    qint64 templateId;
    QString name;
    qint64 created;     // seconds since the epoch, UTC
    qint64 lastUsed;    // seconds since the epoch, UTC
    qint64 elapsed;     // seconds
};

struct SessionMilestone
{
    qint64 milestoneId;
    QString name;
    std::optional<qint64> time;         // no value: not set
    std::optional<qint64> difference;   // no value: absent
};

struct LoadedSession
{
    Session session;
    QList<SessionMilestone> milestones;
};

struct BestEarlierSession
{
    bool ok;                            // false: the statement failed
    std::optional<qint64> sessionId;    // no value: there is none
};

// Creates a session of a template. The name is checked and trimmed first
// (core::checkName). The clock is read once: `created` and `lastUsed` get that value;
// `elapsed` is 0. A template that does not exist is Failed.
WriteResult createSession(QSqlDatabase db, const core::WallClock &clock,
                          qint64 templateId, const QString &name);

// Deletes a session with its times. false (and a WARN) if the statement fails or the
// session does not exist.
bool deleteSession(QSqlDatabase db, qint64 sessionId);

// Deletes every session of a template with their times. A template without sessions
// is a success.
bool deleteSessionsOfTemplate(QSqlDatabase db, qint64 templateId);

// The sessions of a template, newest first. std::nullopt (and a WARN) on failure.
std::optional<QList<Session>> listSessions(QSqlDatabase db, qint64 templateId);

// A session with every milestone of its template in order, each with the session's
// time where one is set. std::nullopt (and a WARN) on failure or if there is no such
// session.
std::optional<LoadedSession> loadSession(QSqlDatabase db, qint64 sessionId);

// Stores the elapsed time, in seconds. false (and a WARN) if the statement fails or
// the session does not exist.
bool storeElapsed(QSqlDatabase db, qint64 sessionId, qint64 elapsed);

// Sets `lastUsed` to the clock's value. false (and a WARN) if the statement fails or
// the session does not exist.
bool markSessionUsed(QSqlDatabase db, const core::WallClock &clock, qint64 sessionId);

// The best earlier session of a session: among the sessions of the same template
// created before it that have a time for the template's last milestone, the one with
// the lowest such time; of several, the earliest created. A session that does not
// exist has none. The caller gets that session's times with loadSession.
BestEarlierSession findBestEarlierSession(QSqlDatabase db, qint64 sessionId);

} // namespace milestoner::storage

#endif // MILESTONER_STORAGE_SESSIONS_H
