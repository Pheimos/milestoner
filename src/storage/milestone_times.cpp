#include "storage/milestone_times.h"

#include "storage/logging.h"

#include <QMetaType>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace milestoner::storage {

namespace {

// The statements of resetSession, inside its transaction. The queries live only inside
// this function, so none is alive when the caller commits or rolls back.
bool writeReset(const QSqlDatabase &db, qint64 sessionId)
{
    {
        QSqlQuery query(db);
        if (!query.prepare(QStringLiteral("UPDATE session SET elapsed = 0 WHERE id = ?"))) {
            qCWarning(lcStorage).noquote()
                << "resetting session" << sessionId << "failed:" << query.lastError().text();
            return false;
        }
        query.addBindValue(sessionId);
        if (!query.exec()) {
            qCWarning(lcStorage).noquote()
                << "resetting session" << sessionId << "failed:" << query.lastError().text();
            return false;
        }
        if (query.numRowsAffected() == 0) {
            qCWarning(lcStorage).noquote()
                << "resetting session" << sessionId << "failed: there is no such session";
            return false;
        }
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM milestone_time WHERE session_id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "resetting session" << sessionId << "failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(sessionId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "resetting session" << sessionId << "failed:" << query.lastError().text();
        return false;
    }
    return true;
}

} // namespace

bool setMilestoneTime(QSqlDatabase db, qint64 sessionId, qint64 milestoneId,
                      qint64 time, std::optional<qint64> difference)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "INSERT INTO milestone_time (session_id, milestone_id, time, difference)"
            " VALUES (?, ?, ?, ?)"
            " ON CONFLICT (session_id, milestone_id)"
            " DO UPDATE SET time = excluded.time, difference = excluded.difference"))) {
        qCWarning(lcStorage).noquote()
            << "setting the time of milestone" << milestoneId << "in session" << sessionId
            << "failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(sessionId);
    query.addBindValue(milestoneId);
    query.addBindValue(time);
    query.addBindValue(difference ? QVariant(*difference)
                                  : QVariant(QMetaType::fromType<qint64>()));
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "setting the time of milestone" << milestoneId << "in session" << sessionId
            << "failed:" << query.lastError().text();
        return false;
    }

    qCDebug(lcStorage).noquote()
        << "set time" << time
        << (difference ? QStringLiteral("(difference %1)").arg(*difference)
                       : QStringLiteral("(no difference)"))
        << "for milestone" << milestoneId << "in session" << sessionId;
    return true;
}

bool clearMilestoneTime(QSqlDatabase db, qint64 sessionId, qint64 milestoneId)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "DELETE FROM milestone_time WHERE session_id = ? AND milestone_id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "clearing the time of milestone" << milestoneId << "in session" << sessionId
            << "failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(sessionId);
    query.addBindValue(milestoneId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "clearing the time of milestone" << milestoneId << "in session" << sessionId
            << "failed:" << query.lastError().text();
        return false;
    }

    qCDebug(lcStorage) << "cleared the time of milestone" << milestoneId << "in session"
                       << sessionId;
    return true;
}

bool resetSession(QSqlDatabase db, qint64 sessionId)
{
    if (!db.transaction()) {
        qCWarning(lcStorage).noquote()
            << "resetting session" << sessionId
            << "failed: the transaction could not be started:" << db.lastError().text();
        return false;
    }

    if (!writeReset(db, sessionId)) {
        if (!db.rollback()) {
            qCWarning(lcStorage).noquote()
                << "rolling back the reset of session" << sessionId
                << "failed:" << db.lastError().text();
        }
        return false;
    }

    if (!db.commit()) {
        qCWarning(lcStorage).noquote()
            << "resetting session" << sessionId
            << "failed: the transaction could not be committed:" << db.lastError().text();
        if (!db.rollback()) {
            qCWarning(lcStorage).noquote()
                << "rolling back the reset of session" << sessionId
                << "failed:" << db.lastError().text();
        }
        return false;
    }

    qCDebug(lcStorage) << "reset session" << sessionId
                       << ": elapsed time 0 and all its times removed";
    return true;
}

} // namespace milestoner::storage
