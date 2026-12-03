#ifndef FRAMEBEHAVIORANALYZER_H
#define FRAMEBEHAVIORANALYZER_H

// SavvyLens headers
#include "can/can_structs.h"
#include "query/canqueryrule.h"

// Qt headers
#include <QByteArray>
#include <QFlags>
#include <QVector>

// C++ standard-library headers
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <unordered_map>

namespace FrameBehavior {

enum class RuleMode {
    Include,
    Exclude
};

enum class AnnotationFlag : uint32_t {
    None                 = 0x00,
    RuleMatched          = 0x01,
    ExcludedByRule       = 0x02,
    SuppressedKnownNoise = 0x04,
    CadenceShift         = 0x08,
    RepeatBurst          = 0x10,
    ContextFrame         = 0x20
};
Q_DECLARE_FLAGS(AnnotationFlags, AnnotationFlag)

struct FrameKey {
    int bus = 0;
    uint32_t frameId = 0;

    bool operator==(const FrameKey &other) const noexcept
    {
        return bus == other.bus && frameId == other.frameId;
    }
};

struct FrameKeyHash {
    std::size_t operator()(const FrameKey &key) const noexcept
    {
        const std::size_t h1 = static_cast<std::size_t>(static_cast<uint32_t>(key.bus)) * 2654435761u;
        const std::size_t h2 = static_cast<std::size_t>(key.frameId);
        return h1 ^ (h2 + 0x9e3779b9u + (h1 << 6) + (h1 >> 2));
    }
};

struct AnalyzerConfig {
    // 1. Rolling counter / CRC high-churn masking
    bool autoIgnoreCounters = true;
    int minSamplesForCounterMask = 16;
    double counterChurnThreshold = 0.80; // Classified as counter when changeRatio > threshold

    // 2. Rule & transition evaluation
    CanQuery::RuleSet ruleSet;
    RuleMode ruleMode = RuleMode::Include;

    // 3. Steady-state cadence shift detector
    bool enableCadenceShift = true;
    int cadenceWindowSize = 12;
    int cadenceMinSamples = 6;
    double cadenceDeviationPercent = 25.0;
    double cadenceMaxBaselineMadRatio = 0.15;
    int cadenceMaxBurstFrames = 8;

    // 4. E-GMP repeat-burst detector (Change -> Repeat N times -> Change)
    bool enableRepeatBurst = true;
    int repeatBurstMinRepeats = 3;
    int repeatBurstMaxRepeats = 3;
};

struct FrameAnnotation {
    AnnotationFlags flags = AnnotationFlag::None;
    uint64_t rawChangedByteMask = 0;
    uint64_t ignoredByteMask = 0;
    uint64_t effectiveChangedByteMask = 0;
    qint64 deltaTimeUs = -1;
    qint64 baselinePeriodUs = -1;
    int prevSameIdIndex = -1;

    bool hasFlag(AnnotationFlag flag) const noexcept
    {
        return flags.testFlag(flag);
    }

    bool isSuppressed() const noexcept
    {
        return flags.testFlag(AnnotationFlag::SuppressedKnownNoise) ||
               flags.testFlag(AnnotationFlag::ExcludedByRule);
    }
};

struct IngestResult {
    int frameIndex = -1;
    FrameAnnotation annotation;
    QVector<int> retroactivelyUpdatedIndices;
};

class FrameBehaviorAnalyzer
{
public:
    explicit FrameBehaviorAnalyzer(const AnalyzerConfig &config = AnalyzerConfig{});

    void setConfig(const AnalyzerConfig &config);
    const AnalyzerConfig &config() const noexcept { return m_config; }

    void setManualIgnoredByteMask(int bus, uint32_t frameId, uint64_t mask);
    void clearManualIgnoredByteMasks();
    uint64_t manualIgnoredByteMask(int bus, uint32_t frameId) const noexcept;
    uint64_t autoCounterByteMask(int bus, uint32_t frameId) const noexcept;
    uint64_t effectiveIgnoredByteMask(int bus, uint32_t frameId) const noexcept;

    void reset();

    // O(N) sequential analysis over a captured frame buffer.
    QVector<FrameAnnotation> analyze(const QVector<CANFrame> &frames);

    // Incremental O(1)-amortized live frame ingestion per (bus, frameId).
    IngestResult ingest(const CANFrame &frame);

    const QVector<FrameAnnotation> &annotations() const noexcept { return m_annotations; }

    // Marks up to `radius` immediately preceding and following frames of the same
    // (bus, frameId) as ContextFrame for every non-suppressed frame matching `targetFlags`.
    static void applyPerIdContextWindow(const QVector<CANFrame> &frames,
                                        QVector<FrameAnnotation> &annotations,
                                        AnnotationFlags targetFlags,
                                        int radius = 1);

    // Converts a 64-bit byte mask into a per-byte (0/1) QByteArray of length `payloadLength`.
    static QByteArray bitmaskToByteArray(uint64_t mask, int payloadLength);

    // Evaluates a single (prevPayload -> currPayload) transition against `ignoredMask`
    // and `ruleSet` without allocating per-frame history.
    static FrameAnnotation evaluateTransition(
        uint32_t frameId,
        const QByteArray &currPayload,
        const QByteArray *prevPayload,
        uint64_t ignoredMask,
        const CanQuery::RuleSet &ruleSet = CanQuery::RuleSet{},
        RuleMode ruleMode = RuleMode::Include) noexcept;

private:
    static constexpr int kMaxCanFdBytes = 64;

    struct IdState {
        bool hasPrev = false;
        QByteArray prevPayload;
        qint64 prevTimestampUs = 0;
        int prevFrameIndex = -1;

        // Rolling counter / CRC churn statistics
        std::array<uint32_t, kMaxCanFdBytes> byteTransitionCounts{};
        std::array<uint32_t, kMaxCanFdBytes> byteChangeCounts{};
        uint64_t autoCounterMask = 0;
        bool autoCounterMaskSeeded = false;

        // Steady-state cadence shift state
        std::deque<qint64> deltaWindowUs;
        QVector<int> pendingCadenceFrames;
        QVector<qint64> pendingCadenceDts;
        qint64 pendingCadenceBaselineUs = -1;
        qint64 pendingCadenceSumUs = 0;
        bool hasPendingPhaseLock = false;
        int pendingPhaseLockIndex = -1;
        qint64 pendingPhaseLockDtUs = 0;

        // Repeat-burst state (Change -> Repeat N -> Change)
        bool hasPreviousRun = false;
        QByteArray currentRunPayload;
        int currentRunLength = 0;
        QVector<int> currentRunFrameIndices;
    };

    void precomputeAutoCounterMasks(const QVector<CANFrame> &frames);
    void updateCounterMaskOnline(IdState &state,
                                 const QByteArray &prevPayload,
                                 const QByteArray &currPayload) const noexcept;
    void evaluateRules(uint32_t frameId,
                       const QByteArray &currPayload,
                       const QByteArray *prevPayload,
                       uint64_t ignoredMask,
                       FrameAnnotation &annotation) const noexcept;
    void evaluateCadence(IdState &state,
                         int frameIndex,
                         qint64 dtUs,
                         FrameAnnotation &annotation,
                         QVector<int> &retroUpdated);
    void evaluateRepeatBurst(IdState &state,
                             int frameIndex,
                             const QByteArray &currPayload,
                             uint64_t ignoredMask,
                             QVector<int> &retroUpdated);

    AnalyzerConfig m_config;
    std::unordered_map<FrameKey, uint64_t, FrameKeyHash> m_manualIgnoredMasks;
    std::unordered_map<FrameKey, IdState, FrameKeyHash> m_idStates;
    QVector<FrameAnnotation> m_annotations;
};

// Bounded O(1)-memory per-key incremental behavior tracker for live aggregate sessions.
class KeyBehaviorTracker
{
public:
    KeyBehaviorTracker() = default;

    void ingest(const CANFrame &frame,
                const AnalyzerConfig &config = AnalyzerConfig{});
    void clear() noexcept;

    uint64_t autoCounterMask() const noexcept { return m_autoCounterMask; }
    bool hasCadenceShift() const noexcept { return m_hasCadenceShift; }
    bool hasRepeatBurst(bool autoIgnoreCounters = true) const noexcept
    {
        return autoIgnoreCounters ? m_maskedBurst.detected : m_rawBurst.detected;
    }

private:
    static constexpr int kMaxCanFdBytes = 64;

    struct BurstRunState {
        bool hasPreviousRun = false;
        QByteArray currentRunPayload;
        int currentRunLength = 0;
        bool detected = false;
    };

    void updateCounterMask(const QByteArray &prevPayload,
                           const QByteArray &currPayload,
                           const AnalyzerConfig &config) noexcept;
    void updateCadence(qint64 dtUs, const AnalyzerConfig &config);
    static void updateBurstRun(BurstRunState &run,
                               const QByteArray &currPayload,
                               uint64_t ignoredMask,
                               int minRepeats,
                               int maxRepeats);

    bool m_hasPrev = false;
    QByteArray m_prevPayload;
    qint64 m_prevTimestampUs = 0;

    std::array<uint32_t, kMaxCanFdBytes> m_byteTransitionCounts{};
    std::array<uint32_t, kMaxCanFdBytes> m_byteChangeCounts{};
    uint64_t m_autoCounterMask = 0;

    std::deque<qint64> m_deltaWindowUs;
    QVector<qint64> m_pendingCadenceDts;
    qint64 m_pendingCadenceBaselineUs = -1;
    qint64 m_pendingCadenceSumUs = 0;
    bool m_hasPendingPhaseLock = false;
    qint64 m_pendingPhaseLockDtUs = 0;
    bool m_hasCadenceShift = false;

    BurstRunState m_maskedBurst;
    BurstRunState m_rawBurst;
};

} // namespace FrameBehavior

Q_DECLARE_OPERATORS_FOR_FLAGS(FrameBehavior::AnnotationFlags)

#endif // FRAMEBEHAVIORANALYZER_H
