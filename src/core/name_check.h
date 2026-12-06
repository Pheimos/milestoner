#ifndef MILESTONER_CORE_NAME_CHECK_H
#define MILESTONER_CORE_NAME_CHECK_H

#include <QString>

namespace milestoner::core {

enum class NameProblem { None, Empty, InvalidCharacter };

struct CheckedName
{
    NameProblem problem;
    QString name;      // the trimmed name; meaningful only when problem is None
};

// The one rule for template, milestone and session names: spaces (U+0020) at the start
// and at the end are removed; what is left must not be empty and may hold only letters,
// digits, the % sign and spaces.
CheckedName checkName(const QString &input);

} // namespace milestoner::core

#endif // MILESTONER_CORE_NAME_CHECK_H
