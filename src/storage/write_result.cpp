#include "storage/write_result.h"

#include "storage/logging.h"

namespace milestoner::storage {

WriteStatus statusOf(core::NameProblem problem)
{
    switch (problem) {
    case core::NameProblem::None:
        return WriteStatus::Ok;
    case core::NameProblem::Empty:
        return WriteStatus::NameEmpty;
    case core::NameProblem::InvalidCharacter:
        return WriteStatus::NameInvalid;
    }
    return WriteStatus::Failed;
}

bool isUniqueViolation(const QSqlError &error)
{
    return error.databaseText().startsWith(QLatin1String("UNIQUE constraint failed"));
}

WriteResult nameRefused(const QString &action, core::NameProblem problem)
{
    const WriteStatus status = statusOf(problem);
    qCWarning(lcStorage).noquote()
        << action << "refused:"
        << (status == WriteStatus::NameEmpty
                ? "the name is empty"
                : "the name contains a character that is not allowed");
    return {status, 0};
}

WriteResult writeFailed(const QString &action, const QSqlError &error)
{
    if (isUniqueViolation(error)) {
        qCWarning(lcStorage).noquote() << action << "refused: the name is already used";
        return {WriteStatus::NameTaken, 0};
    }
    qCWarning(lcStorage).noquote() << action << "failed:" << error.text();
    return {WriteStatus::Failed, 0};
}

} // namespace milestoner::storage
