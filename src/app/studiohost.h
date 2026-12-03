#ifndef STUDIOHOST_H
#define STUDIOHOST_H

// SavvyLens headers
#include "analysis/candidateanalysis.h"
#include "analysis/frameaggregatestore.h"
#include "analysis/rangestatistics.h"
#include "analysis/selectioncontext.h"

// Qt headers
#include <QStringList>
#include <QVector>
#include <QWidget>

struct CANFrame;
class LiveChangeExplorerModel;
class QCloseEvent;
class QQuickWidget;
class StateExplorerPresentation;

class StudioHost final : public QWidget
{
    Q_OBJECT

    Q_PROPERTY(bool hasLoadedCapture READ hasLoadedCapture NOTIFY captureStatusChanged)
    Q_PROPERTY(QString captureFileName READ captureFileName NOTIFY captureStatusChanged)
    Q_PROPERTY(int captureFrameCount READ captureFrameCount NOTIFY captureStatusChanged)
    Q_PROPERTY(int captureAggregateCount READ captureAggregateCount NOTIFY captureStatusChanged)
    Q_PROPERTY(QString captureStatusText READ captureStatusText NOTIFY captureStatusChanged)

public:
    explicit StudioHost(
        LiveChangeExplorerModel *liveChangeExplorerModel,
        QWidget *parent = nullptr);

    Q_INVOKABLE QStringList demoScenarioNames() const;
    Q_INVOKABLE bool loadDemoScenario(int scenarioIndex);
    Q_INVOKABLE bool analyzeStateExplorerCandidate(quint32 canId,
                                                   int startBit,
                                                   int bitLength,
                                                   bool isLittleEndian,
                                                   bool isSigned);
    Q_INVOKABLE void openTrafficWorkspace();
    Q_INVOKABLE void exploreLiveChangeRowInStateExplorer(int row);
    Q_INVOKABLE bool retakeStateExplorerSnapshot();
    Q_INVOKABLE void openFrameInfoForStateExplorerContext(
        const SelectionContext &context);
    Q_INVOKABLE void openGraphingForStateExplorerContext(
        const SelectionContext &context);
    Q_INVOKABLE void openFrameInfoForState(int stateIndex);
    Q_INVOKABLE void openGraphingForState(int stateIndex);
    Q_INVOKABLE void openFrameInfoForTransition(int transitionIndex);
    Q_INVOKABLE void openGraphingForTransition(int transitionIndex);

    bool hasLoadedCapture() const;
    QString captureFileName() const;
    int captureFrameCount() const;
    int captureAggregateCount() const;
    QString captureStatusText() const;

    void setCaptureStatus(
        const QString &filePath,
        int frameCount,
        int aggregateCount);
    void clearCaptureStatus();

    void loadStateExplorerSnapshot(
        const FrameAggregateKey &key,
        const QVector<CANFrame> &frames,
        const SelectionContext &context = SelectionContext(),
        bool fromLoadedCapture = false,
        bool snapshotBounded = false);
    void seedStateExplorerCandidateFromContext(
        const SelectionContext &context);

public slots:
    void closeStudio();

signals:
    void captureStatusChanged();
    void exploreLiveChangeRowRequested(int row);
    void refreshStateExplorerSnapshotRequested(const FrameAggregateKey &key);
    void openFrameInfoRequested(const SelectionContext &context);
    void openGraphingRequested(const SelectionContext &context);
    void studioClosed();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    CandidateAnalysis::Config stateExplorerConfig(
        const RangeSignalSpec &candidate) const;

        void openWorkspace(const QString &workspaceId);
        QString stateExplorerSnapshotSourceLabel(
            const FrameAggregateKey &key,
            bool fromLoadedCapture) const;
    void loadStateExplorerDemo();

    QQuickWidget *quickWidget_ = nullptr;
    StateExplorerPresentation *stateExplorerPresentation_ = nullptr;
    QVector<CANFrame> stateExplorerFrames_;
    FrameAggregateKey currentSnapshotKey_;
    bool hasSnapshotKey_ = false;
    RangeSignalSpec currentCandidate_;
    bool hasCandidate_ = false;
    bool hasLoadedCapture_ = false;
    QString captureFileName_;
    int captureFrameCount_ = 0;
    int captureAggregateCount_ = 0;
};

#endif // STUDIOHOST_H
