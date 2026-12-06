#include "ui/error_label.h"

#include <QApplication>
#include <QEvent>

namespace milestoner::ui {

ErrorLabel::ErrorLabel(QWidget *parent)
    : QLabel(parent)
{
    qApp->installEventFilter(this);
}

void ErrorLabel::showError(const QString &text)
{
    setText(text);
}

bool ErrorLabel::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        const QWidget *widget = qobject_cast<QWidget *>(watched);
        if (widget != nullptr && widget->window() == window()) {
            clear();
        }
    }
    return false;   // the event is never consumed
}

} // namespace milestoner::ui
