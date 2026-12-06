#ifndef MILESTONER_UI_COLOR_SCHEME_H
#define MILESTONER_UI_COLOR_SCHEME_H

#include <QtGlobal>
#include <Qt>

#include <functional>

namespace milestoner::ui {

class ColorSchemeSource;

// How a colour scheme is passed to Qt; a parameter, so that tests see what is asked.
using ColorSchemeRequest = std::function<void(Qt::ColorScheme)>;

// The settings portal's number as a preference: 1 Dark, 2 Light, everything else
// Unknown.
Qt::ColorScheme preferenceFromPortalValue(quint32 value);

// What is passed to Qt for a preference: Dark for Dark, Unknown otherwise. Unknown
// tells Qt that the application has no wish of its own.
Qt::ColorScheme schemeToRequest(Qt::ColorScheme preference);

// Calls request(schemeToRequest(source.preference())) now, and
// request(schemeToRequest(p)) for every preferenceChanged(p), as long as source lives.
void followColorScheme(ColorSchemeSource &source, ColorSchemeRequest request);

// The request the application uses: QGuiApplication::styleHints()->setColorScheme(scheme).
void requestColorScheme(Qt::ColorScheme scheme);

} // namespace milestoner::ui

#endif // MILESTONER_UI_COLOR_SCHEME_H
