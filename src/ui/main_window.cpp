#include "ui/main_window.h"

#include "core/time_format.h"
#include "ui/confirm.h"
#include "ui/error_label.h"
#include "ui/icons.h"
#include "ui/logging.h"
#include "ui/row_button.h"
#include "ui/templates_window.h"
#include "ui/texts.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleOption>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace milestoner::ui {

namespace {

const int displayIntervalMs = 1000;   // the display timer; it only triggers a repaint
const int visibleRows = 10;           // the table is at least this high

const QColor fasterColor(0x2e, 0x9e, 0x4f);   // a difference below zero
const QColor slowerColor(0xd6, 0x45, 0x45);   // a difference above zero

// Whether a size is below a minimum, in width or in height.
bool isBelow(const QSize &size, const QSize &minimum)
{
    return size.width() < minimum.width() || size.height() < minimum.height();
}

QString sizeText(const QSize &size)
{
    return QStringLiteral("%1x%2").arg(size.width()).arg(size.height());
}

} // namespace

MainWindow::MainWindow(QSqlDatabase db, const core::WallClock &wallClock,
                       const core::MonotonicClock &monotonicClock, QWidget *parent)
    : QMainWindow(parent)
    , m_db(db)
    , m_wallClock(wallClock)
    , m_controller(db, wallClock, monotonicClock)
    , m_sessionLabel(new QLabel(this))
    , m_timeLabel(new QLabel(this))
    , m_setButton(new QPushButton(this))
    , m_startStopButton(new QPushButton(this))
    , m_undoButton(new QPushButton(QStringLiteral("Undo"), this))
    , m_table(new QTableWidget(0, 3, this))
    , m_errorLabel(new ErrorLabel(this))
{
    setWindowTitle(QStringLiteral("milestoner"));

    // Left: the timer.
    m_sessionLabel->setObjectName(QStringLiteral("sessionLabel"));
    QToolButton *templatesButton = new QToolButton(this);
    templatesButton->setObjectName(QStringLiteral("templatesButton"));
    templatesButton->setText(QStringLiteral("Templates"));
    templatesButton->setToolTip(QStringLiteral("Templates and sessions"));
    templatesButton->setIcon(themeIcon(QIcon::ThemeIcon::FormatJustifyFill));
    showIconOrText(templatesButton);

    m_timeLabel->setObjectName(QStringLiteral("timeLabel"));
    m_timeLabel->setAlignment(Qt::AlignCenter);
    QFont timeFont = m_timeLabel->font();
    if (timeFont.pointSizeF() > 0) {
        timeFont.setPointSizeF(timeFont.pointSizeF() * 3);
    }
    timeFont.setBold(true);
    m_timeLabel->setFont(timeFont);

    m_setButton->setObjectName(QStringLiteral("setButton"));
    m_setButton->setToolTip(QStringLiteral("Space"));

    m_startStopButton->setObjectName(QStringLiteral("startStopButton"));
    m_undoButton->setObjectName(QStringLiteral("undoButton"));
    m_undoButton->setIcon(themeIcon(QIcon::ThemeIcon::EditUndo));
    QToolButton *resetButton = new QToolButton(this);
    resetButton->setObjectName(QStringLiteral("resetButton"));
    resetButton->setText(QStringLiteral("Reset"));
    resetButton->setToolTip(QStringLiteral("Reset"));
    resetButton->setIcon(themeIcon(QIcon::ThemeIcon::ViewRefresh));
    showIconOrText(resetButton);

    m_errorLabel->setObjectName(QStringLiteral("errorLabel"));

    QHBoxLayout *topRow = new QHBoxLayout;
    topRow->addWidget(m_sessionLabel, 1);
    topRow->addWidget(templatesButton);

    QHBoxLayout *buttonRow = new QHBoxLayout;
    buttonRow->addWidget(m_startStopButton, 1);
    buttonRow->addWidget(m_undoButton, 1);
    buttonRow->addWidget(resetButton);

    QVBoxLayout *timerColumn = new QVBoxLayout;
    timerColumn->addLayout(topRow);
    timerColumn->addWidget(m_timeLabel);
    timerColumn->addWidget(m_setButton);
    timerColumn->addLayout(buttonRow);
    timerColumn->addStretch(1);
    timerColumn->addWidget(m_errorLabel);

    // Right: the milestones of the loaded session.
    m_table->setObjectName(QStringLiteral("milestoneTable"));
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("Milestone"), QStringLiteral("Time"), QStringLiteral("Difference")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMinimumHeight(m_table->horizontalHeader()->sizeHint().height()
                              + visibleRows * m_table->verticalHeader()->defaultSectionSize()
                              + 2 * m_table->frameWidth());

    m_clearButton = new RowButton(m_table, 1, Qt::AlignRight, QStringLiteral("Clear time"));
    m_clearButton->setObjectName(QStringLiteral("clearButton"));
    m_clearButton->setRowFilter([this](int row) {
        const QList<storage::SessionMilestone> &milestones = m_controller.milestones();
        return row >= 0 && row < milestones.size() && milestones.at(row).time.has_value();
    });

    QWidget *centre = new QWidget(this);
    QHBoxLayout *layout = new QHBoxLayout(centre);
    layout->addLayout(timerColumn);
    layout->addWidget(m_table, 1);
    setCentralWidget(centre);

    connect(templatesButton, &QToolButton::clicked, this, &MainWindow::openTemplates);
    connect(m_startStopButton, &QPushButton::clicked, this, &MainWindow::startStopClicked);
    connect(resetButton, &QToolButton::clicked, this, &MainWindow::resetClicked);
    connect(m_setButton, &QPushButton::clicked, this, &MainWindow::setClicked);
    connect(m_undoButton, &QPushButton::clicked, this, &MainWindow::undoClicked);
    connect(m_clearButton, &RowButton::rowClicked, this, &MainWindow::clearRow);
    connect(m_table, &QTableWidget::itemSelectionChanged, this,
            [this]() { m_controller.selectTarget(m_table->currentRow()); });

    // The keys do what the buttons do, while the buttons are enabled.
    const QShortcut *setShortcut = new QShortcut(QKeySequence(Qt::Key_Space), this);
    connect(setShortcut, &QShortcut::activated, this, [this]() {
        if (m_setButton->isEnabled()) {
            setClicked();
        }
    });
    const QShortcut *undoShortcut = new QShortcut(QKeySequence(QKeySequence::Undo), this);
    connect(undoShortcut, &QShortcut::activated, this, [this]() {
        if (m_undoButton->isEnabled()) {
            undoClicked();
        }
    });
    QShortcut *clearShortcut = new QShortcut(QKeySequence(Qt::Key_Delete), m_table);
    clearShortcut->setContext(Qt::WidgetShortcut);
    connect(clearShortcut, &QShortcut::activated, this,
            [this]() { clearRow(m_table->currentRow()); });
    connect(&m_controller, &SessionController::sessionChanged, this, &MainWindow::showSession);
    connect(&m_controller, &SessionController::targetChanged, this, &MainWindow::showTarget);
    // A session started or used: the window takes the size of its content when Templates
    // and sessions has closed, in the next turn of the event loop, not while it is closing.
    connect(&m_controller, &SessionController::sessionLoaded, this, &MainWindow::fitToContent,
            Qt::QueuedConnection);

    // The time is worked out by the controller's timer; this one only shows it.
    QTimer *displayTimer = new QTimer(this);
    connect(displayTimer, &QTimer::timeout, this, [this]() {
        if (!m_controller.tick()) {
            m_errorLabel->showError(storeFailedText());
        }
        showTime();
    });
    displayTimer->start(displayIntervalMs);

    showSession();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    m_controller.storeElapsed();
    event->accept();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    // The platform can give the window a size below the minimum of its content. The
    // window then fits itself again, in the next turn of the event loop and not here.
    if (isBelow(event->size(), minimumSize())) {
        QMetaObject::invokeMethod(this, &MainWindow::fitWhenTooSmall, Qt::QueuedConnection);
    }
}

void MainWindow::showSession()
{
    const bool hasSession = m_controller.hasSession();
    const QList<storage::SessionMilestone> &milestones = m_controller.milestones();

    m_sessionLabel->setText(
        hasSession ? QStringLiteral("%1 · %2").arg(m_controller.templateName(),
                                                   m_controller.sessionName())
                   : QString());
    m_startStopButton->setText(m_controller.isRunning() ? QStringLiteral("Stop")
                                                        : QStringLiteral("Start"));
    m_startStopButton->setIcon(themeIcon(m_controller.isRunning()
                                             ? QIcon::ThemeIcon::MediaPlaybackPause
                                             : QIcon::ThemeIcon::MediaPlaybackStart));
    m_undoButton->setEnabled(hasSession && m_controller.canUndo());
    showTime();

    const QSignalBlocker blocker(m_table);
    m_table->setRowCount(static_cast<int>(milestones.size()));
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const storage::SessionMilestone &milestone = milestones.at(row);
        m_table->setItem(row, 0, new QTableWidgetItem(milestone.name));
        m_table->setItem(row, 1,
                         new QTableWidgetItem(milestone.time ? core::formatTime(*milestone.time)
                                                             : QStringLiteral("–")));
        QTableWidgetItem *difference = new QTableWidgetItem(
            milestone.difference ? core::formatDifference(*milestone.difference) : QString());
        if (milestone.difference && *milestone.difference < 0) {
            difference->setForeground(fasterColor);
        } else if (milestone.difference && *milestone.difference > 0) {
            difference->setForeground(slowerColor);
        }
        m_table->setItem(row, 2, difference);
    }
    fitColumns();
    const bool wasHidden = m_table->isHidden();
    m_table->setVisible(hasSession);
    if (!wasHidden && m_table->isHidden()) {
        // The table disappeared: the window is small at once.
        fitToContent();
    }

    // The target is the selected row, and it can be seen.
    const int target = m_controller.targetRow();
    if (target >= 0) {
        m_table->selectRow(target);
        m_table->scrollToItem(m_table->item(target, 0));
    } else {
        m_table->clearSelection();
        m_table->setCurrentIndex(QModelIndex());
    }
    showTarget();
}

void MainWindow::showTarget()
{
    const int target = m_controller.targetRow();
    m_setButton->setText(
        target >= 0 ? QStringLiteral("Set \"%1\"").arg(m_controller.milestones().at(target).name)
                    : QStringLiteral("Set"));
    m_setButton->setEnabled(target >= 0);
}

void MainWindow::showTime()
{
    m_timeLabel->setText(core::formatTime(m_controller.elapsed()));
}

void MainWindow::showResult(bool stored)
{
    m_errorLabel->showError(stored ? QString() : storeFailedText());
}

void MainWindow::fitColumns()
{
    // Time and Difference are as wide as their texts need, Time with room for the clear
    // button; Milestone takes the rest. The table's minimum width is what the three
    // need, so the layout never makes the table narrower than its texts.
    QHeaderView *header = m_table->horizontalHeader();
    const QAbstractItemView *view = m_table;
    const int milestone = qMax(header->sectionSizeHint(0), view->sizeHintForColumn(0));
    const int time = qMax(header->sectionSizeHint(1),
                          view->sizeHintForColumn(1) + m_clearButton->sizeHint().width());
    const int difference = qMax(header->sectionSizeHint(2), view->sizeHintForColumn(2));

    // More rows than the table is sure to show: room for the vertical scroll bar.
    int scrollBar = 0;
    if (m_table->rowCount() > visibleRows) {
        scrollBar = m_table->verticalScrollBar()->sizeHint().width();
        QStyleOption option;
        option.initFrom(m_table);
        const QStyle *style = m_table->style();
        if (style->styleHint(QStyle::SH_ScrollView_FrameOnlyAroundContents, &option, m_table)) {
            scrollBar += style->pixelMetric(QStyle::PM_ScrollView_ScrollBarSpacing, &option,
                                            m_table);
        }
    }

    // A name too wide for the screen stays cut: at most half the screen's width.
    int needed = milestone + time + difference + 2 * m_table->frameWidth() + scrollBar;
    if (const QScreen *windowScreen = screen()) {
        needed = qMin(needed, windowScreen->availableGeometry().width() / 2);
    }

    header->resizeSection(1, time);
    header->resizeSection(2, difference);
    m_table->setMinimumWidth(needed);
}

void MainWindow::fitToContent()
{
    // The window takes the size of its content. The window's size hint is cached until
    // the central layout is redone.
    centralWidget()->layout()->activate();
    adjustSize();
}

void MainWindow::fitWhenTooSmall()
{
    // The state now, not that of the event: several queued calls fit the window once.
    const QSize before = size();
    const QSize minimum = minimumSize();
    if (!isBelow(before, minimum)) {
        return;
    }
    fitToContent();
    qCDebug(lcUi).noquote()
        << QStringLiteral("main window below the minimum of its content (%1, minimum %2): "
                          "fitted to %3")
               .arg(sizeText(before), sizeText(minimum), sizeText(size()));
}

void MainWindow::openTemplates()
{
    TemplatesWindow *window = new TemplatesWindow(m_db, m_wallClock, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    connect(window, &TemplatesWindow::sessionStarted, this,
            [this](qint64 sessionId) { showResult(m_controller.startSession(sessionId)); });
    connect(window, &TemplatesWindow::sessionUsed, this,
            [this](qint64 sessionId) { showResult(m_controller.continueSession(sessionId)); });
    connect(window, &TemplatesWindow::dataChanged,
            &m_controller, &SessionController::refreshFromStorage);
    window->open();
}

void MainWindow::startStopClicked()
{
    showResult(m_controller.startStop());
}

void MainWindow::resetClicked()
{
    const QString text =
        m_controller.hasSession()
            ? QStringLiteral("Reset the session \"%1\"? The timer is set to zero and all its "
                             "milestone times are cleared.").arg(m_controller.sessionName())
            : QStringLiteral("Reset the timer to zero?");
    if (!confirm(this, text, QStringLiteral("Reset"))) {
        return;
    }
    showResult(m_controller.reset());
}

void MainWindow::setClicked()
{
    if (m_controller.targetHasTime()) {
        const storage::SessionMilestone &milestone =
            m_controller.milestones().at(m_controller.targetRow());
        const QString text = QStringLiteral("\"%1\" already has the time %2. Replace it?")
                                 .arg(milestone.name, core::formatTime(*milestone.time));
        if (!confirm(this, text, QStringLiteral("Replace"))) {
            return;
        }
    }
    showResult(m_controller.set());
}

void MainWindow::undoClicked()
{
    showResult(m_controller.undo());
}

void MainWindow::clearRow(int row)
{
    showResult(m_controller.clear(row));
}

} // namespace milestoner::ui
