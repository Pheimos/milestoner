#ifndef MILESTONER_TESTS_TEST_HELPERS_H
#define MILESTONER_TESTS_TEST_HELPERS_H

// Shared by the user-interface tests.

#include "core/monotonic_clock.h"
#include "core/wall_clock.h"
#include "storage/database.h"
#include "storage/migrations.h"

#include <QAbstractButton>
#include <QApplication>
#include <QMessageBox>
#include <QSqlDatabase>
#include <QString>
#include <QTimer>
#include <QWidget>

#include <optional>

// The tests' wall clock: returns the value the test sets, in seconds.
class TestWallClock : public milestoner::core::WallClock
{
public:
    qint64 secondsSinceEpoch() const override { return now; }

    qint64 now = 0;
};

// The tests' monotonic clock: returns the value the test sets, in milliseconds.
class TestMonotonicClock : public milestoner::core::MonotonicClock
{
public:
    qint64 milliseconds() const override { return now; }

    qint64 now = 0;
};

// Opens a fresh in-memory database with every migration applied. The handle is not
// open if that fails.
inline QSqlDatabase openMigrated(const QString &connection)
{
    QSqlDatabase db = milestoner::storage::openDatabase(QStringLiteral(":memory:"), connection);
    if (db.isOpen() && milestoner::storage::applyMigrations(db) != std::optional<int>(2)) {
        db.close();
    }
    return db;
}

// The first visible child of that type; nullptr when there is none. A closed dialog
// lives until its deferred deletion, so the type alone does not find the open one.
template <typename T>
T *visibleChild(const QObject *parent)
{
    const QList<T *> children = parent->findChildren<T *>();
    for (T *child : children) {
        if (child->isVisible()) {
            return child;
        }
    }
    return nullptr;
}

// Answers the confirmation that the next action asks: armed before the action, it runs
// inside the message box's exec(), stores the box's text in `textSeen` and clicks the
// action button (`confirm`) or Cancel. Any other modal widget, or none, is left alone.
// After the action the test calls QCoreApplication::processEvents() and checks
// `textSeen`: empty means that no confirmation was asked.
inline void answerNextConfirmation(bool confirm, QString *textSeen)
{
    QTimer::singleShot(0, qApp, [confirm, textSeen]() {
        QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        *textSeen = box->text();
        QAbstractButton *button =
            confirm ? box->findChild<QAbstractButton *>(QStringLiteral("confirmButton"))
                    : box->button(QMessageBox::Cancel);
        if (button != nullptr) {
            button->click();
        }
    });
}

#endif // MILESTONER_TESTS_TEST_HELPERS_H
