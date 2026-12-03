#include "analysis/framebehavioranalyzer.h"

// C++ standard-library headers
#include <algorithm>
#include <cmath>
#include <vector>

namespace FrameBehavior {

namespace {

qint64 frameTimestampUs(const CANFrame &frame) noexcept
{
    return frame.timeStamp().seconds() * 1000000LL + frame.timeStamp().microSeconds();
}

uint64_t computeRawChangedByteMask(const QByteArray &prev,
                                   const QByteArray &curr) noexcept
{
    uint64_t mask = 0;
    const int maxLen = std::min(64, std::max(prev.size(), curr.size()));
    for (int i = 0; i < maxLen; ++i) {
        if (i >= prev.size() || i >= curr.size() || prev.at(i) != curr.at(i)) {
            mask |= (1ULL << i);
        }
    }
    return mask;
}

bool payloadsEqualModuloMask(const QByteArray &a,
                             const QByteArray &b,
                             uint64_t ignoredMask) noexcept
{
    if (a.size() != b.size()) {
        return false;
    }
    const int len = a.size();
    for (int i = 0; i < len; ++i) {
        if (i < 64 && (ignoredMask & (1ULL << i)) != 0ULL) {
            continue;
        }
        if (a.at(i) != b.at(i)) {
            return false;
        }
    }
    return true;
}

bool matchPayloadPattern(const QVector<int> &pattern,
                         const QByteArray &payload) noexcept
{
    if (pattern.isEmpty()) {
        return true;
    }
    const int patLen = pattern.size();
    const int payloadLen = payload.size();
    if (patLen > payloadLen) {
        return false;
    }
    for (int offset = 0; offset <= payloadLen - patLen; ++offset) {
        bool allMatch = true;
        for (int i = 0; i < patLen; ++i) {
            const int expected = pattern.at(i);
            if (expected >= 0 &&
                static_cast<unsigned char>(payload.at(offset + i)) != expected) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) {
            return true;
        }
    }
    return false;
}

bool evaluateRule(const CanQuery::Rule &rule,
                  uint32_t frameId,
                  const QByteArray &currPayload,
                  const QByteArray *prevPayload,
                  uint64_t ignoredMask,
                  bool &outHasTransitionClause,
                  uint64_t &outMatchedTransitionMask) noexcept
{
    outHasTransitionClause = false;
    outMatchedTransitionMask = 0;

    if (rule.canId.has_value() && frameId != *rule.canId) {
        return false;
    }

    if (!matchPayloadPattern(rule.payloadPattern, currPayload)) {
        return false;
    }

    uint64_t transitionMask = 0;
    for (const CanQuery::ByteClause &clause : rule.clauses) {
        if (clause.kind == CanQuery::ClauseKind::StaticByte) {
            if (!clause.matches(currPayload, prevPayload)) {
                return false;
            }
            continue;
        }

        // ByteTransition clause
        outHasTransitionClause = true;
        if (prevPayload == nullptr) {
            return false;
        }

        const bool isWildcardTransition =
            (clause.byteIndex < 0 || clause.fromValue < 0 || clause.toValue < 0);

        const auto matchesByteAt = [&](int k) noexcept -> bool {
            if (k < 0 || k >= prevPayload->size() || k >= currPayload.size()) {
                return false;
            }
            if (isWildcardTransition && k < 64 && (ignoredMask & (1ULL << k)) != 0ULL) {
                return false;
            }
            const int prevByte = static_cast<unsigned char>(prevPayload->at(k));
            const int currByte = static_cast<unsigned char>(currPayload.at(k));
            const bool prevOk = (clause.fromValue < 0) || (prevByte == clause.fromValue);
            const bool currOk = (clause.toValue < 0) || (currByte == clause.toValue);
            const bool changedOk = (clause.fromValue >= 0 && clause.toValue >= 0) ||
                                   (prevByte != currByte);
            return prevOk && currOk && changedOk;
        };

        uint64_t clauseMask = 0;
        if (clause.byteIndex >= 0) {
            if (!matchesByteAt(clause.byteIndex)) {
                return false;
            }
            if (clause.byteIndex < 64) {
                clauseMask |= (1ULL << clause.byteIndex);
            }
        } else {
            const int limit = std::min(prevPayload->size(), currPayload.size());
            bool anyMatched = false;
            for (int k = 0; k < limit; ++k) {
                if (matchesByteAt(k)) {
                    anyMatched = true;
                    if (k < 64) {
                        clauseMask |= (1ULL << k);
                    }
                }
            }
            if (!anyMatched) {
                return false;
            }
        }
        transitionMask |= clauseMask;
    }

    outMatchedTransitionMask = transitionMask;
    return true;
}

qint64 computeMedian(std::vector<qint64> &values) noexcept
{
    if (values.empty()) {
        return 0;
    }
    std::sort(values.begin(), values.end());
    const std::size_t n = values.size();
    if (n % 2 == 1) {
        return values[n / 2];
    }
    return (values[n / 2 - 1] + values[n / 2]) / 2;
}

void appendUniqueIndex(QVector<int> &indices, int index)
{
    if (!indices.contains(index)) {
        indices.append(index);
    }
}

void evaluateRuleSet(const CanQuery::RuleSet &ruleSet,
                     RuleMode ruleMode,
                     uint32_t frameId,
                     const QByteArray &currPayload,
                     const QByteArray *prevPayload,
                     uint64_t ignoredMask,
                     FrameAnnotation &annotation) noexcept
{
    if (ruleSet.rules.isEmpty()) {
        return;
    }

    const bool invertAll = (ruleMode == RuleMode::Exclude) ^ ruleSet.queryNegated;

    bool matchedInclude = false;
    bool matchedStaticExclude = false;
    bool matchedTransitionExclude = false;
    uint64_t explainedTransitionMask = 0;

    for (const CanQuery::Rule &rule : ruleSet.rules) {
        const bool isExcludeRule = rule.negated ^ invertAll;

        bool hasTransitionClause = false;
        uint64_t ruleTransitionMask = 0;
        const bool matched = evaluateRule(rule,
                                          frameId,
                                          currPayload,
                                          prevPayload,
                                          ignoredMask,
                                          hasTransitionClause,
                                          ruleTransitionMask);
        if (!matched) {
            continue;
        }

        if (isExcludeRule) {
            if (hasTransitionClause) {
                matchedTransitionExclude = true;
                explainedTransitionMask |= ruleTransitionMask;
            } else {
                matchedStaticExclude = true;
            }
        } else {
            matchedInclude = true;
        }
    }

    if (matchedStaticExclude) {
        annotation.flags |= AnnotationFlag::ExcludedByRule;
    }

    if (matchedTransitionExclude) {
        annotation.effectiveChangedByteMask &= ~explainedTransitionMask;
        if (annotation.effectiveChangedByteMask == 0ULL) {
            annotation.flags |= AnnotationFlag::SuppressedKnownNoise;
        }
    }

    if (matchedInclude && !annotation.isSuppressed()) {
        annotation.flags |= AnnotationFlag::RuleMatched;
    }
}

} // namespace

FrameBehaviorAnalyzer::FrameBehaviorAnalyzer(const AnalyzerConfig &config)
    : m_config(config)
{
}

void FrameBehaviorAnalyzer::setConfig(const AnalyzerConfig &config)
{
    m_config = config;
}

void FrameBehaviorAnalyzer::setManualIgnoredByteMask(int bus, uint32_t frameId, uint64_t mask)
{
    const FrameKey key{bus, frameId};
    if (mask == 0ULL) {
        m_manualIgnoredMasks.erase(key);
    } else {
        m_manualIgnoredMasks[key] = mask;
    }
}

void FrameBehaviorAnalyzer::clearManualIgnoredByteMasks()
{
    m_manualIgnoredMasks.clear();
}

uint64_t FrameBehaviorAnalyzer::manualIgnoredByteMask(int bus, uint32_t frameId) const noexcept
{
    const auto it = m_manualIgnoredMasks.find(FrameKey{bus, frameId});
    return (it != m_manualIgnoredMasks.end()) ? it->second : 0ULL;
}

uint64_t FrameBehaviorAnalyzer::autoCounterByteMask(int bus, uint32_t frameId) const noexcept
{
    const auto it = m_idStates.find(FrameKey{bus, frameId});
    return (it != m_idStates.end()) ? it->second.autoCounterMask : 0ULL;
}

uint64_t FrameBehaviorAnalyzer::effectiveIgnoredByteMask(int bus, uint32_t frameId) const noexcept
{
    const uint64_t autoMask = m_config.autoIgnoreCounters ? autoCounterByteMask(bus, frameId) : 0ULL;
    return autoMask | manualIgnoredByteMask(bus, frameId);
}

void FrameBehaviorAnalyzer::reset()
{
    m_idStates.clear();
    m_annotations.clear();
}

void FrameBehaviorAnalyzer::precomputeAutoCounterMasks(const QVector<CANFrame> &frames)
{
    if (!m_config.autoIgnoreCounters || frames.isEmpty()) {
        return;
    }

    struct CounterScan {
        bool hasPrev = false;
        QByteArray prevPayload;
        std::array<uint32_t, kMaxCanFdBytes> transitions{};
        std::array<uint32_t, kMaxCanFdBytes> changes{};
    };

    std::unordered_map<FrameKey, CounterScan, FrameKeyHash> scans;
    for (const CANFrame &frame : frames) {
        const FrameKey key{frame.bus, frame.frameId()};
        CounterScan &scan = scans[key];
        const QByteArray payload = frame.payload();
        if (scan.hasPrev) {
            const int commonLen = std::min(kMaxCanFdBytes,
                                           std::min(scan.prevPayload.size(), payload.size()));
            for (int b = 0; b < commonLen; ++b) {
                ++scan.transitions[b];
                if (scan.prevPayload.at(b) != payload.at(b)) {
                    ++scan.changes[b];
                }
            }
        }
        scan.prevPayload = payload;
        scan.hasPrev = true;
    }

    const uint32_t minSamples = static_cast<uint32_t>(std::max(1, m_config.minSamplesForCounterMask));
    for (const auto &entry : scans) {
        uint64_t mask = 0;
        for (int b = 0; b < kMaxCanFdBytes; ++b) {
            const uint32_t t = entry.second.transitions[b];
            if (t >= minSamples) {
                const double ratio = static_cast<double>(entry.second.changes[b]) /
                                     static_cast<double>(t);
                if (ratio > m_config.counterChurnThreshold) {
                    mask |= (1ULL << b);
                }
            }
        }
        IdState &state = m_idStates[entry.first];
        state.autoCounterMask = mask;
        state.autoCounterMaskSeeded = true;
    }
}

void FrameBehaviorAnalyzer::updateCounterMaskOnline(IdState &state,
                                                    const QByteArray &prevPayload,
                                                    const QByteArray &currPayload) const noexcept
{
    const int commonLen = std::min(kMaxCanFdBytes,
                                   std::min(prevPayload.size(), currPayload.size()));
    const uint32_t minSamples = static_cast<uint32_t>(std::max(1, m_config.minSamplesForCounterMask));

    for (int b = 0; b < commonLen; ++b) {
        ++state.byteTransitionCounts[b];
        if (prevPayload.at(b) != currPayload.at(b)) {
            ++state.byteChangeCounts[b];
        }
        if (!state.autoCounterMaskSeeded && state.byteTransitionCounts[b] >= minSamples) {
            const double ratio = static_cast<double>(state.byteChangeCounts[b]) /
                                 static_cast<double>(state.byteTransitionCounts[b]);
            if (ratio > m_config.counterChurnThreshold) {
                state.autoCounterMask |= (1ULL << b);
            } else {
                state.autoCounterMask &= ~(1ULL << b);
            }
        }
    }
}

void FrameBehaviorAnalyzer::evaluateRules(uint32_t frameId,
                                          const QByteArray &currPayload,
                                          const QByteArray *prevPayload,
                                          uint64_t ignoredMask,
                                          FrameAnnotation &annotation) const noexcept
{
    evaluateRuleSet(m_config.ruleSet,
                    m_config.ruleMode,
                    frameId,
                    currPayload,
                    prevPayload,
                    ignoredMask,
                    annotation);
}

void FrameBehaviorAnalyzer::evaluateCadence(IdState &state,
                                            int frameIndex,
                                            qint64 dtUs,
                                            FrameAnnotation &annotation,
                                            QVector<int> &retroUpdated)
{
    if (!m_config.enableCadenceShift || dtUs <= 0) {
        return;
    }

    const int minSamples = std::max(2, m_config.cadenceMinSamples);
    const int windowSize = std::max(minSamples, m_config.cadenceWindowSize);
    const double devRatio = std::max(0.0, m_config.cadenceDeviationPercent) / 100.0;
    const int maxBurstFrames = std::max(1, m_config.cadenceMaxBurstFrames);

    const auto pushDelta = [&](qint64 valueUs) {
        state.deltaWindowUs.push_back(valueUs);
        while (static_cast<int>(state.deltaWindowUs.size()) > windowSize) {
            state.deltaWindowUs.pop_front();
        }
    };

    const auto clearPending = [&]() {
        state.pendingCadenceFrames.clear();
        state.pendingCadenceDts.clear();
        state.pendingCadenceBaselineUs = -1;
        state.pendingCadenceSumUs = 0;
        state.hasPendingPhaseLock = false;
        state.pendingPhaseLockIndex = -1;
        state.pendingPhaseLockDtUs = 0;
    };

    if (static_cast<int>(state.deltaWindowUs.size()) < minSamples) {
        pushDelta(dtUs);
        return;
    }

    std::vector<qint64> sorted(state.deltaWindowUs.begin(), state.deltaWindowUs.end());
    const qint64 medianUs = computeMedian(sorted);

    std::vector<qint64> absDevs;
    absDevs.reserve(sorted.size());
    for (const qint64 v : sorted) {
        absDevs.push_back(std::llabs(v - medianUs));
    }
    const qint64 madUs = computeMedian(absDevs);

    const bool isSteady =
        (medianUs > 0) &&
        (static_cast<double>(madUs) / static_cast<double>(medianUs) <=
         m_config.cadenceMaxBaselineMadRatio);

    if (isSteady) {
        annotation.baselinePeriodUs = medianUs;
    }

    if (!state.pendingCadenceFrames.isEmpty()) {
        const qint64 base = state.pendingCadenceBaselineUs;
        const double toleranceUs = devRatio * static_cast<double>(base);
        const bool directRecovery =
            (base > 0) &&
            (std::fabs(static_cast<double>(dtUs - base)) <= toleranceUs);

        if (directRecovery) {
            for (const int idx : state.pendingCadenceFrames) {
                if (idx >= 0 && idx < m_annotations.size()) {
                    m_annotations[idx].flags |= AnnotationFlag::CadenceShift;
                    appendUniqueIndex(retroUpdated, idx);
                }
            }
            clearPending();
            pushDelta(dtUs);
            return;
        }

        if (state.hasPendingPhaseLock) {
            state.pendingCadenceFrames.append(state.pendingPhaseLockIndex);
            state.pendingCadenceDts.append(state.pendingPhaseLockDtUs);
            state.pendingCadenceSumUs += state.pendingPhaseLockDtUs;
            state.hasPendingPhaseLock = false;
            state.pendingPhaseLockIndex = -1;
            state.pendingPhaseLockDtUs = 0;
        }

        const qint64 totalUs = state.pendingCadenceSumUs + dtUs;
        const qint64 k = (base > 0)
                             ? std::max<qint64>(1, static_cast<qint64>(std::llround(
                                                       static_cast<double>(totalUs) /
                                                       static_cast<double>(base))))
                             : 1;
        const bool phaseLockedTick =
            (base > 0) &&
            (std::fabs(static_cast<double>(totalUs - k * base)) <= toleranceUs);

        if (phaseLockedTick && state.pendingCadenceFrames.size() <= maxBurstFrames) {
            state.hasPendingPhaseLock = true;
            state.pendingPhaseLockIndex = frameIndex;
            state.pendingPhaseLockDtUs = dtUs;
            return;
        }

        if (state.pendingCadenceFrames.size() < maxBurstFrames) {
            state.pendingCadenceFrames.append(frameIndex);
            state.pendingCadenceDts.append(dtUs);
            state.pendingCadenceSumUs += dtUs;
            return;
        }

        // Sustained rate change rather than a transient cadence shift:
        // flush buffered intervals into the rolling window so the baseline adapts.
        for (const qint64 pendingDt : state.pendingCadenceDts) {
            pushDelta(pendingDt);
        }
        pushDelta(dtUs);
        clearPending();
        return;
    }

    if (isSteady) {
        const double relDev =
            std::fabs(static_cast<double>(dtUs - medianUs)) / static_cast<double>(medianUs);
        if (relDev > devRatio) {
            state.pendingCadenceFrames.append(frameIndex);
            state.pendingCadenceDts.append(dtUs);
            state.pendingCadenceBaselineUs = medianUs;
            state.pendingCadenceSumUs = dtUs;
            return;
        }
    }

    pushDelta(dtUs);
}

void FrameBehaviorAnalyzer::evaluateRepeatBurst(IdState &state,
                                                int frameIndex,
                                                const QByteArray &currPayload,
                                                uint64_t ignoredMask,
                                                QVector<int> &retroUpdated)
{
    if (!m_config.enableRepeatBurst ||
        m_config.repeatBurstMinRepeats < 1 ||
        m_config.repeatBurstMaxRepeats < m_config.repeatBurstMinRepeats) {
        return;
    }

    if (state.currentRunLength == 0) {
        state.hasPreviousRun = false;
        state.currentRunPayload = currPayload;
        state.currentRunLength = 1;
        state.currentRunFrameIndices.clear();
        state.currentRunFrameIndices.append(frameIndex);
        return;
    }

    if (payloadsEqualModuloMask(state.currentRunPayload, currPayload, ignoredMask)) {
        ++state.currentRunLength;
        if (state.currentRunLength <= m_config.repeatBurstMaxRepeats) {
            state.currentRunFrameIndices.append(frameIndex);
        } else {
            state.currentRunFrameIndices.clear();
        }
        return;
    }

    // Payload changed modulo ignoredMask -> finalize previous run
    if (state.hasPreviousRun &&
        state.currentRunLength >= m_config.repeatBurstMinRepeats &&
        state.currentRunLength <= m_config.repeatBurstMaxRepeats) {
        for (const int idx : state.currentRunFrameIndices) {
            if (idx >= 0 && idx < m_annotations.size()) {
                m_annotations[idx].flags |= AnnotationFlag::RepeatBurst;
                appendUniqueIndex(retroUpdated, idx);
            }
        }
    }

    state.hasPreviousRun = true;
    state.currentRunPayload = currPayload;
    state.currentRunLength = 1;
    state.currentRunFrameIndices.clear();
    state.currentRunFrameIndices.append(frameIndex);
}

QVector<FrameAnnotation> FrameBehaviorAnalyzer::analyze(const QVector<CANFrame> &frames)
{
    reset();
    m_annotations.reserve(frames.size());
    precomputeAutoCounterMasks(frames);

    for (const CANFrame &frame : frames) {
        ingest(frame);
    }

    for (auto &entry : m_idStates) {
        entry.second.autoCounterMaskSeeded = false;
    }

    return m_annotations;
}

IngestResult FrameBehaviorAnalyzer::ingest(const CANFrame &frame)
{
    const int frameIndex = m_annotations.size();
    const FrameKey key{frame.bus, frame.frameId()};
    IdState &state = m_idStates[key];

    const QByteArray currPayload = frame.payload();
    const qint64 currTimestampUs = frameTimestampUs(frame);

    FrameAnnotation annotation;
    QVector<int> retroUpdated;

    if (state.hasPrev) {
        annotation.prevSameIdIndex = state.prevFrameIndex;
        annotation.deltaTimeUs = currTimestampUs - state.prevTimestampUs;

        updateCounterMaskOnline(state, state.prevPayload, currPayload);
        annotation.rawChangedByteMask = computeRawChangedByteMask(state.prevPayload, currPayload);
    }

    const uint64_t ignoredMask =
        (m_config.autoIgnoreCounters ? state.autoCounterMask : 0ULL) |
        manualIgnoredByteMask(frame.bus, frame.frameId());

    annotation.ignoredByteMask = ignoredMask;
    annotation.effectiveChangedByteMask = annotation.rawChangedByteMask & ~ignoredMask;

    evaluateRules(frame.frameId(),
                  currPayload,
                  state.hasPrev ? &state.prevPayload : nullptr,
                  ignoredMask,
                  annotation);

    // Append annotation before retroactive updates so indices stay valid.
    m_annotations.append(annotation);

    if (state.hasPrev) {
        evaluateCadence(state, frameIndex, annotation.deltaTimeUs, m_annotations[frameIndex], retroUpdated);
    }

    evaluateRepeatBurst(state, frameIndex, currPayload, ignoredMask, retroUpdated);

    state.hasPrev = true;
    state.prevPayload = currPayload;
    state.prevTimestampUs = currTimestampUs;
    state.prevFrameIndex = frameIndex;

    IngestResult result;
    result.frameIndex = frameIndex;
    result.annotation = m_annotations[frameIndex];
    result.retroactivelyUpdatedIndices = retroUpdated;
    return result;
}

void FrameBehaviorAnalyzer::applyPerIdContextWindow(const QVector<CANFrame> &frames,
                                                    QVector<FrameAnnotation> &annotations,
                                                    AnnotationFlags targetFlags,
                                                    int radius)
{
    for (FrameAnnotation &ann : annotations) {
        ann.flags &= ~AnnotationFlags(AnnotationFlag::ContextFrame);
    }

    if (frames.size() != annotations.size() ||
        frames.isEmpty() ||
        radius <= 0 ||
        targetFlags == AnnotationFlags()) {
        return;
    }

    struct ContextTrack {
        std::deque<int> recentIndices;
        int remainingFollowing = 0;
    };

    std::unordered_map<FrameKey, ContextTrack, FrameKeyHash> tracks;

    for (int i = 0; i < frames.size(); ++i) {
        if (annotations[i].isSuppressed()) {
            continue;
        }

        const FrameKey key{frames.at(i).bus, frames.at(i).frameId()};
        ContextTrack &track = tracks[key];

        const bool isTarget =
            ((annotations[i].flags & targetFlags) != AnnotationFlags());

        if (isTarget) {
            for (const int prevIdx : track.recentIndices) {
                const bool prevIsTarget =
                    ((annotations[prevIdx].flags & targetFlags) != AnnotationFlags());
                if (!prevIsTarget) {
                    annotations[prevIdx].flags |= AnnotationFlag::ContextFrame;
                }
            }
            track.remainingFollowing = radius;
        } else if (track.remainingFollowing > 0) {
            annotations[i].flags |= AnnotationFlag::ContextFrame;
            --track.remainingFollowing;
        }

        track.recentIndices.push_back(i);
        while (static_cast<int>(track.recentIndices.size()) > radius) {
            track.recentIndices.pop_front();
        }
    }
}

QByteArray FrameBehaviorAnalyzer::bitmaskToByteArray(uint64_t mask, int payloadLength)
{
    if (payloadLength <= 0) {
        return {};
    }
    QByteArray out(payloadLength, '\0');
    const int limit = std::min(payloadLength, kMaxCanFdBytes);
    for (int i = 0; i < limit; ++i) {
        if ((mask & (1ULL << i)) != 0ULL) {
            out[i] = '\x01';
        }
    }
    return out;
}

FrameAnnotation FrameBehaviorAnalyzer::evaluateTransition(
    uint32_t frameId,
    const QByteArray &currPayload,
    const QByteArray *prevPayload,
    uint64_t ignoredMask,
    const CanQuery::RuleSet &ruleSet,
    RuleMode ruleMode) noexcept
{
    FrameAnnotation annotation;
    if (prevPayload != nullptr) {
        annotation.rawChangedByteMask = computeRawChangedByteMask(*prevPayload, currPayload);
    }
    annotation.ignoredByteMask = ignoredMask;
    annotation.effectiveChangedByteMask = annotation.rawChangedByteMask & ~ignoredMask;

    evaluateRuleSet(ruleSet,
                    ruleMode,
                    frameId,
                    currPayload,
                    prevPayload,
                    ignoredMask,
                    annotation);
    return annotation;
}

void KeyBehaviorTracker::clear() noexcept
{
    m_hasPrev = false;
    m_prevPayload.clear();
    m_prevTimestampUs = 0;
    m_byteTransitionCounts.fill(0);
    m_byteChangeCounts.fill(0);
    m_autoCounterMask = 0;
    m_deltaWindowUs.clear();
    m_pendingCadenceDts.clear();
    m_pendingCadenceBaselineUs = -1;
    m_pendingCadenceSumUs = 0;
    m_hasPendingPhaseLock = false;
    m_pendingPhaseLockDtUs = 0;
    m_hasCadenceShift = false;
    m_maskedBurst = BurstRunState{};
    m_rawBurst = BurstRunState{};
}

void KeyBehaviorTracker::updateCounterMask(const QByteArray &prevPayload,
                                           const QByteArray &currPayload,
                                           const AnalyzerConfig &config) noexcept
{
    const int commonLen = std::min(kMaxCanFdBytes,
                                   std::min(prevPayload.size(), currPayload.size()));
    const uint32_t minSamples = static_cast<uint32_t>(std::max(1, config.minSamplesForCounterMask));

    for (int b = 0; b < commonLen; ++b) {
        ++m_byteTransitionCounts[b];
        if (prevPayload.at(b) != currPayload.at(b)) {
            ++m_byteChangeCounts[b];
        }
        if (m_byteTransitionCounts[b] >= minSamples) {
            const double ratio = static_cast<double>(m_byteChangeCounts[b]) /
                                 static_cast<double>(m_byteTransitionCounts[b]);
            if (ratio > config.counterChurnThreshold) {
                m_autoCounterMask |= (1ULL << b);
            } else {
                m_autoCounterMask &= ~(1ULL << b);
            }
        }
    }
}

void KeyBehaviorTracker::updateCadence(qint64 dtUs, const AnalyzerConfig &config)
{
    if (!config.enableCadenceShift || dtUs <= 0) {
        return;
    }

    const int minSamples = std::max(2, config.cadenceMinSamples);
    const int windowSize = std::max(minSamples, config.cadenceWindowSize);
    const double devRatio = std::max(0.0, config.cadenceDeviationPercent) / 100.0;
    const int maxBurstFrames = std::max(1, config.cadenceMaxBurstFrames);

    const auto pushDelta = [&](qint64 valueUs) {
        m_deltaWindowUs.push_back(valueUs);
        while (static_cast<int>(m_deltaWindowUs.size()) > windowSize) {
            m_deltaWindowUs.pop_front();
        }
    };

    const auto clearPending = [&]() {
        m_pendingCadenceDts.clear();
        m_pendingCadenceBaselineUs = -1;
        m_pendingCadenceSumUs = 0;
        m_hasPendingPhaseLock = false;
        m_pendingPhaseLockDtUs = 0;
    };

    if (static_cast<int>(m_deltaWindowUs.size()) < minSamples) {
        pushDelta(dtUs);
        return;
    }

    std::vector<qint64> sorted(m_deltaWindowUs.begin(), m_deltaWindowUs.end());
    const qint64 medianUs = computeMedian(sorted);

    std::vector<qint64> absDevs;
    absDevs.reserve(sorted.size());
    for (const qint64 v : sorted) {
        absDevs.push_back(std::llabs(v - medianUs));
    }
    const qint64 madUs = computeMedian(absDevs);

    const bool isSteady =
        (medianUs > 0) &&
        (static_cast<double>(madUs) / static_cast<double>(medianUs) <=
         config.cadenceMaxBaselineMadRatio);

    if (!m_pendingCadenceDts.isEmpty()) {
        const qint64 base = m_pendingCadenceBaselineUs;
        const double toleranceUs = devRatio * static_cast<double>(base);
        const bool directRecovery =
            (base > 0) &&
            (std::fabs(static_cast<double>(dtUs - base)) <= toleranceUs);

        if (directRecovery) {
            m_hasCadenceShift = true;
            clearPending();
            pushDelta(dtUs);
            return;
        }

        if (m_hasPendingPhaseLock) {
            m_pendingCadenceDts.append(m_pendingPhaseLockDtUs);
            m_pendingCadenceSumUs += m_pendingPhaseLockDtUs;
            m_hasPendingPhaseLock = false;
            m_pendingPhaseLockDtUs = 0;
        }

        const qint64 totalUs = m_pendingCadenceSumUs + dtUs;
        const qint64 k = (base > 0)
                             ? std::max<qint64>(1, static_cast<qint64>(std::llround(
                                                       static_cast<double>(totalUs) /
                                                       static_cast<double>(base))))
                             : 1;
        const bool phaseLockedTick =
            (base > 0) &&
            (std::fabs(static_cast<double>(totalUs - k * base)) <= toleranceUs);

        if (phaseLockedTick && m_pendingCadenceDts.size() <= maxBurstFrames) {
            m_hasPendingPhaseLock = true;
            m_pendingPhaseLockDtUs = dtUs;
            return;
        }

        if (m_pendingCadenceDts.size() < maxBurstFrames) {
            m_pendingCadenceDts.append(dtUs);
            m_pendingCadenceSumUs += dtUs;
            return;
        }

        for (const qint64 pendingDt : m_pendingCadenceDts) {
            pushDelta(pendingDt);
        }
        pushDelta(dtUs);
        clearPending();
        return;
    }

    if (isSteady) {
        const double relDev =
            std::fabs(static_cast<double>(dtUs - medianUs)) / static_cast<double>(medianUs);
        if (relDev > devRatio) {
            m_pendingCadenceDts.append(dtUs);
            m_pendingCadenceBaselineUs = medianUs;
            m_pendingCadenceSumUs = dtUs;
            return;
        }
    }

    pushDelta(dtUs);
}

void KeyBehaviorTracker::updateBurstRun(BurstRunState &run,
                                        const QByteArray &currPayload,
                                        uint64_t ignoredMask,
                                        int minRepeats,
                                        int maxRepeats)
{
    if (minRepeats < 1 || maxRepeats < minRepeats) {
        return;
    }

    if (run.currentRunLength == 0) {
        run.hasPreviousRun = false;
        run.currentRunPayload = currPayload;
        run.currentRunLength = 1;
        return;
    }

    if (payloadsEqualModuloMask(run.currentRunPayload, currPayload, ignoredMask)) {
        ++run.currentRunLength;
        return;
    }

    if (run.hasPreviousRun &&
        run.currentRunLength >= minRepeats &&
        run.currentRunLength <= maxRepeats) {
        run.detected = true;
    }

    run.hasPreviousRun = true;
    run.currentRunPayload = currPayload;
    run.currentRunLength = 1;
}

void KeyBehaviorTracker::ingest(const CANFrame &frame, const AnalyzerConfig &config)
{
    const QByteArray currPayload = frame.payload();
    const qint64 currTimestampUs = frameTimestampUs(frame);

    if (m_hasPrev) {
        updateCounterMask(m_prevPayload, currPayload, config);
        updateCadence(currTimestampUs - m_prevTimestampUs, config);
    }

    if (config.enableRepeatBurst) {
        updateBurstRun(m_maskedBurst,
                       currPayload,
                       m_autoCounterMask,
                       config.repeatBurstMinRepeats,
                       config.repeatBurstMaxRepeats);
        updateBurstRun(m_rawBurst,
                       currPayload,
                       0ULL,
                       config.repeatBurstMinRepeats,
                       config.repeatBurstMaxRepeats);
    }

    m_hasPrev = true;
    m_prevPayload = currPayload;
    m_prevTimestampUs = currTimestampUs;
}

} // namespace FrameBehavior
