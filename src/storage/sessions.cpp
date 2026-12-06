#include "storage/sessions.h"

#include "storage/logging.h"

#include <QSqlQuery>

namespace milestoner::storage {

namespace {

// Reads the current row of a statement that selects
// id, template_id, name, created, last_used, elapsed.
Session sessionOfRow(const QSqlQuery &query)
{
    return {query.value(0).toLongLong(), query.value(1).toLongLong(),
            query.value(2).toString(),   query.value(3).toLongLong(),
            query.value(4).toLongLong(), query.value(5).toLongLong()};
}

std::optional<qint64> optionalNumber(const QSqlQuery &query, int column)
{
    if (query.isNull(column)) {
        return std::nullopt;
    }
    return query.value(column).toLongLong();
}

} // namespace

WriteResult createSession(QSqlDatabase db, const core::WallClock &clock,
                          qint64 templateId, const QString &name)
{
    const QString action =
        QStringLiteral("creating session \"%1\" of template %2")
            .arg(name, QString::number(templateId));
    const core::CheckedName checked = core::checkName(name);
    if (checked.problem != core::NameProblem::None) {
        return nameRefused(action, checked.problem);
    }

    const qint64 now = clock.secondsSinceEpoch();
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "INSERT INTO session (template_id, name, created, last_used, elapsed)"
            " VALUES (?, ?, ?, ?, 0)"))) {
        return writeFailed(action, query.lastError());
    }
    query.addBindValue(templateId);
    query.addBindValue(checked.name);
    query.addBindValue(now);
    query.addBindValue(now);
    if (!query.exec()) {
        return writeFailed(action, query.lastError());
    }

    const qint64 id = query.lastInsertId().toLongLong();
    qCDebug(lcStorage) << "created session" << id << "with the name" << checked.name
                       << "of template" << templateId << "at" << now;
    return {WriteStatus::Ok, id};
}

bool deleteSession(QSqlDatabase db, qint64 sessionId)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM session WHERE id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "deleting session" << sessionId << "failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(sessionId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "deleting session" << sessionId << "failed:" << query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        qCWarning(lcStorage).noquote()
            << "deleting session" << sessionId << "failed: there is no such session";
        return false;
    }

    qCDebug(lcStorage) << "deleted session" << sessionId << "with its times";
    return true;
}

bool deleteSessionsOfTemplate(QSqlDatabase db, qint64 templateId)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM session WHERE template_id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "deleting the sessions of template" << templateId
            << "failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(templateId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "deleting the sessions of template" << templateId
            << "failed:" << query.lastError().text();
        return false;
    }

    qCDebug(lcStorage) << "deleted" << query.numRowsAffected() << "sessions of template"
                       << templateId << "with their times";
    return true;
}

std::optional<QList<Session>> listSessions(QSqlDatabase db, qint64 templateId)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "SELECT id, template_id, name, created, last_used, elapsed FROM session"
            " WHERE template_id = ? ORDER BY created DESC, id DESC"))) {
        qCWarning(lcStorage).noquote()
            << "listing the sessions of template" << templateId
            << "failed:" << query.lastError().text();
        return std::nullopt;
    }
    query.addBindValue(templateId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "listing the sessions of template" << templateId
            << "failed:" << query.lastError().text();
        return std::nullopt;
    }

    QList<Session> sessions;
    while (query.next()) {
        sessions.append(sessionOfRow(query));
    }
    return sessions;
}

std::optional<LoadedSession> loadSession(QSqlDatabase db, qint64 sessionId)
{
    LoadedSession loaded;

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "SELECT id, template_id, name, created, last_used, elapsed FROM session"
            " WHERE id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "loading session" << sessionId << "failed:" << query.lastError().text();
        return std::nullopt;
    }
    query.addBindValue(sessionId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "loading session" << sessionId << "failed:" << query.lastError().text();
        return std::nullopt;
    }
    if (!query.next()) {
        qCWarning(lcStorage).noquote()
            << "loading session" << sessionId << "failed: there is no such session";
        return std::nullopt;
    }
    loaded.session = sessionOfRow(query);

    if (!query.prepare(QStringLiteral(
            "SELECT m.id, m.name, mt.time, mt.difference"
            " FROM milestone m"
            " LEFT JOIN milestone_time mt ON mt.milestone_id = m.id AND mt.session_id = ?"
            " WHERE m.template_id = ?"
            " ORDER BY m.position, m.id"))) {
        qCWarning(lcStorage).noquote()
            << "loading the milestones of session" << sessionId
            << "failed:" << query.lastError().text();
        return std::nullopt;
    }
    query.addBindValue(sessionId);
    query.addBindValue(loaded.session.templateId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "loading the milestones of session" << sessionId
            << "failed:" << query.lastError().text();
        return std::nullopt;
    }
    while (query.next()) {
        loaded.milestones.append({query.value(0).toLongLong(), query.value(1).toString(),
                                  optionalNumber(query, 2), optionalNumber(query, 3)});
    }
    return loaded;
}

bool storeElapsed(QSqlDatabase db, qint64 sessionId, qint64 elapsed)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("UPDATE session SET elapsed = ? WHERE id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "storing the elapsed time of session" << sessionId
            << "failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(elapsed);
    query.addBindValue(sessionId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "storing the elapsed time of session" << sessionId
            << "failed:" << query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        qCWarning(lcStorage).noquote()
            << "storing the elapsed time of session" << sessionId
            << "failed: there is no such session";
        return false;
    }

    qCDebug(lcStorage) << "stored the elapsed time" << elapsed << "for session" << sessionId;
    return true;
}

bool markSessionUsed(QSqlDatabase db, const core::WallClock &clock, qint64 sessionId)
{
    const qint64 now = clock.secondsSinceEpoch();
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("UPDATE session SET last_used = ? WHERE id = ?"))) {
        qCWarning(lcStorage).noquote()
            << "marking session" << sessionId << "as used failed:" << query.lastError().text();
        return false;
    }
    query.addBindValue(now);
    query.addBindValue(sessionId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "marking session" << sessionId << "as used failed:" << query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        qCWarning(lcStorage).noquote()
            << "marking session" << sessionId << "as used failed: there is no such session";
        return false;
    }

    qCDebug(lcStorage) << "marked session" << sessionId << "as used at" << now;
    return true;
}

BestEarlierSession findBestEarlierSession(QSqlDatabase db, qint64 sessionId)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "SELECT e.id"
            " FROM session s"
            " JOIN session e ON e.template_id = s.template_id"
            "     AND (e.created < s.created OR (e.created = s.created AND e.id < s.id))"
            " JOIN milestone_time mt ON mt.session_id = e.id"
            " WHERE s.id = ?"
            "   AND mt.milestone_id = (SELECT m.id FROM milestone m"
            "                          WHERE m.template_id = s.template_id"
            "                          ORDER BY m.position DESC, m.id DESC LIMIT 1)"
            " ORDER BY mt.time, e.created, e.id"
            " LIMIT 1"))) {
        qCWarning(lcStorage).noquote()
            << "finding the best earlier session of session" << sessionId
            << "failed:" << query.lastError().text();
        return {false, std::nullopt};
    }
    query.addBindValue(sessionId);
    if (!query.exec()) {
        qCWarning(lcStorage).noquote()
            << "finding the best earlier session of session" << sessionId
            << "failed:" << query.lastError().text();
        return {false, std::nullopt};
    }
    if (!query.next()) {
        return {true, std::nullopt};
    }
    return {true, query.value(0).toLongLong()};
}

} // namespace milestoner::storage
