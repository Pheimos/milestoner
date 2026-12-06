#include "core/session_rules.h"
#include "core/undo_history.h"

#include <QTest>

#include <optional>

using milestoner::core::differenceTo;
using milestoner::core::targetRow;
using milestoner::core::TimeChange;
using milestoner::core::UndoHistory;

using Times = QList<std::optional<qint64>>;

class TstSessionRules : public QObject
{
    Q_OBJECT

private slots:
    void targetRowIsTheClickedRowOrTheFirstWithoutATime();
    void differenceToTheBestTime();
    void undoHistoryReturnsTheNewestFirst();
    void undoHistoryClear();
    void undoHistoryKeepOnly();
};

void TstSessionRules::targetRowIsTheClickedRowOrTheFirstWithoutATime()
{
    const Times mixed({5, std::nullopt, 9, std::nullopt});
    QCOMPARE(targetRow(mixed, -1), 1);
    QCOMPARE(targetRow(mixed, 2), 2);
    QCOMPARE(targetRow(mixed, 7), 1);

    const Times allSet({5, 9});
    QCOMPARE(targetRow(allSet, -1), -1);
    QCOMPARE(targetRow(allSet, 0), 0);

    QCOMPARE(targetRow(Times(), -1), -1);
}

void TstSessionRules::differenceToTheBestTime()
{
    QCOMPARE(differenceTo(754, 766), std::optional<qint64>(-12));
    QCOMPARE(differenceTo(800, 735), std::optional<qint64>(65));
    QCOMPARE(differenceTo(500, 500), std::optional<qint64>(0));
    QCOMPARE(differenceTo(500, std::nullopt), std::optional<qint64>());
}

void TstSessionRules::undoHistoryReturnsTheNewestFirst()
{
    UndoHistory history;
    QVERIFY(history.isEmpty());
    QVERIFY(!history.takeLast().has_value());

    history.record({1, std::nullopt, std::nullopt});   // A
    history.record({2, 754, -12});                     // B
    QVERIFY(!history.isEmpty());

    const std::optional<TimeChange> b = history.takeLast();
    QVERIFY(b.has_value());
    QCOMPARE(b->milestoneId, qint64(2));
    QCOMPARE(b->timeBefore, std::optional<qint64>(754));
    QCOMPARE(b->differenceBefore, std::optional<qint64>(-12));

    const std::optional<TimeChange> a = history.takeLast();
    QVERIFY(a.has_value());
    QCOMPARE(a->milestoneId, qint64(1));
    QCOMPARE(a->timeBefore, std::optional<qint64>());
    QCOMPARE(a->differenceBefore, std::optional<qint64>());

    QVERIFY(history.isEmpty());
    QVERIFY(!history.takeLast().has_value());
}

void TstSessionRules::undoHistoryClear()
{
    UndoHistory history;
    history.record({1, std::nullopt, std::nullopt});
    history.record({2, 754, -12});

    history.clear();

    QVERIFY(history.isEmpty());
    QVERIFY(!history.takeLast().has_value());
}

void TstSessionRules::undoHistoryKeepOnly()
{
    UndoHistory history;
    history.record({1, std::nullopt, std::nullopt});   // A
    history.record({2, 754, -12});                     // B
    history.record({1, 60, 5});                        // C

    history.keepOnly({1});

    const std::optional<TimeChange> c = history.takeLast();
    QVERIFY(c.has_value());
    QCOMPARE(c->milestoneId, qint64(1));
    QCOMPARE(c->timeBefore, std::optional<qint64>(60));
    QCOMPARE(c->differenceBefore, std::optional<qint64>(5));

    const std::optional<TimeChange> a = history.takeLast();
    QVERIFY(a.has_value());
    QCOMPARE(a->milestoneId, qint64(1));
    QCOMPARE(a->timeBefore, std::optional<qint64>());

    QVERIFY(!history.takeLast().has_value());
}

QTEST_GUILESS_MAIN(TstSessionRules)
#include "tst_session_rules.moc"
