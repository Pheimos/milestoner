#include "ui/portal_color_scheme_source.h"

#include "ui/color_scheme.h"
#include "ui/logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QMetaType>
#include <QVariant>

namespace milestoner::ui {

namespace {

const QString portalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString portalPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString settingsInterface = QStringLiteral("org.freedesktop.portal.Settings");
const QString appearanceGroup = QStringLiteral("org.freedesktop.appearance");
const QString colorSchemeKey = QStringLiteral("color-scheme");

// The longest the start waits for the portal's answer, in milliseconds.
constexpr int readTimeoutMs = 2000;

// The preference in a value of the portal, which arrives wrapped in one or two
// layers of variant. Unknown when it is not an unsigned 32-bit number.
Qt::ColorScheme preferenceFromPortalVariant(QVariant value)
{
    while (value.metaType() == QMetaType::fromType<QDBusVariant>()) {
        value = value.value<QDBusVariant>().variant();
    }
    if (value.metaType() != QMetaType::fromType<quint32>()) {
        qCWarning(lcUi) << "colour scheme: the portal's value is not an unsigned number but of type"
                        << value.metaType().name() << ", it is taken as no preference";
        return Qt::ColorScheme::Unknown;
    }
    const quint32 number = value.toUInt();
    qCDebug(lcUi) << "colour scheme: the portal's value is" << number;
    return preferenceFromPortalValue(number);
}

} // namespace

PortalColorSchemeSource::PortalColorSchemeSource(QObject *parent)
    : ColorSchemeSource(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCWarning(lcUi) << "colour scheme: no session bus, the desktop's preference cannot be read";
        return;
    }
    if (!bus.connect(portalService, portalPath, settingsInterface,
                     QStringLiteral("SettingChanged"), this,
                     SLOT(settingChanged(QString,QString,QDBusVariant)))) {
        qCWarning(lcUi) << "colour scheme: subscribing to the portal's SettingChanged signal"
                        << "failed, changes of the desktop's preference are not followed";
    }
}

Qt::ColorScheme PortalColorSchemeSource::preference()
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        // The constructor has already said so.
        return Qt::ColorScheme::Unknown;
    }

    QDBusMessage message = QDBusMessage::createMethodCall(portalService, portalPath,
                                                          settingsInterface,
                                                          QStringLiteral("Read"));
    message << appearanceGroup << colorSchemeKey;
    // The application never starts another program: the bus must not start the portal.
    message.setAutoStartService(false);

    const QDBusMessage reply = bus.call(message, QDBus::Block, readTimeoutMs);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        qCWarning(lcUi).noquote()
            << "colour scheme: reading the desktop's preference from the portal failed:"
            << reply.errorName() << reply.errorMessage();
        return Qt::ColorScheme::Unknown;
    }
    return preferenceFromPortalVariant(reply.arguments().constFirst());
}

void PortalColorSchemeSource::settingChanged(const QString &group, const QString &key,
                                             const QDBusVariant &value)
{
    if (group != appearanceGroup || key != colorSchemeKey) {
        return;
    }
    emit preferenceChanged(preferenceFromPortalVariant(value.variant()));
}

} // namespace milestoner::ui
