#include "ui/name_dialog.h"

#include "ui/error_label.h"
#include "ui/texts.h"

#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

#include <utility>

namespace milestoner::ui {

NameDialog::NameDialog(const QString &title, const QString &contextLine,
                       const QString &fieldLabel,
                       std::function<storage::WriteResult(const QString &)> create,
                       QWidget *parent)
    : QDialog(parent)
    , m_create(std::move(create))
    , m_nameField(new QLineEdit(this))
    , m_errorLabel(new ErrorLabel(this))
{
    setWindowTitle(title);

    QLabel *contextLabel = new QLabel(contextLine, this);
    contextLabel->setObjectName(QStringLiteral("contextLabel"));
    contextLabel->setVisible(!contextLine.isEmpty());

    QLabel *nameLabel = new QLabel(fieldLabel, this);
    nameLabel->setObjectName(QStringLiteral("fieldLabel"));
    nameLabel->setBuddy(m_nameField);
    m_nameField->setObjectName(QStringLiteral("nameField"));
    m_errorLabel->setObjectName(QStringLiteral("errorLabel"));

    // Create is the default button, so Enter in the field is Create.
    QPushButton *createButton = new QPushButton(QStringLiteral("Create"), this);
    createButton->setObjectName(QStringLiteral("createButton"));
    createButton->setDefault(true);
    QPushButton *cancelButton = new QPushButton(QStringLiteral("Cancel"), this);
    cancelButton->setObjectName(QStringLiteral("cancelButton"));
    cancelButton->setAutoDefault(false);

    // The error is at the bottom left, beside the buttons.
    QGridLayout *layout = new QGridLayout(this);
    layout->addWidget(contextLabel, 0, 0, 1, 3);
    layout->addWidget(nameLabel, 1, 0, 1, 3);
    layout->addWidget(m_nameField, 2, 0, 1, 3);
    layout->addWidget(m_errorLabel, 3, 0);
    layout->addWidget(createButton, 3, 1);
    layout->addWidget(cancelButton, 3, 2);
    layout->setColumnStretch(0, 1);

    connect(createButton, &QPushButton::clicked, this, &NameDialog::createClicked);
    connect(cancelButton, &QPushButton::clicked, this, &NameDialog::reject);
}

qint64 NameDialog::createdId() const
{
    return m_createdId;
}

// The window is wider than its content needs, so that the title bar shows the whole title.
QSize NameDialog::sizeHint() const
{
    const int extraWidth = 50;   // pixels
    return QDialog::sizeHint() + QSize(extraWidth, 0);
}

void NameDialog::createClicked()
{
    const storage::WriteResult result = m_create(m_nameField->text());
    if (result.status != storage::WriteStatus::Ok) {
        m_errorLabel->showError(errorText(result.status));
        return;
    }
    m_createdId = result.id;
    accept();
}

} // namespace milestoner::ui
