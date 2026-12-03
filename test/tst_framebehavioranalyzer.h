#ifndef TST_FRAMEBEHAVIORANALYZER_H
#define TST_FRAMEBEHAVIORANALYZER_H

// Qt headers
#include <QObject>

class TestFrameBehaviorAnalyzer : public QObject
{
    Q_OBJECT

private slots:
    void knownNoiseNotchSuppressesAloneAndKeepsUnexpectedByte();
    void mixedIncludeExcludeMultiClauseAndVariableDlc();
    void plainStaticExcludeRules();
    void wildcardTransitionsIgnoreStaticAndRollingCounters();
    void batchAutoCounterMaskNotCorruptedByEarlyBurst();
    void cadenceShiftTimerResetAndPhaseLockedAndJitter();
    void cadenceShiftMultiFrameMultiPeriodAndSustainedRateChange();
    void repeatBurstEgmpCanFdWithRollingCounters();
    void perIdContextWindowExpansion();
    void edgeCasesEmptyZeroTimestampAndBitmaskHelper();
};

#endif // TST_FRAMEBEHAVIORANALYZER_H
