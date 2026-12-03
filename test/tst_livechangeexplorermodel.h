#ifndef TST_LIVECHANGEEXPLORERMODEL_H
#define TST_LIVECHANGEEXPLORERMODEL_H

// Qt headers
#include <QObject>

class TestLiveChangeExplorerModel : public QObject
{
    Q_OBJECT

private slots:
    void simpleIdSearchBackwardsCompatibilityAndValidation();
    void knownNoiseExclusionAndRollingCountersSuppressChangedBytes();
    void canQueryWildcardsAndStaticExclusions();
    void cadenceAndBurstModesHighlightAndFilter();
};

#endif // TST_LIVECHANGEEXPLORERMODEL_H
