#ifndef MILESTONER_UI_SESSION_CONTROLLER_H
#define MILESTONER_UI_SESSION_CONTROLLER_H

#include "core/monotonic_clock.h"
#include "core/session_timer.h"
#include "core/undo_history.h"
#include "core/wall_clock.h"
#include "storage/sessions.h"

#include <QObject>
#include <QSqlDatabase>

#include <optional>

namespace milestoner::ui {

// Everything the main window does, without a widget: it holds the loaded session, the
// timer and the Undo steps, and makes every storage call of the main window. Every
// function that returns bool gives false when a statement failed; the state in memory
// then matches what is stored. Both clocks must outlive the controller.
class SessionController : public QObject
{
    Q_OBJECT

public:
    SessionController(QSqlDatabase db, const core::WallClock &wallClock,
                      const core::MonotonicClock &monotonicClock, QObject *parent = nullptr);

    bool hasSession() const;
    QString templateName() const;
    QString sessionName() const;
    const QList<storage::SessionMilestone> &milestones() const;   // empty without a session
    int targetRow() const;            // -1: none
    bool targetHasTime() const;
    bool isRunning() const;
    qint64 elapsed() const;           // whole seconds
    bool canUndo() const;

    bool startSession(qint64 sessionId);      // a session just created
    bool continueSession(qint64 sessionId);   // Use
    void refreshFromStorage();                // templates or sessions were changed elsewhere
    bool startStop();
    bool reset();
    void selectTarget(int row);
    bool set();
    bool clear(int row);
    bool undo();
    bool tick();                              // called once a second by the window
    bool storeElapsed();                      // the main window closes

signals:
    void sessionChanged();    // anything shown except the running time and the target
    void targetChanged();
    void sessionLoaded();     // a session was started or used and is the loaded one now

private:
    bool load(qint64 sessionId, bool markUsed);
    std::optional<QString> readTemplateName(qint64 templateId);

    QSqlDatabase m_db;
    const core::WallClock &m_wallClock;
    core::SessionTimer m_timer;
    core::UndoHistory m_history;
    std::optional<storage::LoadedSession> m_session;
    QString m_templateName;
    int m_clickedRow = -1;        // the row the user clicked; -1: none
    qint64 m_storedElapsed = 0;   // the elapsed seconds last stored for the loaded session
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_SESSION_CONTROLLER_H
