#include "tst_framebehavioranalyzer.h"

// SavvyLens headers
#include "analysis/framebehavioranalyzer.h"
#include "query/canqueryrule.h"

// Qt headers
#include <QtTest>

namespace {

CANFrame makeFrame(uint32_t id,
                   const QByteArray &payload,
                   qint64 timestampUs,
                   int bus = 0)
{
    CANFrame f;
    f.bus = bus;
    f.setFrameId(id);
    f.setPayload(payload);
    f.setTimeStamp(QCanBusFrame::TimeStamp::fromMicroSeconds(timestampUs));
    return f;
}

QByteArray hexBytes(const char *hex)
{
    return QByteArray::fromHex(QByteArray(hex));
}

} // namespace

void TestFrameBehaviorAnalyzer::knownNoiseNotchSuppressesAloneAndKeepsUnexpectedByte()
{
    using namespace FrameBehavior;

    const CanQuery::ParseResult parsed = CanQuery::parseRules(QStringLiteral("0x448 D4:40->00"));
    QVERIFY(parsed.ok);

    AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = true;
    cfg.enableCadenceShift = false;
    cfg.enableRepeatBurst = false;
    cfg.ruleSet = parsed.ruleSet;
    cfg.ruleMode = RuleMode::Exclude;

    // Frame 0: initial 0x448 with D4=40
    // Frame 1: D4 goes 40->00 ALONE -> must be SuppressedKnownNoise, effectiveChangedByteMask == 0
    // Frame 2: D4 goes 00->40 (setup)
    // Frame 3: D4 goes 40->00 AND D2 changes 00->AA -> MUST NOT be suppressed,
    //          effectiveChangedByteMask must have ONLY D2 (bit 1), NOT D4 (bit 3)
    QVector<CANFrame> frames;
    frames.append(makeFrame(0x448, hexBytes("10 00 00 40 00 00 00 00"), 100000));
    frames.append(makeFrame(0x448, hexBytes("10 00 00 00 00 00 00 00"), 200000));
    frames.append(makeFrame(0x448, hexBytes("10 00 00 40 00 00 00 00"), 300000));
    frames.append(makeFrame(0x448, hexBytes("10 AA 00 00 00 00 00 00"), 400000));

    FrameBehaviorAnalyzer analyzer(cfg);
    const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
    QCOMPARE(anns.size(), 4);

    // Frame 0: first appearance cannot match transition
    QVERIFY(!anns[0].isSuppressed());

    // Frame 1: D4:40->00 alone -> suppressed
    QVERIFY(anns[1].hasFlag(AnnotationFlag::SuppressedKnownNoise));
    QVERIFY(anns[1].isSuppressed());
    QCOMPARE(anns[1].rawChangedByteMask, uint64_t{1ULL << 3});
    QCOMPARE(anns[1].effectiveChangedByteMask, uint64_t{0ULL});

    // Frame 2: D4:00->40 -> not excluded
    QVERIFY(!anns[2].isSuppressed());
    QCOMPARE(anns[2].effectiveChangedByteMask, uint64_t{1ULL << 3});

    // Frame 3: D4:40->00 + D2:00->AA -> NOT suppressed, only D2 highlighted
    QVERIFY(!anns[3].hasFlag(AnnotationFlag::SuppressedKnownNoise));
    QVERIFY(!anns[3].isSuppressed());
    QCOMPARE(anns[3].rawChangedByteMask, uint64_t{(1ULL << 1) | (1ULL << 3)});
    QCOMPARE(anns[3].effectiveChangedByteMask, uint64_t{1ULL << 1});

    // Also verify inline negation syntax `!0x448 D4:40->00` in Include mode gives identical notch semantics
    const CanQuery::ParseResult parsedNeg = CanQuery::parseRules(QStringLiteral("!0x448 D4:40->00"));
    QVERIFY(parsedNeg.ok);
    cfg.ruleSet = parsedNeg.ruleSet;
    cfg.ruleMode = RuleMode::Include;
    analyzer.setConfig(cfg);
    const QVector<FrameAnnotation> annsNeg = analyzer.analyze(frames);
    QVERIFY(annsNeg[1].hasFlag(AnnotationFlag::SuppressedKnownNoise));
    QVERIFY(!annsNeg[3].isSuppressed());
    QCOMPARE(annsNeg[3].effectiveChangedByteMask, uint64_t{1ULL << 1});
}

void TestFrameBehaviorAnalyzer::mixedIncludeExcludeMultiClauseAndVariableDlc()
{
    using namespace FrameBehavior;

    // 1) Mixed Include + Exclude: `0x448, !0x448 D4:40->00`
    //    Suppressed frame must NOT have RuleMatched set; non-suppressed frame MUST have RuleMatched.
    {
        const CanQuery::ParseResult parsed =
            CanQuery::parseRules(QStringLiteral("0x448, !0x448 D4:40->00"));
        QVERIFY(parsed.ok);

        AnalyzerConfig cfg;
        cfg.autoIgnoreCounters = false;
        cfg.enableCadenceShift = false;
        cfg.enableRepeatBurst = false;
        cfg.ruleSet = parsed.ruleSet;
        cfg.ruleMode = RuleMode::Include;

        QVector<CANFrame> frames;
        frames.append(makeFrame(0x448, hexBytes("10 00 00 40 00 00 00 00"), 10000));
        frames.append(makeFrame(0x448, hexBytes("10 00 00 00 00 00 00 00"), 20000)); // D4 alone -> suppressed
        frames.append(makeFrame(0x448, hexBytes("10 00 00 40 00 00 00 00"), 30000));
        frames.append(makeFrame(0x448, hexBytes("10 AA 00 00 00 00 00 00"), 40000)); // D4 + D2 -> kept

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        QVERIFY(anns[0].hasFlag(AnnotationFlag::RuleMatched));
        QVERIFY(!anns[0].isSuppressed());

        QVERIFY(anns[1].hasFlag(AnnotationFlag::SuppressedKnownNoise));
        QVERIFY(anns[1].isSuppressed());
        QVERIFY(!anns[1].hasFlag(AnnotationFlag::RuleMatched));

        QVERIFY(anns[3].hasFlag(AnnotationFlag::RuleMatched));
        QVERIFY(!anns[3].isSuppressed());
        QCOMPARE(anns[3].effectiveChangedByteMask, uint64_t{1ULL << 1});
    }

    // 2) Multi-clause AND transition exclude: `0x448 D4:40->00 D5:01->02`
    {
        const CanQuery::ParseResult parsed =
            CanQuery::parseRules(QStringLiteral("0x448 D4:40->00 D5:01->02"));
        QVERIFY(parsed.ok);

        AnalyzerConfig cfg;
        cfg.autoIgnoreCounters = false;
        cfg.enableCadenceShift = false;
        cfg.enableRepeatBurst = false;
        cfg.ruleSet = parsed.ruleSet;
        cfg.ruleMode = RuleMode::Exclude;

        QVector<CANFrame> frames;
        frames.append(makeFrame(0x448, hexBytes("00 00 00 40 01 00 00 00"), 10000));
        frames.append(makeFrame(0x448, hexBytes("00 00 00 00 02 00 00 00"), 20000)); // both match alone -> suppressed
        frames.append(makeFrame(0x448, hexBytes("00 00 00 40 01 00 00 00"), 30000));
        frames.append(makeFrame(0x448, hexBytes("00 BB 00 00 02 00 00 00"), 40000)); // both + D2 -> kept, only D2

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        QVERIFY(anns[1].hasFlag(AnnotationFlag::SuppressedKnownNoise));
        QCOMPARE(anns[1].effectiveChangedByteMask, uint64_t{0ULL});

        QVERIFY(!anns[3].isSuppressed());
        QCOMPARE(anns[3].effectiveChangedByteMask, uint64_t{1ULL << 1});
    }

    // 3) Variable DLC on same ID: D4:40->00 while payload grows from 4 bytes to 8 bytes -> NOT suppressed
    {
        const CanQuery::ParseResult parsed = CanQuery::parseRules(QStringLiteral("0x448 D4:40->00"));
        QVERIFY(parsed.ok);

        AnalyzerConfig cfg;
        cfg.autoIgnoreCounters = false;
        cfg.enableCadenceShift = false;
        cfg.enableRepeatBurst = false;
        cfg.ruleSet = parsed.ruleSet;
        cfg.ruleMode = RuleMode::Exclude;

        QVector<CANFrame> frames;
        frames.append(makeFrame(0x448, hexBytes("10 00 00 40"), 10000));
        frames.append(makeFrame(0x448, hexBytes("10 00 00 00 99 88 77 66"), 20000));

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        QVERIFY(!anns[1].isSuppressed());
        // Bits 4..7 changed due to DLC growth; bit 3 (D4) was cleared by notch rule
        QCOMPARE(anns[1].effectiveChangedByteMask, uint64_t{0xF0ULL});
    }
}

void TestFrameBehaviorAnalyzer::plainStaticExcludeRules()
{
    using namespace FrameBehavior;

    const CanQuery::ParseResult parsed =
        CanQuery::parseRules(QStringLiteral("!FF 00, !0x448 D4:00"));
    QVERIFY(parsed.ok);

    AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = false;
    cfg.enableCadenceShift = false;
    cfg.enableRepeatBurst = false;
    cfg.ruleSet = parsed.ruleSet;
    cfg.ruleMode = RuleMode::Include;

    QVector<CANFrame> frames;
    frames.append(makeFrame(0x100, hexBytes("11 FF 00 22 00 00 00 00"), 10000)); // matches !FF 00
    frames.append(makeFrame(0x448, hexBytes("10 20 30 00 40 50 60 70"), 20000)); // matches !0x448 D4:00
    frames.append(makeFrame(0x448, hexBytes("10 20 30 40 40 50 60 70"), 30000)); // does not match

    FrameBehaviorAnalyzer analyzer(cfg);
    const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
    QCOMPARE(anns.size(), 3);

    QVERIFY(anns[0].hasFlag(AnnotationFlag::ExcludedByRule));
    QVERIFY(anns[0].isSuppressed());
    QVERIFY(anns[1].hasFlag(AnnotationFlag::ExcludedByRule));
    QVERIFY(anns[1].isSuppressed());
    QVERIFY(!anns[2].isSuppressed());
}

void TestFrameBehaviorAnalyzer::wildcardTransitionsIgnoreStaticAndRollingCounters()
{
    using namespace FrameBehavior;

    const CanQuery::ParseResult parsed = CanQuery::parseRules(QStringLiteral("*->00, *->FF"));
    QVERIFY(parsed.ok);

    AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = true;
    cfg.minSamplesForCounterMask = 16;
    cfg.counterChurnThreshold = 0.80;
    cfg.enableCadenceShift = false;
    cfg.enableRepeatBurst = false;
    cfg.ruleSet = parsed.ruleSet;
    cfg.ruleMode = RuleMode::Include;

    // Build 25 frames of 0x200 where:
    // - D1 (byte 0) is a rolling counter starting at 0xF8 and wrapping FF -> 00!
    // - D2 (byte 1) is static 00 -> 00 on every frame
    // - D3 (byte 2) is static FF -> FF on every frame
    // - D4 (byte 3) stays 05, except:
    //     frame 20: 05 -> 00 (real *->00 transition!)
    //     frame 22: 00 -> FF (real *->FF transition!)
    QVector<CANFrame> frames;
    for (int i = 0; i < 25; ++i) {
        QByteArray p(8, '\0');
        p[0] = static_cast<char>((0xF8 + i) & 0xFF); // wraps at i=7 (FF) -> i=8 (00)
        p[1] = static_cast<char>(0x00);
        p[2] = static_cast<char>(0xFF);
        if (i < 20) {
            p[3] = static_cast<char>(0x05);
        } else if (i < 22) {
            p[3] = static_cast<char>(0x00);
        } else {
            p[3] = static_cast<char>(0xFF);
        }
        frames.append(makeFrame(0x200, p, i * 20000LL));
    }

    FrameBehaviorAnalyzer analyzer(cfg);
    const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
    QCOMPARE(anns.size(), 25);

    // D1 (bit 0) must be detected as a rolling counter
    QCOMPARE(analyzer.autoCounterByteMask(0, 0x200), uint64_t{1ULL << 0});

    // Only frames 20 (D4: 05->00) and 22 (D4: 00->FF) should match!
    // Frame 7 (D1: FE->FF), frame 8 (D1: FF->00), and static D2=00/D3=FF must NOT match.
    for (int i = 0; i < 25; ++i) {
        const bool expected = (i == 20 || i == 22);
        QCOMPARE(anns[i].hasFlag(AnnotationFlag::RuleMatched), expected);
    }

    // Verify that disabling autoIgnoreCounters causes counter wraps at i=7 (FE->FF) and i=8 (FF->00) to match
    cfg.autoIgnoreCounters = false;
    analyzer.setConfig(cfg);
    const QVector<FrameAnnotation> annsNoMask = analyzer.analyze(frames);
    QVERIFY(annsNoMask[7].hasFlag(AnnotationFlag::RuleMatched));
    QVERIFY(annsNoMask[8].hasFlag(AnnotationFlag::RuleMatched));

    // Verify manual override suppresses D1 even with autoIgnoreCounters == false
    analyzer.setManualIgnoredByteMask(0, 0x200, 1ULL << 0);
    const QVector<FrameAnnotation> annsManual = analyzer.analyze(frames);
    QVERIFY(!annsManual[7].hasFlag(AnnotationFlag::RuleMatched));
    QVERIFY(!annsManual[8].hasFlag(AnnotationFlag::RuleMatched));
    QVERIFY(annsManual[20].hasFlag(AnnotationFlag::RuleMatched));
    QVERIFY(annsManual[22].hasFlag(AnnotationFlag::RuleMatched));
}

void TestFrameBehaviorAnalyzer::batchAutoCounterMaskNotCorruptedByEarlyBurst()
{
    using namespace FrameBehavior;

    const CanQuery::ParseResult parsed = CanQuery::parseRules(QStringLiteral("*->00"));
    QVERIFY(parsed.ok);

    AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = true;
    cfg.minSamplesForCounterMask = 16;
    cfg.counterChurnThreshold = 0.80;
    cfg.enableCadenceShift = false;
    cfg.enableRepeatBurst = false;
    cfg.ruleSet = parsed.ruleSet;
    cfg.ruleMode = RuleMode::Include;

    // 40 frames of 0x210:
    // - D1 (byte 0): true rolling counter (changes 39/39 = 100%)
    // - D2 (byte 1): changes on frames 0..17 (17/39 = 43.6% <= 80%, NOT a counter), then static,
    //                except frame 35 transitions 05 -> 00!
    QVector<CANFrame> frames;
    for (int i = 0; i < 40; ++i) {
        QByteArray p(8, '\0');
        p[0] = static_cast<char>((0xF0 + i) & 0xFF);
        if (i <= 17) {
            p[1] = static_cast<char>(0x10 + i);
        } else if (i < 35) {
            p[1] = static_cast<char>(0x05);
        } else {
            p[1] = static_cast<char>(0x00);
        }
        frames.append(makeFrame(0x210, p, i * 10000LL));
    }

    FrameBehaviorAnalyzer analyzer(cfg);
    const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
    QCOMPARE(anns.size(), 40);

    // ONLY D1 (bit 0) should be classified as a counter; D2 (bit 1) must NOT be misclassified.
    QCOMPARE(analyzer.autoCounterByteMask(0, 0x210), uint64_t{1ULL << 0});
    QVERIFY(anns[35].hasFlag(AnnotationFlag::RuleMatched));
}

void TestFrameBehaviorAnalyzer::cadenceShiftTimerResetAndPhaseLockedAndJitter()
{
    using namespace FrameBehavior;

    AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = false;
    cfg.enableCadenceShift = true;
    cfg.cadenceWindowSize = 12;
    cfg.cadenceMinSamples = 6;
    cfg.cadenceDeviationPercent = 25.0;
    cfg.enableRepeatBurst = false;

    const QByteArray payload = hexBytes("01 02 03 04 05 06 07 08");

    // 1) Timer-reset recovery: 10 frames @ 200ms, spike at +20ms (idx 10), then +200ms (idx 11), +200ms (idx 12)
    {
        QVector<CANFrame> frames;
        qint64 t = 0;
        for (int i = 0; i < 10; ++i) {
            frames.append(makeFrame(0x300, payload, t));
            t += 200000;
        }
        // Frame 10: fires 20 ms after frame 9 (t = 1800ms + 20ms = 1820ms)
        t = 9 * 200000LL + 20000LL;
        frames.append(makeFrame(0x300, payload, t));
        // Frame 11: timer reset -> +200ms
        t += 200000LL;
        frames.append(makeFrame(0x300, payload, t));
        t += 200000LL;
        frames.append(makeFrame(0x300, payload, t));

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        for (int i = 0; i < anns.size(); ++i) {
            QCOMPARE(anns[i].hasFlag(AnnotationFlag::CadenceShift), i == 10);
        }
    }

    // 2) Phase-locked 180ms recovery: 10 frames @ 200ms, spike at +20ms (idx 10), then +180ms (idx 11), +200ms (idx 12)
    {
        QVector<CANFrame> frames;
        for (int i = 0; i < 10; ++i) {
            frames.append(makeFrame(0x301, payload, i * 200000LL));
        }
        frames.append(makeFrame(0x301, payload, 1820000LL)); // +20ms
        frames.append(makeFrame(0x301, payload, 2000000LL)); // +180ms (phase-locked)
        frames.append(makeFrame(0x301, payload, 2200000LL)); // +200ms

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        for (int i = 0; i < anns.size(); ++i) {
            QCOMPARE(anns[i].hasFlag(AnnotationFlag::CadenceShift), i == 10);
        }
    }

    // 3) Phase-locked 100ms + 100ms recovery (where recovery interval itself is >25% off 200ms,
    //    but sum 100ms + 100ms == 200ms restores original phase)
    {
        QVector<CANFrame> frames;
        for (int i = 0; i < 10; ++i) {
            frames.append(makeFrame(0x302, payload, i * 200000LL));
        }
        frames.append(makeFrame(0x302, payload, 1900000LL)); // +100ms (event)
        frames.append(makeFrame(0x302, payload, 2000000LL)); // +100ms (phase-locked tick)
        frames.append(makeFrame(0x302, payload, 2200000LL)); // +200ms

        FrameBehaviorAnalyzer analyzer(cfg);
        // Test incremental mode as well: phase-locked tick at idx 11 is confirmed
        // when idx 12 returns to the 200ms baseline cadence.
        QVector<int> retroAt12;
        for (int i = 0; i < frames.size(); ++i) {
            const IngestResult res = analyzer.ingest(frames[i]);
            if (i == 12) {
                retroAt12 = res.retroactivelyUpdatedIndices;
            }
        }
        QCOMPARE(retroAt12, QVector<int>({10}));
        const QVector<FrameAnnotation> &anns = analyzer.annotations();
        for (int i = 0; i < anns.size(); ++i) {
            QCOMPARE(anns[i].hasFlag(AnnotationFlag::CadenceShift), i == 10);
        }
    }

    // 4) Jitter within tolerance (±15% around 200ms) -> zero false triggers
    {
        const qint64 dts[] = {
            200000, 195000, 205000, 190000, 210000, 200000,
            175000, 225000, 180000, 220000, 195000, 205000,
            172000, 228000, 200000
        };
        QVector<CANFrame> frames;
        qint64 t = 0;
        frames.append(makeFrame(0x303, payload, t));
        for (const qint64 dt : dts) {
            t += dt;
            frames.append(makeFrame(0x303, payload, t));
        }

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        for (const FrameAnnotation &ann : anns) {
            QVERIFY(!ann.hasFlag(AnnotationFlag::CadenceShift));
        }
    }
}

void TestFrameBehaviorAnalyzer::cadenceShiftMultiFrameMultiPeriodAndSustainedRateChange()
{
    using namespace FrameBehavior;

    AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = false;
    cfg.enableCadenceShift = true;
    cfg.cadenceWindowSize = 12;
    cfg.cadenceMinSamples = 6;
    cfg.cadenceDeviationPercent = 25.0;
    cfg.cadenceMaxBurstFrames = 8;
    cfg.enableRepeatBurst = false;

    const QByteArray payload = hexBytes("01 02 03 04 05 06 07 08");

    // 1) Multi-frame fast burst (3x 20ms + 140ms phase-locked tick + 200ms),
    //    followed shortly by a second spike (verifying baseline window was not polluted).
    {
        QVector<CANFrame> frames;
        qint64 t = 0;
        for (int i = 0; i < 10; ++i) {
            frames.append(makeFrame(0x310, payload, t));
            t += 200000LL;
        }
        // Burst at idx 10, 11, 12 (+20ms each), phase-locked tick at idx 13 (+140ms), baseline at idx 14 (+200ms)
        t = 9 * 200000LL;
        t += 20000LL;  frames.append(makeFrame(0x310, payload, t)); // 10
        t += 20000LL;  frames.append(makeFrame(0x310, payload, t)); // 11
        t += 20000LL;  frames.append(makeFrame(0x310, payload, t)); // 12
        t += 140000LL; frames.append(makeFrame(0x310, payload, t)); // 13 (phase-locked)
        t += 200000LL; frames.append(makeFrame(0x310, payload, t)); // 14 (baseline)
        // Follow-up spike at idx 15 (+20ms), timer-reset at idx 16 (+200ms)
        t += 20000LL;  frames.append(makeFrame(0x310, payload, t)); // 15
        t += 200000LL; frames.append(makeFrame(0x310, payload, t)); // 16

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        for (int i = 0; i < anns.size(); ++i) {
            const bool expected = (i == 10 || i == 11 || i == 12 || i == 15);
            QCOMPARE(anns[i].hasFlag(AnnotationFlag::CadenceShift), expected);
        }
    }

    // 2) Multi-period phase-locked recovery (k = 2): 200ms -> +260ms -> +140ms (sum=400ms=2*200ms) -> +200ms
    {
        QVector<CANFrame> frames;
        for (int i = 0; i < 10; ++i) {
            frames.append(makeFrame(0x311, payload, i * 200000LL));
        }
        qint64 t = 9 * 200000LL;
        t += 260000LL; frames.append(makeFrame(0x311, payload, t)); // 10 (delayed)
        t += 140000LL; frames.append(makeFrame(0x311, payload, t)); // 11 (phase-locked k=2)
        t += 200000LL; frames.append(makeFrame(0x311, payload, t)); // 12 (baseline)

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        for (int i = 0; i < anns.size(); ++i) {
            QCOMPARE(anns[i].hasFlag(AnnotationFlag::CadenceShift), i == 10);
        }
    }

    // 3) Sustained rate changes (200ms -> 50ms sustained, and 200ms -> 100ms sustained)
    //    must NOT false-trigger CadenceShift.
    for (const qint64 newPeriodUs : {50000LL, 100000LL}) {
        QVector<CANFrame> frames;
        qint64 t = 0;
        for (int i = 0; i < 10; ++i) {
            frames.append(makeFrame(0x312, payload, t));
            t += 200000LL;
        }
        t = 9 * 200000LL;
        for (int i = 0; i < 20; ++i) {
            t += newPeriodUs;
            frames.append(makeFrame(0x312, payload, t));
        }

        FrameBehaviorAnalyzer analyzer(cfg);
        const QVector<FrameAnnotation> anns = analyzer.analyze(frames);
        for (const FrameAnnotation &ann : anns) {
            QVERIFY(!ann.hasFlag(AnnotationFlag::CadenceShift));
        }
    }
}

void TestFrameBehaviorAnalyzer::repeatBurstEgmpCanFdWithRollingCounters()
{
    using namespace FrameBehavior;

    AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = true;
    cfg.minSamplesForCounterMask = 16;
    cfg.counterChurnThreshold = 0.80;
    cfg.enableCadenceShift = false;
    cfg.enableRepeatBurst = true;
    cfg.repeatBurstMinRepeats = 3;
    cfg.repeatBurstMaxRepeats = 3;

    // E-GMP 32-byte CAN-FD frames:
    // - D1 (byte 0) = alive counter (changes every frame)
    // - D2 (byte 1) = CRC-8-like churn (changes every frame)
    // - D5 (byte 4) = 00 for frames 0..19, 08 for frames 20..22 (x3), 00 for frames 23..26
    QVector<CANFrame> frames;
    for (int i = 0; i < 27; ++i) {
        QByteArray p(32, '\0');
        p[0] = static_cast<char>(i & 0xFF);
        p[1] = static_cast<char>((i * 73 + 19) & 0xFF);
        p[4] = static_cast<char>((i >= 20 && i <= 22) ? 0x08 : 0x00);
        frames.append(makeFrame(0x1E5, p, i * 20000LL));
    }

    // Batch mode
    FrameBehaviorAnalyzer batchAnalyzer(cfg);
    const QVector<FrameAnnotation> batchAnns = batchAnalyzer.analyze(frames);
    QCOMPARE(batchAnns.size(), 27);
    QCOMPARE(batchAnalyzer.autoCounterByteMask(0, 0x1E5), uint64_t{(1ULL << 0) | (1ULL << 1)});
    for (int i = 0; i < 27; ++i) {
        const bool expected = (i >= 20 && i <= 22);
        QCOMPARE(batchAnns[i].hasFlag(AnnotationFlag::RepeatBurst), expected);
    }

    // Incremental live mode: retroactively sets RepeatBurst on frames 20, 21, 22
    // as soon as frame 23 (first frame of trailing 00 run) arrives.
    FrameBehaviorAnalyzer liveAnalyzer(cfg);
    for (int i = 0; i < 27; ++i) {
        const IngestResult res = liveAnalyzer.ingest(frames[i]);
        if (i == 23) {
            QCOMPARE(res.retroactivelyUpdatedIndices, QVector<int>({20, 21, 22}));
        } else {
            QVERIFY(res.retroactivelyUpdatedIndices.isEmpty());
        }
    }
    const QVector<FrameAnnotation> &liveAnns = liveAnalyzer.annotations();
    for (int i = 0; i < 27; ++i) {
        const bool expected = (i >= 20 && i <= 22);
        QCOMPARE(liveAnns[i].hasFlag(AnnotationFlag::RepeatBurst), expected);
    }

    // Verify configurable range 3..5 accepts 4-frame burst and rejects initial run with no preceding run
    QVector<CANFrame> fourFrames;
    for (int i = 0; i < 10; ++i) {
        QByteArray p(8, '\0');
        if (i < 3) {
            p[0] = 0x01; // No preceding run -> must NOT trigger RepeatBurst
        } else if (i < 7) {
            p[0] = 0x02; // 4-frame burst preceded by 01 and followed by 03
        } else {
            p[0] = 0x03;
        }
        fourFrames.append(makeFrame(0x250, p, i * 10000LL));
    }

    cfg.autoIgnoreCounters = false;
    cfg.repeatBurstMinRepeats = 3;
    cfg.repeatBurstMaxRepeats = 5;
    FrameBehaviorAnalyzer rangeAnalyzer(cfg);
    const QVector<FrameAnnotation> rangeAnns = rangeAnalyzer.analyze(fourFrames);
    for (int i = 0; i < 10; ++i) {
        const bool expected = (i >= 3 && i <= 6);
        QCOMPARE(rangeAnns[i].hasFlag(AnnotationFlag::RepeatBurst), expected);
    }
}

void TestFrameBehaviorAnalyzer::perIdContextWindowExpansion()
{
    using namespace FrameBehavior;

    AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = false;
    cfg.enableCadenceShift = false;
    cfg.enableRepeatBurst = true;
    cfg.repeatBurstMinRepeats = 3;
    cfg.repeatBurstMaxRepeats = 3;

    // Interleave 0x500 (bus 0) with noise ID 0x100 (bus 0) and 0x500 on bus 1:
    // idx 0: 0x500 bus 0 Idle (00)
    // idx 1: 0x500 bus 0 Idle (00)   <-- should become ContextFrame (-1)
    // idx 2: 0x100 bus 0 noise
    // idx 3: 0x500 bus 0 Cmd  (08)   <-- RepeatBurst
    // idx 4: 0x500 bus 1 Idle (00)   <-- different bus, untouched
    // idx 5: 0x500 bus 0 Cmd  (08)   <-- RepeatBurst
    // idx 6: 0x500 bus 0 Cmd  (08)   <-- RepeatBurst
    // idx 7: 0x100 bus 0 noise
    // idx 8: 0x500 bus 0 Idle (00)   <-- should become ContextFrame (+1)
    // idx 9: 0x500 bus 0 Idle (00)   <-- outside +-1 context
    QVector<CANFrame> frames;
    frames.append(makeFrame(0x500, hexBytes("00"), 1000, 0));
    frames.append(makeFrame(0x500, hexBytes("00"), 2000, 0));
    frames.append(makeFrame(0x100, hexBytes("AA"), 2500, 0));
    frames.append(makeFrame(0x500, hexBytes("08"), 3000, 0));
    frames.append(makeFrame(0x500, hexBytes("00"), 3500, 1));
    frames.append(makeFrame(0x500, hexBytes("08"), 4000, 0));
    frames.append(makeFrame(0x500, hexBytes("08"), 5000, 0));
    frames.append(makeFrame(0x100, hexBytes("BB"), 5500, 0));
    frames.append(makeFrame(0x500, hexBytes("00"), 6000, 0));
    frames.append(makeFrame(0x500, hexBytes("00"), 7000, 0));

    FrameBehaviorAnalyzer analyzer(cfg);
    QVector<FrameAnnotation> anns = analyzer.analyze(frames);

    FrameBehaviorAnalyzer::applyPerIdContextWindow(
        frames, anns, AnnotationFlag::RepeatBurst, 1);

    QVERIFY(!anns[0].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(anns[1].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(!anns[2].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(anns[3].hasFlag(AnnotationFlag::RepeatBurst));
    QVERIFY(!anns[3].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(!anns[4].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(anns[5].hasFlag(AnnotationFlag::RepeatBurst));
    QVERIFY(!anns[5].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(anns[6].hasFlag(AnnotationFlag::RepeatBurst));
    QVERIFY(!anns[6].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(!anns[7].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(anns[8].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(!anns[9].hasFlag(AnnotationFlag::ContextFrame));

    // Re-applying with radius=0 clears ContextFrame idempotently
    FrameBehaviorAnalyzer::applyPerIdContextWindow(
        frames, anns, AnnotationFlag::RepeatBurst, 0);
    for (const FrameAnnotation &ann : anns) {
        QVERIFY(!ann.hasFlag(AnnotationFlag::ContextFrame));
    }

    // Suppressed frames must NOT be marked ContextFrame; visible neighbors receive ContextFrame instead.
    anns[1].flags |= AnnotationFlag::SuppressedKnownNoise;
    anns[8].flags |= AnnotationFlag::ExcludedByRule;
    FrameBehaviorAnalyzer::applyPerIdContextWindow(
        frames, anns, AnnotationFlag::RepeatBurst, 1);
    QVERIFY(anns[0].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(!anns[1].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(!anns[8].hasFlag(AnnotationFlag::ContextFrame));
    QVERIFY(anns[9].hasFlag(AnnotationFlag::ContextFrame));
}

void TestFrameBehaviorAnalyzer::edgeCasesEmptyZeroTimestampAndBitmaskHelper()
{
    using namespace FrameBehavior;

    FrameBehaviorAnalyzer analyzer;
    QVERIFY(analyzer.analyze({}).isEmpty());

    // Zero / duplicate timestamps must not crash or false-trigger CadenceShift
    QVector<CANFrame> zeroTsFrames;
    for (int i = 0; i < 12; ++i) {
        zeroTsFrames.append(makeFrame(0x123, hexBytes("01 02"), 0));
    }
    const QVector<FrameAnnotation> anns = analyzer.analyze(zeroTsFrames);
    QCOMPARE(anns.size(), 12);
    for (const FrameAnnotation &ann : anns) {
        QVERIFY(!ann.hasFlag(AnnotationFlag::CadenceShift));
    }

    // bitmaskToByteArray helper
    const QByteArray maskArr =
        FrameBehaviorAnalyzer::bitmaskToByteArray((1ULL << 1) | (1ULL << 4), 6);
    QCOMPARE(maskArr.size(), 6);
    QCOMPARE(maskArr.at(0), '\0');
    QCOMPARE(maskArr.at(1), '\x01');
    QCOMPARE(maskArr.at(2), '\0');
    QCOMPARE(maskArr.at(3), '\0');
    QCOMPARE(maskArr.at(4), '\x01');
    QCOMPARE(maskArr.at(5), '\0');
    QVERIFY(FrameBehaviorAnalyzer::bitmaskToByteArray(0xFF, 0).isEmpty());
}
