#ifndef MILESTONER_UI_CONFIRM_H
#define MILESTONER_UI_CONFIRM_H

#include <QString>

class QWidget;

namespace milestoner::ui {

// Asks before an action that destroys data: a message box (icon Warning, title
// "milestoner") with `text`, a button `actionText` (object name "confirmButton") and
// Cancel, which is the default and the Escape button. Blocks until it is answered;
// true when the action button was clicked.
bool confirm(QWidget *parent, const QString &text, const QString &actionText);

} // namespace milestoner::ui

#endif // MILESTONER_UI_CONFIRM_H
