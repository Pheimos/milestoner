#include "storage/milestone_times.h"
#include "storage/milestones.h"
#include "storage/sessions.h"
#include "storage/templates.h"
#include "test_helpers.h"
#include "ui/main_window.h"
#include "ui/name_dialog.h"
#include "ui/row_button.h"
#include "ui/template_editor.h"
#include "ui/templates_window.h"

#include <QAbstractButton>
#include <QAction>
#include <QFontMetrics>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollBar>
#include <QSqlQuery>
#include <QTableWidget>
#include <QTest>
#include <QWindow>

using namespace milestoner::storage;
using milestoner::ui::MainWindow;
using milestoner::ui::NameDialog;
using milestoner::ui::RowButton;
using milestoner::ui::TemplateEditor;
using milestoner::ui::TemplatesWindow;

namespace {

using Time = std::optional<qint64>;
const Time none;

const QColor green(0x2e, 0x9e, 0x4f);
const QColor red(0xd6, 0x45, 0x45);

// What most functions start from: the template "Any%" with the milestones A, B, C and
// the sessions "Run 1" (created at 1000, elapsed 754, A at 118 with the difference -12,
// B at 331) and "Run 2" (created at 2000, no times), and the template "Glitchless"
// without sessions. In Templates and sessions "Any%" is row 0 of the list; in its
// table "Run 2" is row 0 and "Run 1" row 1.
struct Fixture
{
    qint64 anyId = 0;
    qint64 glitchlessId = 0;
    qint64 a = 0;
    qint64 b = 0;
    qint64 c = 0;
    qint64 run1Id = 0;
    qint64 run2Id = 0;
    bool ok = false;
};

Fixture createFixture(QSqlDatabase db, TestWallClock &clock)
{
    Fixture fixture;
    const WriteResult any = createTemplate(db, QStringLiteral("Any%"));
    const WriteResult glitchless = createTemplate(db, QStringLiteral("Glitchless"));
    const WriteResult a = addMilestone(db, any.id, QStringLiteral("A"));
    const WriteResult b = addMilestone(db, any.id, QStringLiteral("B"));
    const WriteResult c = addMilestone(db, any.id, QStringLiteral("C"));
    clock.now = 1000;
    const WriteResult run1 = createSession(db, clock, any.id, QStringLiteral("Run 1"));
    clock.now = 2000;
    const WriteResult run2 = createSession(db, clock, any.id, QStringLiteral("Run 2"));
    clock.now = 5000;
    for (const WriteResult &result : {any, glitchless, a, b, c, run1, run2}) {
        if (result.status != WriteStatus::Ok) {
            return fixture;
        }
    }
    fixture.anyId = any.id;
    fixture.glitchlessId = glitchless.id;
    fixture.a = a.id;
    fixture.b = b.id;
    fixture.c = c.id;
    fixture.run1Id = run1.id;
    fixture.run2Id = run2.id;
    fixture.ok = storeElapsed(db, run1.id, 754)
                 && setMilestoneTime(db, run1.id, a.id, 118, -12)
                 && setMilestoneTime(db, run1.id, b.id, 331, std::nullopt);
    return fixture;
}

// What is stored for a session. A session that cannot be read gives values no test expects.
qint64 storedElapsed(const QSqlDatabase &db, qint64 sessionId)
{
    const std::optional<LoadedSession> loaded = loadSession(db, sessionId);
    return loaded ? loaded->session.elapsed : -1;
}

QList<Time> storedTimes(const QSqlDatabase &db, qint64 sessionId)
{
    QList<Time> times;
    const std::optional<LoadedSession> loaded = loadSession(db, sessionId);
    if (!loaded) {
        return {Time(-1)};
    }
    for (const SessionMilestone &milestone : loaded->milestones) {
        times.append(milestone.time);
    }
    return times;
}

QList<Time> storedDifferences(const QSqlDatabase &db, qint64 sessionId)
{
    QList<Time> differences;
    const std::optional<LoadedSession> loaded = loadSession(db, sessionId);
    if (!loaded) {
        return {Time(-1)};
    }
    for (const SessionMilestone &milestone : loaded->milestones) {
        differences.append(milestone.difference);
    }
    return differences;
}

// The number of rows of a table; -1 when the statement fails.
int rowCount(QSqlDatabase db, const char *table)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM %1").arg(QLatin1String(table)))
        || !query.next()) {
        return -1;
    }
    return query.value(0).toInt();
}

// The widgets of the main window, found once before any other window is open.
struct Widgets
{
    explicit Widgets(const MainWindow &window)
        : sessionLabel(window.findChild<QLabel *>(QStringLiteral("sessionLabel")))
        , timeLabel(window.findChild<QLabel *>(QStringLiteral("timeLabel")))
        , errorLabel(window.findChild<QLabel *>(QStringLiteral("errorLabel")))
        , templatesButton(window.findChild<QAbstractButton *>(QStringLiteral("templatesButton")))
        , setButton(window.findChild<QAbstractButton *>(QStringLiteral("setButton")))
        , startStopButton(window.findChild<QAbstractButton *>(QStringLiteral("startStopButton")))
        , undoButton(window.findChild<QAbstractButton *>(QStringLiteral("undoButton")))
        , resetButton(window.findChild<QAbstractButton *>(QStringLiteral("resetButton")))
        , table(window.findChild<QTableWidget *>(QStringLiteral("milestoneTable")))
    {
    }

    bool complete() const
    {
        return sessionLabel != nullptr && timeLabel != nullptr && errorLabel != nullptr
               && templatesButton != nullptr && setButton != nullptr
               && startStopButton != nullptr && undoButton != nullptr && resetButton != nullptr
               && table != nullptr;
    }

    QLabel *sessionLabel;
    QLabel *timeLabel;
    QLabel *errorLabel;
    QAbstractButton *templatesButton;
    QAbstractButton *setButton;
    QAbstractButton *startStopButton;
    QAbstractButton *undoButton;
    QAbstractButton *resetButton;
    QTableWidget *table;
};

// The texts of a column of the main window's table.
QStringList column(const QTableWidget *table, int column)
{
    QStringList texts;
    for (int row = 0; row < table->rowCount(); ++row) {
        texts.append(table->item(row, column)->text());
    }
    return texts;
}

// The selected row of the table; -1 when there is none.
int selectedRow(const QTableWidget *table)
{
    const QList<QTableWidgetItem *> selected = table->selectedItems();
    return selected.isEmpty() ? -1 : selected.first()->row();
}

// Opens Templates and sessions with the main window's button and selects a row of the
// template list; nullptr when the window did not open or has no such row.
TemplatesWindow *openTemplates(const MainWindow &window, const Widgets &widgets, int templateRow)
{
    QTest::mouseClick(widgets.templatesButton, Qt::LeftButton);
    TemplatesWindow *templates = visibleChild<TemplatesWindow>(&window);
    if (templates == nullptr) {
        return nullptr;
    }
    QListWidget *list = templates->findChild<QListWidget *>(QStringLiteral("templateList"));
    if (list == nullptr || templateRow >= list->count()) {
        return nullptr;
    }
    list->setCurrentRow(templateRow);
    return templates;
}

// Use, as the user does it: the session at `sessionRow` of the template at
// `templateRow`. False when a step could not be made.
bool useSession(const MainWindow &window, const Widgets &widgets, int templateRow, int sessionRow)
{
    TemplatesWindow *templates = openTemplates(window, widgets, templateRow);
    if (templates == nullptr) {
        return false;
    }
    QTableWidget *sessions = templates->findChild<QTableWidget *>(QStringLiteral("sessionTable"));
    QAction *use = templates->findChild<QAction *>(QStringLiteral("useSessionAction"));
    if (sessions == nullptr || use == nullptr || sessionRow >= sessions->rowCount()) {
        return false;
    }
    sessions->selectRow(sessionRow);
    use->trigger();
    return visibleChild<TemplatesWindow>(&window) == nullptr;
}

// Use, for the first session of the template with that name in the template list.
bool useSessionOf(const MainWindow &window, const Widgets &widgets, const QString &templateName)
{
    QTest::mouseClick(widgets.templatesButton, Qt::LeftButton);
    TemplatesWindow *templates = visibleChild<TemplatesWindow>(&window);
    if (templates == nullptr) {
        return false;
    }
    QListWidget *list = templates->findChild<QListWidget *>(QStringLiteral("templateList"));
    QTableWidget *sessions = templates->findChild<QTableWidget *>(QStringLiteral("sessionTable"));
    QAction *use = templates->findChild<QAction *>(QStringLiteral("useSessionAction"));
    if (list == nullptr || sessions == nullptr || use == nullptr) {
        return false;
    }
    const QList<QListWidgetItem *> found = list->findItems(templateName, Qt::MatchExactly);
    if (found.size() != 1) {
        return false;
    }
    list->setCurrentItem(found.first());
    if (sessions->rowCount() < 1) {
        return false;
    }
    sessions->selectRow(0);
    use->trigger();
    return visibleChild<TemplatesWindow>(&window) == nullptr;
}

// The template "Long" with the milestones M1 to M15 and its session "Run 1", the only
// template and session of the database: more rows than the table shows.
struct LongFixture
{
    QList<qint64> milestoneIds;
    qint64 sessionId = 0;
    bool ok = false;
};

LongFixture createLongFixture(QSqlDatabase db, TestWallClock &clock)
{
    LongFixture fixture;
    const WriteResult created = createTemplate(db, QStringLiteral("Long"));
    if (created.status != WriteStatus::Ok) {
        return fixture;
    }
    for (int i = 1; i <= 15; ++i) {
        const WriteResult milestone = addMilestone(db, created.id, QStringLiteral("M%1").arg(i));
        if (milestone.status != WriteStatus::Ok) {
            return fixture;
        }
        fixture.milestoneIds.append(milestone.id);
    }
    clock.now = 1000;
    const WriteResult session = createSession(db, clock, created.id, QStringLiteral("Run 1"));
    clock.now = 5000;
    fixture.sessionId = session.id;
    fixture.ok = session.status == WriteStatus::Ok;
    return fixture;
}

// Whether the row lies completely inside the table's viewport.
bool insideViewport(const QTableWidget *table, int row)
{
    const QRect rect = table->visualItemRect(table->item(row, 0));
    return rect.top() >= 0 && rect.bottom() < table->viewport()->height();
}

// Records the size of every resize event the watched object receives; it filters
// nothing out. It shows that the platform really gave a window a size.
class ResizeRecorder : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Resize) {
            sizes.append(static_cast<QResizeEvent *>(event)->size());
        }
        return QObject::eventFilter(watched, event);
    }

    QList<QSize> sizes;
};

// What the table does not show whole: the header texts and the cell texts that are not
// narrower than their column, and "horizontal scroll bar" when the columns do not fit
// the table. Empty: everything is whole.
QStringList cutTexts(const QTableWidget *table)
{
    QStringList cut;
    QFont headerFont = table->horizontalHeader()->font();
    headerFont.setBold(true);
    const QFontMetrics headerMetrics(headerFont);
    const QFontMetrics cellMetrics(table->font());
    for (int column = 0; column < table->columnCount(); ++column) {
        const int width = table->columnWidth(column);
        const QString header = table->horizontalHeaderItem(column)->text();
        if (headerMetrics.horizontalAdvance(header) >= width) {
            cut.append(header);
        }
        for (int row = 0; row < table->rowCount(); ++row) {
            const QString text = table->item(row, column)->text();
            if (cellMetrics.horizontalAdvance(text) >= width) {
                cut.append(text);
            }
        }
    }
    if (table->horizontalScrollBar()->isVisible() || table->horizontalScrollBar()->maximum() > 0
        || table->horizontalHeader()->length() > table->viewport()->width()) {
        cut.append(QStringLiteral("horizontal scroll bar"));
    }
    return cut;
}

// The width the cell leaves to its text beside the button, minus the width of that text.
// Not negative: the button does not lie over the text.
int roomBesideButton(const QTableWidget *table, int row, int column, const QWidget *button)
{
    const QTableWidgetItem *item = table->item(row, column);
    return table->visualItemRect(item).width() - button->width()
           - QFontMetrics(table->font()).horizontalAdvance(item->text());
}

} // namespace

class TstMainWindow : public QObject
{
    Q_OBJECT

private slots:
    void timerWithoutASession();
    void newSessionIsLoaded();
    void useShowsTheStoredSession();
    void elapsedTimeIsStored();
    void loadingASecondSessionStoresTheFirst();
    void deletedSessionLeavesTheTimerAlone();
    void deletedTemplateLeavesTheTimerAlone();
    void editedTemplateIsShown();
    void setWritesTheTimeToTheTarget();
    void setOverATimeAsksFirst();
    void clearAndUndo();
    void resetWithASessionAsksFirst();
    void clearButtonIsAtTheRightOfTheTimeCell();
    void targetRowIsVisibleAfterSet();
    void targetRowIsVisibleAfterLoad();
    void windowSizeFollowsTheTable();
    void windowGrowsAfterTemplatesHasClosed();
    void windowGrowsAfterANewSession();
    void windowBelowItsMinimumFitsItsContent();
    void columnsAreAsWideAsTheirText();
    void veryLongNameIsLimitedInTheTable();
    void windowFitsEverySessionLoaded();
    void clearButtonFollowsItsColumn();
};

void TstMainWindow::timerWithoutASession()
{
    const QString connection = QStringLiteral("alone");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(window.windowTitle(), QStringLiteral("milestoner"));

        QVERIFY(!widgets.table->isVisible());
        QVERIFY(!widgets.setButton->isEnabled());
        QVERIFY(!widgets.undoButton->isEnabled());
        QVERIFY(widgets.startStopButton->isEnabled());
        QVERIFY(widgets.resetButton->isEnabled());
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:00:00"));
        QVERIFY(widgets.sessionLabel->text().isEmpty());
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Start"));

        // The timer runs: the display follows the clock.
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Stop"));
        clock.now = 3000;
        QTRY_COMPARE(widgets.timeLabel->text(), QStringLiteral("00:00:03"));

        // Stop keeps the time, whatever the clock does afterwards.
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Start"));
        clock.now = 9000;
        QTest::qWait(1200);   // longer than one period of the display timer
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:00:03"));

        // Reset asks first. Declined: nothing changes.
        const QString text = QStringLiteral("Reset the timer to zero?");
        QString seen;
        answerNextConfirmation(false, &seen);
        QTest::mouseClick(widgets.resetButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:00:03"));

        // Confirmed: zero, stopped.
        seen.clear();
        answerNextConfirmation(true, &seen);
        QTest::mouseClick(widgets.resetButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:00:00"));
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Start"));
        QVERIFY(!widgets.table->isVisible());
        QVERIFY(!widgets.setButton->isEnabled());
        QVERIFY(!widgets.undoButton->isEnabled());

        // The timer used alone is not stored.
        QVERIFY(window.close());
        QCOMPARE(rowCount(db, "session"), 0);
        QCOMPARE(rowCount(db, "milestone_time"), 0);
        QVERIFY(widgets.errorLabel->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstMainWindow::newSessionIsLoaded()
{
    const QString connection = QStringLiteral("new-session");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // The button opens Templates and sessions.
        TemplatesWindow *templates = openTemplates(window, widgets, 0);
        QVERIFY(templates != nullptr);
        QVERIFY(templates->isVisible());
        QCOMPARE(templates->windowTitle(), QStringLiteral("Templates and sessions"));

        // A session created through it closes both windows and is loaded.
        templates->findChild<QAction *>(QStringLiteral("newSessionAction"))->trigger();
        NameDialog *dialog = visibleChild<NameDialog>(templates);
        QVERIFY(dialog != nullptr);
        QTest::keyClicks(dialog->findChild<QLineEdit *>(QStringLiteral("nameField")),
                         QStringLiteral("Run 3"));
        QTest::mouseClick(dialog->findChild<QPushButton *>(QStringLiteral("createButton")),
                          Qt::LeftButton);
        QVERIFY(visibleChild<NameDialog>(&window) == nullptr);
        QVERIFY(visibleChild<TemplatesWindow>(&window) == nullptr);

        const std::optional<QList<Session>> sessions = listSessions(db, fixture.anyId);
        QVERIFY(sessions.has_value());
        QCOMPARE(sessions->size(), 3);
        QCOMPARE(sessions->at(0).name, QStringLiteral("Run 3"));

        QVERIFY(widgets.table->isVisible());
        QCOMPARE(widgets.table->columnCount(), 3);
        QCOMPARE(widgets.table->horizontalHeaderItem(0)->text(), QStringLiteral("Milestone"));
        QCOMPARE(widgets.table->horizontalHeaderItem(1)->text(), QStringLiteral("Time"));
        QCOMPARE(widgets.table->horizontalHeaderItem(2)->text(), QStringLiteral("Difference"));
        QCOMPARE(column(widgets.table, 0), QStringList({"A", "B", "C"}));
        QCOMPARE(column(widgets.table, 1), QStringList({"–", "–", "–"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"", "", ""}));
        QCOMPARE(widgets.sessionLabel->text(), QStringLiteral("Any% · Run 3"));
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:00:00"));
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Start"));
        QCOMPARE(selectedRow(widgets.table), 0);
        QVERIFY(widgets.errorLabel->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstMainWindow::useShowsTheStoredSession()
{
    const QString connection = QStringLiteral("use");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        QVERIFY(useSession(window, widgets, 0, 1));
        QVERIFY(widgets.table->isVisible());
        QCOMPARE(widgets.sessionLabel->text(), QStringLiteral("Any% · Run 1"));
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:12:34"));
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Start"));
        QCOMPARE(column(widgets.table, 0), QStringList({"A", "B", "C"}));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:58", "00:05:31", "–"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"-00:00:12", "", ""}));
        QCOMPARE(selectedRow(widgets.table), 2);

        // Stopped: the clock does not move the time.
        clock.now = 60000;
        QTest::qWait(1200);
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:12:34"));

        // Use marks the session as used now.
        const std::optional<LoadedSession> loaded = loadSession(db, fixture.run1Id);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->session.lastUsed, qint64(5000));
    }
    closeDatabase(connection);
}

void TstMainWindow::elapsedTimeIsStored()
{
    const QString connection = QStringLiteral("stored");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 0));
        QCOMPARE(widgets.sessionLabel->text(), QStringLiteral("Any% · Run 2"));

        // Every 10 seconds while the timer runs: the display timer fires within a second.
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        QCOMPARE(storedElapsed(db, fixture.run2Id), qint64(0));
        clock.now = 10000;
        QTRY_COMPARE(storedElapsed(db, fixture.run2Id), qint64(10));

        // On Stop.
        clock.now = 13000;
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        QCOMPARE(storedElapsed(db, fixture.run2Id), qint64(13));
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:00:13"));

        // When the window closes while the timer runs. No event is processed between
        // the clock's change and close(), so the display timer cannot have stored it.
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Stop"));
        clock.now = 25000;
        QCOMPARE(storedElapsed(db, fixture.run2Id), qint64(13));
        QVERIFY(window.close());
        QCOMPARE(storedElapsed(db, fixture.run2Id), qint64(25));
        QVERIFY(widgets.errorLabel->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstMainWindow::loadingASecondSessionStoresTheFirst()
{
    const QString connection = QStringLiteral("second");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // "Run 2" runs for 7 seconds; less than 10, so only the load can store it.
        QVERIFY(useSession(window, widgets, 0, 0));
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        clock.now = 7000;
        QCOMPARE(storedElapsed(db, fixture.run2Id), qint64(0));

        QVERIFY(useSession(window, widgets, 0, 1));
        QCOMPARE(storedElapsed(db, fixture.run2Id), qint64(7));
        QCOMPARE(widgets.sessionLabel->text(), QStringLiteral("Any% · Run 1"));
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:12:34"));
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Start"));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:58", "00:05:31", "–"}));
        QCOMPARE(storedElapsed(db, fixture.run1Id), qint64(754));
    }
    closeDatabase(connection);
}

void TstMainWindow::deletedSessionLeavesTheTimerAlone()
{
    const QString connection = QStringLiteral("deleted-session");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 1));
        QVERIFY(widgets.table->isVisible());

        // The loaded session is deleted in Templates and sessions.
        TemplatesWindow *templates = openTemplates(window, widgets, 0);
        QVERIFY(templates != nullptr);
        templates->findChild<QTableWidget *>(QStringLiteral("sessionTable"))->selectRow(1);
        QString seen;
        answerNextConfirmation(true, &seen);
        templates->findChild<QAction *>(QStringLiteral("deleteSessionAction"))->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(seen, QStringLiteral("Delete the session \"Run 1\"?"));
        QVERIFY(!loadSession(db, fixture.run1Id).has_value());

        QVERIFY(!widgets.table->isVisible());
        QVERIFY(!widgets.setButton->isEnabled());
        QVERIFY(!widgets.undoButton->isEnabled());
        QVERIFY(widgets.sessionLabel->text().isEmpty());
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:12:34"));   // the timer keeps its time
        QVERIFY(widgets.errorLabel->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstMainWindow::deletedTemplateLeavesTheTimerAlone()
{
    const QString connection = QStringLiteral("deleted-template");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 1));
        QVERIFY(widgets.table->isVisible());

        // The template of the loaded session is deleted in Templates and sessions.
        TemplatesWindow *templates = openTemplates(window, widgets, 0);
        QVERIFY(templates != nullptr);
        QString seen;
        answerNextConfirmation(true, &seen);
        templates->findChild<QAction *>(QStringLiteral("deleteTemplateAction"))->trigger();
        QCoreApplication::processEvents();
        QVERIFY(!seen.isEmpty());
        QVERIFY(!loadSession(db, fixture.run1Id).has_value());

        QVERIFY(!widgets.table->isVisible());
        QVERIFY(!widgets.setButton->isEnabled());
        QVERIFY(!widgets.undoButton->isEnabled());
        QVERIFY(widgets.sessionLabel->text().isEmpty());
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:12:34"));
    }
    closeDatabase(connection);
}

void TstMainWindow::editedTemplateIsShown()
{
    const QString connection = QStringLiteral("edited");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 1));
        QCOMPARE(column(widgets.table, 0), QStringList({"A", "B", "C"}));

        // A milestone is added to the loaded template in the editor.
        TemplatesWindow *templates = openTemplates(window, widgets, 0);
        QVERIFY(templates != nullptr);
        templates->findChild<QAction *>(QStringLiteral("editTemplateAction"))->trigger();
        TemplateEditor *editor = visibleChild<TemplateEditor>(templates);
        QVERIFY(editor != nullptr);
        QTest::keyClicks(editor->findChild<QLineEdit *>(QStringLiteral("addField")),
                         QStringLiteral("D"));
        QTest::mouseClick(editor->findChild<QPushButton *>(QStringLiteral("addButton")),
                          Qt::LeftButton);
        QTest::mouseClick(editor->findChild<QPushButton *>(QStringLiteral("closeButton")),
                          Qt::LeftButton);
        QVERIFY(visibleChild<TemplateEditor>(&window) == nullptr);

        // It appears as a row; the times are kept.
        QVERIFY(widgets.table->isVisible());
        QCOMPARE(column(widgets.table, 0), QStringList({"A", "B", "C", "D"}));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:58", "00:05:31", "–", "–"}));
        QCOMPARE(widgets.sessionLabel->text(), QStringLiteral("Any% · Run 1"));
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:12:34"));
    }
    closeDatabase(connection);
}

// C7: Set by the button and by Space, with the table and with a button in focus.
void TstMainWindow::setWritesTheTimeToTheTarget()
{
    const QString connection = QStringLiteral("set");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);
        // "Run 1" is complete, so it is the best earlier session of "Run 2".
        QVERIFY(setMilestoneTime(db, fixture.run1Id, fixture.c, 754, std::nullopt));

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 0));
        QCOMPARE(selectedRow(widgets.table), 0);
        QVERIFY(widgets.setButton->isEnabled());
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set \"A\""));
        QVERIFY(!widgets.undoButton->isEnabled());

        // The button: faster than the best session, green.
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        clock.now = 106000;
        QTest::mouseClick(widgets.setButton, Qt::LeftButton);
        QCOMPARE(storedTimes(db, fixture.run2Id), QList<Time>({106, none, none}));
        QCOMPARE(storedDifferences(db, fixture.run2Id), QList<Time>({-12, none, none}));
        QCOMPARE(storedElapsed(db, fixture.run2Id), qint64(106));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:46", "–", "–"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"-00:00:12", "", ""}));
        QCOMPARE(widgets.table->item(0, 2)->foreground().color(), green);
        QCOMPARE(selectedRow(widgets.table), 1);
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set \"B\""));
        QVERIFY(widgets.undoButton->isEnabled());

        // Space while the table has the focus: slower, red.
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        widgets.table->setFocus();
        QVERIFY(widgets.table->hasFocus());
        clock.now = 356000;
        QTest::keyClick(widgets.table, Qt::Key_Space);
        QCOMPARE(storedTimes(db, fixture.run2Id), QList<Time>({106, 356, none}));
        QCOMPARE(storedDifferences(db, fixture.run2Id), QList<Time>({-12, 25, none}));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:46", "00:05:56", "–"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"-00:00:12", "+00:00:25", ""}));
        QCOMPARE(widgets.table->item(1, 2)->foreground().color(), red);
        QCOMPARE(selectedRow(widgets.table), 2);
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set \"C\""));

        // Space while Start/Stop has the focus sets, and does not press that button:
        // equal to the best session, no colour.
        widgets.startStopButton->setFocus();
        QVERIFY(widgets.startStopButton->hasFocus());
        clock.now = 754000;
        QTest::keyClick(widgets.startStopButton, Qt::Key_Space);
        QCOMPARE(storedTimes(db, fixture.run2Id), QList<Time>({106, 356, 754}));
        QCOMPARE(storedDifferences(db, fixture.run2Id), QList<Time>({-12, 25, 0}));
        QCOMPARE(storedElapsed(db, fixture.run2Id), qint64(754));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:46", "00:05:56", "00:12:34"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"-00:00:12", "+00:00:25", "00:00:00"}));
        QVERIFY(!widgets.table->item(2, 2)->data(Qt::ForegroundRole).isValid());
        QVERIFY(!widgets.table->item(0, 1)->data(Qt::ForegroundRole).isValid());
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Stop"));   // still running

        // Every milestone has a time: there is no target.
        QCOMPARE(selectedRow(widgets.table), -1);
        QVERIFY(!widgets.setButton->isEnabled());
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set"));
        clock.now = 800000;
        QTest::keyClick(widgets.startStopButton, Qt::Key_Space);
        QCOMPARE(storedTimes(db, fixture.run2Id), QList<Time>({106, 356, 754}));
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Stop"));
        QVERIFY(widgets.errorLabel->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstMainWindow::setOverATimeAsksFirst()
{
    const QString connection = QStringLiteral("set-over");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);
        const QString text = QStringLiteral("\"A\" already has the time 00:01:58. Replace it?");

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 1));
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set \"C\""));

        // The clicked row is the target, also when it has a time.
        QTest::mouseClick(widgets.table->viewport(), Qt::LeftButton, Qt::NoModifier,
                          widgets.table->visualItemRect(widgets.table->item(0, 0)).center());
        QCOMPARE(selectedRow(widgets.table), 0);
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set \"A\""));
        QVERIFY(widgets.setButton->isEnabled());

        // Declined: unchanged.
        QString seen;
        answerNextConfirmation(false, &seen);
        QTest::mouseClick(widgets.setButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({118, 331, none}));
        QCOMPARE(storedDifferences(db, fixture.run1Id), QList<Time>({-12, none, none}));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:58", "00:05:31", "–"}));
        QCOMPARE(selectedRow(widgets.table), 0);
        QVERIFY(!widgets.undoButton->isEnabled());

        // Confirmed: replaced by the timer's time (stopped at 754), and the difference
        // is worked out anew: "Run 1" has no earlier session, so there is none.
        seen.clear();
        answerNextConfirmation(true, &seen);
        QTest::mouseClick(widgets.setButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({754, 331, none}));
        QCOMPARE(storedDifferences(db, fixture.run1Id), QList<Time>({none, none, none}));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:12:34", "00:05:31", "–"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"", "", ""}));
        QCOMPARE(selectedRow(widgets.table), 2);
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set \"C\""));
        QVERIFY(widgets.undoButton->isEnabled());
    }
    closeDatabase(connection);
}

void TstMainWindow::clearAndUndo()
{
    const QString connection = QStringLiteral("clear");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 1));
        RowButton *clearButton = window.findChild<RowButton *>(QStringLiteral("clearButton"));
        QVERIFY(clearButton != nullptr);

        // No button on a row without a time.
        QCOMPARE(selectedRow(widgets.table), 2);
        QVERIFY(!clearButton->isVisible());

        // The button on the selected row clears its time.
        widgets.table->selectRow(1);
        QVERIFY(clearButton->isVisible());
        QCOMPARE(clearButton->row(), 1);
        QTest::mouseClick(clearButton, Qt::LeftButton);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({118, none, none}));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:58", "–", "–"}));
        QCOMPARE(selectedRow(widgets.table), 1);
        QVERIFY(!clearButton->isVisible());
        QVERIFY(widgets.undoButton->isEnabled());

        // Undo by the button puts the time back.
        QTest::mouseClick(widgets.undoButton, Qt::LeftButton);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({118, 331, none}));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:58", "00:05:31", "–"}));
        QVERIFY(!widgets.undoButton->isEnabled());

        // The Delete key clears the current row.
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        widgets.table->setFocus();
        widgets.table->selectRow(0);
        QVERIFY(widgets.table->hasFocus());
        QTest::keyClick(widgets.table, Qt::Key_Delete);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({none, 331, none}));
        QCOMPARE(storedDifferences(db, fixture.run1Id), QList<Time>({none, none, none}));
        QCOMPARE(column(widgets.table, 1), QStringList({"–", "00:05:31", "–"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"", "", ""}));
        QVERIFY(widgets.undoButton->isEnabled());

        // Ctrl+Z restores the time with its difference.
        QTest::keyClick(widgets.table, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({118, 331, none}));
        QCOMPARE(storedDifferences(db, fixture.run1Id), QList<Time>({-12, none, none}));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:58", "00:05:31", "–"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"-00:00:12", "", ""}));
        QCOMPARE(widgets.table->item(0, 2)->foreground().color(), green);
        QVERIFY(!widgets.undoButton->isEnabled());

        // Delete on a row without a time does nothing and adds no Undo step.
        QCOMPARE(selectedRow(widgets.table), 2);
        QTest::keyClick(widgets.table, Qt::Key_Delete);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({118, 331, none}));
        QVERIFY(!widgets.undoButton->isEnabled());
        QVERIFY(widgets.errorLabel->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstMainWindow::resetWithASessionAsksFirst()
{
    const QString connection = QStringLiteral("reset");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);
        const QString text = QStringLiteral(
            "Reset the session \"Run 1\"? The timer is set to zero and all its milestone times "
            "are cleared.");

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 1));

        // Declined: nothing changes.
        QString seen;
        answerNextConfirmation(false, &seen);
        QTest::mouseClick(widgets.resetButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({118, 331, none}));
        QCOMPARE(storedElapsed(db, fixture.run1Id), qint64(754));
        QCOMPARE(column(widgets.table, 1), QStringList({"00:01:58", "00:05:31", "–"}));
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:12:34"));

        // Confirmed: the times are gone and the time is zero, in the window and stored.
        seen.clear();
        answerNextConfirmation(true, &seen);
        QTest::mouseClick(widgets.resetButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedTimes(db, fixture.run1Id), QList<Time>({none, none, none}));
        QCOMPARE(storedElapsed(db, fixture.run1Id), qint64(0));
        QCOMPARE(column(widgets.table, 1), QStringList({"–", "–", "–"}));
        QCOMPARE(column(widgets.table, 2), QStringList({"", "", ""}));
        QCOMPARE(widgets.timeLabel->text(), QStringLiteral("00:00:00"));
        QCOMPARE(widgets.startStopButton->text(), QStringLiteral("Start"));
        QVERIFY(widgets.table->isVisible());
        QCOMPARE(selectedRow(widgets.table), 0);
        QVERIFY(!widgets.undoButton->isEnabled());
    }
    closeDatabase(connection);
}

void TstMainWindow::clearButtonIsAtTheRightOfTheTimeCell()
{
    const QString connection = QStringLiteral("clear-place");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 1));
        RowButton *clearButton = window.findChild<RowButton *>(QStringLiteral("clearButton"));
        QVERIFY(clearButton != nullptr);

        // "B" has the time 00:05:31: the button is on its row.
        widgets.table->selectRow(1);
        QVERIFY(clearButton->isVisible());
        QCOMPARE(clearButton->row(), 1);

        // Inside the Time cell, at its right edge.
        const QRect cell = widgets.table->visualItemRect(widgets.table->item(1, 1));
        QTRY_VERIFY(cell.contains(clearButton->geometry()));
        QCOMPARE(clearButton->geometry().right(), cell.right());
    }
    closeDatabase(connection);
}

void TstMainWindow::targetRowIsVisibleAfterSet()
{
    const QString connection = QStringLiteral("scroll-set");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const LongFixture fixture = createLongFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 0));
        QCOMPARE(widgets.table->rowCount(), 15);
        QCOMPARE(selectedRow(widgets.table), 0);

        // The table holds more rows than it shows.
        QTRY_VERIFY(insideViewport(widgets.table, 0));
        QVERIFY(!insideViewport(widgets.table, 13));

        // Set down the list (the timer is stopped; no row has a time, so nothing is asked).
        for (int i = 0; i < 13; ++i) {
            QTest::mouseClick(widgets.setButton, Qt::LeftButton);
        }
        QCOMPARE(selectedRow(widgets.table), 13);
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set \"M14\""));
        QTRY_VERIFY(insideViewport(widgets.table, 13));
        QVERIFY(widgets.errorLabel->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstMainWindow::targetRowIsVisibleAfterLoad()
{
    const QString connection = QStringLiteral("scroll-load");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const LongFixture fixture = createLongFixture(db, wallClock);
        QVERIFY(fixture.ok);
        // M1 to M12 have times: the target of the loaded session is M13.
        for (int i = 0; i < 12; ++i) {
            QVERIFY(setMilestoneTime(db, fixture.sessionId, fixture.milestoneIds.at(i),
                                     60 * (i + 1), std::nullopt));
        }

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 0));
        QCOMPARE(widgets.table->rowCount(), 15);
        QCOMPARE(selectedRow(widgets.table), 12);
        QTRY_VERIFY(insideViewport(widgets.table, 12));
    }
    closeDatabase(connection);
}

void TstMainWindow::windowSizeFollowsTheTable()
{
    const QString connection = QStringLiteral("window-size");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const QSize small = window.size();

        // With the table the window is larger. "Run 2" has the elapsed time 0, so the
        // timer side shows afterwards what it showed before.
        QVERIFY(useSession(window, widgets, 0, 0));
        QVERIFY(widgets.table->isVisible());
        QTRY_VERIFY(window.width() > small.width());
        QTRY_VERIFY(window.height() > small.height());

        // The loaded session is deleted: the table goes and the window is small again.
        TemplatesWindow *templates = openTemplates(window, widgets, 0);
        QVERIFY(templates != nullptr);
        templates->findChild<QTableWidget *>(QStringLiteral("sessionTable"))->selectRow(0);
        QString seen;
        answerNextConfirmation(true, &seen);
        templates->findChild<QAction *>(QStringLiteral("deleteSessionAction"))->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(seen, QStringLiteral("Delete the session \"Run 2\"?"));
        QVERIFY(!loadSession(db, fixture.run2Id).has_value());

        QVERIFY(!widgets.table->isVisible());
        QTRY_COMPARE(window.size(), small);
    }
    closeDatabase(connection);
}

void TstMainWindow::windowGrowsAfterTemplatesHasClosed()
{
    const QString connection = QStringLiteral("grows-after-use");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const QSize small = window.size();

        // "Run 2" is used. No event is processed between the dialog's closing and the
        // next line: this is the window's size at the moment the dialog has closed.
        QVERIFY(useSession(window, widgets, 0, 0));
        const QSize atClose = window.size();
        QVERIFY(widgets.table->isVisible());

        // The window takes its size after the dialog has closed, not while it closes.
        QTRY_VERIFY(window.width() > atClose.width());
        QVERIFY(window.width() > small.width());
        QVERIFY(window.height() > small.height());
        QVERIFY(visibleChild<TemplatesWindow>(&window) == nullptr);

        // A session that replaces another gives the window the size of its content again.
        const QSize byHand = window.size() + QSize(60, 40);
        window.resize(byHand);
        QTRY_COMPARE(window.size(), byHand);
        QVERIFY(useSession(window, widgets, 0, 1));
        QTRY_VERIFY(window.size() != byHand);
        QCOMPARE(window.size(), window.sizeHint());
        QCOMPARE(widgets.sessionLabel->text(), QStringLiteral("Any% · Run 1"));
    }
    closeDatabase(connection);
}

void TstMainWindow::windowGrowsAfterANewSession()
{
    const QString connection = QStringLiteral("grows-after-new");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const QSize small = window.size();

        // A session is started through the name window: both windows close.
        TemplatesWindow *templates = openTemplates(window, widgets, 0);
        QVERIFY(templates != nullptr);
        templates->findChild<QAction *>(QStringLiteral("newSessionAction"))->trigger();
        NameDialog *dialog = visibleChild<NameDialog>(templates);
        QVERIFY(dialog != nullptr);
        QTest::keyClicks(dialog->findChild<QLineEdit *>(QStringLiteral("nameField")),
                         QStringLiteral("Run 3"));
        QTest::mouseClick(dialog->findChild<QPushButton *>(QStringLiteral("createButton")),
                          Qt::LeftButton);
        QVERIFY(visibleChild<NameDialog>(&window) == nullptr);
        QVERIFY(visibleChild<TemplatesWindow>(&window) == nullptr);
        QVERIFY(widgets.table->isVisible());

        // The window has the size its content asks for.
        QTRY_COMPARE(window.size(), window.sizeHint());
        QVERIFY(window.width() > small.width());
        QVERIFY(window.height() > small.height());
    }
    closeDatabase(connection);
}

void TstMainWindow::windowBelowItsMinimumFitsItsContent()
{
    const QString connection = QStringLiteral("below-minimum");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const QSize small = window.size();

        // With the table the window has the size its content asks for.
        QVERIFY(useSession(window, widgets, 0, 0));
        QVERIFY(widgets.table->isVisible());
        QTRY_COMPARE(window.size(), window.sizeHint());
        const QSize fitted = window.size();

        // The size the timer alone had is below the minimum of the content now.
        QVERIFY(small.width() < window.minimumSize().width());
        QVERIFY(small.height() < window.minimumSize().height());
        QVERIFY(window.windowHandle() != nullptr);

        ResizeRecorder recorder;
        window.installEventFilter(&recorder);

        // Whenever the platform gives the window that size, not only the first time.
        for (int round = 0; round < 2; ++round) {
            recorder.sizes.clear();
            window.windowHandle()->resize(small);
            QTRY_VERIFY(recorder.sizes.contains(small));

            // The window fits itself to its content again.
            QTRY_COMPARE(window.size(), fitted);
            QCOMPARE(window.size(), window.sizeHint());
            QVERIFY(widgets.table->isVisible());
        }
    }
    closeDatabase(connection);
}

void TstMainWindow::columnsAreAsWideAsTheirText()
{
    const QString connection = QStringLiteral("columns");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;

        // The template "Wide", the only one: twelve milestones, more than the table
        // shows, the first with a long name. Its session has a time of more than a day.
        const WriteResult created = createTemplate(db, QStringLiteral("Wide"));
        QCOMPARE(created.status, WriteStatus::Ok);
        const WriteResult first =
            addMilestone(db, created.id, QStringLiteral("Reach the lighthouse"));
        QCOMPARE(first.status, WriteStatus::Ok);
        for (int i = 2; i <= 12; ++i) {
            QCOMPARE(addMilestone(db, created.id, QStringLiteral("M%1").arg(i)).status,
                     WriteStatus::Ok);
        }
        wallClock.now = 1000;
        const WriteResult session = createSession(db, wallClock, created.id, QStringLiteral("Run 1"));
        QCOMPARE(session.status, WriteStatus::Ok);
        wallClock.now = 5000;
        QVERIFY(storeElapsed(db, session.id, 200000));
        QVERIFY(setMilestoneTime(db, session.id, first.id, 118, -12));

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        RowButton *clearButton = window.findChild<RowButton *>(QStringLiteral("clearButton"));
        QVERIFY(clearButton != nullptr);

        QVERIFY(useSession(window, widgets, 0, 0));
        QTRY_COMPARE(window.size(), window.sizeHint());

        // Every header and every value is whole, beside the vertical scroll bar.
        QTRY_COMPARE(cutTexts(widgets.table), QStringList());
        QVERIFY(widgets.table->verticalScrollBar()->isVisible());

        // The clear button leaves the time of its row whole.
        widgets.table->selectRow(0);
        QVERIFY(clearButton->isVisible());
        QVERIFY(roomBesideButton(widgets.table, 0, 1, clearButton) >= 0);

        // A value set later that is wider than those before.
        widgets.table->selectRow(1);
        QCOMPARE(widgets.setButton->text(), QStringLiteral("Set \"M2\""));
        QTest::mouseClick(widgets.setButton, Qt::LeftButton);
        QCOMPARE(widgets.table->item(1, 1)->text(), QStringLiteral("2 07:33:20"));
        QTRY_COMPARE(cutTexts(widgets.table), QStringList());
        widgets.table->selectRow(1);
        QVERIFY(clearButton->isVisible());
        QVERIFY(roomBesideButton(widgets.table, 1, 1, clearButton) >= 0);
        QVERIFY(widgets.errorLabel->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstMainWindow::veryLongNameIsLimitedInTheTable()
{
    const QString connection = QStringLiteral("very-long-name");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;

        // One milestone whose name no screen shows whole.
        const QString name(300, QLatin1Char('m'));
        const WriteResult created = createTemplate(db, QStringLiteral("Endless"));
        QCOMPARE(created.status, WriteStatus::Ok);
        QCOMPARE(addMilestone(db, created.id, name).status, WriteStatus::Ok);
        wallClock.now = 1000;
        QCOMPARE(createSession(db, wallClock, created.id, QStringLiteral("Run 1")).status,
                 WriteStatus::Ok);
        wallClock.now = 5000;

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        QVERIFY(useSession(window, widgets, 0, 0));
        QTRY_COMPARE(window.size(), window.sizeHint());   // the settled state

        // The name is too wide for what the table may ask for: half the screen.
        QVERIFY(window.screen() != nullptr);
        const int limit = window.screen()->availableGeometry().width() / 2;
        QVERIFY(QFontMetrics(widgets.table->font()).horizontalAdvance(name) > limit);

        // The table asks for exactly that.
        QCOMPARE(widgets.table->minimumWidth(), limit);

        // Only the name is cut: the headers and the other columns are whole, and the
        // table does not scroll sideways.
        QTRY_COMPARE(cutTexts(widgets.table), QStringList{name});
        QCOMPARE(window.size(), window.sizeHint());
    }
    closeDatabase(connection);
}

void TstMainWindow::windowFitsEverySessionLoaded()
{
    const QString connection = QStringLiteral("fits-every-load");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        // A second template whose one milestone has a long name.
        const QString longName = QStringLiteral("Reach the lighthouse before the storm");
        const WriteResult named = createTemplate(db, QStringLiteral("Named"));
        QCOMPARE(named.status, WriteStatus::Ok);
        QCOMPARE(addMilestone(db, named.id, longName).status, WriteStatus::Ok);
        QCOMPARE(createSession(db, wallClock, named.id, QStringLiteral("Run 1")).status,
                 WriteStatus::Ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // Short names: the window has the size of its content.
        QVERIFY(useSessionOf(window, widgets, QStringLiteral("Any%")));
        QTRY_COMPARE(window.size(), window.sizeHint());
        QCOMPARE(cutTexts(widgets.table), QStringList());
        const int shortColumn = widgets.table->columnWidth(0);
        const QSize shortWindow = window.size();
        QVERIFY(QFontMetrics(widgets.table->font()).horizontalAdvance(longName) > shortColumn);

        // A session with a longer name replaces it: the window grows to its content.
        QVERIFY(useSessionOf(window, widgets, QStringLiteral("Named")));
        QTRY_VERIFY(window.width() > shortWindow.width());
        QCOMPARE(window.size(), window.sizeHint());
        QVERIFY(widgets.table->columnWidth(0) > shortColumn);
        QCOMPARE(cutTexts(widgets.table), QStringList());

        // Back to the short names: the window is small again.
        QVERIFY(useSessionOf(window, widgets, QStringLiteral("Any%")));
        QTRY_COMPARE(window.size(), shortWindow);

        // Between two loads the window keeps the size the user gave it.
        const QSize byHand = window.size() + QSize(60, 40);
        window.resize(byHand);
        QTRY_COMPARE(window.size(), byHand);
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        QTest::mouseClick(widgets.startStopButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(window.size(), byHand);
    }
    closeDatabase(connection);
}

void TstMainWindow::clearButtonFollowsItsColumn()
{
    const QString connection = QStringLiteral("clear-follows");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock wallClock;
        TestMonotonicClock clock;
        const Fixture fixture = createFixture(db, wallClock);
        QVERIFY(fixture.ok);

        MainWindow window(db, wallClock, clock);
        const Widgets widgets(window);
        QVERIFY(widgets.complete());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(useSession(window, widgets, 0, 1));
        RowButton *clearButton = window.findChild<RowButton *>(QStringLiteral("clearButton"));
        QVERIFY(clearButton != nullptr);

        // "B" has a time: the button is on its row.
        widgets.table->selectRow(1);
        QVERIFY(clearButton->isVisible());
        const int before = widgets.table->visualItemRect(widgets.table->item(1, 1)).right();

        // A column changes its width: the Time cell moves, and the button with it.
        widgets.table->horizontalHeader()->resizeSection(2, widgets.table->columnWidth(2) + 40);
        QTRY_COMPARE(clearButton->geometry().right(),
                     widgets.table->visualItemRect(widgets.table->item(1, 1)).right());
        QVERIFY(widgets.table->visualItemRect(widgets.table->item(1, 1)).right() != before);
    }
    closeDatabase(connection);
}

QTEST_MAIN(TstMainWindow)
#include "tst_main_window.moc"
