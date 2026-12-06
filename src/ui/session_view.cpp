#include "ui/session_view.h"

#include "core/time_format.h"
#include "storage/sessions.h"
#include "ui/texts.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace milestoner::ui {

SessionView::SessionView(QSqlDatabase db, qint64 sessionId, const QString &templateName,
                         QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Session"));

    QLabel *templateLabel = new QLabel(this);
    templateLabel->setObjectName(QStringLiteral("templateLabel"));
    QLabel *sessionLabel = new QLabel(this);
    sessionLabel->setObjectName(QStringLiteral("sessionLabel"));
    QLabel *createdLabel = new QLabel(this);
    createdLabel->setObjectName(QStringLiteral("createdLabel"));
    QLabel *timeLabel = new QLabel(this);
    timeLabel->setObjectName(QStringLiteral("timeLabel"));

    QTableWidget *table = new QTableWidget(0, 2, this);
    table->setObjectName(QStringLiteral("milestoneTable"));
    table->setHorizontalHeaderLabels({QStringLiteral("Milestone"), QStringLiteral("Time")});
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);

    QPushButton *closeButton = new QPushButton(QStringLiteral("Close"), this);
    closeButton->setObjectName(QStringLiteral("closeButton"));
    closeButton->setDefault(true);
    connect(closeButton, &QPushButton::clicked, this, &SessionView::accept);

    QHBoxLayout *summaryRow = new QHBoxLayout;
    summaryRow->addWidget(createdLabel, 1);
    summaryRow->addWidget(timeLabel);

    QHBoxLayout *bottomRow = new QHBoxLayout;
    bottomRow->addStretch(1);
    bottomRow->addWidget(closeButton);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(templateLabel);
    layout->addWidget(sessionLabel);
    layout->addLayout(summaryRow);
    layout->addWidget(table, 1);
    layout->addLayout(bottomRow);

    // A session that cannot be read leaves the labels and the table empty.
    const std::optional<storage::LoadedSession> loaded = storage::loadSession(db, sessionId);
    if (!loaded) {
        return;
    }
    templateLabel->setText(templateName);
    sessionLabel->setText(loaded->session.name);
    createdLabel->setText(QStringLiteral("Created %1").arg(formatCreated(loaded->session.created)));
    timeLabel->setText(core::formatTime(loaded->session.elapsed));

    table->setRowCount(static_cast<int>(loaded->milestones.size()));
    for (int row = 0; row < table->rowCount(); ++row) {
        const storage::SessionMilestone &milestone = loaded->milestones.at(row);
        table->setItem(row, 0, new QTableWidgetItem(milestone.name));
        table->setItem(row, 1,
                       new QTableWidgetItem(milestone.time ? core::formatTime(*milestone.time)
                                                           : QStringLiteral("–")));
    }
}

} // namespace milestoner::ui
