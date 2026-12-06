#include "ui/session_controller.h"

#include "core/session_rules.h"
#include "core/time_format.h"
#include "storage/milestone_times.h"
#include "storage/templates.h"
#include "ui/logging.h"

namespace milestoner::ui {

namespace {

const qint64 storeIntervalSeconds = 10;   // the elapsed time is stored this often while running

} // namespace

SessionController::SessionController(QSqlDatabase db, const core::WallClock &wallClock,
                                     const core::MonotonicClock &monotonicClock, QObject *parent)
    : QObject(parent)
    , m_db(db)
    , m_wallClock(wallClock)
    , m_timer(monotonicClock)
{
}

bool SessionController::hasSession() const
{
    return m_session.has_value();
}

QString SessionController::templateName() const
{
    return m_templateName;
}

QString SessionController::sessionName() const
{
    return m_session ? m_session->session.name : QString();
}

const QList<storage::SessionMilestone> &SessionController::milestones() const
{
    static const QList<storage::SessionMilestone> none;
    return m_session ? m_session->milestones : none;
}

int SessionController::targetRow() const
{
    QList<std::optional<qint64>> times;
    for (const storage::SessionMilestone &milestone : milestones()) {
        times.append(milestone.time);
    }
    return core::targetRow(times, m_clickedRow);
}

bool SessionController::targetHasTime() const
{
    const int row = targetRow();
    return row >= 0 && milestones().at(row).time.has_value();
}

bool SessionController::isRunning() const
{
    return m_timer.isRunning();
}

qint64 SessionController::elapsed() const
{
    return m_timer.elapsedSeconds();
}

bool SessionController::canUndo() const
{
    return !m_history.isEmpty();
}

bool SessionController::startSession(qint64 sessionId)
{
    return load(sessionId, false);
}

bool SessionController::continueSession(qint64 sessionId)
{
    return load(sessionId, true);
}

// Stops the timer, stores the time of the loaded session and replaces it. When the
// new session cannot be loaded the earlier one stays loaded, stopped.
bool SessionController::load(qint64 sessionId, bool markUsed)
{
    m_timer.stop();
    const bool stored = storeElapsed();

    std::optional<storage::LoadedSession> loaded;
    std::optional<QString> name;
    if (!markUsed || storage::markSessionUsed(m_db, m_wallClock, sessionId)) {
        loaded = storage::loadSession(m_db, sessionId);
    }
    if (loaded) {
        name = readTemplateName(loaded->session.templateId);
    }
    if (!loaded || !name) {
        emit sessionChanged();
        return false;
    }

    m_session = loaded;
    m_templateName = *name;
    m_timer.setElapsedSeconds(m_session->session.elapsed);
    m_storedElapsed = m_session->session.elapsed;
    m_history.clear();
    m_clickedRow = -1;
    if (markUsed) {
        qCInfo(lcUi).noquote()
            << QStringLiteral("session continued: \"%1\" of template \"%2\" (session %3) at %4")
                   .arg(m_session->session.name, m_templateName)
                   .arg(sessionId)
                   .arg(core::formatTime(m_session->session.elapsed));
    } else {
        qCInfo(lcUi).noquote()
            << QStringLiteral("session started: \"%1\" of template \"%2\" (session %3)")
                   .arg(m_session->session.name, m_templateName)
                   .arg(sessionId);
    }
    emit sessionChanged();
    emit sessionLoaded();
    return stored;
}

// The name of a template; no value when the read failed or the template is gone.
std::optional<QString> SessionController::readTemplateName(qint64 templateId)
{
    const std::optional<QList<storage::Template>> templates = storage::listTemplates(m_db);
    if (templates) {
        for (const storage::Template &t : *templates) {
            if (t.id == templateId) {
                return t.name;
            }
        }
    }
    return std::nullopt;
}

// The loaded session or its template may have been changed or deleted elsewhere.
void SessionController::refreshFromStorage()
{
    if (!m_session) {
        return;
    }
    const qint64 sessionId = m_session->session.id;

    // Asked with the list: it does not warn about a session or template that is gone.
    const std::optional<QList<storage::Session>> sessions =
        storage::listSessions(m_db, m_session->session.templateId);
    if (!sessions) {
        return;
    }
    bool exists = false;
    for (const storage::Session &session : *sessions) {
        exists = exists || session.id == sessionId;
    }
    if (!exists) {
        // The timer keeps its time and keeps running; nothing more is stored.
        m_session.reset();
        m_templateName.clear();
        m_history.clear();
        m_clickedRow = -1;
        qCInfo(lcUi).noquote()
            << QStringLiteral("the loaded session %1 no longer exists: the timer continues alone")
                   .arg(sessionId);
        emit sessionChanged();
        return;
    }

    const std::optional<storage::LoadedSession> loaded = storage::loadSession(m_db, sessionId);
    const std::optional<QString> name =
        loaded ? readTemplateName(loaded->session.templateId) : std::nullopt;
    if (!loaded || !name) {
        return;
    }
    m_session = loaded;
    m_templateName = *name;
    QList<qint64> milestoneIds;
    for (const storage::SessionMilestone &milestone : m_session->milestones) {
        milestoneIds.append(milestone.milestoneId);
    }
    m_history.keepOnly(milestoneIds);
    m_clickedRow = -1;
    emit sessionChanged();
}

bool SessionController::startStop()
{
    bool stored = true;
    if (m_timer.isRunning()) {
        m_timer.stop();
        stored = storeElapsed();
    } else {
        m_timer.start();
    }
    emit sessionChanged();
    return stored;
}

bool SessionController::reset()
{
    if (m_session) {
        if (!storage::resetSession(m_db, m_session->session.id)) {
            return false;
        }
        for (storage::SessionMilestone &milestone : m_session->milestones) {
            milestone.time.reset();
            milestone.difference.reset();
        }
        qCInfo(lcUi).noquote() << QStringLiteral("session reset: \"%1\" (session %2)")
                                      .arg(m_session->session.name)
                                      .arg(m_session->session.id);
    } else {
        qCInfo(lcUi) << "timer reset";
    }
    m_timer.setElapsedSeconds(0);
    m_storedElapsed = 0;
    m_history.clear();
    m_clickedRow = -1;
    emit sessionChanged();
    return true;
}

void SessionController::selectTarget(int row)
{
    m_clickedRow = row;
    emit targetChanged();
}

// Writes the current time to the target, with its difference to the same milestone
// of the best earlier session.
bool SessionController::set()
{
    const int row = targetRow();
    if (!m_session || row < 0) {
        return false;
    }
    const qint64 sessionId = m_session->session.id;
    storage::SessionMilestone &milestone = m_session->milestones[row];
    const qint64 time = elapsed();

    const storage::BestEarlierSession best = storage::findBestEarlierSession(m_db, sessionId);
    if (!best.ok) {
        return false;
    }
    std::optional<qint64> bestTime;
    if (best.sessionId) {
        const std::optional<storage::LoadedSession> bestSession =
            storage::loadSession(m_db, *best.sessionId);
        if (!bestSession) {
            return false;
        }
        for (const storage::SessionMilestone &other : bestSession->milestones) {
            if (other.milestoneId == milestone.milestoneId) {
                bestTime = other.time;
            }
        }
    }
    const std::optional<qint64> difference = core::differenceTo(time, bestTime);
    if (!storage::setMilestoneTime(m_db, sessionId, milestone.milestoneId, time, difference)) {
        return false;
    }

    m_history.record({milestone.milestoneId, milestone.time, milestone.difference});
    milestone.time = time;
    milestone.difference = difference;
    m_clickedRow = -1;
    const bool stored = storeElapsed();
    emit sessionChanged();
    return stored;
}

bool SessionController::clear(int row)
{
    if (!m_session || row < 0 || row >= m_session->milestones.size()
        || !m_session->milestones.at(row).time.has_value()) {
        return true;   // nothing to clear, and no Undo step
    }
    storage::SessionMilestone &milestone = m_session->milestones[row];
    if (!storage::clearMilestoneTime(m_db, m_session->session.id, milestone.milestoneId)) {
        return false;
    }

    m_history.record({milestone.milestoneId, milestone.time, milestone.difference});
    milestone.time.reset();
    milestone.difference.reset();
    m_clickedRow = -1;
    const bool stored = storeElapsed();
    emit sessionChanged();
    return stored;
}

// Puts back what the milestone of the newest step held before.
bool SessionController::undo()
{
    if (!m_session) {
        return false;
    }
    const std::optional<core::TimeChange> change = m_history.takeLast();
    if (!change) {
        return false;
    }
    storage::SessionMilestone *milestone = nullptr;
    for (storage::SessionMilestone &candidate : m_session->milestones) {
        if (candidate.milestoneId == change->milestoneId) {
            milestone = &candidate;
        }
    }
    if (milestone == nullptr) {
        return false;   // its milestone is gone: the step is dropped
    }

    const qint64 sessionId = m_session->session.id;
    const bool written =
        change->timeBefore
            ? storage::setMilestoneTime(m_db, sessionId, change->milestoneId,
                                        *change->timeBefore, change->differenceBefore)
            : storage::clearMilestoneTime(m_db, sessionId, change->milestoneId);
    if (!written) {
        m_history.record(*change);
        return false;
    }

    milestone->time = change->timeBefore;
    milestone->difference = change->differenceBefore;
    m_clickedRow = -1;
    const bool stored = storeElapsed();
    emit sessionChanged();
    return stored;
}

// While the timer of a session runs, its time is stored every ten seconds of timer
// time since it was last stored.
bool SessionController::tick()
{
    if (m_session && m_timer.isRunning() && elapsed() >= m_storedElapsed + storeIntervalSeconds) {
        return storeElapsed();
    }
    return true;
}

bool SessionController::storeElapsed()
{
    if (!m_session) {
        return true;   // the timer used alone is not stored
    }
    const qint64 seconds = elapsed();
    if (!storage::storeElapsed(m_db, m_session->session.id, seconds)) {
        return false;
    }
    m_storedElapsed = seconds;
    return true;
}

} // namespace milestoner::ui
