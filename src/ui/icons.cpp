#include "ui/icons.h"

#include <QColor>
#include <QPainter>
#include <QPixmap>
#include <QToolButton>

#include <algorithm>

namespace milestoner::ui {

QIcon themeIcon(QIcon::ThemeIcon icon)
{
    if (!QIcon::hasThemeIcon(icon)) {
        return QIcon();
    }
    return QIcon::fromTheme(icon);
}

QIcon greenPlusIcon()
{
    const QColor green(QStringLiteral("#26a269"));
    QIcon icon;
    for (const int size : {16, 22, 24, 32, 48, 64}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);

        // Two centred bars: an eighth of the size free on each side, a fifth of it thick.
        const qreal margin = size / 8.0;
        const qreal length = size - 2 * margin;
        const qreal thickness = std::max(size / 5.0, 2.0);
        const qreal offset = (size - thickness) / 2.0;

        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(green);
        painter.drawRect(QRectF(margin, offset, length, thickness));
        painter.drawRect(QRectF(offset, margin, thickness, length));
        painter.end();

        icon.addPixmap(pixmap);
    }
    return icon;
}

QIcon trashIcon()
{
    return QIcon(QStringLiteral(":/resources/icons/trash-svgrepo-com.svg"));
}

void showIconOrText(QToolButton *button)
{
    button->setToolButtonStyle(button->icon().isNull() ? Qt::ToolButtonTextOnly
                                                       : Qt::ToolButtonIconOnly);
}

} // namespace milestoner::ui
