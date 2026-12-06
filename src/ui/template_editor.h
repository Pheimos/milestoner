#ifndef MILESTONER_UI_TEMPLATE_EDITOR_H
#define MILESTONER_UI_TEMPLATE_EDITOR_H

#include <QDialog>
#include <QSqlDatabase>

class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QModelIndex;

namespace milestoner::ui {

class ErrorLabel;

// The window that edits a template: its name, stored when the window closes, and its
// milestones, each change stored when it is made. There is no Cancel: while the name
// is refused the window stays open.
class TemplateEditor : public QDialog
{
    Q_OBJECT

public:
    TemplateEditor(QSqlDatabase db, qint64 templateId, const QString &templateName, QWidget *parent);

    void done(int result) override;          // Close, Enter, Escape, the window's close button

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    void reloadMilestones();
    void addClicked();
    void itemChanged(QListWidgetItem *item);
    void rowsMoved(const QModelIndex &parent, int start, int end,
                   const QModelIndex &destination, int destinationRow);
    void deleteRow(int row);

    QSqlDatabase m_db;
    qint64 m_templateId;
    QString m_storedName;
    QLineEdit *m_nameField;
    QListWidget *m_list;
    QLineEdit *m_addField;
    ErrorLabel *m_errorLabel;
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_TEMPLATE_EDITOR_H
