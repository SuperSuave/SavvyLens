#include "tst_livechangeexplorermodel.h"

// SavvyLens headers
#include "src/analysis/analysissession.h"
#include "src/analysis/livechangeexplorermodel.h"
#include "src/can/can_structs.h"

// Qt headers
#include <QCanBusFrame>
#include <QVariantList>
#include <QtTest>

namespace
{

CANFrame makeTimedFrame(quint32 frameId,
                        const QByteArray &payload,
                        qint64 timestampUs,
                        int bus = 0)
{
    CANFrame frame;
    frame.bus = bus;
    frame.isReceived = true;
    frame.setExtendedFrameFormat(false);
    frame.setFrameType(QCanBusFrame::DataFrame);
    frame.setFrameId(frameId);
    frame.setPayload(payload);
    frame.setTimeStamp(QCanBusFrame::TimeStamp::fromMicroSeconds(timestampUs));
    return frame;
}

QByteArray hexBytes(const char *hex)
{
    return QByteArray::fromHex(QByteArray(hex));
}

int findRowByCanId(const LiveChangeExplorerModel &model, quint32 canId)
{
    for (int row = 0; row < model.rowCount(); ++row)
    {
        const QModelIndex idx = model.index(row, 0);
        if (model.data(idx, LiveChangeExplorerModel::CanIdRole).toUInt() == canId)
        {
            return row;
        }
    }
    return -1;
}

} // namespace

void TestLiveChangeExplorerModel::simpleIdSearchBackwardsCompatibilityAndValidation()
{
    AnalysisSession session;
    session.ingest(makeTimedFrame(0x123, hexBytes("01 02 03 04"), 10000));
    session.ingest(makeTimedFrame(0x448, hexBytes("10 20 30 40"), 20000));
    session.ingest(makeTimedFrame(0x646, hexBytes("AA BB CC DD"), 30000));
    session.ingest(makeTimedFrame(0x7E0, hexBytes("02 01 00 00"), 40000));

    LiveChangeExplorerModel model(session);
    model.refresh();

    QCOMPARE(model.rowCount(), 4);
    QVERIFY(model.filterValid());
    QVERIFY(model.filterErrorText().isEmpty());

    // Simple comma/hex CAN ID search: "123, 0x646"
    model.setFilterText(QStringLiteral("123, 0x646"));
    QVERIFY(model.filterValid());
    QVERIFY(model.filterErrorText().isEmpty());
    QCOMPARE(model.rowCount(), 2);
    QVERIFY(findRowByCanId(model, 0x123) >= 0);
    QVERIFY(findRowByCanId(model, 0x646) >= 0);
    QCOMPARE(findRowByCanId(model, 0x448), -1);

    // Mixed comma and space-separated IDs: "123, 7E0 0x646"
    model.setFilterText(QStringLiteral("123, 7E0 0x646"));
    QVERIFY(model.filterValid());
    QVERIFY(model.filterErrorText().isEmpty());
    QCOMPARE(model.rowCount(), 3);
    QVERIFY(findRowByCanId(model, 0x123) >= 0);
    QVERIFY(findRowByCanId(model, 0x646) >= 0);
    QVERIFY(findRowByCanId(model, 0x7E0) >= 0);

    // Invalid CanQuery syntax sets filterValid=false and non-empty filterErrorText
    model.setFilterText(QStringLiteral("0x448 D0:00"));
    QVERIFY(!model.filterValid());
    QVERIFY(!model.filterErrorText().isEmpty());

    // Clearing restores valid state and all rows
    model.setFilterText(QString());
    QVERIFY(model.filterValid());
    QVERIFY(model.filterErrorText().isEmpty());
    QCOMPARE(model.rowCount(), 4);
}

void TestLiveChangeExplorerModel::knownNoiseExclusionAndRollingCountersSuppressChangedBytes()
{
    AnalysisSession session;

    // Warm up 0x448 with 18 frames where D1 (byte 0) is a rolling counter
    // and D4 (byte 3) is 0x40 on the final warmup frame.
    qint64 t = 0;
    for (int i = 0; i < 18; ++i)
    {
        QByteArray payload(8, '\0');
        payload[0] = static_cast<char>(i & 0xFF); // rolling counter (D1)
        payload[3] = static_cast<char>(0x40);     // D4 = 40
        session.ingest(makeTimedFrame(0x448, payload, t));
        t += 20000;
    }

    const FrameAggregateKey key448 =
        AnalysisSession::makeKey(makeTimedFrame(0x448, QByteArray(8, '\0'), 0));
    QCOMPARE(session.autoCounterByteMask(key448), std::uint64_t{1ULL << 0});

    LiveChangeExplorerModel model(session);
    QVERIFY(model.autoIgnoreCounters()); // default true
    model.setFilterText(QStringLiteral("!0x448 D4:40->00"));
    QVERIFY(model.filterValid());

    // Transition 1: D1 increments (rolling counter) AND D4 goes 40->00 ALONE.
    // Row 0x448 stays visible, but changedBytesText must be "None" (flash suppressed).
    {
        QByteArray payload(8, '\0');
        payload[0] = static_cast<char>(18);
        payload[3] = static_cast<char>(0x00);
        session.ingest(makeTimedFrame(0x448, payload, t));
        t += 20000;
        model.refresh();

        const int row = findRowByCanId(model, 0x448);
        QVERIFY(row >= 0);
        const QModelIndex idx = model.index(row, 0);
        QCOMPARE(model.data(idx, LiveChangeExplorerModel::ChangedBytesTextRole).toString(),
                 QStringLiteral("None"));
        QVERIFY(model.data(idx, LiveChangeExplorerModel::ChangedByteIndexesRole).toList().isEmpty());
    }

    // Setup frame: D4 back to 40 while D1 increments.
    {
        QByteArray payload(8, '\0');
        payload[0] = static_cast<char>(19);
        payload[3] = static_cast<char>(0x40);
        session.ingest(makeTimedFrame(0x448, payload, t));
        t += 20000;
    }

    // Transition 2: D1 increments + D4 goes 40->00 + D2 (byte index 1) changes 00->AA.
    // Must surface ONLY D2 (index 1 -> "01"), suppressing D1 and D4.
    {
        QByteArray payload(8, '\0');
        payload[0] = static_cast<char>(20);
        payload[1] = static_cast<char>(0xAA);
        payload[3] = static_cast<char>(0x00);
        session.ingest(makeTimedFrame(0x448, payload, t));
        t += 20000;
        model.refresh();

        const int row = findRowByCanId(model, 0x448);
        QVERIFY(row >= 0);
        const QModelIndex idx = model.index(row, 0);
        QCOMPARE(model.data(idx, LiveChangeExplorerModel::ChangedBytesTextRole).toString(),
                 QStringLiteral("01"));
        QCOMPARE(model.data(idx, LiveChangeExplorerModel::ChangedByteIndexesRole).toList(),
                 QVariantList({1}));

        // Turning autoIgnoreCounters off surfaces D1 (index 0) alongside D2 (index 1),
        // while D4 (index 3) remains suppressed by !0x448 D4:40->00.
        model.setAutoIgnoreCounters(false);
        QCOMPARE(model.data(idx, LiveChangeExplorerModel::ChangedBytesTextRole).toString(),
                 QStringLiteral("00 01"));
        QCOMPARE(model.data(idx, LiveChangeExplorerModel::ChangedByteIndexesRole).toList(),
                 QVariantList({0, 1}));
    }
}

void TestLiveChangeExplorerModel::canQueryWildcardsAndStaticExclusions()
{
    AnalysisSession session;

    session.ingest(makeTimedFrame(0x200, hexBytes("10 20 05 00"), 10000));
    session.ingest(makeTimedFrame(0x200, hexBytes("10 20 FF 00"), 20000)); // *->FF

    session.ingest(makeTimedFrame(0x201, hexBytes("00 99 AA 12"), 10000));
    session.ingest(makeTimedFrame(0x201, hexBytes("00 99 AA 12"), 20000)); // static payload

    LiveChangeExplorerModel model(session);
    model.refresh();
    QCOMPARE(model.rowCount(), 2);

    // Wildcard transition query: "*->00, *->FF" matches 0x200 only
    model.setFilterText(QStringLiteral("*->00, *->FF"));
    QVERIFY(model.filterValid());
    QCOMPARE(model.rowCount(), 1);
    QVERIFY(findRowByCanId(model, 0x200) >= 0);

    // Payload wildcard query: "00 ** AA" matches 0x201 only
    model.setFilterText(QStringLiteral("00 ** AA"));
    QVERIFY(model.filterValid());
    QCOMPARE(model.rowCount(), 1);
    QVERIFY(findRowByCanId(model, 0x201) >= 0);

    // Static ID exclusion: "!0x200" hides 0x200 and keeps 0x201
    model.setFilterText(QStringLiteral("!0x200"));
    QVERIFY(model.filterValid());
    QCOMPARE(model.rowCount(), 1);
    QVERIFY(findRowByCanId(model, 0x201) >= 0);
}

void TestLiveChangeExplorerModel::cadenceAndBurstModesHighlightAndFilter()
{
    AnalysisSession session;

    // 1) Normal steady ID 0x100 (no cadence shift, no 3x repeat burst)
    for (int i = 0; i < 12; ++i)
    {
        session.ingest(makeTimedFrame(0x100, hexBytes("01 02 03 04 05 06 07 08"), i * 100000LL));
    }

    // 2) Cadence-shifted ID 0x300: 10 frames @ 200ms, spike at +20ms, recovery at +200ms
    {
        qint64 t = 0;
        const QByteArray steadyPayload = hexBytes("11 22 33 44 55 66 77 88");
        for (int i = 0; i < 10; ++i)
        {
            session.ingest(makeTimedFrame(0x300, steadyPayload, t));
            t += 200000LL;
        }
        t = 9 * 200000LL + 20000LL;
        session.ingest(makeTimedFrame(0x300, steadyPayload, t));
        t += 200000LL;
        session.ingest(makeTimedFrame(0x300, steadyPayload, t));
    }

    // 3) Repeat-burst ID 0x1E5 with rolling counter (D1) & CRC (D2):
    //    frames 0..19: D5=00, frames 20..22 (3x): D5=08, frame 23: D5=00
    for (int i = 0; i < 24; ++i)
    {
        QByteArray p(8, '\0');
        p[0] = static_cast<char>(i & 0xFF);
        p[1] = static_cast<char>((i * 73 + 19) & 0xFF);
        p[4] = static_cast<char>((i >= 20 && i <= 22) ? 0x08 : 0x00);
        session.ingest(makeTimedFrame(0x1E5, p, i * 20000LL));
    }

    LiveChangeExplorerModel model(session);
    model.refresh();
    QCOMPARE(model.rowCount(), 3);

    // Off mode: all rows visible, badge roles are false
    QCOMPARE(model.cadenceFilterMode(), LiveChangeExplorerModel::Off);
    QCOMPARE(model.burstFilterMode(), LiveChangeExplorerModel::Off);
    for (int r = 0; r < model.rowCount(); ++r)
    {
        const QModelIndex idx = model.index(r, 0);
        QVERIFY(!model.data(idx, LiveChangeExplorerModel::HasCadenceShiftRole).toBool());
        QVERIFY(!model.data(idx, LiveChangeExplorerModel::HasRepeatBurstRole).toBool());
    }

    // Highlight mode: all 3 rows stay visible, badges light up only on matching rows
    model.setCadenceFilterMode(LiveChangeExplorerModel::Highlight);
    model.setBurstFilterMode(LiveChangeExplorerModel::Highlight);
    QCOMPARE(model.rowCount(), 3);

    const int row100 = findRowByCanId(model, 0x100);
    const int row300 = findRowByCanId(model, 0x300);
    const int row1E5 = findRowByCanId(model, 0x1E5);
    QVERIFY(row100 >= 0 && row300 >= 0 && row1E5 >= 0);

    QVERIFY(!model.data(model.index(row100, 0), LiveChangeExplorerModel::HasCadenceShiftRole).toBool());
    QVERIFY(!model.data(model.index(row100, 0), LiveChangeExplorerModel::HasRepeatBurstRole).toBool());

    QVERIFY(model.data(model.index(row300, 0), LiveChangeExplorerModel::HasCadenceShiftRole).toBool());
    QVERIFY(!model.data(model.index(row300, 0), LiveChangeExplorerModel::HasRepeatBurstRole).toBool());

    QVERIFY(!model.data(model.index(row1E5, 0), LiveChangeExplorerModel::HasCadenceShiftRole).toBool());
    QVERIFY(model.data(model.index(row1E5, 0), LiveChangeExplorerModel::HasRepeatBurstRole).toBool());

    // Cadence Filter mode (burst Off): only 0x300 remains
    model.setCadenceFilterMode(LiveChangeExplorerModel::Filter);
    model.setBurstFilterMode(LiveChangeExplorerModel::Off);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(findRowByCanId(model, 0x300), 0);
    QVERIFY(model.data(model.index(0, 0), LiveChangeExplorerModel::HasCadenceShiftRole).toBool());

    // Burst Filter mode (cadence Off): only 0x1E5 remains
    model.setCadenceFilterMode(LiveChangeExplorerModel::Off);
    model.setBurstFilterMode(LiveChangeExplorerModel::Filter);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(findRowByCanId(model, 0x1E5), 0);
    QVERIFY(model.data(model.index(0, 0), LiveChangeExplorerModel::HasRepeatBurstRole).toBool());

    // Both Filter modes active: 0x1E5 and 0x300 remain
    model.setCadenceFilterMode(LiveChangeExplorerModel::Filter);
    QCOMPARE(model.rowCount(), 2);
    QVERIFY(findRowByCanId(model, 0x1E5) >= 0);
    QVERIFY(findRowByCanId(model, 0x300) >= 0);

    // Cycle helper verifies Off -> Highlight -> Filter -> Off
    model.setCadenceFilterMode(LiveChangeExplorerModel::Off);
    model.cycleCadenceFilterMode();
    QCOMPARE(model.cadenceFilterMode(), LiveChangeExplorerModel::Highlight);
    model.cycleCadenceFilterMode();
    QCOMPARE(model.cadenceFilterMode(), LiveChangeExplorerModel::Filter);
    model.cycleCadenceFilterMode();
    QCOMPARE(model.cadenceFilterMode(), LiveChangeExplorerModel::Off);
}
