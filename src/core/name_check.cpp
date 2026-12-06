#include "core/name_check.h"

namespace milestoner::core {

CheckedName checkName(const QString &input)
{
    const QChar space = QLatin1Char(' ');

    // Only U+0020 is removed: QString::trimmed() would also remove tabs, line breaks
    // and other whitespace, which are refused instead.
    qsizetype begin = 0;
    qsizetype end = input.size();
    while (begin < end && input.at(begin) == space) {
        ++begin;
    }
    while (end > begin && input.at(end - 1) == space) {
        --end;
    }
    const QString name = input.mid(begin, end - begin);

    if (name.isEmpty()) {
        return {NameProblem::Empty, QString()};
    }
    for (const QChar c : name) {
        if (!(c.isLetter() || c.isDigit() || c == QLatin1Char('%') || c == space)) {
            return {NameProblem::InvalidCharacter, QString()};
        }
    }
    return {NameProblem::None, name};
}

} // namespace milestoner::core
