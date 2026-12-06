#include "ui/color_scheme.h"
#include "ui/color_scheme_source.h"

#include <QApplication>
#include <QLabel>
#include <QList>
#include <QPalette>
#include <QStyleHints>
#include <QTest>
#include <QVBoxLayout>
#include <QWidget>

using milestoner::ui::ColorSchemeRequest;
using milestoner::ui::ColorSchemeSource;
using milestoner::ui::followColorScheme;
using milestoner::ui::preferenceFromPortalValue;
using milestoner::ui::requestColorScheme;

namespace {

// The stand-in for the desktop: the test writes the preference, and announces a
// change by emitting preferenceChanged itself.
class FakeColorSchemeSource : public ColorSchemeSource
{
public:
    Qt::ColorScheme preference() override { return value; }

    Qt::ColorScheme value = Qt::ColorScheme::Unknown;
};

// A request that records what is asked of Qt, in order.
ColorSchemeRequest recordInto(QList<Qt::ColorScheme> &asked)
{
    return [&asked](Qt::ColorScheme scheme) { asked.append(scheme); };
}

} // namespace

class TstColorScheme : public QObject
{
    Q_OBJECT

private slots:
    void darkAtStartAsksForDark();
    void darkAsAChangeAsksForDark();
    void leavingDarkTakesTheDarkSchemeAway_data();
    void leavingDarkTakesTheDarkSchemeAway();
    void darkAgainAfterLight();
    void portalValues_data();
    void portalValues();
    void noAnswerLeavesQtsOwnLook();
};

void TstColorScheme::darkAtStartAsksForDark()
{
    FakeColorSchemeSource source;
    source.value = Qt::ColorScheme::Dark;
    QList<Qt::ColorScheme> asked;

    followColorScheme(source, recordInto(asked));

    QCOMPARE(asked, QList<Qt::ColorScheme>{Qt::ColorScheme::Dark});
}

void TstColorScheme::darkAsAChangeAsksForDark()
{
    FakeColorSchemeSource source;
    source.value = Qt::ColorScheme::Unknown;
    QList<Qt::ColorScheme> asked;

    followColorScheme(source, recordInto(asked));
    emit source.preferenceChanged(Qt::ColorScheme::Dark);

    QCOMPARE(asked, (QList<Qt::ColorScheme>{Qt::ColorScheme::Unknown, Qt::ColorScheme::Dark}));
}

void TstColorScheme::leavingDarkTakesTheDarkSchemeAway_data()
{
    QTest::addColumn<Qt::ColorScheme>("announced");

    QTest::newRow("Light") << Qt::ColorScheme::Light;
    QTest::newRow("Unknown") << Qt::ColorScheme::Unknown;
}

void TstColorScheme::leavingDarkTakesTheDarkSchemeAway()
{
    QFETCH(Qt::ColorScheme, announced);
    FakeColorSchemeSource source;
    source.value = Qt::ColorScheme::Dark;
    QList<Qt::ColorScheme> asked;

    followColorScheme(source, recordInto(asked));
    emit source.preferenceChanged(announced);

    QCOMPARE(asked, (QList<Qt::ColorScheme>{Qt::ColorScheme::Dark, Qt::ColorScheme::Unknown}));
}

void TstColorScheme::darkAgainAfterLight()
{
    FakeColorSchemeSource source;
    source.value = Qt::ColorScheme::Dark;
    QList<Qt::ColorScheme> asked;

    followColorScheme(source, recordInto(asked));
    emit source.preferenceChanged(Qt::ColorScheme::Light);
    emit source.preferenceChanged(Qt::ColorScheme::Dark);

    QCOMPARE(asked, (QList<Qt::ColorScheme>{Qt::ColorScheme::Dark, Qt::ColorScheme::Unknown,
                                            Qt::ColorScheme::Dark}));
}

// The numbers of the settings portal's specification for
// org.freedesktop.appearance color-scheme; unknown values count as no preference.
void TstColorScheme::portalValues_data()
{
    QTest::addColumn<quint32>("value");
    QTest::addColumn<Qt::ColorScheme>("expected");

    QTest::newRow("0") << quint32(0) << Qt::ColorScheme::Unknown;
    QTest::newRow("1") << quint32(1) << Qt::ColorScheme::Dark;
    QTest::newRow("2") << quint32(2) << Qt::ColorScheme::Light;
    QTest::newRow("3") << quint32(3) << Qt::ColorScheme::Unknown;
    QTest::newRow("4294967295") << quint32(4294967295u) << Qt::ColorScheme::Unknown;
}

void TstColorScheme::portalValues()
{
    QFETCH(quint32, value);
    QFETCH(Qt::ColorScheme, expected);

    QCOMPARE(preferenceFromPortalValue(value), expected);
}

// A source that gives no answer returns Unknown; the application works, with the look
// Qt gives by itself. This one uses the real request.
void TstColorScheme::noAnswerLeavesQtsOwnLook()
{
    const Qt::ColorScheme schemeBefore = QGuiApplication::styleHints()->colorScheme();
    const QPalette paletteBefore = QApplication::palette();
    FakeColorSchemeSource source;
    source.value = Qt::ColorScheme::Unknown;

    followColorScheme(source, requestColorScheme);

    QWidget window;
    QVBoxLayout *layout = new QVBoxLayout(&window);
    layout->addWidget(new QLabel(QStringLiteral("milestoner"), &window));
    window.show();
    QCoreApplication::processEvents();

    QVERIFY(window.isVisible());
    QCOMPARE(QGuiApplication::styleHints()->colorScheme(), schemeBefore);
    QCOMPARE(QApplication::palette(), paletteBefore);
}

QTEST_MAIN(TstColorScheme)
#include "tst_color_scheme.moc"
