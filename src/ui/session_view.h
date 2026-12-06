#ifndef MILESTONER_UI_SESSION_VIEW_H
#define MILESTONER_UI_SESSION_VIEW_H

#include <QDialog>
#include <QSqlDatabase>

namespace milestoner::ui {

// The read-only view of a session: its names, creation date, elapsed time and the
// times of its milestones.
class SessionView : public QDialog
{
    Q_OBJECT    // no signals or slots of its own; needed so that it can be found by type

public:
    SessionView(QSqlDatabase db, qint64 sessionId, const QString &templateName, QWidget *parent);
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_SESSION_VIEW_H
