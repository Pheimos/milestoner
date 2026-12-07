#include "storage/sessions.h"
#include "storage/templates.h"
#include "ui/confirm.h"
#include "ui/name_dialog.h"
#include "ui/texts.h"
#include "test_helpers.h"

#include <QIcon>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

using namespace milestoner::storage;
using milestoner::ui::NameDialog;

namespace {

// The number of stored templates; -1 for a failed read, which no test expects.
qsizetype templateCount(const QSqlDatabase &db)
{
    const std::optional<QList<Template>> templates = listTemplates(db);
    return templates ? templates->size() : -1;
}

QLineEdit *nameField(const NameDialog &dialog)
{
    return dialog.findChild<QLineEdit *>(QStringLiteral("nameField"));
}

QLabel *errorLabel(const NameDialog &dialog)
{
    return dialog.findChild<QLabel *>(QStringLiteral("errorLabel"));
}

QPushButton *button(const NameDialog &dialog, const char *name)
{
    return dialog.findChild<QPushButton *>(QLatin1String(name));
}

} // namespace

class TstNameDialog : public QObject
{
    Q_OBJECT

private slots:
    void confirmIsAnsweredByTheHelper();
    void iconsOfThisPlatform();
    void errorTexts();
    void createStoresTheTemplate();
    void enterIsCreate();
    void refusedNamesKeepTheWindowOpen();
    void cancelAndEscapeStoreNothing();
    void newSession();
    void windowIsWiderThanItsLayout();
};

// C1: a confirmation is answered inside QMessageBox::exec().
void TstNameDialog::confirmIsAnsweredByTheHelper()
{
    const QString text = QStringLiteral("Delete the session \"Run 1\"?");

    QString seen;
    answerNextConfirmation(true, &seen);
    QVERIFY(milestoner::ui::confirm(nullptr, text, QStringLiteral("Delete")));
    QCOMPARE(seen, text);

    seen.clear();
    answerNextConfirmation(false, &seen);
    QVERIFY(!milestoner::ui::confirm(nullptr, text, QStringLiteral("Delete")));
    QCOMPARE(seen, text);

    // Without a confirmation the helper does nothing.
    seen.clear();
    answerNextConfirmation(true, &seen);
    QCoreApplication::processEvents();
    QVERIFY(seen.isEmpty());
}

// C2: what the icon theme offers on this platform. Printed only; nothing depends on it.
void TstNameDialog::iconsOfThisPlatform()
{
    qInfo() << "icon theme name:" << QIcon::themeName();
    qInfo() << "DocumentProperties:" << QIcon::hasThemeIcon(QIcon::ThemeIcon::DocumentProperties);
    qInfo() << "EditDelete:" << QIcon::hasThemeIcon(QIcon::ThemeIcon::EditDelete);
    qInfo() << "EditUndo:" << QIcon::hasThemeIcon(QIcon::ThemeIcon::EditUndo);
    qInfo() << "FormatJustifyFill:" << QIcon::hasThemeIcon(QIcon::ThemeIcon::FormatJustifyFill);
    qInfo() << "ListAdd:" << QIcon::hasThemeIcon(QIcon::ThemeIcon::ListAdd);
    qInfo() << "MediaPlaybackPause:" << QIcon::hasThemeIcon(QIcon::ThemeIcon::MediaPlaybackPause);
    qInfo() << "MediaPlaybackStart:" << QIcon::hasThemeIcon(QIcon::ThemeIcon::MediaPlaybackStart);
    qInfo() << "ViewRefresh:" << QIcon::hasThemeIcon(QIcon::ThemeIcon::ViewRefresh);
}

void TstNameDialog::errorTexts()
{
    using milestoner::ui::errorText;

    QCOMPARE(errorText(WriteStatus::NameEmpty), QStringLiteral("The name cannot be empty."));
    QCOMPARE(errorText(WriteStatus::NameInvalid),
             QStringLiteral("Only letters, digits, % and spaces are allowed."));
    QCOMPARE(errorText(WriteStatus::NameTaken), QStringLiteral("This name is already used."));
    QCOMPARE(errorText(WriteStatus::Failed), QStringLiteral("The change could not be stored."));
}

void TstNameDialog::createStoresTheTemplate()
{
    const QString connection = QStringLiteral("create");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());

        NameDialog dialog(QStringLiteral("New template"), QString(),
                          QStringLiteral("Template name"),
                          [&db](const QString &name) { return createTemplate(db, name); },
                          nullptr);
        QSignalSpy accepted(&dialog, &QDialog::accepted);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QCOMPARE(dialog.windowTitle(), QStringLiteral("New template"));

        QTest::keyClicks(nameField(dialog), QStringLiteral("Any%"));
        QTest::mouseClick(button(dialog, "createButton"), Qt::LeftButton);

        const std::optional<QList<Template>> templates = listTemplates(db);
        QVERIFY(templates.has_value());
        QCOMPARE(templates->size(), 1);
        QCOMPARE(templates->at(0).name, QStringLiteral("Any%"));
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(dialog.createdId(), templates->at(0).id);
        QVERIFY(!dialog.isVisible());
    }
    closeDatabase(connection);
}

// C3: Enter in the field reaches the dialog and triggers Create.
void TstNameDialog::enterIsCreate()
{
    const QString connection = QStringLiteral("enter");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());

        NameDialog dialog(QStringLiteral("New template"), QString(),
                          QStringLiteral("Template name"),
                          [&db](const QString &name) { return createTemplate(db, name); },
                          nullptr);
        QSignalSpy accepted(&dialog, &QDialog::accepted);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));

        QTest::keyClicks(nameField(dialog), QStringLiteral("Any%"));
        QTest::keyClick(nameField(dialog), Qt::Key_Return);

        const std::optional<QList<Template>> templates = listTemplates(db);
        QVERIFY(templates.has_value());
        QCOMPARE(templates->size(), 1);
        QCOMPARE(templates->at(0).name, QStringLiteral("Any%"));
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(dialog.createdId(), templates->at(0).id);
        QVERIFY(!dialog.isVisible());
    }
    closeDatabase(connection);
}

void TstNameDialog::refusedNamesKeepTheWindowOpen()
{
    const QString connection = QStringLiteral("refusals");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        QCOMPARE(createTemplate(db, QStringLiteral("Any%")).status, WriteStatus::Ok);

        NameDialog dialog(QStringLiteral("New template"), QString(),
                          QStringLiteral("Template name"),
                          [&db](const QString &name) { return createTemplate(db, name); },
                          nullptr);
        QSignalSpy accepted(&dialog, &QDialog::accepted);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QVERIFY(errorLabel(dialog)->text().isEmpty());

        // Empty.
        QTest::mouseClick(button(dialog, "createButton"), Qt::LeftButton);
        QCOMPARE(errorLabel(dialog)->text(), QStringLiteral("The name cannot be empty."));
        QVERIFY(dialog.isVisible());
        QCOMPARE(templateCount(db), 1);

        // A character that is not allowed.
        QTest::keyClicks(nameField(dialog), QStringLiteral("a_b"));
        QTest::mouseClick(button(dialog, "createButton"), Qt::LeftButton);
        QCOMPARE(errorLabel(dialog)->text(),
                 QStringLiteral("Only letters, digits, % and spaces are allowed."));
        QVERIFY(dialog.isVisible());
        QCOMPARE(templateCount(db), 1);

        // A name that exists.
        nameField(dialog)->clear();
        QTest::keyClicks(nameField(dialog), QStringLiteral("Any%"));
        QTest::mouseClick(button(dialog, "createButton"), Qt::LeftButton);
        QCOMPARE(errorLabel(dialog)->text(), QStringLiteral("This name is already used."));
        QVERIFY(dialog.isVisible());
        QCOMPARE(templateCount(db), 1);

        // A key press leaves the text; a mouse press on the field removes it.
        QTest::keyClick(nameField(dialog), Qt::Key_X);
        QCOMPARE(errorLabel(dialog)->text(), QStringLiteral("This name is already used."));
        QTest::mousePress(nameField(dialog), Qt::LeftButton);
        QVERIFY(errorLabel(dialog)->text().isEmpty());
        QTest::mouseRelease(nameField(dialog), Qt::LeftButton);

        QCOMPARE(accepted.count(), 0);
    }
    closeDatabase(connection);
}

void TstNameDialog::cancelAndEscapeStoreNothing()
{
    const QString connection = QStringLiteral("cancel");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());

        // Cancel.
        {
            NameDialog dialog(QStringLiteral("New template"), QString(),
                              QStringLiteral("Template name"),
                              [&db](const QString &name) { return createTemplate(db, name); },
                              nullptr);
            QSignalSpy accepted(&dialog, &QDialog::accepted);
            QSignalSpy rejected(&dialog, &QDialog::rejected);
            dialog.show();
            QVERIFY(QTest::qWaitForWindowExposed(&dialog));

            QTest::keyClicks(nameField(dialog), QStringLiteral("Any%"));
            QTest::mouseClick(button(dialog, "cancelButton"), Qt::LeftButton);

            QVERIFY(!dialog.isVisible());
            QCOMPARE(accepted.count(), 0);
            QCOMPARE(rejected.count(), 1);
            QCOMPARE(templateCount(db), 0);
        }

        // Escape.
        {
            NameDialog dialog(QStringLiteral("New template"), QString(),
                              QStringLiteral("Template name"),
                              [&db](const QString &name) { return createTemplate(db, name); },
                              nullptr);
            QSignalSpy accepted(&dialog, &QDialog::accepted);
            QSignalSpy rejected(&dialog, &QDialog::rejected);
            dialog.show();
            QVERIFY(QTest::qWaitForWindowExposed(&dialog));

            QTest::keyClicks(nameField(dialog), QStringLiteral("Any%"));
            QTest::keyClick(nameField(dialog), Qt::Key_Escape);

            QVERIFY(!dialog.isVisible());
            QCOMPARE(accepted.count(), 0);
            QCOMPARE(rejected.count(), 1);
            QCOMPARE(templateCount(db), 0);
        }
    }
    closeDatabase(connection);
}

void TstNameDialog::newSession()
{
    const QString connection = QStringLiteral("new-session");
    {
        QSqlDatabase db = openMigrated(connection);
        QVERIFY(db.isOpen());
        TestWallClock clock;
        clock.now = 1000;
        const WriteResult t = createTemplate(db, QStringLiteral("Any%"));
        QCOMPARE(t.status, WriteStatus::Ok);
        const auto create = [&db, &clock, &t](const QString &name) {
            return createSession(db, clock, t.id, name);
        };

        // Create stores the session with the clock's time.
        {
            NameDialog dialog(QStringLiteral("New session"), QStringLiteral("Template: Any%"),
                              QStringLiteral("Session name"), create, nullptr);
            QSignalSpy accepted(&dialog, &QDialog::accepted);
            dialog.show();
            QVERIFY(QTest::qWaitForWindowExposed(&dialog));
            QCOMPARE(dialog.windowTitle(), QStringLiteral("New session"));

            const QLabel *context = dialog.findChild<QLabel *>(QStringLiteral("contextLabel"));
            QVERIFY(context != nullptr);
            QVERIFY(context->isVisible());
            QCOMPARE(context->text(), QStringLiteral("Template: Any%"));

            QTest::keyClicks(nameField(dialog), QStringLiteral("Run 1"));
            QTest::mouseClick(button(dialog, "createButton"), Qt::LeftButton);

            const std::optional<QList<Session>> sessions = listSessions(db, t.id);
            QVERIFY(sessions.has_value());
            QCOMPARE(sessions->size(), 1);
            QCOMPARE(sessions->at(0).name, QStringLiteral("Run 1"));
            QCOMPARE(sessions->at(0).created, qint64(1000));
            QCOMPARE(accepted.count(), 1);
            QCOMPARE(dialog.createdId(), sessions->at(0).id);
        }

        // The same name again is refused.
        {
            NameDialog dialog(QStringLiteral("New session"), QStringLiteral("Template: Any%"),
                              QStringLiteral("Session name"), create, nullptr);
            dialog.show();
            QVERIFY(QTest::qWaitForWindowExposed(&dialog));

            QTest::keyClicks(nameField(dialog), QStringLiteral("Run 1"));
            QTest::mouseClick(button(dialog, "createButton"), Qt::LeftButton);

            QCOMPARE(errorLabel(dialog)->text(), QStringLiteral("This name is already used."));
            QVERIFY(dialog.isVisible());
            const std::optional<QList<Session>> sessions = listSessions(db, t.id);
            QVERIFY(sessions.has_value());
            QCOMPARE(sessions->size(), 1);
        }
    }
    closeDatabase(connection);
}

// The window is 50 pixels wider than its layout needs, so that the title bar shows the
// whole title.
void TstNameDialog::windowIsWiderThanItsLayout()
{
    NameDialog dialog(QStringLiteral("New template"), QString(), QStringLiteral("Template name"),
                      [](const QString &) { return WriteResult{WriteStatus::Failed, 0}; },
                      nullptr);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    QCOMPARE(dialog.width(), dialog.layout()->totalSizeHint().width() + 50);
}

QTEST_MAIN(TstNameDialog)
#include "tst_name_dialog.moc"
