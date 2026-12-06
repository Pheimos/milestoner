#ifndef MILESTONER_STORAGE_MILESTONE_TIMES_H
#define MILESTONER_STORAGE_MILESTONE_TIMES_H

#include <QSqlDatabase>

#include <optional>

namespace milestoner::storage {

// Sets the time of a milestone in a session, in seconds, replacing the one that is
// set. The difference is stored as given; no value means absent. false (and a WARN)
// if the statement fails, for example because the session or milestone does not exist.
bool setMilestoneTime(QSqlDatabase db, qint64 sessionId, qint64 milestoneId,
                      qint64 time, std::optional<qint64> difference);

// Removes the time of a milestone in a session. A time that is not set is a success.
bool clearMilestoneTime(QSqlDatabase db, qint64 sessionId, qint64 milestoneId);

// Reset: sets the session's elapsed time to zero and removes all its times, together
// or not at all. false (and a WARN) if a statement fails or the session does not exist.
bool resetSession(QSqlDatabase db, qint64 sessionId);

} // namespace milestoner::storage

#endif // MILESTONER_STORAGE_MILESTONE_TIMES_H
