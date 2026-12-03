// SavvyLens headers
#include "tst_analysissession.h"
#include "src/analysis/analysissession.h"
#include "src/can/can_structs.h"

// Qt headers
#include <QtTest>

namespace
{

    CANFrame makeFrame(quint32 frameId,
                       int bus,
                       bool isReceived,
                       bool isExtended,
                       QCanBusFrame::FrameType frameType,
                       const QByteArray &payload,
                       std::uint64_t timedelta = 0,
                       std::uint32_t frameCount = 1)
    {
        CANFrame frame;

        frame.setFrameId(frameId);
        frame.bus = bus;
        frame.isReceived = isReceived;
        frame.setExtendedFrameFormat(isExtended);
        frame.setFrameType(frameType);
        frame.setPayload(payload);
        frame.timedelta = timedelta;
        frame.frameCount = frameCount;

        return frame;
    }

}

void TestAnalysisSession::firstFrameCreatesAggregateAndLatestSnapshot()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("1020"), 25, 3);

    session.ingest(frame);

    const FrameAggregateKey key = AnalysisSession::makeKey(frame);
    const FrameAggregate *aggregate = session.findAggregate(key);
    const FrameHistorySnapshot *latest = session.latestSnapshot(key);

    QVERIFY(!session.empty());
    QCOMPARE(session.aggregateCount(), static_cast<std::size_t>(1));
    QVERIFY(aggregate != nullptr);
    QVERIFY(latest != nullptr);
    QVERIFY(session.previousSnapshot(key) == nullptr);

    QCOMPARE(aggregate->occurrenceCount, static_cast<std::uint64_t>(1));
    QCOMPARE(latest->payload, QByteArray::fromHex("1020"));
    QCOMPARE(latest->sourceTimedelta, static_cast<std::uint64_t>(25));
    QCOMPARE(latest->sourceFrameCount, static_cast<std::uint32_t>(3));
}

void TestAnalysisSession::secondSameKeyFrameCreatesComparison()
{
    AnalysisSession session;

    const CANFrame first = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("1020"));
    const CANFrame second = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("1025"));

    session.ingest(first);
    session.ingest(second);

    const FrameAggregateKey key = AnalysisSession::makeKey(first);
    const FrameAggregate *aggregate = session.findAggregate(key);
    FrameComparison comparison;

    QVERIFY(aggregate != nullptr);
    QCOMPARE(aggregate->occurrenceCount, static_cast<std::uint64_t>(2));
    QVERIFY(session.compareLatest(key, &comparison));
    QCOMPARE(comparison.previous.payload, QByteArray::fromHex("1020"));
    QCOMPARE(comparison.current.payload, QByteArray::fromHex("1025"));
    QCOMPARE(comparison.payloadDiff.changedByteMask,
             QByteArray::fromHex("00FF"));
    QCOMPARE(comparison.payloadDiff.changedBitMask,
             QByteArray::fromHex("0005"));
}

void TestAnalysisSession::differentKeysRemainIndependent()
{
    AnalysisSession session;

    const CANFrame busOneFirst = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));
    const CANFrame busOneSecond = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));
    const CANFrame busTwo = makeFrame(
        0x123, 2, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("03"));

    session.ingest(busOneFirst);
    session.ingest(busOneSecond);
    session.ingest(busTwo);

    const FrameAggregateKey busOneKey =
        AnalysisSession::makeKey(busOneFirst);
    const FrameAggregateKey busTwoKey =
        AnalysisSession::makeKey(busTwo);

    FrameComparison busOneComparison;
    FrameComparison busTwoComparison;

    QCOMPARE(session.aggregateCount(), static_cast<std::size_t>(2));
    QVERIFY(session.compareLatest(busOneKey, &busOneComparison));
    QVERIFY(!session.compareLatest(busTwoKey, &busTwoComparison));

    QCOMPARE(busOneComparison.previous.payload, QByteArray::fromHex("01"));
    QCOMPARE(busOneComparison.current.payload, QByteArray::fromHex("02"));
    QCOMPARE(session.latestSnapshot(busTwoKey)->payload,
             QByteArray::fromHex("03"));
}

void TestAnalysisSession::comparisonUnavailableAfterFirstFrame()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    session.ingest(frame);

    FrameComparison comparison;

    QVERIFY(!session.compareLatest(
        AnalysisSession::makeKey(frame),
        &comparison));
}

void TestAnalysisSession::comparisonRejectsNullOutputPointer()
{
    AnalysisSession session;

    const CANFrame first = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));
    const CANFrame second = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));

    session.ingest(first);
    session.ingest(second);

    QVERIFY(!session.compareLatest(
        AnalysisSession::makeKey(first),
        nullptr));
}

void TestAnalysisSession::depthOneNeverCreatesComparison()
{
    AnalysisSession session(1);

    const CANFrame first = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));
    const CANFrame second = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));

    session.ingest(first);
    session.ingest(second);

    FrameComparison comparison;

    QVERIFY(!session.compareLatest(
        AnalysisSession::makeKey(first),
        &comparison));
    QCOMPARE(session.latestSnapshot(
                        AnalysisSession::makeKey(first))
                 ->payload,
             QByteArray::fromHex("02"));
}

void TestAnalysisSession::clearRemovesAggregateAndHistoryState()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    session.ingest(frame);

    const FrameAggregateKey key = AnalysisSession::makeKey(frame);

    session.clear();

    QVERIFY(session.empty());
    QCOMPARE(session.aggregateCount(), static_cast<std::size_t>(0));
    QVERIFY(session.findAggregate(key) == nullptr);
    QVERIFY(session.latestSnapshot(key) == nullptr);
    QVERIFY(session.previousSnapshot(key) == nullptr);
}

void TestAnalysisSession::activityAgeIsAvailableAfterIngest()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    const FrameAggregateKey key = AnalysisSession::makeKey(frame);

    QVERIFY(!session.hasActivityTimestamp(key));
    QCOMPARE(session.activityAgeMilliseconds(key), static_cast<qint64>(-1));

    session.ingest(frame);

    QVERIFY(session.hasActivityTimestamp(key));

    const qint64 activityAgeMilliseconds =
        session.activityAgeMilliseconds(key);

    QVERIFY(activityAgeMilliseconds >= 0);
}

void TestAnalysisSession::clearRemovesActivityAgeState()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    const FrameAggregateKey key = AnalysisSession::makeKey(frame);

    session.ingest(frame);

    QVERIFY(session.hasActivityTimestamp(key));

    session.clear();

    QVERIFY(!session.hasActivityTimestamp(key));
    QCOMPARE(session.activityAgeMilliseconds(key), static_cast<qint64>(-1));
}

void TestAnalysisSession::comparisonOwnsDataAfterLaterIngest()
{
    AnalysisSession session;

    const CANFrame first = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));
    const CANFrame second = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));
    const CANFrame third = makeFrame(
        0x123, 1, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("03"));

    session.ingest(first);
    session.ingest(second);

    const FrameAggregateKey key = AnalysisSession::makeKey(first);
    FrameComparison comparison;

    QVERIFY(session.compareLatest(key, &comparison));

    session.ingest(third);

    QCOMPARE(comparison.previous.payload, QByteArray::fromHex("01"));
    QCOMPARE(comparison.current.payload, QByteArray::fromHex("02"));
    QCOMPARE(comparison.payloadDiff.changedByteMask,
             QByteArray::fromHex("FF"));
    QCOMPARE(comparison.payloadDiff.changedBitMask,
             QByteArray::fromHex("03"));
}

void TestAnalysisSession::stateExplorerSnapshotFiltersByCompleteAggregateKey()
{
    AnalysisSession session;

    const CANFrame selected = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    const CANFrame sameKeyLater = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));

    const CANFrame otherBus = makeFrame(
        0x123,
        2,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("03"));

    const CANFrame otherDirection = makeFrame(
        0x123,
        1,
        false,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("04"));

    const CANFrame otherFormat = makeFrame(
        0x123,
        1,
        true,
        true,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("05"));

    const CANFrame otherType = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::RemoteRequestFrame,
        QByteArray::fromHex("06"));

    session.ingest(selected);
    session.ingest(otherBus);
    session.ingest(otherDirection);
    session.ingest(otherFormat);
    session.ingest(otherType);
    session.ingest(sameKeyLater);

    QVector<CANFrame> snapshot;

    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(selected),
        &snapshot));

    QCOMPARE(snapshot.size(), 2);
    QCOMPARE(snapshot.at(0).payload(), QByteArray::fromHex("01"));
    QCOMPARE(snapshot.at(1).payload(), QByteArray::fromHex("02"));
}

void TestAnalysisSession::stateExplorerSnapshotOwnsFramesAfterLaterIngest()
{
    AnalysisSession session;

    const CANFrame first = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    const CANFrame second = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));

    session.ingest(first);

    QVector<CANFrame> snapshot;

    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(first),
        &snapshot));

    session.ingest(second);

    QCOMPARE(snapshot.size(), 1);
    QCOMPARE(snapshot.constFirst().payload(),
             QByteArray::fromHex("01"));
}

void TestAnalysisSession::stateExplorerSnapshotSupportsCanIdZero()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x000,
        0,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("7F"));

    session.ingest(frame);

    QVector<CANFrame> snapshot;

    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(frame),
        &snapshot));

    QCOMPARE(snapshot.size(), 1);
    QCOMPARE(snapshot.constFirst().frameId(),
             static_cast<quint32>(0x000));
}

void TestAnalysisSession::stateExplorerSnapshotAllowsEmptyFrameVector()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    session.ingest(frame);

    QVector<CANFrame> snapshot;

    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(frame),
        &snapshot));

    QVERIFY(!snapshot.isEmpty());
}

void TestAnalysisSession::stateExplorerSnapshotRetentionIsGloballyBounded()
{
    AnalysisSession session(2, 3);

    const CANFrame selectedFirst = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    const CANFrame otherFirst = makeFrame(
        0x456,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("10"));

    const CANFrame selectedSecond = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));

    const CANFrame selectedThird = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("03"));

    session.ingest(selectedFirst);
    session.ingest(otherFirst);
    session.ingest(selectedSecond);
    session.ingest(selectedThird);

    QVector<CANFrame> selectedSnapshot;

    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(selectedFirst),
        &selectedSnapshot));

    // The global capacity is three. The oldest selected frame was evicted,
    // while the two newest matching frames retain chronological order.
    QCOMPARE(selectedSnapshot.size(), 2);
    QCOMPARE(selectedSnapshot.at(0).payload(), QByteArray::fromHex("02"));
    QCOMPARE(selectedSnapshot.at(1).payload(), QByteArray::fromHex("03"));

    QVector<CANFrame> otherSnapshot;

    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(otherFirst),
        &otherSnapshot));

    QCOMPARE(otherSnapshot.size(), 1);
    QCOMPARE(otherSnapshot.constFirst().payload(),
             QByteArray::fromHex("10"));
}

void TestAnalysisSession::stateExplorerSnapshotCanBeEmptyAfterMatchingFramesAgeOut()
{
    AnalysisSession session(2, 2);

    const CANFrame selected = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    const CANFrame otherFirst = makeFrame(
        0x456,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("10"));

    const CANFrame otherSecond = makeFrame(
        0x456,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("11"));

    session.ingest(selected);
    session.ingest(otherFirst);
    session.ingest(otherSecond);

    const FrameAggregateKey selectedKey =
        AnalysisSession::makeKey(selected);

    // Aggregate identity is still present even though its only raw frame
    // has been evicted from the global State Explorer retention window.
    QVERIFY(session.findAggregate(selectedKey) != nullptr);

    QVector<CANFrame> snapshot;

    QVERIFY(session.stateExplorerSnapshot(selectedKey, &snapshot));
    QVERIFY(snapshot.isEmpty());
}

void TestAnalysisSession::stateExplorerSnapshotRejectsNullOutputPointer()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    session.ingest(frame);

    QVERIFY(!session.stateExplorerSnapshot(
        AnalysisSession::makeKey(frame),
        nullptr));
}

void TestAnalysisSession::stateExplorerSnapshotUnknownKeyClearsOutput()
{
    AnalysisSession session;

    const CANFrame knownFrame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    const CANFrame unknownFrame = makeFrame(
        0x456,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));

    session.ingest(knownFrame);

    QVector<CANFrame> snapshot;
    snapshot.append(knownFrame);

    QVERIFY(!session.stateExplorerSnapshot(
        AnalysisSession::makeKey(unknownFrame),
        &snapshot));

    QVERIFY(snapshot.isEmpty());
}

void TestAnalysisSession::clearRemovesStateExplorerSnapshotFrames()
{
    AnalysisSession session;

    const CANFrame frame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    session.ingest(frame);
    session.clear();

    QVector<CANFrame> snapshot;

    QVERIFY(!session.stateExplorerSnapshot(
        AnalysisSession::makeKey(frame),
        &snapshot));

    QVERIFY(snapshot.isEmpty());
}

void TestAnalysisSession::stateExplorerSnapshotRequeriesAfterNewerFrames()
{
    AnalysisSession session;

    const CANFrame firstFrame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    session.ingest(firstFrame);

    QVector<CANFrame> initialSnapshot;
    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(firstFrame),
        &initialSnapshot));
    QCOMPARE(initialSnapshot.size(), 1);
    QCOMPARE(initialSnapshot.at(0).payload(), QByteArray::fromHex("01"));

    const CANFrame secondFrame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));

    session.ingest(secondFrame);

    QVector<CANFrame> refreshedSnapshot;
    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(firstFrame),
        &refreshedSnapshot));
    QCOMPARE(refreshedSnapshot.size(), 2);
    QCOMPARE(refreshedSnapshot.at(0).payload(), QByteArray::fromHex("01"));
    QCOMPARE(refreshedSnapshot.at(1).payload(), QByteArray::fromHex("02"));
}

void TestAnalysisSession::stateExplorerSnapshotRequeryHandlesEmptyAgedOutSnapshots()
{
    AnalysisSession session(2, 1);

    const CANFrame firstFrame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("01"));

    session.ingest(firstFrame);

    const CANFrame secondFrame = makeFrame(
        0x123,
        1,
        true,
        false,
        QCanBusFrame::DataFrame,
        QByteArray::fromHex("02"));

    session.ingest(secondFrame);

    QVector<CANFrame> snapshot;
    QVERIFY(session.stateExplorerSnapshot(
        AnalysisSession::makeKey(firstFrame),
        &snapshot));
    
    QCOMPARE(snapshot.size(), 1);
    QCOMPARE(snapshot.at(0).payload(), QByteArray::fromHex("02"));
}

void TestAnalysisSession::loadCapturePopulatesAggregatesHistoryAndBoundedSnapshots()
{
    AnalysisSession session(2, 2);

    CANFrame frame1 = makeFrame(
        0x200, 0, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("0102"));
    frame1.setTimeStamp(QCanBusFrame::TimeStamp(1, 0));

    CANFrame frame2 = makeFrame(
        0x200, 0, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("0103"));
    frame2.setTimeStamp(QCanBusFrame::TimeStamp(1, 500000));

    CANFrame frame3 = makeFrame(
        0x200, 0, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("0104"));
    frame3.setTimeStamp(QCanBusFrame::TimeStamp(2, 0));

    QVector<CANFrame> captureFrames{frame1, frame2, frame3};
    session.loadCapture(captureFrames);

    QVERIFY(session.isCaptureSource());
    QCOMPARE(session.loadedCaptureFrameCount(), static_cast<std::size_t>(3));
    QCOMPARE(session.aggregateCount(), static_cast<std::size_t>(1));

    const FrameAggregateKey key = AnalysisSession::makeKey(frame1);
    const FrameAggregate *aggregate = session.findAggregate(key);
    QVERIFY(aggregate != nullptr);
    QCOMPARE(aggregate->occurrenceCount, static_cast<std::uint64_t>(3));
    QCOMPARE(aggregate->firstObservedActivityMilliseconds, static_cast<qint64>(1000));
    QCOMPARE(aggregate->lastObservedActivityMilliseconds, static_cast<qint64>(2000));

    // Loaded captures do not stamp wall-clock live activity ages.
    QVERIFY(!session.hasActivityTimestamp(key));
    QCOMPARE(session.activityAgeMilliseconds(key), static_cast<qint64>(-1));

    FrameComparison comparison;
    QVERIFY(session.compareLatest(key, &comparison));
    QCOMPARE(comparison.previous.payload, QByteArray::fromHex("0103"));
    QCOMPARE(comparison.current.payload, QByteArray::fromHex("0104"));

    // State Explorer retention stays bounded to the configured tail capacity.
    QVector<CANFrame> snapshot;
    QVERIFY(session.stateExplorerSnapshot(key, &snapshot));
    QCOMPARE(snapshot.size(), 2);
    QCOMPARE(snapshot.at(0).payload(), QByteArray::fromHex("0103"));
    QCOMPARE(snapshot.at(1).payload(), QByteArray::fromHex("0104"));
}

void TestAnalysisSession::loadCaptureClearsPreviousSessionAndLiveIngestSwitchesBackToLive()
{
    AnalysisSession session;

    const CANFrame initialLive = makeFrame(
        0x111, 0, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("AA"));
    session.ingest(initialLive);
    QVERIFY(!session.isCaptureSource());

    CANFrame captureFrame = makeFrame(
        0x222, 0, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("BB"));
    captureFrame.setTimeStamp(QCanBusFrame::TimeStamp(5, 250000));

    session.loadCapture(QVector<CANFrame>{captureFrame});
    QVERIFY(session.isCaptureSource());
    QCOMPARE(session.aggregateCount(), static_cast<std::size_t>(1));
    QVERIFY(session.findAggregate(AnalysisSession::makeKey(initialLive)) == nullptr);
    QVERIFY(session.findAggregate(AnalysisSession::makeKey(captureFrame)) != nullptr);

    const CANFrame laterLive = makeFrame(
        0x333, 0, true, false, QCanBusFrame::DataFrame,
        QByteArray::fromHex("CC"));
    session.ingest(laterLive);
    QVERIFY(!session.isCaptureSource());
    QVERIFY(session.hasActivityTimestamp(AnalysisSession::makeKey(laterLive)));

    session.clear();
    QVERIFY(!session.isCaptureSource());
    QCOMPARE(session.loadedCaptureFrameCount(), static_cast<std::size_t>(0));
}
