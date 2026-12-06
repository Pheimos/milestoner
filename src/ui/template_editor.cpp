#include "ui/template_editor.h"

#include "core/name_check.h"
#include "storage/milestones.h"
#include "storage/templates.h"
#include "ui/confirm.h"
#include "ui/error_label.h"
#include "ui/icons.h"
#include "ui/row_button.h"
#include "ui/texts.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace milestoner::ui {

namespace {

const int idRole = Qt::UserRole;               // the milestone's id
const int storedNameRole = Qt::UserRole + 1;   // the name as it is stored

// Draws a row as the drag handle, the row number from 1 and the name. The item's text
// stays the bare name, so the in-place editor holds the name alone.
class MilestoneDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->text = QStringLiteral("≡   %1   %2").arg(index.row() + 1).arg(option->text);
    }
};

} // namespace

TemplateEditor::TemplateEditor(QSqlDatabase db, qint64 templateId, const QString &templateName,
                               QWidget *parent)
    : QDialog(parent)
    , m_db(db)
    , m_templateId(templateId)
    , m_storedName(templateName)
    , m_nameField(new QLineEdit(templateName, this))
    , m_list(new QListWidget(this))
    , m_addField(new QLineEdit(this))
    , m_errorLabel(new ErrorLabel(this))
{
    setWindowTitle(QStringLiteral("Edit template"));

    QLabel *nameLabel = new QLabel(QStringLiteral("Template name"), this);
    nameLabel->setBuddy(m_nameField);
    m_nameField->setObjectName(QStringLiteral("nameField"));

    QLabel *listLabel = new QLabel(QStringLiteral("Milestones, in game order"), this);
    m_list->setObjectName(QStringLiteral("milestoneList"));
    m_list->setItemDelegate(new MilestoneDelegate(m_list));
    m_list->setEditTriggers(QAbstractItemView::DoubleClicked);
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);

    RowButton *deleteButton =
        new RowButton(m_list, 0, Qt::AlignRight, QStringLiteral("Delete milestone"));
    deleteButton->setObjectName(QStringLiteral("deleteButton"));

    m_addField->setObjectName(QStringLiteral("addField"));
    m_addField->setPlaceholderText(QStringLiteral("Milestone name"));
    QPushButton *addButton = new QPushButton(QStringLiteral("Add"), this);
    addButton->setObjectName(QStringLiteral("addButton"));
    addButton->setIcon(themeIcon(QIcon::ThemeIcon::ListAdd));
    addButton->setAutoDefault(false);

    m_errorLabel->setObjectName(QStringLiteral("errorLabel"));
    QPushButton *closeButton = new QPushButton(QStringLiteral("Close"), this);
    closeButton->setObjectName(QStringLiteral("closeButton"));
    closeButton->setAutoDefault(false);

    QHBoxLayout *addRow = new QHBoxLayout;
    addRow->addWidget(m_addField, 1);
    addRow->addWidget(addButton);

    // The error is at the bottom left, beside the button.
    QHBoxLayout *bottomRow = new QHBoxLayout;
    bottomRow->addWidget(m_errorLabel, 1);
    bottomRow->addWidget(closeButton);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(nameLabel);
    layout->addWidget(m_nameField);
    layout->addWidget(listLabel);
    layout->addWidget(m_list, 1);
    layout->addLayout(addRow);
    layout->addLayout(bottomRow);

    reloadMilestones();

    connect(addButton, &QPushButton::clicked, this, &TemplateEditor::addClicked);
    connect(closeButton, &QPushButton::clicked, this, [this]() { done(QDialog::Accepted); });
    connect(m_list, &QListWidget::itemChanged, this, &TemplateEditor::itemChanged);
    connect(m_list->model(), &QAbstractItemModel::rowsMoved, this, &TemplateEditor::rowsMoved);
    connect(deleteButton, &RowButton::rowClicked, this, &TemplateEditor::deleteRow);

    // Delete removes the current row while the list itself has the focus.
    QShortcut *deleteShortcut = new QShortcut(QKeySequence(Qt::Key_Delete), m_list);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    connect(deleteShortcut, &QShortcut::activated, this,
            [this]() { deleteRow(m_list->currentRow()); });
}

// Every way of closing comes here. A changed name is stored first; while it is
// refused the window stays open.
void TemplateEditor::done(int result)
{
    if (m_nameField->text() != m_storedName) {
        const storage::WriteResult renamed =
            storage::renameTemplate(m_db, m_templateId, m_nameField->text());
        if (renamed.status != storage::WriteStatus::Ok) {
            m_errorLabel->showError(errorText(renamed.status));
            return;
        }
    }
    QDialog::done(result);
}

// Enter adds the milestone while its name is being typed and closes the window
// otherwise. Enter and Escape in a row's editor never arrive here.
void TemplateEditor::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Enter || event->key() == Qt::Key_Return) {
        if (focusWidget() == m_addField) {
            addClicked();
        } else {
            done(QDialog::Accepted);
        }
        return;
    }
    QDialog::keyPressEvent(event);
}

void TemplateEditor::reloadMilestones()
{
    const QSignalBlocker blocker(m_list);
    m_list->clear();

    const std::optional<QList<storage::Milestone>> milestones =
        storage::listMilestones(m_db, m_templateId);
    if (!milestones) {
        m_errorLabel->showError(storeFailedText());
        return;
    }
    for (const storage::Milestone &milestone : *milestones) {
        QListWidgetItem *item = new QListWidgetItem(milestone.name, m_list);
        item->setData(idRole, milestone.id);
        item->setData(storedNameRole, milestone.name);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
    }
}

void TemplateEditor::addClicked()
{
    const storage::WriteResult added =
        storage::addMilestone(m_db, m_templateId, m_addField->text());
    if (added.status != storage::WriteStatus::Ok) {
        m_errorLabel->showError(errorText(added.status));
        return;
    }
    m_errorLabel->showError(QString());
    reloadMilestones();
    m_addField->clear();
    m_addField->setFocus();
}

// A row was renamed in place.
void TemplateEditor::itemChanged(QListWidgetItem *item)
{
    const QString storedName = item->data(storedNameRole).toString();
    if (item->text() == storedName) {
        return;
    }

    const storage::WriteResult renamed =
        storage::renameMilestone(m_db, item->data(idRole).toLongLong(), item->text());
    const QSignalBlocker blocker(m_list);
    if (renamed.status != storage::WriteStatus::Ok) {
        item->setText(storedName);
        m_errorLabel->showError(errorText(renamed.status));
        return;
    }
    const QString name = core::checkName(item->text()).name;
    item->setText(name);
    item->setData(storedNameRole, name);
    m_errorLabel->showError(QString());
}

// A row was dragged to another place: `destinationRow` is the row before which it was
// put, in the numbering before the move.
void TemplateEditor::rowsMoved(const QModelIndex &, int start, int, const QModelIndex &,
                               int destinationRow)
{
    const int row = destinationRow > start ? destinationRow - 1 : destinationRow;
    const QListWidgetItem *item = m_list->item(row);
    if (item != nullptr && storage::moveMilestone(m_db, item->data(idRole).toLongLong(), row)) {
        m_errorLabel->showError(QString());
        m_list->viewport()->update();   // the row numbers
        return;
    }
    // The list is put back as it is stored, but not inside the model's own signal.
    m_errorLabel->showError(storeFailedText());
    QMetaObject::invokeMethod(this, &TemplateEditor::reloadMilestones, Qt::QueuedConnection);
}

void TemplateEditor::deleteRow(int row)
{
    const QListWidgetItem *item = m_list->item(row);
    if (item == nullptr) {
        return;
    }
    const QString text =
        QStringLiteral("Delete the milestone \"%1\"? Its times in all sessions are deleted too.")
            .arg(item->data(storedNameRole).toString());
    if (!confirm(this, text, QStringLiteral("Delete"))) {
        return;
    }

    const bool deleted = storage::deleteMilestone(m_db, item->data(idRole).toLongLong());
    m_errorLabel->showError(deleted ? QString() : storeFailedText());
    reloadMilestones();
}

} // namespace milestoner::ui
