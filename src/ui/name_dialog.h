#ifndef MILESTONER_UI_NAME_DIALOG_H
#define MILESTONER_UI_NAME_DIALOG_H

#include "storage/write_result.h"

#include <QDialog>

#include <functional>

class QLineEdit;

namespace milestoner::ui {

class ErrorLabel;

// The window that asks for a name: New template and New session. They differ in the
// three texts and in what Create does.
class NameDialog : public QDialog
{
    Q_OBJECT

public:
    // `create` stores the name and returns the result; it is called by Create.
    // An empty `contextLine` is not shown.
    NameDialog(const QString &title, const QString &contextLine, const QString &fieldLabel,
               std::function<storage::WriteResult(const QString &)> create, QWidget *parent);

    qint64 createdId() const;   // after accepted()

    QSize sizeHint() const override;

private:
    void createClicked();

    std::function<storage::WriteResult(const QString &)> m_create;
    QLineEdit *m_nameField;
    ErrorLabel *m_errorLabel;
    qint64 m_createdId = 0;
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_NAME_DIALOG_H
