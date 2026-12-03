// SavvyLens headers
#include "analysissession.h"
#include "can/can_structs.h"

// C++ standard-library headers
#include <algorithm>

AnalysisSession::AnalysisSession(
    std::size_t maximumSnapshotsPerKey,
    std::size_t maximumStateExplorerFrames)
    : maximumStateExplorerFrames_(maximumStateExplorerFrames),
      frameHistory(maximumSnapshotsPerKey)
{
    activityClock.start();
}

void AnalysisSession::ingest(const CANFrame &frame)
{
    captureSource_ = false;

    if (!activityClock.isValid())
    {
        activityClock.start();
    }

    const FrameAggregateKey key = makeKey(frame);

    const qint64 observedActivityMilliseconds =
        activityClock.elapsed();

    aggregateStore.ingest(frame, observedActivityMilliseconds);

    frameHistory.ingest(frame);

    behaviorTrackers[key].ingest(frame);

    stateExplorerFrames_.append(frame);

    while (static_cast<std::size_t>(stateExplorerFrames_.size())
        > maximumStateExplorerFrames_)
    {
        stateExplorerFrames_.removeFirst();
    }

    lastActivityMilliseconds.insert(key, observedActivityMilliseconds);
}

void AnalysisSession::loadCapture(const QVector<CANFrame> &frames)
{
    clear();

    if (frames.isEmpty())
    {
        return;
    }

    captureSource_ = true;
    loadedCaptureFrameCount_ = static_cast<std::size_t>(frames.size());

    for (const CANFrame &frame : frames)
    {
        const FrameAggregateKey key = makeKey(frame);
        const qint64 frameTimeMilliseconds =
            frame.timeStamp().seconds() * 1000 +
            frame.timeStamp().microSeconds() / 1000;

        aggregateStore.ingest(frame, frameTimeMilliseconds);
        frameHistory.ingest(frame);
        behaviorTrackers[key].ingest(frame);
    }

    if (maximumStateExplorerFrames_ > 0)
    {
        const int totalCount = frames.size();
        const int keepCount = static_cast<int>(
            std::min<std::size_t>(
                static_cast<std::size_t>(totalCount),
                maximumStateExplorerFrames_));
        const int startIndex = totalCount - keepCount;

        stateExplorerFrames_.reserve(keepCount);
        for (int index = startIndex; index < totalCount; ++index)
        {
            stateExplorerFrames_.append(frames.at(index));
        }
    }
}

void AnalysisSession::clear() noexcept
{
    aggregateStore.clear();
    frameHistory.clear();
    markerStore.clear();
    behaviorTrackers.clear();
    stateExplorerFrames_.clear();
    lastActivityMilliseconds.clear();
    captureSource_ = false;
    loadedCaptureFrameCount_ = 0;

    activityClock.restart();
}

bool AnalysisSession::isCaptureSource() const noexcept
{
    return captureSource_;
}

std::size_t AnalysisSession::loadedCaptureFrameCount() const noexcept
{
    return loadedCaptureFrameCount_;
}

std::size_t AnalysisSession::aggregateCount() const noexcept
{
    return aggregateStore.size();
}

bool AnalysisSession::empty() const noexcept
{
    return aggregateStore.empty();
}

QVector<FrameAggregateKey> AnalysisSession::aggregateKeys() const
{
    return aggregateStore.keys();
}

const FrameAggregate *AnalysisSession::findAggregate(
    const FrameAggregateKey &key) const noexcept
{
    return aggregateStore.find(key);
}

const FrameHistorySnapshot *AnalysisSession::latestSnapshot(
    const FrameAggregateKey &key) const noexcept
{
    return frameHistory.latest(key);
}

const FrameHistorySnapshot *AnalysisSession::previousSnapshot(
    const FrameAggregateKey &key) const noexcept
{
    return frameHistory.previous(key);
}

bool AnalysisSession::compareLatest(
    const FrameAggregateKey &key,
    FrameComparison *comparison) const
{
    if (comparison == nullptr)
    {
        return false;
    }

    const FrameHistorySnapshot *previous = frameHistory.previous(key);
    const FrameHistorySnapshot *current = frameHistory.latest(key);

    if (previous == nullptr || current == nullptr)
    {
        return false;
    }

    *comparison = FrameComparisonCalculator::compare(
        *previous,
        *current);

    return true;
}

std::uint64_t AnalysisSession::autoCounterByteMask(
    const FrameAggregateKey &key) const noexcept
{
    const auto iterator = behaviorTrackers.constFind(key);
    return (iterator != behaviorTrackers.constEnd())
               ? iterator.value().autoCounterMask()
               : 0ULL;
}

bool AnalysisSession::hasCadenceShift(
    const FrameAggregateKey &key) const noexcept
{
    const auto iterator = behaviorTrackers.constFind(key);
    return (iterator != behaviorTrackers.constEnd())
               ? iterator.value().hasCadenceShift()
               : false;
}

bool AnalysisSession::hasRepeatBurst(
    const FrameAggregateKey &key,
    bool autoIgnoreCounters) const noexcept
{
    const auto iterator = behaviorTrackers.constFind(key);
    return (iterator != behaviorTrackers.constEnd())
               ? iterator.value().hasRepeatBurst(autoIgnoreCounters)
               : false;
}

FrameBehavior::FrameAnnotation AnalysisSession::evaluateLatestBehavior(
    const FrameAggregateKey &key,
    bool autoIgnoreCounters,
    const CanQuery::RuleSet &ruleSet,
    FrameBehavior::RuleMode ruleMode) const noexcept
{
    const FrameAggregate *aggregate = aggregateStore.find(key);
    if (aggregate == nullptr)
    {
        return FrameBehavior::FrameAnnotation{};
    }

    const FrameHistorySnapshot *latest = frameHistory.latest(key);
    const FrameHistorySnapshot *previous = frameHistory.previous(key);

    const QByteArray &currPayload =
        (latest != nullptr) ? latest->payload : aggregate->lastIngested.payload;
    const QByteArray *prevPayload =
        (previous != nullptr) ? &previous->payload : nullptr;

    const std::uint64_t ignoredMask =
        autoIgnoreCounters ? autoCounterByteMask(key) : 0ULL;

    return FrameBehavior::FrameBehaviorAnalyzer::evaluateTransition(
        key.frameId,
        currPayload,
        prevPayload,
        ignoredMask,
        ruleSet,
        ruleMode);
}

bool AnalysisSession::stateExplorerSnapshot(
    const FrameAggregateKey &key,
    QVector<CANFrame> *frames) const
{
    if (frames == nullptr)
    {
        return false;
    }

    frames->clear();

    if (aggregateStore.find(key) == nullptr)
    {
        return false;
    }

    frames->reserve(stateExplorerFrames_.size());

    for (const CANFrame &frame : stateExplorerFrames_)
    {
        if (makeKey(frame) == key)
        {
            frames->append(frame);
        }
    }

    return true;
}

FrameAggregateKey AnalysisSession::makeKey(const CANFrame &frame)
{
    return FrameAggregateKey{
        frame.bus,
        static_cast<std::uint32_t>(frame.frameId()),
        frame.frameType(),
        frame.hasExtendedFrameFormat(),
        frame.isReceived};
}

bool AnalysisSession::hasActivityTimestamp(
    const FrameAggregateKey &key) const noexcept
{
    return lastActivityMilliseconds.contains(key);
}

qint64 AnalysisSession::activityAgeMilliseconds(
    const FrameAggregateKey &key) const noexcept
{
    if (!activityClock.isValid())
    {
        return -1;
    }

    const auto iterator = lastActivityMilliseconds.constFind(key);

    if (iterator == lastActivityMilliseconds.constEnd())
    {
        return -1;
    }

    return activityClock.elapsed() - iterator.value();
}

bool AnalysisSession::addMarker(
    const SelectionContext &context,
    const QString &label)
{
    if (!context.hasBus() || !context.hasSingleCanId())
    {
        return false;
    }

    markerStore.addMarker(AnalysisMarker(context, label));

    return true;
}

const QVector<AnalysisMarker> &AnalysisSession::markers() const noexcept
{
    return markerStore.markers();
}
