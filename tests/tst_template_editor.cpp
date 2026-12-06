#include "storage/milestone_times.h"
#include "storage/milestones.h"
#include "storage/sessions.h"
#include "storage/templates.h"
#include "test_helpers.h"
#include "ui/row_button.h"
#include "ui/template_editor.h"

#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

using namespace milestoner::storage;
using milestoner::ui::RowButton;
using milestoner::ui::TemplateEditor;

namespace {

const QString deleteText =
    QStringLiteral("Delete the milestone \"B\"? Its times in all sessions are deleted too.");

// What every function starts from: the template "Any%" with the milestones A, B, C, D
// and a session with a time on B.
struct Fixture
{
    qint64 templateId = 0;
    qint64 sessionId = 0;
    bool ok = false;
};

Fixture createFixture(QSqlDatabase db)
{
    Fixture fixture;
    const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
    if (t.status != WriteStatus::Ok) {
        return fixture;
    }
    fixture.templateId = t.id;
    qint64 milestoneB = 0;
    for (const char *name : {"A", "B", "C", "D"}) {
        const WriteResult m = addMilestone(db, t.id, QLatin1String(name));
        if (m.status != WriteStatus::Ok) {
            return fixture;
        }
        if (QLatin1String(name) == QLatin1String("B")) {
            milestoneB = m.id;
        }
    }
    TestWallClock clock;
    clock.now = 1000;
    const WriteResult s = createSession(db, clock, t.id, QStringLiteral("Run 1"));
    if (s.status != WriteStatus::Ok) {
        return fixture;
    }
    fixture.sessionId = s.id;
    fixture.ok = setMilestoneTime(db, s.id, milestoneB, 100, std::nullopt);
    return fixture;
}

// The stored milestone names in order; a failed read gives a list no test expects.
QStringList storedNames(const QSqlDatabase &db, qint64 templateId)
{
    const std::optional<QList<Milestone>> milestones = listMilestones(db, templateId);
    if (!milestones) {
        return {QStringLiteral("<failed>")};
    }
    QStringList names;
    for (const Milestone &milestone : *milestones) {
        names.append(milestone.name);
    }
    return names;
}

// The number of times stored for the session; -1 for a failed read.
int storedTimes(const QSqlDatabase &db, qint64 sessionId)
{
    const std::optional<LoadedSession> loaded = loadSession(db, sessionId);
    if (!loaded) {
        return -1;
    }
    int count = 0;
    for (const SessionMilestone &milestone : loaded->milestones) {
        if (milestone.time.has_value()) {
            ++count;
        }
    }
    return count;
}

// The stored name of the template; empty when it is not found.
QString storedTemplateName(const QSqlDatabase &db, qint64 templateId)
{
    const std::optional<QList<Template>> templates = listTemplates(db);
    if (templates) {
        for (const Template &t : *templates) {
            if (t.id == templateId) {
                return t.name;
            }
        }
    }
    return QString();
}

QStringList shownNames(const QListWidget *list)
{
    QStringList names;
    for (int row = 0; row < list->count(); ++row) {
        names.append(list->item(row)->text());
    }
    return names;
}

QListWidget *milestoneList(const TemplateEditor &editor)
{
    return editor.findChild<QListWidget *>(QStringLiteral("milestoneList"));
}

QLineEdit *field(const TemplateEditor &editor, const char *name)
{
    return editor.findChild<QLineEdit *>(QLatin1String(name), Qt::FindDirectChildrenOnly);
}

QLabel *errorLabel(const TemplateEditor &editor)
{
    return editor.findChild<QLabel *>(QStringLiteral("errorLabel"));
}

QPushButton *button(const TemplateEditor &editor, const char *name)
{
    return editor.findChild<QPushButton *>(QLatin1String(name));
}

// Replaces the text of a field as the user would.
void typeInto(QLineEdit *lineEdit, const QString &text)
{
    lineEdit->selectAll();
    QTest::keyClick(lineEdit, Qt::Key_Backspace);
    QTest::keyClicks(lineEdit, text);
}

// Opens the in-place editor of a row with a double click (C4) and returns it; nullptr
// when none opened.
QLineEdit *openRowEditor(QListWidget *list, int row)
{
    const QPoint centre = list->visualItemRect(list->item(row)).center();
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, centre);
    QTest::mouseDClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, centre);
    return visibleChild<QLineEdit>(list->viewport());
}

} // namespace

class TstTemplateEditor : public QObject
{
    Q_OBJECT

private slots:
    void showsTheTemplate();
    void addStoresTheMilestone();
    void refusedAddStoresNothing();
    void renameInPlace();
    void moveStoresTheOrder();
    void deleteAsksFirst();
    void deleteButtonFollowsTheMouse();
    void closeStoresTheName();
    void refusedNameKeepsTheWindowOpen();
};

void TstTemplateEditor::showsTheTemplate()
{
    const QString connection = QStringLiteral("shows");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);

        TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));

        QCOMPARE(editor.windowTitle(), QStringLiteral("Edit template"));
        QCOMPARE(field(editor, "nameField")->text(), QStringLiteral("Any%"));
        QCOMPARE(shownNames(milestoneList(editor)), QStringList({"A", "B", "C", "D"}));
    }
    closeDatabase(connection);
}

void TstTemplateEditor::addStoresTheMilestone()
{
    const QString connection = QStringLiteral("add");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);

        TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        QLineEdit *addField = field(editor, "addField");

        // Enter in the field.
        addField->setFocus();
        QTest::keyClicks(addField, QStringLiteral("E"));
        QTest::keyClick(addField, Qt::Key_Return);
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"A", "B", "C", "D", "E"}));
        QVERIFY(addField->text().isEmpty());
        QVERIFY(editor.isVisible());

        // The button.
        QTest::keyClicks(addField, QStringLiteral("F"));
        QTest::mouseClick(button(editor, "addButton"), Qt::LeftButton);
        QCOMPARE(storedNames(db, fixture.templateId),
                 QStringList({"A", "B", "C", "D", "E", "F"}));
        QVERIFY(addField->text().isEmpty());
        QVERIFY(editor.isVisible());

        QCOMPARE(shownNames(milestoneList(editor)), QStringList({"A", "B", "C", "D", "E", "F"}));
        QVERIFY(errorLabel(editor)->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstTemplateEditor::refusedAddStoresNothing()
{
    const QString connection = QStringLiteral("add-refused");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const QStringList stored({"A", "B", "C", "D"});

        TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        QLineEdit *addField = field(editor, "addField");
        addField->setFocus();

        // Empty, with Enter: the window stays open.
        QTest::keyClick(addField, Qt::Key_Return);
        QCOMPARE(errorLabel(editor)->text(), QStringLiteral("The name cannot be empty."));
        QCOMPARE(storedNames(db, fixture.templateId), stored);
        QVERIFY(editor.isVisible());

        // A character that is not allowed, with Enter.
        QTest::keyClicks(addField, QStringLiteral("a_b"));
        QTest::keyClick(addField, Qt::Key_Return);
        QCOMPARE(errorLabel(editor)->text(),
                 QStringLiteral("Only letters, digits, % and spaces are allowed."));
        QCOMPARE(storedNames(db, fixture.templateId), stored);
        QCOMPARE(addField->text(), QStringLiteral("a_b"));
        QVERIFY(editor.isVisible());

        // A name that exists, with the button.
        typeInto(addField, QStringLiteral("A"));
        QTest::mouseClick(button(editor, "addButton"), Qt::LeftButton);
        QCOMPARE(errorLabel(editor)->text(), QStringLiteral("This name is already used."));
        QCOMPARE(storedNames(db, fixture.templateId), stored);
        QVERIFY(editor.isVisible());
    }
    closeDatabase(connection);
}

// C4: a double click on a row opens its editor.
void TstTemplateEditor::renameInPlace()
{
    const QString connection = QStringLiteral("rename");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        const std::optional<QList<Milestone>> before = listMilestones(db, fixture.templateId);
        QVERIFY(before.has_value());

        TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        QListWidget *list = milestoneList(editor);

        // Enter stores the name under the same id. The editor holds the name alone.
        QLineEdit *rowEditor = openRowEditor(list, 1);
        QVERIFY(rowEditor != nullptr);
        QCOMPARE(rowEditor->text(), QStringLiteral("B"));
        typeInto(rowEditor, QStringLiteral("Boss"));
        QTest::keyClick(rowEditor, Qt::Key_Return);
        // The delegate commits through a queued call.
        QTRY_COMPARE(shownNames(list), QStringList({"A", "Boss", "C", "D"}));
        const std::optional<QList<Milestone>> renamed = listMilestones(db, fixture.templateId);
        QVERIFY(renamed.has_value());
        QCOMPARE(renamed->at(1).name, QStringLiteral("Boss"));
        QCOMPARE(renamed->at(1).id, before->at(1).id);
        QCOMPARE(shownNames(list), QStringList({"A", "Boss", "C", "D"}));
        QVERIFY(editor.isVisible());
        QTRY_VERIFY(visibleChild<QLineEdit>(list->viewport()) == nullptr);

        // Escape leaves the name.
        rowEditor = openRowEditor(list, 2);
        QVERIFY(rowEditor != nullptr);
        typeInto(rowEditor, QStringLiteral("Cave"));
        QTest::keyClick(rowEditor, Qt::Key_Escape);
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"A", "Boss", "C", "D"}));
        QCOMPARE(shownNames(list), QStringList({"A", "Boss", "C", "D"}));
        QVERIFY(editor.isVisible());
        QTRY_VERIFY(visibleChild<QLineEdit>(list->viewport()) == nullptr);

        // A name that exists is refused and the row shows the old name again.
        rowEditor = openRowEditor(list, 1);
        QVERIFY(rowEditor != nullptr);
        typeInto(rowEditor, QStringLiteral("A"));
        QTest::keyClick(rowEditor, Qt::Key_Return);
        QTRY_COMPARE(errorLabel(editor)->text(), QStringLiteral("This name is already used."));
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"A", "Boss", "C", "D"}));
        QCOMPARE(shownNames(list), QStringList({"A", "Boss", "C", "D"}));
        QVERIFY(editor.isVisible());
    }
    closeDatabase(connection);
}

// C6: the call a drop makes moves the row and stores the order.
void TstTemplateEditor::moveStoresTheOrder()
{
    const QString connection = QStringLiteral("move");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);

        TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        QListWidget *list = milestoneList(editor);
        QSignalSpy rowsMoved(list->model(), &QAbstractItemModel::rowsMoved);

        QVERIFY(list->model()->moveRow(QModelIndex(), 3, QModelIndex(), 0));
        QCOMPARE(rowsMoved.count(), 1);
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"D", "A", "B", "C"}));
        QCOMPARE(shownNames(list), QStringList({"D", "A", "B", "C"}));

        QVERIFY(list->model()->moveRow(QModelIndex(), 0, QModelIndex(), 4));
        QCOMPARE(rowsMoved.count(), 2);
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"A", "B", "C", "D"}));
        QCOMPARE(shownNames(list), QStringList({"A", "B", "C", "D"}));
        QVERIFY(errorLabel(editor)->text().isEmpty());
    }
    closeDatabase(connection);
}

void TstTemplateEditor::deleteAsksFirst()
{
    const QString connection = QStringLiteral("delete");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);

        TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        QListWidget *list = milestoneList(editor);
        RowButton *deleteButton = editor.findChild<RowButton *>(QStringLiteral("deleteButton"));
        QVERIFY(deleteButton != nullptr);
        QVERIFY(!deleteButton->isVisible());

        // The button is on the selected row.
        list->setCurrentRow(1);
        QVERIFY(deleteButton->isVisible());
        QCOMPARE(deleteButton->row(), 1);
        QVERIFY(list->visualItemRect(list->item(1)).contains(deleteButton->geometry()));

        // Declined: nothing changes.
        QString seen;
        answerNextConfirmation(false, &seen);
        QTest::mouseClick(deleteButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, deleteText);
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"A", "B", "C", "D"}));
        QCOMPARE(storedTimes(db, fixture.sessionId), 1);

        // Confirmed: the milestone and its time are gone.
        seen.clear();
        answerNextConfirmation(true, &seen);
        QTest::mouseClick(deleteButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(seen, deleteText);
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"A", "C", "D"}));
        QCOMPARE(shownNames(list), QStringList({"A", "C", "D"}));
        QCOMPARE(storedTimes(db, fixture.sessionId), 0);

        // The Delete key does the same for the current row: declined, then confirmed.
        const QString deleteD =
            QStringLiteral("Delete the milestone \"D\"? Its times in all sessions are deleted too.");
        editor.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&editor));
        list->setFocus();
        list->setCurrentRow(2);
        QVERIFY(list->hasFocus());
        seen.clear();
        answerNextConfirmation(false, &seen);
        QTest::keyClick(list, Qt::Key_Delete);
        QCoreApplication::processEvents();
        QCOMPARE(seen, deleteD);
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"A", "C", "D"}));

        // The offscreen platform has no window manager that would make the window
        // active again after the confirmation has closed.
        editor.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&editor));
        QVERIFY(list->hasFocus());
        QCOMPARE(list->currentRow(), 2);
        seen.clear();
        answerNextConfirmation(true, &seen);
        QTest::keyClick(list, Qt::Key_Delete);
        QCoreApplication::processEvents();
        QCOMPARE(seen, deleteD);
        QCOMPARE(storedNames(db, fixture.templateId), QStringList({"A", "C"}));
        QCOMPARE(shownNames(list), QStringList({"A", "C"}));
        QVERIFY(editor.isVisible());
    }
    closeDatabase(connection);
}

// C5: the button moves to the row under the mouse.
void TstTemplateEditor::deleteButtonFollowsTheMouse()
{
    const QString connection = QStringLiteral("hover");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);

        TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        QListWidget *list = milestoneList(editor);
        RowButton *deleteButton = editor.findChild<RowButton *>(QStringLiteral("deleteButton"));
        QVERIFY(deleteButton != nullptr);
        list->setCurrentRow(1);
        QCOMPARE(deleteButton->row(), 1);

        QTest::mouseMove(list->viewport(), list->visualItemRect(list->item(3)).center());
        QTRY_COMPARE(deleteButton->row(), 3);
        QVERIFY(deleteButton->isVisible());
        QVERIFY(list->visualItemRect(list->item(3)).contains(deleteButton->geometry()));
    }
    closeDatabase(connection);
}

void TstTemplateEditor::closeStoresTheName()
{
    const QString connection = QStringLiteral("close");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);

        // The Close button.
        {
            TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
            QSignalSpy finished(&editor, &QDialog::finished);
            editor.show();
            QVERIFY(QTest::qWaitForWindowExposed(&editor));
            typeInto(field(editor, "nameField"), QStringLiteral("100%"));
            QTest::mouseClick(button(editor, "closeButton"), Qt::LeftButton);
            QCOMPARE(storedTemplateName(db, fixture.templateId), QStringLiteral("100%"));
            QVERIFY(!editor.isVisible());
            QCOMPARE(finished.count(), 1);
        }
        // Enter in the name field.
        {
            TemplateEditor editor(db, fixture.templateId, QStringLiteral("100%"), nullptr);
            editor.show();
            QVERIFY(QTest::qWaitForWindowExposed(&editor));
            field(editor, "nameField")->setFocus();
            typeInto(field(editor, "nameField"), QStringLiteral("Low%"));
            QTest::keyClick(field(editor, "nameField"), Qt::Key_Return);
            QCOMPARE(storedTemplateName(db, fixture.templateId), QStringLiteral("Low%"));
            QVERIFY(!editor.isVisible());
        }
        // Escape.
        {
            TemplateEditor editor(db, fixture.templateId, QStringLiteral("Low%"), nullptr);
            editor.show();
            QVERIFY(QTest::qWaitForWindowExposed(&editor));
            typeInto(field(editor, "nameField"), QStringLiteral("Glitchless"));
            QTest::keyClick(field(editor, "nameField"), Qt::Key_Escape);
            QCOMPARE(storedTemplateName(db, fixture.templateId), QStringLiteral("Glitchless"));
            QVERIFY(!editor.isVisible());
        }
        // The window's close button.
        {
            TemplateEditor editor(db, fixture.templateId, QStringLiteral("Glitchless"), nullptr);
            editor.show();
            QVERIFY(QTest::qWaitForWindowExposed(&editor));
            typeInto(field(editor, "nameField"), QStringLiteral("All bosses"));
            editor.close();
            QCOMPARE(storedTemplateName(db, fixture.templateId), QStringLiteral("All bosses"));
            QVERIFY(!editor.isVisible());
        }
        // An unchanged name closes too.
        {
            TemplateEditor editor(db, fixture.templateId, QStringLiteral("All bosses"), nullptr);
            editor.show();
            QVERIFY(QTest::qWaitForWindowExposed(&editor));
            QTest::mouseClick(button(editor, "closeButton"), Qt::LeftButton);
            QCOMPARE(storedTemplateName(db, fixture.templateId), QStringLiteral("All bosses"));
            QVERIFY(!editor.isVisible());
        }
    }
    closeDatabase(connection);
}

void TstTemplateEditor::refusedNameKeepsTheWindowOpen()
{
    const QString connection = QStringLiteral("close-refused");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        const Fixture fixture = createFixture(db);
        QVERIFY(fixture.ok);
        QCOMPARE(createTemplate(db, QStringLiteral("Other")).status, WriteStatus::Ok);

        TemplateEditor editor(db, fixture.templateId, QStringLiteral("Any%"), nullptr);
        QSignalSpy finished(&editor, &QDialog::finished);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        QLineEdit *nameField = field(editor, "nameField");
        nameField->setFocus();

        const QList<std::pair<QString, QString>> refusals = {
            {QString(), QStringLiteral("The name cannot be empty.")},
            {QStringLiteral("a_b"), QStringLiteral("Only letters, digits, % and spaces are allowed.")},
            {QStringLiteral("Other"), QStringLiteral("This name is already used.")},
        };
        for (const auto &[name, text] : refusals) {
            typeInto(nameField, name);
            for (int way = 0; way < 4; ++way) {
                errorLabel(editor)->clear();
                switch (way) {
                case 0:
                    QTest::mouseClick(button(editor, "closeButton"), Qt::LeftButton);
                    break;
                case 1:
                    QTest::keyClick(nameField, Qt::Key_Return);
                    break;
                case 2:
                    QTest::keyClick(nameField, Qt::Key_Escape);
                    break;
                default:
                    editor.close();
                    break;
                }
                QCOMPARE(errorLabel(editor)->text(), text);
                QVERIFY(editor.isVisible());
                QCOMPARE(storedTemplateName(db, fixture.templateId), QStringLiteral("Any%"));
            }
        }
        QCOMPARE(finished.count(), 0);

        // With the stored name restored the window closes.
        typeInto(nameField, QStringLiteral("Any%"));
        QTest::mouseClick(button(editor, "closeButton"), Qt::LeftButton);
        QVERIFY(!editor.isVisible());
        QCOMPARE(finished.count(), 1);
        QCOMPARE(storedTemplateName(db, fixture.templateId), QStringLiteral("Any%"));
    }
    closeDatabase(connection);
}

QTEST_MAIN(TstTemplateEditor)
#include "tst_template_editor.moc"
