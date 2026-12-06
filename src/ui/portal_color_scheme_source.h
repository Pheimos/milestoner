#ifndef MILESTONER_UI_PORTAL_COLOR_SCHEME_SOURCE_H
#define MILESTONER_UI_PORTAL_COLOR_SCHEME_SOURCE_H

#include "ui/color_scheme_source.h"

#include <QDBusVariant>
#include <QString>

namespace milestoner::ui {

// The desktop's settings portal on the session D-Bus. Never built in a test.
class PortalColorSchemeSource : public ColorSchemeSource
{
    Q_OBJECT

public:
    // Subscribes to the portal's SettingChanged signal.
    explicit PortalColorSchemeSource(QObject *parent = nullptr);

    // One Read of the portal, blocking, 2000 ms at most. Unknown when there is no
    // session bus or no usable answer.
    Qt::ColorScheme preference() override;

private slots:
    void settingChanged(const QString &group, const QString &key, const QDBusVariant &value);
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_PORTAL_COLOR_SCHEME_SOURCE_H
