#include "ui/templates_window.h"

#include "core/time_format.h"
#include "storage/sessions.h"
#include "storage/templates.h"
#include "ui/confirm.h"
#include "ui/error_label.h"
#include "ui/icons.h"
#include "ui/name_dialog.h"
#include "ui/session_view.h"
#include "ui/template_editor.h"
#include "ui/texts.h"

#include <QAction>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace milestoner::ui {

namespace {

const int idRole = Qt::UserRole;   // the template's or the session's id

QAction *createAction(QObject *parent, const char *objectName, const QString &text,
                      QIcon::ThemeIcon icon)
{
    QAction *action = new QAction(themeIcon(icon), text, parent);
    action->setObjectName(QLatin1String(objectName));
    return action;
}

// A button of a bar: the action's icon, or its text when the theme has no icon.
QToolButton *createBarButton(QWidget *parent, QAction *action)
{
    QToolButton *button = new QToolButton(parent);
    button->setDefaultAction(action);
    showIconOrText(button);
    return button;
}

} // namespace

TemplatesWindow::TemplatesWindow(QSqlDatabase db, const core::WallClock &wallClock,
                                 QWidget *parent)
    : QDialog(parent)
    , m_db(db)
    , m_wallClock(wallClock)
    , m_searchField(new QLineEdit(this))
    , m_templateList(new QListWidget(this))
    , m_sessionTable(new QTableWidget(0, 3, this))
    , m_deleteAllButton(new QPushButton(QStringLiteral("Delete all"), this))
    , m_errorLabel(new ErrorLabel(this))
    , m_newSessionAction(createAction(this, "newSessionAction", QStringLiteral("New session"),
                                      QIcon::ThemeIcon::MediaPlaybackStart))
    , m_newTemplateAction(createAction(this, "newTemplateAction", QStringLiteral("New template"),
                                       QIcon::ThemeIcon::ListAdd))
    , m_editTemplateAction(createAction(this, "editTemplateAction", QStringLiteral("Edit"),
                                        QIcon::ThemeIcon::DocumentProperties))
    , m_deleteTemplateAction(createAction(this, "deleteTemplateAction", QStringLiteral("Delete"),
                                          QIcon::ThemeIcon::EditDelete))
    , m_useSessionAction(createAction(this, "useSessionAction", QStringLiteral("Use"),
                                      QIcon::ThemeIcon::MediaPlaybackStart))
    , m_deleteSessionAction(createAction(this, "deleteSessionAction", QStringLiteral("Delete"),
                                         QIcon::ThemeIcon::EditDelete))
{
    setWindowTitle(QStringLiteral("Templates and sessions"));

    // Left: the templates.
    QToolButton *newSessionButton = createBarButton(this, m_newSessionAction);
    QHBoxLayout *templateBar = new QHBoxLayout;
    templateBar->addWidget(new QLabel(QStringLiteral("Templates"), this));
    templateBar->addStretch(1);
    templateBar->addWidget(newSessionButton);
    templateBar->addSpacing(newSessionButton->sizeHint().width());
    templateBar->addWidget(createBarButton(this, m_newTemplateAction));
    templateBar->addWidget(createBarButton(this, m_editTemplateAction));
    templateBar->addWidget(createBarButton(this, m_deleteTemplateAction));

    m_searchField->setObjectName(QStringLiteral("searchField"));
    m_searchField->setPlaceholderText(QStringLiteral("Search templates"));

    m_templateList->setObjectName(QStringLiteral("templateList"));
    m_templateList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_templateList->addActions({m_newSessionAction, m_newTemplateAction, m_editTemplateAction,
                                m_deleteTemplateAction});
    m_templateList->setContextMenuPolicy(Qt::ActionsContextMenu);

    QVBoxLayout *templateColumn = new QVBoxLayout;
    templateColumn->addLayout(templateBar);
    templateColumn->addWidget(m_searchField);
    templateColumn->addWidget(m_templateList, 1);

    // Right: the sessions of the selected template.
    QHBoxLayout *sessionBar = new QHBoxLayout;
    sessionBar->addWidget(new QLabel(QStringLiteral("Sessions"), this));
    sessionBar->addStretch(1);
    sessionBar->addWidget(createBarButton(this, m_useSessionAction));
    sessionBar->addWidget(createBarButton(this, m_deleteSessionAction));

    m_sessionTable->setObjectName(QStringLiteral("sessionTable"));
    m_sessionTable->setHorizontalHeaderLabels(
        {QStringLiteral("Name"), QStringLiteral("Time"), QStringLiteral("Created")});
    m_sessionTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_sessionTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_sessionTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_sessionTable->verticalHeader()->hide();
    m_sessionTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_sessionTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_sessionTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_sessionTable->addActions({m_useSessionAction, m_deleteSessionAction});
    m_sessionTable->setContextMenuPolicy(Qt::ActionsContextMenu);

    m_deleteAllButton->setObjectName(QStringLiteral("deleteAllButton"));
    m_deleteAllButton->setAutoDefault(false);
    QHBoxLayout *sessionFooter = new QHBoxLayout;
    sessionFooter->addWidget(
        new QLabel(QStringLiteral("Double-click a session to view its times"), this), 1);
    sessionFooter->addWidget(m_deleteAllButton);

    QVBoxLayout *sessionColumn = new QVBoxLayout;
    sessionColumn->addLayout(sessionBar);
    sessionColumn->addWidget(m_sessionTable, 1);
    sessionColumn->addLayout(sessionFooter);

    QHBoxLayout *columns = new QHBoxLayout;
    columns->addLayout(templateColumn, 1);
    columns->addLayout(sessionColumn, 2);

    m_errorLabel->setObjectName(QStringLiteral("errorLabel"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(columns, 1);
    layout->addWidget(m_errorLabel);

    connect(m_searchField, &QLineEdit::textChanged, this, &TemplatesWindow::reloadTemplates);
    connect(m_templateList, &QListWidget::itemSelectionChanged,
            this, &TemplatesWindow::reloadSessions);
    connect(m_sessionTable, &QTableWidget::itemSelectionChanged,
            this, &TemplatesWindow::updateActions);
    connect(m_sessionTable, &QTableWidget::cellDoubleClicked,
            this, &TemplatesWindow::viewSession);
    connect(m_newSessionAction, &QAction::triggered, this, &TemplatesWindow::newSession);
    connect(m_newTemplateAction, &QAction::triggered, this, &TemplatesWindow::newTemplate);
    connect(m_editTemplateAction, &QAction::triggered, this, &TemplatesWindow::editTemplate);
    connect(m_deleteTemplateAction, &QAction::triggered, this, &TemplatesWindow::deleteTemplate);
    connect(m_useSessionAction, &QAction::triggered, this, &TemplatesWindow::useSession);
    connect(m_deleteSessionAction, &QAction::triggered, this, &TemplatesWindow::deleteSession);
    connect(m_deleteAllButton, &QPushButton::clicked, this, &TemplatesWindow::deleteAllSessions);

    reloadTemplates();
}

qint64 TemplatesWindow::selectedTemplateId() const
{
    const QList<QListWidgetItem *> selected = m_templateList->selectedItems();
    return selected.isEmpty() ? 0 : selected.first()->data(idRole).toLongLong();
}

QString TemplatesWindow::selectedTemplateName() const
{
    const QList<QListWidgetItem *> selected = m_templateList->selectedItems();
    return selected.isEmpty() ? QString() : selected.first()->text();
}

qint64 TemplatesWindow::selectedSessionId() const
{
    const QList<QTableWidgetItem *> selected = m_sessionTable->selectedItems();
    return selected.isEmpty() ? 0 : m_sessionTable->item(selected.first()->row(), 0)
                                        ->data(idRole).toLongLong();
}

QString TemplatesWindow::selectedSessionName() const
{
    const QList<QTableWidgetItem *> selected = m_sessionTable->selectedItems();
    return selected.isEmpty() ? QString()
                              : m_sessionTable->item(selected.first()->row(), 0)->text();
}

// Fills the template list for the search text, keeping the selection when its
// template is still listed, and then the session table.
void TemplatesWindow::reloadTemplates()
{
    const qint64 selectedId = selectedTemplateId();
    {
        const QSignalBlocker blocker(m_templateList);
        m_templateList->clear();

        const std::optional<QList<storage::TemplateUsage>> templates =
            storage::listTemplatesByUse(m_db, m_searchField->text());
        if (!templates) {
            m_errorLabel->showError(storeFailedText());
        } else {
            for (const storage::TemplateUsage &usage : *templates) {
                QListWidgetItem *item = new QListWidgetItem(usage.name, m_templateList);
                item->setData(idRole, usage.id);
                if (usage.id == selectedId) {
                    m_templateList->setCurrentItem(item);
                }
            }
        }
    }
    reloadSessions();
}

void TemplatesWindow::reloadSessions()
{
    {
        const QSignalBlocker blocker(m_sessionTable);
        m_sessionTable->setRowCount(0);

        const qint64 templateId = selectedTemplateId();
        if (templateId != 0) {
            const std::optional<QList<storage::Session>> sessions =
                storage::listSessions(m_db, templateId);
            if (!sessions) {
                m_errorLabel->showError(storeFailedText());
            } else {
                m_sessionTable->setRowCount(static_cast<int>(sessions->size()));
                for (int row = 0; row < m_sessionTable->rowCount(); ++row) {
                    const storage::Session &session = sessions->at(row);
                    QTableWidgetItem *nameItem = new QTableWidgetItem(session.name);
                    nameItem->setData(idRole, session.id);
                    m_sessionTable->setItem(row, 0, nameItem);
                    m_sessionTable->setItem(
                        row, 1, new QTableWidgetItem(core::formatTime(session.elapsed)));
                    m_sessionTable->setItem(
                        row, 2, new QTableWidgetItem(formatCreated(session.created)));
                }
            }
        }
    }
    updateActions();
}

void TemplatesWindow::updateActions()
{
    const bool hasTemplate = selectedTemplateId() != 0;
    const bool hasSession = selectedSessionId() != 0;
    m_newSessionAction->setEnabled(hasTemplate);
    m_editTemplateAction->setEnabled(hasTemplate);
    m_deleteTemplateAction->setEnabled(hasTemplate);
    m_useSessionAction->setEnabled(hasSession);
    m_deleteSessionAction->setEnabled(hasSession);
    m_deleteAllButton->setEnabled(hasTemplate && m_sessionTable->rowCount() > 0);
}

void TemplatesWindow::newTemplate()
{
    QSqlDatabase db = m_db;
    NameDialog *dialog = new NameDialog(
        QStringLiteral("New template"), QString(), QStringLiteral("Template name"),
        [db](const QString &name) { return storage::createTemplate(db, name); }, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog]() {
        m_errorLabel->showError(QString());
        m_searchField->clear();   // a search text must not hide the new template
        reloadTemplates();
        // Select the new template and open it in the editor.
        for (int row = 0; row < m_templateList->count(); ++row) {
            if (m_templateList->item(row)->data(idRole).toLongLong() == dialog->createdId()) {
                m_templateList->setCurrentRow(row);
                editTemplate();
                break;
            }
        }
    });
    dialog->open();
}

void TemplatesWindow::editTemplate()
{
    if (selectedTemplateId() == 0) {
        return;
    }
    TemplateEditor *editor =
        new TemplateEditor(m_db, selectedTemplateId(), selectedTemplateName(), this);
    editor->setAttribute(Qt::WA_DeleteOnClose);
    connect(editor, &QDialog::finished, this, [this]() {
        reloadTemplates();
        emit dataChanged();
    });
    editor->open();
}

void TemplatesWindow::newSession()
{
    const qint64 templateId = selectedTemplateId();
    if (templateId == 0) {
        return;
    }
    QSqlDatabase db = m_db;
    const core::WallClock &wallClock = m_wallClock;
    NameDialog *dialog = new NameDialog(
        QStringLiteral("New session"),
        QStringLiteral("Template: %1").arg(selectedTemplateName()),
        QStringLiteral("Session name"),
        [db, &wallClock, templateId](const QString &name) {
            return storage::createSession(db, wallClock, templateId, name);
        },
        this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog]() {
        emit sessionStarted(dialog->createdId());
        accept();
    });
    dialog->open();
}

void TemplatesWindow::useSession()
{
    const qint64 sessionId = selectedSessionId();
    if (sessionId == 0) {
        return;
    }
    emit sessionUsed(sessionId);
    accept();
}

void TemplatesWindow::deleteTemplate()
{
    const qint64 templateId = selectedTemplateId();
    if (templateId == 0) {
        return;
    }
    const QString text =
        QStringLiteral("Delete the template \"%1\"? Its milestones and all its sessions are "
                       "deleted too.").arg(selectedTemplateName());
    if (!confirm(this, text, QStringLiteral("Delete"))) {
        return;
    }
    const bool deleted = storage::deleteTemplate(m_db, templateId);
    m_errorLabel->showError(deleted ? QString() : storeFailedText());
    reloadTemplates();
    emit dataChanged();
}

void TemplatesWindow::deleteSession()
{
    const qint64 sessionId = selectedSessionId();
    if (sessionId == 0) {
        return;
    }
    const QString text =
        QStringLiteral("Delete the session \"%1\"?").arg(selectedSessionName());
    if (!confirm(this, text, QStringLiteral("Delete"))) {
        return;
    }
    const bool deleted = storage::deleteSession(m_db, sessionId);
    m_errorLabel->showError(deleted ? QString() : storeFailedText());
    reloadTemplates();
    emit dataChanged();
}

void TemplatesWindow::deleteAllSessions()
{
    const qint64 templateId = selectedTemplateId();
    if (templateId == 0) {
        return;
    }
    const QString text = QStringLiteral("Delete all sessions of the template \"%1\"?")
                             .arg(selectedTemplateName());
    if (!confirm(this, text, QStringLiteral("Delete all"))) {
        return;
    }
    const bool deleted = storage::deleteSessionsOfTemplate(m_db, templateId);
    m_errorLabel->showError(deleted ? QString() : storeFailedText());
    reloadTemplates();
    emit dataChanged();
}

// A double click on a session opens its read-only view.
void TemplatesWindow::viewSession(int row)
{
    const QTableWidgetItem *item = m_sessionTable->item(row, 0);
    if (item == nullptr) {
        return;
    }
    SessionView *view =
        new SessionView(m_db, item->data(idRole).toLongLong(), selectedTemplateName(), this);
    view->setAttribute(Qt::WA_DeleteOnClose);
    view->open();
}

} // namespace milestoner::ui
