#ifndef MILESTONER_UI_ICONS_H
#define MILESTONER_UI_ICONS_H

#include <QIcon>

class QToolButton;

namespace milestoner::ui {

// The icon of the desktop's icon theme when it has one, otherwise a null icon.
QIcon themeIcon(QIcon::ThemeIcon icon);

// The project's own icon: a green plus, drawn in code.
QIcon greenPlusIcon();

// The trash bin of the Delete buttons, from the compiled-in SVG file. Null when Qt
// cannot read SVG files, so that the button shows its text.
QIcon trashIcon();

// Shows the button's icon alone when it has one, otherwise its text, so that the
// button is never blank. Called after the button got its icon or its default action.
void showIconOrText(QToolButton *button);

} // namespace milestoner::ui

#endif // MILESTONER_UI_ICONS_H
