#ifndef TST_CANQUERYRULE_H
#define TST_CANQUERYRULE_H

// Qt headers
#include <QObject>

class TestCanQueryRule : public QObject
{
    Q_OBJECT

private slots:
    void parseEmptyAndWhitespace();
    void parsePlainWildcardPatterns();
    void parseOneIndexedByteBoundsAndZeroCanId();
    void parseAllTransitionCombinations();
    void parseMultiClauseAnd();
    void parseMultiRuleSeparators();
    void parseNegationForms();
    void rejectMalformedSyntax();
};

#endif // TST_CANQUERYRULE_H
