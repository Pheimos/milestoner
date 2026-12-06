#include "core/monotonic_clock.h"
#include "core/session_timer.h"

#include <QTest>

using milestoner::core::SessionTimer;

namespace {

// The tests' clock: returns the value the test sets, in milliseconds.
class TestClock : public milestoner::core::MonotonicClock
{
public:
    qint64 milliseconds() const override { return now; }

    qint64 now = 0;
};

} // namespace

class TstSessionTimer : public QObject
{
    Q_OBJECT

private slots:
    void startsStoppedAtZero();
    void countsWholeSecondsFromTheClock();
    void setElapsedSecondsStopsAndSets();
};

void TstSessionTimer::startsStoppedAtZero()
{
    TestClock clock;
    clock.now = 777777;
    const SessionTimer timer(clock);

    QVERIFY(!timer.isRunning());
    QCOMPARE(timer.elapsedSeconds(), qint64(0));
}

void TstSessionTimer::countsWholeSecondsFromTheClock()
{
    TestClock clock;
    SessionTimer timer(clock);

    clock.now = 1000;
    timer.start();
    QVERIFY(timer.isRunning());
    clock.now = 1999;
    QCOMPARE(timer.elapsedSeconds(), qint64(0));
    clock.now = 2000;
    QCOMPARE(timer.elapsedSeconds(), qint64(1));

    // A second start while running changes nothing.
    clock.now = 5000;
    timer.start();
    QVERIFY(timer.isRunning());
    clock.now = 13500;
    QCOMPARE(timer.elapsedSeconds(), qint64(12));

    timer.stop();
    QVERIFY(!timer.isRunning());
    clock.now = 99999;
    QCOMPARE(timer.elapsedSeconds(), qint64(12));

    // The half second gathered before the stop is kept.
    clock.now = 100000;
    timer.start();
    clock.now = 100499;
    QCOMPARE(timer.elapsedSeconds(), qint64(12));
    clock.now = 100500;
    QCOMPARE(timer.elapsedSeconds(), qint64(13));

    // A stop while stopped changes nothing.
    timer.stop();
    clock.now = 200000;
    timer.stop();
    QVERIFY(!timer.isRunning());
    QCOMPARE(timer.elapsedSeconds(), qint64(13));
}

void TstSessionTimer::setElapsedSecondsStopsAndSets()
{
    TestClock clock;
    SessionTimer timer(clock);

    clock.now = 1000;
    timer.start();
    clock.now = 6000;
    timer.setElapsedSeconds(4321);
    QVERIFY(!timer.isRunning());
    QCOMPARE(timer.elapsedSeconds(), qint64(4321));
    clock.now = 9000;
    QCOMPARE(timer.elapsedSeconds(), qint64(4321));

    timer.start();
    clock.now = 10000;
    QVERIFY(timer.isRunning());
    QCOMPARE(timer.elapsedSeconds(), qint64(4322));

    timer.setElapsedSeconds(0);
    QVERIFY(!timer.isRunning());
    QCOMPARE(timer.elapsedSeconds(), qint64(0));
}

QTEST_GUILESS_MAIN(TstSessionTimer)
#include "tst_session_timer.moc"
