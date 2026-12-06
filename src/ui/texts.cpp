#include "ui/texts.h"

#include <QDateTime>
#include <QLocale>

namespace milestoner::ui {

QString errorText(storage::WriteStatus status)
{
    switch (status) {
    case storage::WriteStatus::Ok:
        return QString();
    case storage::WriteStatus::NameEmpty:
        return QStringLiteral("The name cannot be empty.");
    case storage::WriteStatus::NameInvalid:
        return QStringLiteral("Only letters, digits, % and spaces are allowed.");
    case storage::WriteStatus::NameTaken:
        return QStringLiteral("This name is already used.");
    case storage::WriteStatus::Failed:
        return QStringLiteral("The change could not be stored.");
    }
    return QString();
}

QString storeFailedText()
{
    return errorText(storage::WriteStatus::Failed);
}

QString formatCreated(qint64 secondsSinceEpoch)
{
    return QLocale(QLocale::English)
        .toString(QDateTime::fromSecsSinceEpoch(secondsSinceEpoch),
                  QStringLiteral("d MMM yyyy, HH:mm"));
}

} // namespace milestoner::ui
