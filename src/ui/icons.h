#ifndef MILESTONER_UI_ICONS_H
#define MILESTONER_UI_ICONS_H

#include <QIcon>

class QToolButton;

namespace milestoner::ui {

// The icon of the desktop's icon theme when it has one, otherwise a null icon.
QIcon themeIcon(QIcon::ThemeIcon icon);

// Shows the button's icon alone when it has one, otherwise its text, so that the
// button is never blank. Called after the button got its icon or its default action.
void showIconOrText(QToolButton *button);

} // namespace milestoner::ui

#endif // MILESTONER_UI_ICONS_H
