#ifndef MILESTONER_UI_MAIN_WINDOW_H
#define MILESTONER_UI_MAIN_WINDOW_H

#include "core/monotonic_clock.h"
#include "core/wall_clock.h"
#include "ui/session_controller.h"

#include <QMainWindow>
#include <QSqlDatabase>

class QLabel;
class QPushButton;
class QTableWidget;

namespace milestoner::ui {

class ErrorLabel;
class RowButton;

// The application's main window: the timer on the left and, while a session is
// loaded, its milestones on the right. It contains no rule of its own: every handler
// calls one function of the SessionController. Both clocks must outlive the window.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QSqlDatabase db, const core::WallClock &wallClock,
               const core::MonotonicClock &monotonicClock, QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;   // m_controller.storeElapsed(), then accept
    void resizeEvent(QResizeEvent *event) override;   // a size below the content's minimum: fitWhenTooSmall(), queued

private:
    void showSession();                 // everything shown except the running time
    void showTarget();                  // the Set button
    void showTime();
    void showResult(bool stored);       // the error text of a failed statement, or none
    void fitColumns();                  // the widths of Time and Difference, and the table's minimum width, from the texts shown
    void fitToContent();                // the window takes the size its content asks for now
    void fitWhenTooSmall();             // fitToContent() if the window is still below the minimum of its content

    void openTemplates();
    void startStopClicked();
    void resetClicked();
    void setClicked();
    void undoClicked();
    void clearRow(int row);

    QSqlDatabase m_db;
    const core::WallClock &m_wallClock;
    SessionController m_controller;
    QLabel *m_sessionLabel;
    QLabel *m_timeLabel;
    QPushButton *m_setButton;
    QPushButton *m_startStopButton;
    QPushButton *m_undoButton;
    QTableWidget *m_table;
    ErrorLabel *m_errorLabel;
    RowButton *m_clearButton = nullptr;
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_MAIN_WINDOW_H
