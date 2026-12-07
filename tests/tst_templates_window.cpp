#include "storage/milestone_times.h"
#include "storage/milestones.h"
#include "storage/sessions.h"
#include "storage/templates.h"
#include "test_helpers.h"
#include "ui/name_dialog.h"
#include "ui/session_view.h"
#include "ui/template_editor.h"
#include "ui/templates_window.h"

#include <QAction>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTest>
#include <QToolButton>

using namespace milestoner::storage;
using milestoner::ui::NameDialog;
using milestoner::ui::SessionView;
using milestoner::ui::TemplateEditor;
using milestoner::ui::TemplatesWindow;

namespace {

// What most functions start from: the template "Any%" with the milestones A, B, C and
// the sessions "Run 1" (created at 1000, elapsed 754, A at 118, B at 331) and "Run 2"
// (created at 2000), and the template "Glitchless" without sessions. In the list
// "Any%" is row 0 and "Glitchless" row 1; in the table "Run 2" is row 0 and "Run 1" row 1.
struct Fixture
{
    qint64 anyId = 0;
    qint64 glitchlessId = 0;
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
    fixture.run1Id = run1.id;
    fixture.run2Id = run2.id;
    fixture.ok = storeElapsed(db, run1.id, 754)
                 && setMilestoneTime(db, run1.id, a.id, 118, std::nullopt)
                 && setMilestoneTime(db, run1.id, b.id, 331, std::nullopt);
    return fixture;
}

// The stored template names by name; a failed read gives a list no test expects.
QStringList storedTemplates(const QSqlDatabase &db)
{
    const std::optional<QList<Template>> templates = listTemplates(db);
    if (!templates) {
        return {QStringLiteral("<failed>")};
    }
    QStringList names;
    for (const Template &t : *templates) {
        names.append(t.name);
    }
    return names;
}

// The stored session names of a template, newest first.
QStringList storedSessions(const QSqlDatabase &db, qint64 templateId)
{
    const std::optional<QList<Session>> sessions = listSessions(db, templateId);
    if (!sessions) {
        return {QStringLiteral("<failed>")};
    }
    QStringList names;
    for (const Session &session : *sessions) {
        names.append(session.name);
    }
    return names;
}

QListWidget *templateList(const TemplatesWindow &window)
{
    return window.findChild<QListWidget *>(QStringLiteral("templateList"));
}

QTableWidget *sessionTable(const TemplatesWindow &window)
{
    return window.findChild<QTableWidget *>(QStringLiteral("sessionTable"));
}

QAction *action(const TemplatesWindow &window, const char *name)
{
    return window.findChild<QAction *>(QLatin1String(name));
}

QStringList shownTemplates(const TemplatesWindow &window)
{
    QStringList names;
    const QListWidget *list = templateList(window);
    for (int row = 0; row < list->count(); ++row) {
        names.append(list->item(row)->text());
    }
    return names;
}

QStringList shownSessions(const TemplatesWindow &window)
{
    QStringList names;
    const QTableWidget *table = sessionTable(window);
    for (int row = 0; row < table->rowCount(); ++row) {
        names.append(table->item(row, 0)->text());
    }
    return names;
}

} // namespace

class TstTemplatesWindow : public QObject
{
    Q_OBJECT

private slots:
    void orderAndSearch();
    void selectingATemplateListsItsSessions();
    void enabledStates();
    void contextMenus();
    void newTemplateOpensTheEditor();
    void editOpensTheEditor();
    void newSession();
    void useSession();
    void deleteTemplateAsksFirst();
    void deleteSessionAsksFirst();
    void deleteAllAsksFirst();
    void doubleClickOpensTheSessionView();
    void newTemplateEmptiesTheSearchField();
    void newTemplateAndDeleteShowIcons();
};

// The templates and sessions of tst_sessions templatesByUse.
void TstTemplatesWindow::orderAndSearch()
{
    const QString connection = QStringLiteral("order");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;

        QStringList templateNames({QStringLiteral("Any%"), QStringLiteral("Glitchless"),
                                   QStringLiteral("100%"), QStringLiteral("Low%"),
                                   QStringLiteral(u"ÉCLAIR")});
        for (int i = 6; i <= 16; ++i) {
            templateNames.append(QStringLiteral("Extra %1").arg(i));
        }
        for (qsizetype i = 0; i < templateNames.size(); ++i) {
            const WriteResult created = createTemplate(db, templateNames.at(i));
            QCOMPARE(created.status, WriteStatus::Ok);
            QCOMPARE(created.id, qint64(i + 1));
        }
        clock.now = 1000;
        QCOMPARE(createSession(db, clock, 3, QStringLiteral("Run 1")).status, WriteStatus::Ok);
        clock.now = 800;
        QCOMPARE(createSession(db, clock, 3, QStringLiteral("Run 2")).status, WriteStatus::Ok);
        clock.now = 2000;
        QCOMPARE(createSession(db, clock, 1, QStringLiteral("Run 1")).status, WriteStatus::Ok);
        QCOMPARE(createSession(db, clock, 5, QStringLiteral("Run 1")).status, WriteStatus::Ok);
        clock.now = 500;
        const WriteResult marked = createSession(db, clock, 2, QStringLiteral("Run 1"));
        QCOMPARE(marked.status, WriteStatus::Ok);
        clock.now = 3000;
        QVERIFY(markSessionUsed(db, clock, marked.id));

        TemplatesWindow window(db, clock, nullptr);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(window.windowTitle(), QStringLiteral("Templates and sessions"));

        // The most recently used first, then the never used ones.
        QStringList expected({QStringLiteral("Glitchless"), QStringLiteral("Any%"),
                              QStringLiteral(u"ÉCLAIR"), QStringLiteral("100%"),
                              QStringLiteral("Low%")});
        for (int i = 6; i <= 16; ++i) {
            expected.append(QStringLiteral("Extra %1").arg(i));
        }
        QCOMPARE(shownTemplates(window), expected);

        // Nothing is selected at first.
        QVERIFY(templateList(window)->selectedItems().isEmpty());
        QCOMPARE(sessionTable(window)->rowCount(), 0);

        QLineEdit *searchField = window.findChild<QLineEdit *>(QStringLiteral("searchField"));
        QTest::keyClicks(searchField, QStringLiteral("extra"));
        QCOMPARE(shownTemplates(window).size(), 11);

        searchField->selectAll();
        QTest::keyClicks(searchField, QStringLiteral("ANY"));
        QCOMPARE(shownTemplates(window), QStringList({QStringLiteral("Any%")}));
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::selectingATemplateListsItsSessions()
{
    const QString connection = QStringLiteral("select");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);

        TemplatesWindow window(db, clock, nullptr);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(shownTemplates(window), QStringList({"Any%", "Glitchless"}));
        const QTableWidget *table = sessionTable(window);
        QCOMPARE(table->columnCount(), 3);
        QCOMPARE(table->horizontalHeaderItem(0)->text(), QStringLiteral("Name"));
        QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("Time"));
        QCOMPARE(table->horizontalHeaderItem(2)->text(), QStringLiteral("Created"));

        // Newest first.
        templateList(window)->setCurrentRow(0);
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("Run 2"));
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("00:00:00"));
        QVERIFY(!table->item(0, 2)->text().isEmpty());
        QCOMPARE(table->item(1, 0)->text(), QStringLiteral("Run 1"));
        QCOMPARE(table->item(1, 1)->text(), QStringLiteral("00:12:34"));
        QVERIFY(!table->item(1, 2)->text().isEmpty());

        // A template without sessions.
        templateList(window)->setCurrentRow(1);
        QCOMPARE(table->rowCount(), 0);
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::enabledStates()
{
    const QString connection = QStringLiteral("enabled");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);

        TemplatesWindow window(db, clock, nullptr);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const QPushButton *deleteAll =
            window.findChild<QPushButton *>(QStringLiteral("deleteAllButton"));

        // Nothing selected.
        QVERIFY(action(window, "newTemplateAction")->isEnabled());
        QVERIFY(!action(window, "newSessionAction")->isEnabled());
        QVERIFY(!action(window, "editTemplateAction")->isEnabled());
        QVERIFY(!action(window, "deleteTemplateAction")->isEnabled());
        QVERIFY(!action(window, "useSessionAction")->isEnabled());
        QVERIFY(!action(window, "deleteSessionAction")->isEnabled());
        QVERIFY(!deleteAll->isEnabled());

        // A template with sessions selected.
        templateList(window)->setCurrentRow(0);
        QVERIFY(action(window, "newTemplateAction")->isEnabled());
        QVERIFY(action(window, "newSessionAction")->isEnabled());
        QVERIFY(action(window, "editTemplateAction")->isEnabled());
        QVERIFY(action(window, "deleteTemplateAction")->isEnabled());
        QVERIFY(!action(window, "useSessionAction")->isEnabled());
        QVERIFY(!action(window, "deleteSessionAction")->isEnabled());
        QVERIFY(deleteAll->isEnabled());

        // A session selected.
        sessionTable(window)->selectRow(0);
        QVERIFY(action(window, "newSessionAction")->isEnabled());
        QVERIFY(action(window, "useSessionAction")->isEnabled());
        QVERIFY(action(window, "deleteSessionAction")->isEnabled());
        QVERIFY(deleteAll->isEnabled());

        // A template without sessions selected.
        templateList(window)->setCurrentRow(1);
        QVERIFY(action(window, "newSessionAction")->isEnabled());
        QVERIFY(action(window, "editTemplateAction")->isEnabled());
        QVERIFY(action(window, "deleteTemplateAction")->isEnabled());
        QVERIFY(!action(window, "useSessionAction")->isEnabled());
        QVERIFY(!action(window, "deleteSessionAction")->isEnabled());
        QVERIFY(!deleteAll->isEnabled());
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::contextMenus()
{
    const QString connection = QStringLiteral("menus");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;

        TemplatesWindow window(db, clock, nullptr);
        const QList<QAction *> templateActions(
            {action(window, "newSessionAction"), action(window, "newTemplateAction"),
             action(window, "editTemplateAction"), action(window, "deleteTemplateAction")});
        const QList<QAction *> sessionActions(
            {action(window, "useSessionAction"), action(window, "deleteSessionAction")});
        QVERIFY(!templateActions.contains(nullptr));
        QVERIFY(!sessionActions.contains(nullptr));

        QCOMPARE(templateList(window)->contextMenuPolicy(), Qt::ActionsContextMenu);
        QCOMPARE(templateList(window)->actions(), templateActions);
        QCOMPARE(sessionTable(window)->contextMenuPolicy(), Qt::ActionsContextMenu);
        QCOMPARE(sessionTable(window)->actions(), sessionActions);

        // The bar buttons carry the same actions, in the order of the bars.
        QList<QAction *> barActions;
        const QList<QToolButton *> buttons =
            window.findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
        for (const QToolButton *button : buttons) {
            barActions.append(button->defaultAction());
        }
        QCOMPARE(barActions, templateActions + sessionActions);
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::newTemplateOpensTheEditor()
{
    const QString connection = QStringLiteral("new-template");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);

        TemplatesWindow window(db, clock, nullptr);
        QSignalSpy dataChanged(&window, &TemplatesWindow::dataChanged);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        action(window, "newTemplateAction")->trigger();
        NameDialog *dialog = visibleChild<NameDialog>(&window);
        QVERIFY(dialog != nullptr);
        QCOMPARE(dialog->windowTitle(), QStringLiteral("New template"));
        QVERIFY(visibleChild<TemplateEditor>(&window) == nullptr);

        // Create stores the template and opens it in the editor.
        QTest::keyClicks(dialog->findChild<QLineEdit *>(QStringLiteral("nameField")),
                         QStringLiteral("Fresh"));
        QTest::mouseClick(dialog->findChild<QPushButton *>(QStringLiteral("createButton")),
                          Qt::LeftButton);
        QCOMPARE(storedTemplates(db), QStringList({"Any%", "Fresh", "Glitchless"}));
        QVERIFY(visibleChild<NameDialog>(&window) == nullptr);
        TemplateEditor *editor = visibleChild<TemplateEditor>(&window);
        QVERIFY(editor != nullptr);
        QCOMPARE(editor->findChild<QLineEdit *>(QStringLiteral("nameField"))->text(),
                 QStringLiteral("Fresh"));
        QCOMPARE(dataChanged.count(), 0);

        // A milestone added in the editor belongs to the new template.
        QLineEdit *addField = editor->findChild<QLineEdit *>(QStringLiteral("addField"));
        QTest::keyClicks(addField, QStringLiteral("First"));
        QTest::mouseClick(editor->findChild<QPushButton *>(QStringLiteral("addButton")),
                          Qt::LeftButton);

        // Closing the editor tells the main window and the list shows the template.
        QTest::mouseClick(editor->findChild<QPushButton *>(QStringLiteral("closeButton")),
                          Qt::LeftButton);
        QCOMPARE(dataChanged.count(), 1);
        QVERIFY(visibleChild<TemplateEditor>(&window) == nullptr);
        QVERIFY(shownTemplates(window).contains(QStringLiteral("Fresh")));
        QCOMPARE(templateList(window)->selectedItems().size(), 1);
        QCOMPARE(templateList(window)->selectedItems().first()->text(), QStringLiteral("Fresh"));
        QVERIFY(window.isVisible());

        const qint64 freshId =
            templateList(window)->selectedItems().first()->data(Qt::UserRole).toLongLong();
        const std::optional<QList<Milestone>> milestones = listMilestones(db, freshId);
        QVERIFY(milestones.has_value());
        QCOMPARE(milestones->size(), 1);
        QCOMPARE(milestones->at(0).name, QStringLiteral("First"));
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::editOpensTheEditor()
{
    const QString connection = QStringLiteral("edit");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);

        TemplatesWindow window(db, clock, nullptr);
        QSignalSpy dataChanged(&window, &TemplatesWindow::dataChanged);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        templateList(window)->setCurrentRow(0);
        action(window, "editTemplateAction")->trigger();
        TemplateEditor *editor = visibleChild<TemplateEditor>(&window);
        QVERIFY(editor != nullptr);
        QLineEdit *nameField = editor->findChild<QLineEdit *>(QStringLiteral("nameField"));
        QCOMPARE(nameField->text(), QStringLiteral("Any%"));
        QCOMPARE(editor->findChild<QListWidget *>(QStringLiteral("milestoneList"))->count(), 3);

        // The name stored by Close is shown in the list, still selected with its sessions.
        nameField->selectAll();
        QTest::keyClicks(nameField, QStringLiteral("All bosses"));
        QTest::mouseClick(editor->findChild<QPushButton *>(QStringLiteral("closeButton")),
                          Qt::LeftButton);
        QCOMPARE(dataChanged.count(), 1);
        QCOMPARE(storedTemplates(db), QStringList({"All bosses", "Glitchless"}));
        QCOMPARE(shownTemplates(window), QStringList({"All bosses", "Glitchless"}));
        QCOMPARE(templateList(window)->selectedItems().size(), 1);
        QCOMPARE(templateList(window)->selectedItems().first()->text(),
                 QStringLiteral("All bosses"));
        QCOMPARE(shownSessions(window), QStringList({"Run 2", "Run 1"}));
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::newSession()
{
    const QString connection = QStringLiteral("new-session");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);

        TemplatesWindow window(db, clock, nullptr);
        QSignalSpy sessionStarted(&window, &TemplatesWindow::sessionStarted);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        templateList(window)->setCurrentRow(0);

        // Cancel stores nothing and the window stays.
        action(window, "newSessionAction")->trigger();
        NameDialog *dialog = visibleChild<NameDialog>(&window);
        QVERIFY(dialog != nullptr);
        QCOMPARE(dialog->windowTitle(), QStringLiteral("New session"));
        QCOMPARE(dialog->findChild<QLabel *>(QStringLiteral("contextLabel"))->text(),
                 QStringLiteral("Template: Any%"));
        QTest::keyClicks(dialog->findChild<QLineEdit *>(QStringLiteral("nameField")),
                         QStringLiteral("Run 3"));
        QTest::mouseClick(dialog->findChild<QPushButton *>(QStringLiteral("cancelButton")),
                          Qt::LeftButton);
        QCOMPARE(storedSessions(db, fixture.anyId), QStringList({"Run 2", "Run 1"}));
        QCOMPARE(sessionStarted.count(), 0);
        QVERIFY(window.isVisible());
        QVERIFY(visibleChild<NameDialog>(&window) == nullptr);

        // Create stores the session, announces it and closes the window.
        action(window, "newSessionAction")->trigger();
        dialog = visibleChild<NameDialog>(&window);
        QVERIFY(dialog != nullptr);
        QTest::keyClicks(dialog->findChild<QLineEdit *>(QStringLiteral("nameField")),
                         QStringLiteral("Run 3"));
        QTest::mouseClick(dialog->findChild<QPushButton *>(QStringLiteral("createButton")),
                          Qt::LeftButton);
        const std::optional<QList<Session>> sessions = listSessions(db, fixture.anyId);
        QVERIFY(sessions.has_value());
        QCOMPARE(sessions->size(), 3);
        QCOMPARE(sessions->at(0).name, QStringLiteral("Run 3"));
        QCOMPARE(sessions->at(0).created, qint64(5000));
        QCOMPARE(sessionStarted.count(), 1);
        QCOMPARE(sessionStarted.at(0).at(0).toLongLong(), sessions->at(0).id);
        QVERIFY(!window.isVisible());
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::useSession()
{
    const QString connection = QStringLiteral("use");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);

        TemplatesWindow window(db, clock, nullptr);
        QSignalSpy sessionUsed(&window, &TemplatesWindow::sessionUsed);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        templateList(window)->setCurrentRow(0);
        sessionTable(window)->selectRow(1);
        action(window, "useSessionAction")->trigger();
        QCOMPARE(sessionUsed.count(), 1);
        QCOMPARE(sessionUsed.at(0).at(0).toLongLong(), fixture.run1Id);
        QVERIFY(!window.isVisible());
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::deleteTemplateAsksFirst()
{
    const QString connection = QStringLiteral("delete-template");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);
        const QString text = QStringLiteral(
            "Delete the template \"Any%\"? Its milestones and all its sessions are deleted too.");

        TemplatesWindow window(db, clock, nullptr);
        QSignalSpy dataChanged(&window, &TemplatesWindow::dataChanged);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        templateList(window)->setCurrentRow(0);

        // Declined: nothing changes.
        QString seen;
        answerNextConfirmation(false, &seen);
        action(window, "deleteTemplateAction")->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedTemplates(db), QStringList({"Any%", "Glitchless"}));
        QCOMPARE(storedSessions(db, fixture.anyId), QStringList({"Run 2", "Run 1"}));
        QCOMPARE(shownTemplates(window), QStringList({"Any%", "Glitchless"}));
        QCOMPARE(dataChanged.count(), 0);

        // Confirmed: the template and its sessions are gone.
        seen.clear();
        answerNextConfirmation(true, &seen);
        action(window, "deleteTemplateAction")->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedTemplates(db), QStringList({"Glitchless"}));
        QCOMPARE(storedSessions(db, fixture.anyId), QStringList());
        QVERIFY(!loadSession(db, fixture.run1Id).has_value());
        QCOMPARE(shownTemplates(window), QStringList({"Glitchless"}));
        QCOMPARE(sessionTable(window)->rowCount(), 0);
        QVERIFY(templateList(window)->selectedItems().isEmpty());
        QCOMPARE(dataChanged.count(), 1);
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::deleteSessionAsksFirst()
{
    const QString connection = QStringLiteral("delete-session");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);
        const QString text = QStringLiteral("Delete the session \"Run 1\"?");

        TemplatesWindow window(db, clock, nullptr);
        QSignalSpy dataChanged(&window, &TemplatesWindow::dataChanged);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        templateList(window)->setCurrentRow(0);
        sessionTable(window)->selectRow(1);

        // Declined: nothing changes.
        QString seen;
        answerNextConfirmation(false, &seen);
        action(window, "deleteSessionAction")->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedSessions(db, fixture.anyId), QStringList({"Run 2", "Run 1"}));
        QCOMPARE(shownSessions(window), QStringList({"Run 2", "Run 1"}));
        QCOMPARE(dataChanged.count(), 0);

        // Confirmed: the session is gone.
        seen.clear();
        answerNextConfirmation(true, &seen);
        action(window, "deleteSessionAction")->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedSessions(db, fixture.anyId), QStringList({"Run 2"}));
        QCOMPARE(shownSessions(window), QStringList({"Run 2"}));
        QCOMPARE(shownTemplates(window), QStringList({"Any%", "Glitchless"}));
        QCOMPARE(dataChanged.count(), 1);
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::deleteAllAsksFirst()
{
    const QString connection = QStringLiteral("delete-all");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);
        const QString text = QStringLiteral("Delete all sessions of the template \"Any%\"?");

        TemplatesWindow window(db, clock, nullptr);
        QSignalSpy dataChanged(&window, &TemplatesWindow::dataChanged);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        templateList(window)->setCurrentRow(0);
        QPushButton *deleteAll = window.findChild<QPushButton *>(QStringLiteral("deleteAllButton"));

        // Declined: nothing changes.
        QString seen;
        answerNextConfirmation(false, &seen);
        QTest::mouseClick(deleteAll, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedSessions(db, fixture.anyId), QStringList({"Run 2", "Run 1"}));
        QCOMPARE(shownSessions(window), QStringList({"Run 2", "Run 1"}));
        QCOMPARE(dataChanged.count(), 0);

        // Confirmed: the sessions are gone and the template stays.
        seen.clear();
        answerNextConfirmation(true, &seen);
        QTest::mouseClick(deleteAll, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, text);
        QCOMPARE(storedSessions(db, fixture.anyId), QStringList());
        QCOMPARE(storedTemplates(db), QStringList({"Any%", "Glitchless"}));
        QCOMPARE(sessionTable(window)->rowCount(), 0);
        QCOMPARE(shownTemplates(window), QStringList({"Any%", "Glitchless"}));
        QVERIFY(!deleteAll->isEnabled());
        QCOMPARE(dataChanged.count(), 1);
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::doubleClickOpensTheSessionView()
{
    const QString connection = QStringLiteral("view");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);

        TemplatesWindow window(db, clock, nullptr);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        templateList(window)->setCurrentRow(0);
        QTableWidget *sessions = sessionTable(window);

        const QPoint centre = sessions->visualItemRect(sessions->item(1, 0)).center();
        QTest::mouseClick(sessions->viewport(), Qt::LeftButton, Qt::NoModifier, centre);
        QTest::mouseDClick(sessions->viewport(), Qt::LeftButton, Qt::NoModifier, centre);
        SessionView *view = visibleChild<SessionView>(&window);
        QVERIFY(view != nullptr);
        QCOMPARE(view->windowTitle(), QStringLiteral("Session"));

        QCOMPARE(view->findChild<QLabel *>(QStringLiteral("templateLabel"))->text(),
                 QStringLiteral("Any%"));
        QCOMPARE(view->findChild<QLabel *>(QStringLiteral("sessionLabel"))->text(),
                 QStringLiteral("Run 1"));
        QCOMPARE(view->findChild<QLabel *>(QStringLiteral("timeLabel"))->text(),
                 QStringLiteral("00:12:34"));
        const QString created = view->findChild<QLabel *>(QStringLiteral("createdLabel"))->text();
        QVERIFY(created.startsWith(QStringLiteral("Created ")));
        QVERIFY(created.size() > 8);

        const QTableWidget *table = view->findChild<QTableWidget *>(QStringLiteral("milestoneTable"));
        QCOMPARE(table->columnCount(), 2);
        QCOMPARE(table->rowCount(), 3);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("A"));
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("00:01:58"));
        QCOMPARE(table->item(1, 0)->text(), QStringLiteral("B"));
        QCOMPARE(table->item(1, 1)->text(), QStringLiteral("00:05:31"));
        QCOMPARE(table->item(2, 0)->text(), QStringLiteral("C"));
        QCOMPARE(table->item(2, 1)->text(), QStringLiteral("–"));

        // Close closes the view only.
        QTest::mouseClick(view->findChild<QPushButton *>(QStringLiteral("closeButton")),
                          Qt::LeftButton);
        QVERIFY(visibleChild<SessionView>(&window) == nullptr);
        QVERIFY(window.isVisible());
    }
    closeDatabase(connection);
}

void TstTemplatesWindow::newTemplateEmptiesTheSearchField()
{
    const QString connection = QStringLiteral("new-template-search");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        const Fixture fixture = createFixture(db, clock);
        QVERIFY(fixture.ok);

        TemplatesWindow window(db, clock, nullptr);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // A search text that does not match the new name.
        QLineEdit *searchField = window.findChild<QLineEdit *>(QStringLiteral("searchField"));
        QVERIFY(searchField != nullptr);
        QTest::keyClicks(searchField, QStringLiteral("Glitch"));
        QCOMPARE(shownTemplates(window), QStringList({QStringLiteral("Glitchless")}));

        // Cancel leaves the search text as it is.
        action(window, "newTemplateAction")->trigger();
        NameDialog *dialog = visibleChild<NameDialog>(&window);
        QVERIFY(dialog != nullptr);
        QTest::keyClicks(dialog->findChild<QLineEdit *>(QStringLiteral("nameField")),
                         QStringLiteral("Fresh"));
        QTest::mouseClick(dialog->findChild<QPushButton *>(QStringLiteral("cancelButton")),
                          Qt::LeftButton);
        QVERIFY(visibleChild<NameDialog>(&window) == nullptr);
        QCOMPARE(searchField->text(), QStringLiteral("Glitch"));

        // Create empties it: the new template is listed and selected, and the editor opens.
        action(window, "newTemplateAction")->trigger();
        dialog = visibleChild<NameDialog>(&window);
        QVERIFY(dialog != nullptr);
        QTest::keyClicks(dialog->findChild<QLineEdit *>(QStringLiteral("nameField")),
                         QStringLiteral("Fresh"));
        QTest::mouseClick(dialog->findChild<QPushButton *>(QStringLiteral("createButton")),
                          Qt::LeftButton);
        QVERIFY(searchField->text().isEmpty());
        QCOMPARE(shownTemplates(window).size(), 3);
        QVERIFY(shownTemplates(window).contains(QStringLiteral("Fresh")));
        QCOMPARE(templateList(window)->selectedItems().size(), 1);
        QCOMPARE(templateList(window)->selectedItems().first()->text(), QStringLiteral("Fresh"));
        TemplateEditor *editor = visibleChild<TemplateEditor>(&window);
        QVERIFY(editor != nullptr);
        QCOMPARE(editor->findChild<QLineEdit *>(QStringLiteral("nameField"))->text(),
                 QStringLiteral("Fresh"));
    }
    closeDatabase(connection);
}

// The icons of New template and Delete are the project's own: the drawn plus and the
// compiled-in SVG file. Offscreen there is no icon theme, so they can come only from these.
void TstTemplatesWindow::newTemplateAndDeleteShowIcons()
{
    const QString connection = QStringLiteral("icons");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;

        TemplatesWindow window(db, clock, nullptr);
        const QList<QToolButton *> buttons =
            window.findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);

        for (const char *name : {"newTemplateAction", "deleteTemplateAction",
                                 "deleteSessionAction"}) {
            QAction *iconAction = action(window, name);
            QVERIFY2(iconAction != nullptr, name);
            QVERIFY2(!iconAction->icon().isNull(), name);
            QVERIFY2(!iconAction->icon().pixmap(16, 16).isNull(), name);

            const QToolButton *barButton = nullptr;
            for (const QToolButton *button : buttons) {
                if (button->defaultAction() == iconAction) {
                    barButton = button;
                }
            }
            QVERIFY2(barButton != nullptr, name);
            QCOMPARE(barButton->toolButtonStyle(), Qt::ToolButtonIconOnly);
        }
    }
    closeDatabase(connection);
}

QTEST_MAIN(TstTemplatesWindow)
#include "tst_templates_window.moc"
