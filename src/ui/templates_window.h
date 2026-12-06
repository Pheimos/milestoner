#ifndef MILESTONER_UI_TEMPLATES_WINDOW_H
#define MILESTONER_UI_TEMPLATES_WINDOW_H

#include "core/wall_clock.h"

#include <QDialog>
#include <QSqlDatabase>

class QAction;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;

namespace milestoner::ui {

class ErrorLabel;

// Templates and sessions: the templates on the left, the sessions of the selected one
// on the right. Everything except the main window is opened from here. The clock must
// outlive the window.
class TemplatesWindow : public QDialog
{
    Q_OBJECT

public:
    TemplatesWindow(QSqlDatabase db, const core::WallClock &wallClock, QWidget *parent);

signals:
    void sessionStarted(qint64 sessionId);   // New session: created, to be loaded
    void sessionUsed(qint64 sessionId);      // Use
    void dataChanged();                      // a template or session was deleted, or the editor closed

private:
    qint64 selectedTemplateId() const;       // 0: none
    QString selectedTemplateName() const;
    qint64 selectedSessionId() const;        // 0: none
    QString selectedSessionName() const;

    void reloadTemplates();
    void reloadSessions();
    void updateActions();

    void newTemplate();
    void editTemplate();
    void newSession();
    void useSession();
    void deleteTemplate();
    void deleteSession();
    void deleteAllSessions();
    void viewSession(int row);

    QSqlDatabase m_db;
    const core::WallClock &m_wallClock;
    QLineEdit *m_searchField;
    QListWidget *m_templateList;
    QTableWidget *m_sessionTable;
    QPushButton *m_deleteAllButton;
    ErrorLabel *m_errorLabel;
    QAction *m_newSessionAction;
    QAction *m_newTemplateAction;
    QAction *m_editTemplateAction;
    QAction *m_deleteTemplateAction;
    QAction *m_useSessionAction;
    QAction *m_deleteSessionAction;
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_TEMPLATES_WINDOW_H
