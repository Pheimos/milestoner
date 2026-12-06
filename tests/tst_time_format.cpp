#include "core/time_format.h"

#include <QTest>

class TstTimeFormat : public QObject
{
    Q_OBJECT

private slots:
    void formatTime_data();
    void formatTime();
    void formatDifference_data();
    void formatDifference();
};

void TstTimeFormat::formatTime_data()
{
    QTest::addColumn<qint64>("seconds");
    QTest::addColumn<QString>("text");

    QTest::newRow("zero") << qint64(0) << QStringLiteral("00:00:00");
    QTest::newRow("59 seconds") << qint64(59) << QStringLiteral("00:00:59");
    QTest::newRow("one minute") << qint64(60) << QStringLiteral("00:01:00");
    QTest::newRow("one second below an hour") << qint64(3599) << QStringLiteral("00:59:59");
    QTest::newRow("one hour") << qint64(3600) << QStringLiteral("01:00:00");
    QTest::newRow("one second below a day") << qint64(86399) << QStringLiteral("23:59:59");
    QTest::newRow("one day") << qint64(86400) << QStringLiteral("1 00:00:00");
    QTest::newRow("a day and more") << qint64(94449) << QStringLiteral("1 02:14:09");
    QTest::newRow("a hundred days") << qint64(8640000) << QStringLiteral("100 00:00:00");
    QTest::newRow("negative") << qint64(-5) << QStringLiteral("00:00:00");
}

void TstTimeFormat::formatTime()
{
    QFETCH(qint64, seconds);
    QFETCH(QString, text);

    QCOMPARE(milestoner::core::formatTime(seconds), text);
}

void TstTimeFormat::formatDifference_data()
{
    QTest::addColumn<qint64>("seconds");
    QTest::addColumn<QString>("text");

    QTest::newRow("faster") << qint64(-12) << QStringLiteral("-00:00:12");
    QTest::newRow("slower") << qint64(65) << QStringLiteral("+00:01:05");
    QTest::newRow("equal") << qint64(0) << QStringLiteral("00:00:00");
    QTest::newRow("a day faster") << qint64(-86400) << QStringLiteral("-1 00:00:00");
}

void TstTimeFormat::formatDifference()
{
    QFETCH(qint64, seconds);
    QFETCH(QString, text);

    QCOMPARE(milestoner::core::formatDifference(seconds), text);
}

QTEST_GUILESS_MAIN(TstTimeFormat)
#include "tst_time_format.moc"
