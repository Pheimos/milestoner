#ifndef MILESTONER_UI_COLOR_SCHEME_SOURCE_H
#define MILESTONER_UI_COLOR_SCHEME_SOURCE_H

#include <QObject>

namespace milestoner::ui {

// Where the desktop's dark or light preference comes from, behind an interface so that
// tests replace it. Dark, Light, or Unknown: no preference, or no answer.
class ColorSchemeSource : public QObject
{
    Q_OBJECT

public:
    explicit ColorSchemeSource(QObject *parent = nullptr);

    // The preference now.
    virtual Qt::ColorScheme preference() = 0;

signals:
    // The desktop announced a new preference.
    void preferenceChanged(Qt::ColorScheme preference);
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_COLOR_SCHEME_SOURCE_H
