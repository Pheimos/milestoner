#include "core/name_check.h"

#include <QTest>

using milestoner::core::CheckedName;
using milestoner::core::checkName;
using milestoner::core::NameProblem;

Q_DECLARE_METATYPE(milestoner::core::NameProblem)

class TstNameCheck : public QObject
{
    Q_OBJECT

private slots:
    void checkName_data();
    void checkName();
};

void TstNameCheck::checkName_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<NameProblem>("problem");
    QTest::addColumn<QString>("name");

    // Accepted; the name is the input without the spaces around it.
    QTest::newRow("plain") << QStringLiteral("Any%") << NameProblem::None
                           << QStringLiteral("Any%");
    QTest::newRow("spaces around") << QStringLiteral("  Any%  ") << NameProblem::None
                                   << QStringLiteral("Any%");
    QTest::newRow("digits, percent, spaces inside")
        << QStringLiteral("100% run 2") << NameProblem::None << QStringLiteral("100% run 2");
    QTest::newRow("two spaces inside") << QStringLiteral("a  b") << NameProblem::None
                                       << QStringLiteral("a  b");
    QTest::newRow("letters outside ASCII")
        << QStringLiteral(u"Éclair Ж") << NameProblem::None
        << QStringLiteral(u"Éclair Ж");
    QTest::newRow("Arabic-Indic digit three")
        << QStringLiteral(u"٣") << NameProblem::None << QStringLiteral(u"٣");

    // Empty.
    QTest::newRow("empty string") << QString() << NameProblem::Empty << QString();
    QTest::newRow("three spaces") << QStringLiteral("   ") << NameProblem::Empty << QString();

    // A character that is not allowed.
    QTest::newRow("underscore") << QStringLiteral("a_b") << NameProblem::InvalidCharacter
                                << QString();
    QTest::newRow("hyphen") << QStringLiteral("a-b") << NameProblem::InvalidCharacter
                            << QString();
    QTest::newRow("full stop") << QStringLiteral("a.b") << NameProblem::InvalidCharacter
                               << QString();
    QTest::newRow("slash") << QStringLiteral("a/b") << NameProblem::InvalidCharacter
                           << QString();
    QTest::newRow("tab inside") << QStringLiteral("a\tb") << NameProblem::InvalidCharacter
                                << QString();
    QTest::newRow("line break inside") << QStringLiteral("a\nb")
                                       << NameProblem::InvalidCharacter << QString();
    QTest::newRow("no-break space inside") << QStringLiteral(u"a b")
                                           << NameProblem::InvalidCharacter << QString();
    QTest::newRow("tab at the end") << QStringLiteral("Any%\t")
                                    << NameProblem::InvalidCharacter << QString();
    QTest::newRow("superscript two") << QStringLiteral(u"x²")
                                     << NameProblem::InvalidCharacter << QString();
    QTest::newRow("combining accent") << QStringLiteral(u"é")
                                      << NameProblem::InvalidCharacter << QString();
}

void TstNameCheck::checkName()
{
    QFETCH(QString, input);
    QFETCH(NameProblem, problem);
    QFETCH(QString, name);

    const CheckedName checked = ::checkName(input);
    QCOMPARE(checked.problem, problem);
    if (problem == NameProblem::None) {
        QCOMPARE(checked.name, name);
    }
}

QTEST_GUILESS_MAIN(TstNameCheck)
#include "tst_name_check.moc"
