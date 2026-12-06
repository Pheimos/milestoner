#ifndef MILESTONER_STORAGE_WRITE_RESULT_H
#define MILESTONER_STORAGE_WRITE_RESULT_H

#include "core/name_check.h"

#include <QSqlError>
#include <QString>

namespace milestoner::storage {

// The result of a write that takes a name. A window maps the status to the sentence
// it shows.
enum class WriteStatus { Ok, NameEmpty, NameInvalid, NameTaken, Failed };

struct WriteResult
{
    WriteStatus status;
    qint64 id;         // the row created or renamed; 0 unless status is Ok
};

// For the storage files only.

// None -> Ok, Empty -> NameEmpty, InvalidCharacter -> NameInvalid.
WriteStatus statusOf(core::NameProblem problem);

// True when the database refused the statement because of a UNIQUE constraint.
bool isUniqueViolation(const QSqlError &error);

// Logs "<action> refused: <reason>" at WARN and returns the status of the problem.
// `action` says what was being done, for example: creating template "a_b".
WriteResult nameRefused(const QString &action, core::NameProblem problem);

// Logs the failed statement of `action` at WARN and returns NameTaken for a UNIQUE
// violation, Failed otherwise.
WriteResult writeFailed(const QString &action, const QSqlError &error);

} // namespace milestoner::storage

#endif // MILESTONER_STORAGE_WRITE_RESULT_H
