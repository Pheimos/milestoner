#include "ui/color_scheme.h"

#include "ui/color_scheme_source.h"
#include "ui/logging.h"

#include <QGuiApplication>
#include <QObject>
#include <QStyleHints>

#include <utility>

namespace milestoner::ui {

namespace {

// Passes the scheme that follows from the preference to the request, and logs both.
void requestFor(Qt::ColorScheme preference, const ColorSchemeRequest &request)
{
    switch (preference) {
    case Qt::ColorScheme::Dark:
        qCInfo(lcUi)
            << "colour scheme: the desktop prefers dark, the dark scheme is asked of Qt";
        break;
    case Qt::ColorScheme::Light:
        qCInfo(lcUi) << "colour scheme: the desktop prefers light, Qt's own choice is kept";
        break;
    case Qt::ColorScheme::Unknown:
        qCInfo(lcUi)
            << "colour scheme: the desktop has no dark preference, Qt's own choice is kept";
        break;
    }
    request(schemeToRequest(preference));
}

} // namespace

Qt::ColorScheme preferenceFromPortalValue(quint32 value)
{
    switch (value) {
    case 1:
        return Qt::ColorScheme::Dark;
    case 2:
        return Qt::ColorScheme::Light;
    default:
        return Qt::ColorScheme::Unknown;
    }
}

Qt::ColorScheme schemeToRequest(Qt::ColorScheme preference)
{
    return preference == Qt::ColorScheme::Dark ? Qt::ColorScheme::Dark
                                               : Qt::ColorScheme::Unknown;
}

void followColorScheme(ColorSchemeSource &source, ColorSchemeRequest request)
{
    requestFor(source.preference(), request);
    QObject::connect(&source, &ColorSchemeSource::preferenceChanged, &source,
                     [request = std::move(request)](Qt::ColorScheme preference) {
                         requestFor(preference, request);
                     });
}

void requestColorScheme(Qt::ColorScheme scheme)
{
    QGuiApplication::styleHints()->setColorScheme(scheme);
}

} // namespace milestoner::ui
