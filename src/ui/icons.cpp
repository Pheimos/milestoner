#include "ui/icons.h"

#include <QToolButton>

namespace milestoner::ui {

QIcon themeIcon(QIcon::ThemeIcon icon)
{
    if (!QIcon::hasThemeIcon(icon)) {
        return QIcon();
    }
    return QIcon::fromTheme(icon);
}

void showIconOrText(QToolButton *button)
{
    button->setToolButtonStyle(button->icon().isNull() ? Qt::ToolButtonTextOnly
                                                       : Qt::ToolButtonIconOnly);
}

} // namespace milestoner::ui
