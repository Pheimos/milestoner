#include "ui/confirm.h"

#include <QMessageBox>
#include <QPushButton>

namespace milestoner::ui {

bool confirm(QWidget *parent, const QString &text, const QString &actionText)
{
    QMessageBox box(QMessageBox::Warning, QStringLiteral("milestoner"), text,
                    QMessageBox::Cancel, parent);
    QPushButton *actionButton = box.addButton(actionText, QMessageBox::AcceptRole);
    actionButton->setObjectName(QStringLiteral("confirmButton"));
    box.setDefaultButton(QMessageBox::Cancel);
    box.setEscapeButton(QMessageBox::Cancel);

    box.exec();
    return box.clickedButton() == actionButton;
}

} // namespace milestoner::ui
