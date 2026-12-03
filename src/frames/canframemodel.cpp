#include "frames/canframemodel.h"

// SavvyLens headers
#include "common/utility.h"

// QT headers
#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QDateTime>
#include <QFile>
#include <QPalette>
#include <QSettings>

static inline qint64 frameTimestampMicros(const CANFrame &frame)
{
    return (frame.timeStamp().seconds() * 1000000ll) + frame.timeStamp().microSeconds();
}

static QColor blendTint(const QColor &base, const QColor &tint, qreal alpha)
{
    const qreal inv = 1.0 - alpha;
    return QColor::fromRgbF(
        base.redF() * inv + tint.redF() * alpha,
        base.greenF() * inv + tint.greenF() * alpha,
        base.blueF() * inv + tint.blueF() * alpha,
        base.alphaF());
}

static QString queryModeToToken(CANFrameModel::QueryFilterMode mode)
{
    switch (mode)
    {
    case CANFrameModel::QueryFilterMode::Exclude:
        return QStringLiteral("EXCLUDE");
    case CANFrameModel::QueryFilterMode::Highlight:
        return QStringLiteral("HIGHLIGHT");
    case CANFrameModel::QueryFilterMode::Include:
    default:
        return QStringLiteral("INCLUDE");
    }
}

static CANFrameModel::QueryFilterMode queryModeFromToken(const QString &token)
{
    const QString upper = token.trimmed().toUpper();
    if (upper == QStringLiteral("EXCLUDE"))
        return CANFrameModel::QueryFilterMode::Exclude;
    if (upper == QStringLiteral("HIGHLIGHT"))
        return CANFrameModel::QueryFilterMode::Highlight;
    return CANFrameModel::QueryFilterMode::Include;
}

static QString detectorModeToToken(CANFrameModel::BehaviorDetectorMode mode)
{
    switch (mode)
    {
    case CANFrameModel::BehaviorDetectorMode::Highlight:
        return QStringLiteral("HIGHLIGHT");
    case CANFrameModel::BehaviorDetectorMode::ShowOnly:
        return QStringLiteral("SHOW_ONLY");
    case CANFrameModel::BehaviorDetectorMode::ShowOnlyWithContext:
        return QStringLiteral("SHOW_ONLY_CTX");
    case CANFrameModel::BehaviorDetectorMode::Off:
    default:
        return QStringLiteral("OFF");
    }
}

static CANFrameModel::BehaviorDetectorMode detectorModeFromToken(const QString &token)
{
    const QString upper = token.trimmed().toUpper();
    if (upper == QStringLiteral("HIGHLIGHT"))
        return CANFrameModel::BehaviorDetectorMode::Highlight;
    if (upper == QStringLiteral("SHOW_ONLY"))
        return CANFrameModel::BehaviorDetectorMode::ShowOnly;
    if (upper == QStringLiteral("SHOW_ONLY_CTX"))
        return CANFrameModel::BehaviorDetectorMode::ShowOnlyWithContext;
    return CANFrameModel::BehaviorDetectorMode::Off;
}

CANFrameModel::~CANFrameModel()
{
    frames.clear();
    filteredFrames.clear();
    filters.clear();
    busFilters.clear();
    behaviorAnnotations.clear();
    behaviorAnalyzer.reset();
}

int CANFrameModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    if (filteredFrames.data())
    {
        int rows = filteredFrames.count();
        return rows;
    }

     //just in case somehow data is invalid which I have seen before.
    //But, this should not happen so issue a debugging message too
    qDebug() << "Invalid data for filteredFrames. Returning 0.";
    return 0;
}

int CANFrameModel::totalFrameCount()
{
    int count;
    count = frames.count();
    return count;
}

int CANFrameModel::columnCount(const QModelIndex &index) const
{
    Q_UNUSED(index);
    return (int)Column::NUM_COLUMN;
}

CANFrameModel::CANFrameModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    int maxFramesDefault;
    if (QSysInfo::WordSize > 32)
    {
        qDebug() << "64 bit OS detected. Requesting a large preallocation";
        maxFramesDefault = 10000000;
    }
    else //if compiling for 32 bit you can't ask for gigabytes of preallocation so tone it down.
    {
        qDebug() << "32 bit OS detected. Requesting a much restricted prealloc";
        maxFramesDefault = 2000000;
    }

    QSettings settings;
    preallocSize = settings.value("Main/MaximumFrames", maxFramesDefault).toInt();

    //Each CANFrame object takes up 56 bytes and we're allocating two arrays here so take the
    //# of pre-alloc frames and multiply by 112 to get the RAM usage. This is around 1GiB for the default.

    //the goal is to prevent a reallocation from ever happening
    frames.reserve(preallocSize);
    //this is pretty wasteful. We're storing all frames twice. It may be better for filteredFrames to be a list of pointers.
    //Pointers take up 8 bytes instead of 56 so this is quite a savings for RAM usage. But, then filteredFrames would
    //work differently from frames above so the two could not be used interchangeably. Still think about what can be done.
    filteredFrames.reserve(preallocSize);

    dbcHandler = DBCHandler::getReference();
    interpretFrames = false;
    overwriteDups = false;
    filtersPersistDuringClear = false;
    useHexMode = true;
    useColorsByCanId = false;
    timeStyle = TS_MICROS;
    timeOffset = 0;
    needFilterRefresh = false;
    needBehaviorFilteredRebuild = false;
    lastUpdateNumFrames = 0;
    timeFormat =  "MMM-dd HH:mm:ss.zzz";
    sortDirAsc = false;
    bytesPerLine = 8;
    payloadFilterActive = false;
    payloadFilterMode = QueryFilterMode::Include;
    payloadFilterText = QString();
    payloadFilterError = QString();
    cadenceShiftMode = BehaviorDetectorMode::Off;
    cadenceShiftTolerancePercent = 25;
    repeatBurstMode = BehaviorDetectorMode::Off;
    repeatBurstMinRepeats = 3;
    repeatBurstMaxRepeats = 3;
    autoIgnoreCounters = true;
    behaviorAnalyzer.setConfig(buildAnalyzerConfig());
}

void CANFrameModel::setBytesPerLine(int bpl)
{
    bytesPerLine = bpl;
}

void CANFrameModel::setHexMode(bool mode)
{
    if (useHexMode != mode)
    {
        this->beginResetModel();
        useHexMode = mode;
        Utility::decimalMode = !useHexMode;
        this->endResetModel();
    }
}

void CANFrameModel::setUseColorsByCanId(bool mode)
{
    if (useColorsByCanId != mode)
    {
        this->beginResetModel();
        useColorsByCanId = mode;
        this->endResetModel();
    }
}

void CANFrameModel::setTimeStyle(TimeStyle newStyle)
{
    if (timeStyle != newStyle)
    {
        this->beginResetModel();
        timeStyle = newStyle;
        Utility::timeStyle = newStyle;
        this->endResetModel();
    }
}

void CANFrameModel::setInterpretMode(bool mode)
{
    //if the state of interpretFrames changes then we need to reset the model
    //so that QT will refresh the view properly
    if (interpretFrames != mode)
    {
        this->beginResetModel();
        interpretFrames = mode;
        this->endResetModel();
    }
}

bool CANFrameModel::getInterpretMode()
{
    return interpretFrames;
}

void CANFrameModel::setTimeFormat(QString format)
{
    Utility::timeFormat = format;
    timeFormat = format;
    beginResetModel(); //reset model to show new time format
    endResetModel();
}

void CANFrameModel::setIgnoreDBCColors(bool mode)
{
    if(ignoreDBCColors != mode)
    {
        beginResetModel(); //reset model to update the view
        ignoreDBCColors = mode;
        endResetModel();
    }
}

/*
 * Scan all frames for the smallest timestamp and offset all timestamps so that smallest one is at 0
*/
void CANFrameModel::normalizeTiming()
{
    mutex.lock();
    if (frames.count() == 0) 
    {
        mutex.unlock();
        return;
    }
    timeOffset = frameTimestampMicros(frames[0]);
    qint64 prevStamp = 0;

    //find the absolute lowest timestamp in the whole time. Needed because maybe timestamp was reset in the middle.
    for (int j = 0; j < frames.count(); j++)
    {
        const qint64 thisStamp = frameTimestampMicros(frames[j]);
        if (thisStamp < timeOffset) timeOffset = thisStamp;
    }

    for (int i = 0; i < frames.count(); i++)
    {
        qint64 thisStamp = frameTimestampMicros(frames[i]) - timeOffset;
        if (thisStamp <= prevStamp)
        {
            timeOffset -= prevStamp;
        }
        frames[i].setTimeStamp(QCanBusFrame::TimeStamp(0, thisStamp));
        prevStamp = thisStamp;
    }

    recomputeBehaviorAnnotationsLocked();

    this->beginResetModel();
    for (int i = 0; i < filteredFrames.count(); i++)
    {
        filteredFrames[i].setTimeStamp(QCanBusFrame::TimeStamp(0, frameTimestampMicros(filteredFrames[i]) - timeOffset));
    }
    this->endResetModel();

    mutex.unlock();
}

void CANFrameModel::setOverwriteMode(bool mode)
{
    beginResetModel();
    overwriteDups = mode;
    recalcOverwrite();
    endResetModel();
}

void CANFrameModel::setClearMode(bool mode)
{
    filtersPersistDuringClear = mode;
}

void CANFrameModel::setFilterState(unsigned int ID, bool state)
{
    const bool isNewFilterId =
        !filters.contains(static_cast<int>(ID));

    filters.insert(static_cast<int>(ID), state);

    if (needFilterRefresh)
    {
        needFilterRefresh = false;
        emit updatedFiltersList();
    }

    sendRefresh();
}

void CANFrameModel::setActiveFilterIds(const QSet<uint32_t> &ids)
{
    // Preserve all known IDs in the working set, but deactivate them.
    for (auto iter = filters.begin();
         iter != filters.end();
         ++iter)
    {
        iter.value() = false;
    }

    // Add any newly selected IDs and activate all selected IDs.
    for (uint32_t id : ids)
    {
        filters.insert(static_cast<int>(id), true);
    }

    qDebug() << "Active CAN ID filters updated:"
             << filters.count()
             << "saved IDs,"
             << ids.count()
             << "active IDs";

    // Rebuild MainWindow's checkbox list from the updated QMap.
    emit updatedFiltersList();

    // Refresh the actual filtered CAN-frame table.
    sendRefresh();
}

void CANFrameModel::setBusFilterState(unsigned int BusID, bool state)
{
    busFilters.insert(BusID, state);
    sendRefresh();
}

void CANFrameModel::setAllFilters(bool state)
{
    QMap<int, bool>::iterator it;
    for (it = filters.begin(); it != filters.end(); ++it)
    {
        it.value() = state;
    }
    sendRefresh();
}

FrameBehavior::AnalyzerConfig CANFrameModel::buildAnalyzerConfig() const
{
    FrameBehavior::AnalyzerConfig cfg;
    cfg.autoIgnoreCounters = autoIgnoreCounters;
    cfg.ruleSet = parsedRuleSet;
    cfg.ruleMode = (payloadFilterMode == QueryFilterMode::Exclude)
        ? FrameBehavior::RuleMode::Exclude
        : FrameBehavior::RuleMode::Include;
    cfg.enableCadenceShift = (cadenceShiftMode != BehaviorDetectorMode::Off);
    cfg.cadenceDeviationPercent = static_cast<double>(cadenceShiftTolerancePercent);
    cfg.enableRepeatBurst = (repeatBurstMode != BehaviorDetectorMode::Off);
    cfg.repeatBurstMinRepeats = repeatBurstMinRepeats;
    cfg.repeatBurstMaxRepeats = repeatBurstMaxRepeats;
    return cfg;
}

FrameBehavior::AnnotationFlags CANFrameModel::activeContextTargetFlags() const
{
    FrameBehavior::AnnotationFlags targetFlags;
    if (cadenceShiftMode == BehaviorDetectorMode::ShowOnlyWithContext)
        targetFlags |= FrameBehavior::AnnotationFlag::CadenceShift;
    if (repeatBurstMode == BehaviorDetectorMode::ShowOnlyWithContext)
        targetFlags |= FrameBehavior::AnnotationFlag::RepeatBurst;
    return targetFlags;
}

bool CANFrameModel::hasShowOnlyBehaviorDetector() const
{
    return cadenceShiftMode == BehaviorDetectorMode::ShowOnly ||
           cadenceShiftMode == BehaviorDetectorMode::ShowOnlyWithContext ||
           repeatBurstMode == BehaviorDetectorMode::ShowOnly ||
           repeatBurstMode == BehaviorDetectorMode::ShowOnlyWithContext;
}

bool CANFrameModel::hasPositiveIncludeRule() const
{
    if (!payloadFilterActive || parsedRuleSet.isEmpty() || payloadFilterMode != QueryFilterMode::Include)
        return false;

    const bool invertAll = parsedRuleSet.queryNegated;
    for (const CanQuery::Rule &rule : parsedRuleSet.rules)
    {
        if (!(rule.negated ^ invertAll))
            return true;
    }
    return false;
}

void CANFrameModel::recomputeBehaviorAnnotationsLocked()
{
    behaviorAnalyzer.setConfig(buildAnalyzerConfig());
    behaviorAnnotations = behaviorAnalyzer.analyze(frames);

    const FrameBehavior::AnnotationFlags contextFlags = activeContextTargetFlags();
    if (contextFlags != FrameBehavior::AnnotationFlags())
    {
        FrameBehavior::FrameBehaviorAnalyzer::applyPerIdContextWindow(
            frames, behaviorAnnotations, contextFlags, 1);
    }
    needBehaviorFilteredRebuild = false;
}

void CANFrameModel::applyIncrementalContextLocked(int frameIndex,
                                                  const QVector<int> &retroUpdated,
                                                  QVector<int> &allUpdatedIndices)
{
    const FrameBehavior::AnnotationFlags contextFlags = activeContextTargetFlags();
    if (contextFlags == FrameBehavior::AnnotationFlags())
        return;

    auto markPrevAsContext = [&](int targetIdx) {
        if (targetIdx < 0 || targetIdx >= behaviorAnnotations.size())
            return;
        const FrameBehavior::FrameAnnotation &targetAnn = behaviorAnnotations[targetIdx];
        if (targetAnn.isSuppressed() || ((targetAnn.flags & contextFlags) == FrameBehavior::AnnotationFlags()))
            return;

        const int prevIdx = targetAnn.prevSameIdIndex;
        if (prevIdx >= 0 && prevIdx < behaviorAnnotations.size())
        {
            FrameBehavior::FrameAnnotation &prevAnn = behaviorAnnotations[prevIdx];
            if (!prevAnn.isSuppressed() && ((prevAnn.flags & contextFlags) == FrameBehavior::AnnotationFlags()))
            {
                if (!prevAnn.hasFlag(FrameBehavior::AnnotationFlag::ContextFrame))
                {
                    prevAnn.flags |= FrameBehavior::AnnotationFlag::ContextFrame;
                    if (!allUpdatedIndices.contains(prevIdx))
                        allUpdatedIndices.append(prevIdx);
                }
            }
        }
    };

    for (const int idx : retroUpdated)
        markPrevAsContext(idx);
    markPrevAsContext(frameIndex);

    if (frameIndex >= 0 && frameIndex < behaviorAnnotations.size())
    {
        FrameBehavior::FrameAnnotation &currAnn = behaviorAnnotations[frameIndex];
        if (!currAnn.isSuppressed() && ((currAnn.flags & contextFlags) == FrameBehavior::AnnotationFlags()))
        {
            const int prevIdx = currAnn.prevSameIdIndex;
            if (prevIdx >= 0 && prevIdx < behaviorAnnotations.size())
            {
                const FrameBehavior::FrameAnnotation &prevAnn = behaviorAnnotations[prevIdx];
                if (!prevAnn.isSuppressed() && ((prevAnn.flags & contextFlags) != FrameBehavior::AnnotationFlags()))
                {
                    currAnn.flags |= FrameBehavior::AnnotationFlag::ContextFrame;
                }
            }
        }
    }
}

bool CANFrameModel::passesBehaviorAndRuleFilter(int originalIndex) const
{
    if (originalIndex < 0 || originalIndex >= behaviorAnnotations.size())
        return true;

    const FrameBehavior::FrameAnnotation &ann = behaviorAnnotations[originalIndex];

    // 1. Text rule filter (Include / Exclude; Highlight never hides rows)
    if (payloadFilterActive && !parsedRuleSet.isEmpty())
    {
        if (payloadFilterMode == QueryFilterMode::Exclude)
        {
            if (ann.isSuppressed())
                return false;
        }
        else if (payloadFilterMode == QueryFilterMode::Include)
        {
            if (ann.isSuppressed())
                return false;
            if (hasPositiveIncludeRule() && !ann.hasFlag(FrameBehavior::AnnotationFlag::RuleMatched))
                return false;
        }
    }

    // 2. Behavior detectors (ShowOnly / ShowOnlyWithContext)
    const bool cadenceShowOnly = (cadenceShiftMode == BehaviorDetectorMode::ShowOnly ||
                                  cadenceShiftMode == BehaviorDetectorMode::ShowOnlyWithContext);
    const bool burstShowOnly = (repeatBurstMode == BehaviorDetectorMode::ShowOnly ||
                                repeatBurstMode == BehaviorDetectorMode::ShowOnlyWithContext);

    if (cadenceShowOnly || burstShowOnly)
    {
        bool matchedDetector = false;
        if (cadenceShowOnly && ann.hasFlag(FrameBehavior::AnnotationFlag::CadenceShift))
            matchedDetector = true;
        if (burstShowOnly && ann.hasFlag(FrameBehavior::AnnotationFlag::RepeatBurst))
            matchedDetector = true;
        if ((cadenceShiftMode == BehaviorDetectorMode::ShowOnlyWithContext ||
             repeatBurstMode == BehaviorDetectorMode::ShowOnlyWithContext) &&
            ann.hasFlag(FrameBehavior::AnnotationFlag::ContextFrame))
            matchedDetector = true;

        if (!matchedDetector)
            return false;
    }

    return true;
}

bool CANFrameModel::passesFrameFilter(const CANFrame &frame) const
{
    if (!filters.value(frame.frameId(), false) || !busFilters.value(frame.bus, false))
        return false;

    return passesBehaviorAndRuleFilter(frame.originalIndex);
}

const FrameBehavior::FrameAnnotation *CANFrameModel::annotationForFilteredRow(int filteredRow) const
{
    if (filteredRow < 0 || filteredRow >= filteredFrames.count())
        return nullptr;

    const int sourceIdx = filteredFrames[filteredRow].originalIndex;
    if (sourceIdx < 0 || sourceIdx >= behaviorAnnotations.size())
        return nullptr;

    return &behaviorAnnotations[sourceIdx];
}

bool CANFrameModel::setPayloadFilter(const QString &filterText, QueryFilterMode mode, QString *errorOut)
{
    const QString text = filterText.trimmed();
    CanQuery::RuleSet newRuleSet;
    QString newError;

    if (!text.isEmpty())
    {
        const CanQuery::ParseResult parsed = CanQuery::parseRules(text);
        if (!parsed.ok)
        {
            newError = parsed.error.message;
            if (errorOut != nullptr)
                *errorOut = newError;
            mutex.lock();
            payloadFilterError = newError;
            mutex.unlock();
            return false;
        }
        newRuleSet = parsed.ruleSet;
    }

    if (errorOut != nullptr)
        errorOut->clear();

    mutex.lock();
    payloadFilterText = text;
    payloadFilterMode = mode;
    payloadFilterError.clear();
    parsedRuleSet = newRuleSet;
    payloadFilterActive = !parsedRuleSet.isEmpty();
    recomputeBehaviorAnnotationsLocked();
    mutex.unlock();

    sendRefresh();
    return true;
}

void CANFrameModel::setPayloadFilter(const QString &filterText, bool isExcludeMode)
{
    setPayloadFilter(filterText,
                     isExcludeMode ? QueryFilterMode::Exclude : QueryFilterMode::Include,
                     nullptr);
}

void CANFrameModel::clearPayloadFilter()
{
    mutex.lock();
    payloadFilterActive = false;
    payloadFilterMode = QueryFilterMode::Include;
    payloadFilterText.clear();
    payloadFilterError.clear();
    parsedRuleSet = CanQuery::RuleSet{};
    recomputeBehaviorAnnotationsLocked();
    mutex.unlock();

    sendRefresh();
}

bool CANFrameModel::isPayloadFilterActive() const
{
    return payloadFilterActive;
}

bool CANFrameModel::isPayloadFilterExclude() const
{
    return payloadFilterMode == QueryFilterMode::Exclude;
}

CANFrameModel::QueryFilterMode CANFrameModel::getPayloadFilterMode() const
{
    return payloadFilterMode;
}

QString CANFrameModel::getPayloadFilterText() const
{
    return payloadFilterText;
}

QString CANFrameModel::getPayloadFilterError() const
{
    return payloadFilterError;
}

void CANFrameModel::setCadenceShiftConfig(BehaviorDetectorMode mode, int tolerancePercent)
{
    const int clampedTol = qBound(5, tolerancePercent, 200);
    mutex.lock();
    if (cadenceShiftMode == mode && cadenceShiftTolerancePercent == clampedTol)
    {
        mutex.unlock();
        return;
    }
    cadenceShiftMode = mode;
    cadenceShiftTolerancePercent = clampedTol;
    recomputeBehaviorAnnotationsLocked();
    mutex.unlock();

    sendRefresh();
}

CANFrameModel::BehaviorDetectorMode CANFrameModel::getCadenceShiftMode() const
{
    return cadenceShiftMode;
}

int CANFrameModel::getCadenceShiftTolerance() const
{
    return cadenceShiftTolerancePercent;
}

void CANFrameModel::setRepeatBurstConfig(BehaviorDetectorMode mode, int minRepeats, int maxRepeats)
{
    const int clampedMin = qBound(1, minRepeats, 10);
    const int clampedMax = qBound(clampedMin, maxRepeats, 10);
    mutex.lock();
    if (repeatBurstMode == mode &&
        repeatBurstMinRepeats == clampedMin &&
        repeatBurstMaxRepeats == clampedMax)
    {
        mutex.unlock();
        return;
    }
    repeatBurstMode = mode;
    repeatBurstMinRepeats = clampedMin;
    repeatBurstMaxRepeats = clampedMax;
    recomputeBehaviorAnnotationsLocked();
    mutex.unlock();

    sendRefresh();
}

CANFrameModel::BehaviorDetectorMode CANFrameModel::getRepeatBurstMode() const
{
    return repeatBurstMode;
}

int CANFrameModel::getRepeatBurstMinRepeats() const
{
    return repeatBurstMinRepeats;
}

int CANFrameModel::getRepeatBurstMaxRepeats() const
{
    return repeatBurstMaxRepeats;
}

void CANFrameModel::setAutoIgnoreCounters(bool enabled)
{
    mutex.lock();
    if (autoIgnoreCounters == enabled)
    {
        mutex.unlock();
        return;
    }
    autoIgnoreCounters = enabled;
    recomputeBehaviorAnnotationsLocked();
    mutex.unlock();

    sendRefresh();
}

bool CANFrameModel::getAutoIgnoreCounters() const
{
    return autoIgnoreCounters;
}

bool CANFrameModel::setBehaviorFilterConfig(const QString &filterText,
                                            QueryFilterMode ruleMode,
                                            BehaviorDetectorMode cadenceMode,
                                            int cadenceTolerancePercent,
                                            BehaviorDetectorMode burstMode,
                                            int burstMinRepeats,
                                            int burstMaxRepeats,
                                            bool autoIgnore,
                                            QString *errorOut)
{
    const QString text = filterText.trimmed();
    CanQuery::RuleSet newRuleSet;
    QString newError;
    bool ok = true;

    if (!text.isEmpty())
    {
        const CanQuery::ParseResult parsed = CanQuery::parseRules(text);
        if (!parsed.ok)
        {
            ok = false;
            newError = parsed.error.message;
        }
        else
        {
            newRuleSet = parsed.ruleSet;
        }
    }

    if (errorOut != nullptr)
        *errorOut = newError;

    const int clampedTol = qBound(5, cadenceTolerancePercent, 200);
    const int clampedMin = qBound(1, burstMinRepeats, 10);
    const int clampedMax = qBound(clampedMin, burstMaxRepeats, 10);

    mutex.lock();
    if (ok)
    {
        payloadFilterText = text;
        payloadFilterMode = ruleMode;
        payloadFilterError.clear();
        parsedRuleSet = newRuleSet;
        payloadFilterActive = !parsedRuleSet.isEmpty();
    }
    else
    {
        payloadFilterError = newError;
    }

    cadenceShiftMode = cadenceMode;
    cadenceShiftTolerancePercent = clampedTol;
    repeatBurstMode = burstMode;
    repeatBurstMinRepeats = clampedMin;
    repeatBurstMaxRepeats = clampedMax;
    autoIgnoreCounters = autoIgnore;

    recomputeBehaviorAnnotationsLocked();
    mutex.unlock();

    sendRefresh();
    return ok;
}

/*
 * There is probably a more correct way to have done this but below are several functions that collectively implement
 * quicksort on the columns and interpret the columns numerically. But, correct or not, this implementation is quite fast
 * and sorts the columns properly.
*/
uint64_t CANFrameModel::getCANFrameVal(QVector<CANFrame> *frames, int row, Column col)
{
    uint64_t temp = 0;
    if (row >= frames->count()) return 0;
    CANFrame frame = frames->at(row);
    switch (col)
    {
    case Column::TimeStamp:
        if (overwriteDups) return frame.timedelta;
        return frameTimestampMicros(frame);
    case Column::FrameId:
        return frame.frameId();
    case Column::Extended:
        if (frame.hasExtendedFrameFormat()) return 1;
        return 0;
    case Column::Remote:
        if (overwriteDups) return frame.frameCount;
        if (frame.frameType() == QCanBusFrame::RemoteRequestFrame) return 1;
        return 0;
    case Column::Direction:
        if (frame.isReceived) return 1;
        return 0;
    case Column::Bus:
        return static_cast<uint64_t>(frame.bus);
    case Column::Length:
        return static_cast<uint64_t>(frame.payload().length());
    case Column::ASCII: //sort both the same for now
    case Column::Data:
        for (int i = 0; i < std::min(frame.payload().length(), 8); i++) temp += (static_cast<uint64_t>(frame.payload()[i]) << (56 - (8 * i)));
        //qDebug() << temp;
        return temp;
    case Column::Idx: ///< The frames original number --AI Helped Here
        return static_cast<uint64_t>(frame.originalIndex);
    case Column::NUM_COLUMN:
        return 0;
    }
    return 0;
}

void CANFrameModel::qSortCANFrameAsc(QVector<CANFrame> *frames, Column column, int lowerBound, int upperBound)
{
    int p, i, j;
    qDebug() << "Lower " << lowerBound << " Upper" << upperBound;
    if (lowerBound < upperBound)
    {
        uint64_t piv = getCANFrameVal(frames, lowerBound + (upperBound - lowerBound) / 2, column);
        i = lowerBound - 1;
        j = upperBound + 1;
        for (;;){
            do {
                i++;
            } while ((i < upperBound) && getCANFrameVal(frames, i, column) < piv);

            do
            {
                j--;
            } while ((j > lowerBound) && getCANFrameVal(frames, j, column) > piv);
            if (i < j) {
                CANFrame temp = frames->at(i);
                frames->replace(i, frames->at(j));
                frames->replace(j, temp);
            }
            else {p = j; break;}
        }

        qSortCANFrameAsc(frames, column, lowerBound, p);
        qSortCANFrameAsc(frames, column, p+1, upperBound);
    }
}

void CANFrameModel::qSortCANFrameDesc(QVector<CANFrame> *frames, Column column, int lowerBound, int upperBound)
{
    int p, i, j;
    qDebug() << "Lower " << lowerBound << " Upper" << upperBound;
    if (lowerBound < upperBound)
    {
        uint64_t piv = getCANFrameVal(frames, lowerBound + (upperBound - lowerBound) / 2, column);
        i = lowerBound - 1;
        j = upperBound + 1;
        for (;;){
            do {
                i++;
            } while ((i < upperBound) && getCANFrameVal(frames, i, column) > piv);

            do
            {
                j--;
            } while ((j > lowerBound) && getCANFrameVal(frames, j, column) < piv);
            if (i < j) {
                CANFrame temp = frames->at(i);
                frames->replace(i, frames->at(j));
                frames->replace(j, temp);
            }
            else {p = j; break;}
        }

        qSortCANFrameDesc(frames, column, lowerBound, p);
        qSortCANFrameDesc(frames, column, p+1, upperBound);
    }
}

void CANFrameModel::sortByColumn(int column)
{
    sortDirAsc = !sortDirAsc;
    if (sortDirAsc) qSortCANFrameAsc(&filteredFrames, Column(column), 0, filteredFrames.count()-1);
    else qSortCANFrameDesc(&filteredFrames, Column(column), 0, filteredFrames.count()-1);

    mutex.lock();
    beginResetModel();
    endResetModel();
    mutex.unlock();
}

//End of custom sorting code

void CANFrameModel::recalcOverwrite()
{
    if (!overwriteDups) return; //no need to do a thing if mode is disabled

    qDebug() << "recalcOverwrite called in model";

    mutex.lock();
    beginResetModel();

    //Look at the current list of frames and turn it into just a list of unique IDs
    QHash<uint64_t, CANFrame> overWriteFrames;
    uint64_t idAugmented; //id in lower 29 bits, bus number shifted up 29 bits
    foreach(CANFrame frame, frames)
    {
        if (frame.frameType() != frame.DataFrame) continue;

        idAugmented = frame.frameId();
        idAugmented = idAugmented + (frame.bus << 29ull);
        if (passesFrameFilter(frame))
        {
            if (!overWriteFrames.contains(idAugmented))
            {
                frame.timedelta = 0;
                frame.frameCount = 1;
                overWriteFrames.insert(idAugmented, frame);
            }
            else
            {
                frame.timedelta = frameTimestampMicros(frame) - frameTimestampMicros(overWriteFrames[idAugmented]);
                frame.frameCount = overWriteFrames[idAugmented].frameCount + 1;
                overWriteFrames[idAugmented] = frame;
            }
        }
    }
    //Then replace the old list of frames with just the unique list
    //frames.clear();
    //frames.append(overWriteFrames.values().toVector());
    //frames.reserve(preallocSize);

    filteredFrames.clear();
    filteredFrames.append(overWriteFrames.values().toVector());
    filteredFrames.reserve(preallocSize);

    /*for (int i = 0; i < frames.count(); i++)
    {
        if (filters[frames[i].frameId()] && busFilters[frames[i].bus])
        {
            filteredFrames.append(frames[i]);
        }
    }*/

    endResetModel();
    mutex.unlock();
}

QVariant CANFrameModel::data(const QModelIndex &index, int role) const
{
    QString tempString;
    CANFrame thisFrame;
    QVariant ts;

    if (!index.isValid())
        return QVariant();

    if (index.row() >= (filteredFrames.count()))
        return QVariant();

    thisFrame = filteredFrames.at(index.row());

    if (role == CanIDRole)
    {
        return QVariant::fromValue(
            static_cast<qulonglong>(thisFrame.frameId()));
    }

    const unsigned char *data =
        reinterpret_cast<const unsigned char *>(
            thisFrame.payload().constData());

    int dataLen = thisFrame.payload().count();

    if (role == Qt::BackgroundRole)
    {
        QColor bg = (index.row() % 2) ?
            QApplication::palette().color(QPalette::Base) :
            QApplication::palette().color(QPalette::AlternateBase);

        if (dbcHandler != nullptr && interpretFrames && !ignoreDBCColors)
        {
            DBC_MESSAGE *msg = dbcHandler->findMessage(thisFrame);
            if (msg != nullptr)
            {
                bg = msg->bgColor;
            }
        }
        else if (useColorsByCanId)
        {
            QString frameStr = Utility::formatCANID(thisFrame.frameId(), thisFrame.hasExtendedFrameFormat());
            bg = Utility::colorForString(frameStr);
        }

        const FrameBehavior::FrameAnnotation *ann = annotationForFilteredRow(index.row());
        if (ann != nullptr)
        {
            const bool isDark = bg.lightnessF() < 0.5;
            bool hasPrimaryTint = false;

            if (payloadFilterActive &&
                payloadFilterMode == QueryFilterMode::Highlight &&
                ann->hasFlag(FrameBehavior::AnnotationFlag::RuleMatched))
            {
                bg = blendTint(bg, QColor(59, 130, 246), isDark ? 0.24 : 0.16);
                hasPrimaryTint = true;
            }

            if (repeatBurstMode != BehaviorDetectorMode::Off &&
                ann->hasFlag(FrameBehavior::AnnotationFlag::RepeatBurst))
            {
                bg = blendTint(bg, QColor(20, 184, 166), isDark ? 0.24 : 0.18);
                hasPrimaryTint = true;
            }

            if (cadenceShiftMode != BehaviorDetectorMode::Off &&
                ann->hasFlag(FrameBehavior::AnnotationFlag::CadenceShift))
            {
                const qreal alpha = (index.column() == int(Column::TimeStamp))
                    ? (isDark ? 0.36 : 0.30)
                    : (isDark ? 0.10 : 0.08);
                bg = blendTint(bg, QColor(245, 158, 11), alpha);
                hasPrimaryTint = true;
            }

            if (!hasPrimaryTint && ann->hasFlag(FrameBehavior::AnnotationFlag::ContextFrame))
            {
                bg = blendTint(bg, QColor(128, 128, 128), isDark ? 0.12 : 0.08);
            }
        }

        return QBrush(bg);
    }

    if (role == Qt::ToolTipRole)
    {
        const FrameBehavior::FrameAnnotation *ann = annotationForFilteredRow(index.row());
        if (ann != nullptr)
        {
            QStringList notes;
            if (index.column() == int(Column::TimeStamp) &&
                cadenceShiftMode != BehaviorDetectorMode::Off &&
                ann->hasFlag(FrameBehavior::AnnotationFlag::CadenceShift))
            {
                if (ann->deltaTimeUs >= 0 && ann->baselinePeriodUs > 0)
                {
                    notes.append(tr("Cadence shift: dt %1 ms (baseline %2 ms)")
                                     .arg(ann->deltaTimeUs / 1000.0, 0, 'f', 2)
                                     .arg(ann->baselinePeriodUs / 1000.0, 0, 'f', 2));
                }
                else
                {
                    notes.append(tr("Cadence shift"));
                }
            }
            if (repeatBurstMode != BehaviorDetectorMode::Off &&
                ann->hasFlag(FrameBehavior::AnnotationFlag::RepeatBurst))
            {
                notes.append(tr("Repeat burst"));
            }
            if (payloadFilterActive &&
                payloadFilterMode == QueryFilterMode::Highlight &&
                ann->hasFlag(FrameBehavior::AnnotationFlag::RuleMatched))
            {
                notes.append(tr("Matches rule filter"));
            }
            if (ann->hasFlag(FrameBehavior::AnnotationFlag::ContextFrame))
            {
                notes.append(tr("Context frame (+/-1)"));
            }
            if (!notes.isEmpty())
                return notes.join(QStringLiteral(" | "));
        }
        return QVariant();
    }

    if (role == Qt::ForegroundRole)
    {
        if (dbcHandler != nullptr && interpretFrames && !ignoreDBCColors)
        {
            DBC_MESSAGE *msg = dbcHandler->findMessage(thisFrame);
            if (msg != nullptr)
            {
                return msg->fgColor;
            }
        }

        return QApplication::palette().color(QPalette::WindowText);
    }

    if (role == Qt::TextAlignmentRole)
    {
        switch(Column(index.column()))
        {
        case Column::TimeStamp:
            return Qt::AlignRight;
        case Column::FrameId:
        case Column::Direction:
        case Column::Extended:
        case Column::Bus:
        case Column::Remote:
        case Column::Length:
            return Qt::AlignHCenter;
        case Column::Idx:
            return Qt::AlignHCenter;
        default:
            return Qt::AlignLeft;
        }
    }

    if (index.column() == int(Column::Data))
    {
        if (role == RawPayloadRole)
            return filteredFrames.at(index.row()).payload();

        if (role == ChangedBytesRole)
            return getChangedByteMaskForRow(index.row());
    }

    if (role == Qt::DisplayRole) {
        switch (Column(index.column()))
        {
        case Column::TimeStamp:            
            //Reformatting the output a bit with custom code
            if (overwriteDups)
            {
                if (timeStyle == TS_SECONDS) return QString::number(thisFrame.timedelta / 1000000.0, 'f', 5);
                return QString::number(thisFrame.timedelta);
            }
            else ts = Utility::formatTimestamp(frameTimestampMicros(thisFrame));
            if (ts.type() == QVariant::Double) return QString::number(ts.toDouble(), 'f', 5); //never scientific notation, 5 decimal places
            if (ts.type() == QVariant::LongLong) return QString::number(ts.toLongLong()); //never scientific notion, all digits shown
            if (ts.type() == QVariant::DateTime) return ts.toDateTime().toString(timeFormat); //custom set format for dates and times
            return Utility::formatTimestamp(frameTimestampMicros(thisFrame));
        case Column::FrameId:
            return Utility::formatCANID(thisFrame.frameId(), thisFrame.hasExtendedFrameFormat());
        case Column::Extended:
            return QString::number(thisFrame.hasExtendedFrameFormat());
        case Column::Remote:
            if (!overwriteDups) return QString::number(thisFrame.frameType() == QCanBusFrame::RemoteRequestFrame);
            return QString::number(thisFrame.frameCount);
        case Column::Direction:
            if (thisFrame.isReceived) return QString(tr("Rx"));
            return QString(tr("Tx"));
        case Column::Bus:
            return QString::number(thisFrame.bus);
        case Column::Length:
            return QString::number(dataLen);
        case Column::ASCII:
            if (thisFrame.frameId() >= 0x7FFFFFF0ull)
            {
                tempString.append("MARK ");
                tempString.append(QString::number(thisFrame.frameId() & 0x7));
                return tempString;
            }
            if (thisFrame.frameType() == QCanBusFrame::DataFrame) {
                if (dataLen < 0) dataLen = 0;
                //if (dLen > 8) dLen = 8;
                for (int i = 0; i < dataLen; i++)
                {
                    char byt = thisFrame.payload()[i];
                    //0x20 through 0x7E are printable characters. Outside of that range they aren't. So use dots instead
                    if (byt < 0x20) byt = 0x2E; //dot character
                    if (byt > 0x7E) byt = 0x2E;
                    tempString.append(QString::fromUtf8(&byt, 1));
                    if (!((i+1) % bytesPerLine) && (i != (dataLen - 1))) tempString.append("\n");
                }
            }
            if (thisFrame.frameType() == QCanBusFrame::ErrorFrame)
            {
                 tempString = "ERROR";
            }
            return tempString;
        case Column::Data:
            if (dataLen < 0) dataLen = 0;
            //if (useHexMode) tempString.append("0x ");
            if (thisFrame.frameType() == QCanBusFrame::RemoteRequestFrame) {
                return tempString;
            }
            for (int i = 0; i < dataLen; i++)
            {
                if (useHexMode) tempString.append( QString::number(data[i], 16).toUpper().rightJustified(2, '0'));
                else tempString.append(QString::number(data[i], 10));
                if (!((i+1) % bytesPerLine) && (i != (dataLen - 1))) tempString.append("\n");
                else tempString.append(" ");
            }
            if (thisFrame.frameType() == thisFrame.ErrorFrame)
            {
                if (thisFrame.error() & thisFrame.TransmissionTimeoutError) tempString.append("\nTX Timeout");
                if (thisFrame.error() & thisFrame.LostArbitrationError) tempString.append("\nLost Arbitration");
                if (thisFrame.error() & thisFrame.ControllerError) tempString.append("\nController Error");
                if (thisFrame.error() & thisFrame.ProtocolViolationError) tempString.append("\nProtocol Violation");
                if (thisFrame.error() & thisFrame.TransceiverError) tempString.append("\nTransceiver Error");
                if (thisFrame.error() & thisFrame.MissingAcknowledgmentError) tempString.append("\nMissing ACK");
                if (thisFrame.error() & thisFrame.BusOffError) tempString.append("\nBus OFF");
                if (thisFrame.error() & thisFrame.BusError) tempString.append("\nBus ERR");
                if (thisFrame.error() & thisFrame.ControllerRestartError) tempString.append("\nController restart err");
                if (thisFrame.error() & thisFrame.UnknownError) tempString.append("\nUnknown error type");
            }
            //TODO: technically the actual returned bytes for an error frame encode some more info. Not interpreting it yet.

            //now, if we're supposed to interpret the data and the DBC handler is loaded then use it
            if ( (dbcHandler != nullptr) && interpretFrames && (thisFrame.frameType() == thisFrame.DataFrame) )
            {
                DBC_MESSAGE *msg = dbcHandler->findMessage(thisFrame);
                if (msg != nullptr)
                {
                    tempString.append("   <" + msg->name + ">\n");
                    if (msg->comment.length() > 1) tempString.append(msg->comment + "\n");
                    for (int j = 0; j < msg->sigHandler->getCount(); j++)
                    {                        
                        QString sigString;
                        DBC_SIGNAL* sig = msg->sigHandler->findSignalByIdx(j);

                        if ( (sig->multiplexParent == nullptr) && sig->processAsText(thisFrame, sigString))
                        {
                            tempString.append(sigString);
                            tempString.append("\n");
                            if (sig->isMultiplexor)
                            {
                                qDebug() << "Multiplexor. Diving into the tree";
                                tempString.append(sig->processSignalTree(thisFrame));
                            }
                        }
                        else if (sig->isMultiplexed && overwriteDups) //wasn't in this exact frame but is in the message. Use cached value
                        {
                            bool isInteger = false;
                            if (sig->valType == UNSIGNED_INT || sig->valType == SIGNED_INT) isInteger = true;
                            tempString.append(sig->makePrettyOutput(sig->cachedValue.toDouble(), sig->cachedValue.toLongLong(), true, isInteger));
                            tempString.append("\n");
                        }
                    }
                }
            }
            return tempString;
        case Column::Idx: ///< The frames original number --AI Helped Here
            return QString::number(thisFrame.originalIndex + 1);
        default:
            return tempString;
        }
    }

    return QVariant();
}

QVariant CANFrameModel::headerData(int section, Qt::Orientation orientation,
                                     int role) const
{
    if (role != Qt::DisplayRole)
        return QVariant();

    if (orientation == Qt::Horizontal)
    {
        switch (Column(section))
        {
        case Column::TimeStamp:
            if (overwriteDups) return QString(tr("Time Delta"));
            return QString(tr("Timestamp"));
        case Column::FrameId:
            return QString(tr("ID"));
        case Column::Extended:
            return QString(tr("Ext"));
        case Column::Remote:
            if (!overwriteDups) return QString(tr("RTR"));
            return QString(tr("Cnt"));
        case Column::Direction:
            return QString(tr("Dir"));
        case Column::Bus:
            return QString(tr("Bus"));
        case Column::Length:
            return QString(tr("Len"));
        case Column::ASCII:
            return QString(tr("ASCII"));
        case Column::Data:
            return QString(tr("Data"));
        case Column::Idx: ///< The frames original number --AI Helped Here
            return QString(tr("Frame"));
        default:
            return QString("");
        }
    }

    else
        return QString::number(section + 1);

    return QVariant();
}

bool CANFrameModel::any_filters_are_configured(void)
{
    for (auto const &val : filters)
    {
        if (val == true)
            continue;
        else
            return true;
    }
    return false;
}

bool CANFrameModel::any_busfilters_are_configured(void)
{
    for (auto const &val : busFilters)
    {
        if (val == true)
            continue;
        else
            return true;
    }
    return false;
}

void CANFrameModel::addFrame(const CANFrame& frame, bool autoRefresh = false)
{
    /*TODO: remove mutex */
    mutex.lock();
    CANFrame tempFrame;
    tempFrame = frame;

    tempFrame.setTimeStamp(QCanBusFrame::TimeStamp(0, frameTimestampMicros(tempFrame) - timeOffset));

    lastUpdateNumFrames++;

    //if this ID isn't found in the filters list then add it and show it by default
    if (!filters.contains(tempFrame.frameId()))
    {
        // if there are any filters already configured, leave the new filter disabled
        if (any_filters_are_configured())
            filters.insert(tempFrame.frameId(), false);
        else
            filters.insert(tempFrame.frameId(), true);
        needFilterRefresh = true;
    }

    //if this BusID isn't found in the busFilters list then add it and show it by default
    if (!busFilters.contains(tempFrame.bus))
    {
        // if there are any busFilters already configured, leave the new filter disabled
        if (any_busfilters_are_configured())
            busFilters.insert(tempFrame.bus, false);
        else
            busFilters.insert(tempFrame.bus, true);
        needFilterRefresh = true;
    }

    tempFrame.originalIndex = frames.count(); ///< The frames original number --AI Helped Here
    try
    {
        frames.append(tempFrame);
    }
    catch (const std::exception& ex)
    {
        qDebug() << "addFrame failed to append. App is probably going to crash. frames.length(): " << frames.length() << " Exception: " << ex.what();
        mutex.unlock();
        return;
    }

    const FrameBehavior::IngestResult ingestRes = behaviorAnalyzer.ingest(tempFrame);
    behaviorAnnotations.append(ingestRes.annotation);

    QVector<int> allUpdatedIndices;
    const auto &analyzerAnnotations = behaviorAnalyzer.annotations();
    for (const int idx : ingestRes.retroactivelyUpdatedIndices)
    {
        if (idx >= 0 && idx < behaviorAnnotations.size() && idx < analyzerAnnotations.size())
        {
            behaviorAnnotations[idx] = analyzerAnnotations[idx];
            allUpdatedIndices.append(idx);
        }
    }
    applyIncrementalContextLocked(tempFrame.originalIndex,
                                  ingestRes.retroactivelyUpdatedIndices,
                                  allUpdatedIndices);

    if (!overwriteDups)
    {
        bool rebuiltFiltered = false;
        if (!allUpdatedIndices.isEmpty())
        {
            if (hasShowOnlyBehaviorDetector())
            {
                if (autoRefresh)
                {
                    beginResetModel();
                    filteredFrames.clear();
                    for (int i = 0; i < frames.count(); ++i)
                    {
                        if (passesFrameFilter(frames[i]))
                            filteredFrames.append(frames[i]);
                    }
                    endResetModel();
                    rebuiltFiltered = true;
                }
                else
                {
                    needBehaviorFilteredRebuild = true;
                }
            }
            else if (autoRefresh)
            {
                for (const int updatedOrigIdx : allUpdatedIndices)
                {
                    for (int row = filteredFrames.count() - 1; row >= 0; --row)
                    {
                        if (filteredFrames[row].originalIndex == updatedOrigIdx)
                        {
                            const QModelIndex topLeft = index(row, 0);
                            const QModelIndex bottomRight = index(row, int(Column::NUM_COLUMN) - 1);
                            emit dataChanged(topLeft, bottomRight,
                                             {Qt::BackgroundRole, Qt::ToolTipRole, ChangedBytesRole});
                            break;
                        }
                    }
                }
            }
        }

        if (!rebuiltFiltered && passesFrameFilter(tempFrame))
        {
            if (autoRefresh) beginInsertRows(QModelIndex(), filteredFrames.count(), filteredFrames.count());
            tempFrame.frameCount = 1;
            filteredFrames.append(tempFrame);
            if (autoRefresh) endInsertRows();
        }
    }
    else //yes, overwrite dups
    {
        int existingIdx = -1;
        for (int i = 0; i < filteredFrames.count(); i++)
        {
            if ((filteredFrames[i].frameId() == tempFrame.frameId()) &&
                (filteredFrames[i].bus == tempFrame.bus))
            {
                existingIdx = i;
                break;
            }
        }

        if (existingIdx < 0)
        {
            if (passesFrameFilter(tempFrame))
            {
                if (autoRefresh) beginInsertRows(QModelIndex(), filteredFrames.count(), filteredFrames.count());
                tempFrame.frameCount = 1;
                tempFrame.timedelta = 0;
                filteredFrames.append(tempFrame);
                if (autoRefresh) endInsertRows();
            }
        }
        else
        {
            tempFrame.frameCount = filteredFrames[existingIdx].frameCount + 1;
            tempFrame.timedelta = frameTimestampMicros(tempFrame) - frameTimestampMicros(filteredFrames[existingIdx]);
            if (passesFrameFilter(tempFrame))
            {
                if (autoRefresh) beginResetModel();
                filteredFrames.replace(existingIdx, tempFrame);
                if (autoRefresh) endResetModel();
            }
            else
            {
                if (autoRefresh) beginResetModel();
                filteredFrames.remove(existingIdx);
                if (autoRefresh) endResetModel();
            }
        }
    }

    mutex.unlock();
}


void CANFrameModel::addFrames(const CANConnection*, const QVector<CANFrame>& pFrames)
{
    if(frames.length() > frames.capacity() * 0.99)
    {
        mutex.lock();
        frames.remove(0, (int)(frames.capacity() * 0.05));
        for (int i = 0; i < frames.count(); ++i)
            frames[i].originalIndex = i;
        recomputeBehaviorAnnotationsLocked();
        needBehaviorFilteredRebuild = true;
        mutex.unlock();
    }

    if(filteredFrames.length() > filteredFrames.capacity() * 0.99)
    {
        mutex.lock();
        filteredFrames.remove(0, (int)(filteredFrames.capacity() * 0.05));
        mutex.unlock();
    }

    foreach(const CANFrame& frame, pFrames)
    {
        addFrame(frame);
    }
    if (overwriteDups) //if in overwrite mode we'll update every time frames come in
    {
        beginResetModel();
        endResetModel();
    }
}

void CANFrameModel::sendRefresh()
{
    // qDebug() << "Sending mass refresh";    

    if(overwriteDups)
    {
        recalcOverwrite();
    }
    else
    {
        mutex.lock();
        QVector<CANFrame> tempContainer;
        int count = frames.count();
        for (int i = 0; i < count; i++)
        {
            if (passesFrameFilter(frames[i]))
            {
                tempContainer.append(frames[i]);
            }
        }

        beginResetModel();
        filteredFrames.clear();
        filteredFrames.append(tempContainer);
        filteredFrames.reserve(preallocSize);
        lastUpdateNumFrames = 0;
        needBehaviorFilteredRebuild = false;
        endResetModel();
        mutex.unlock();
    }
}

void CANFrameModel::sendRefresh(int pos)
{
    beginInsertRows(QModelIndex(), pos, pos);
    endInsertRows();
}

//issue a refresh for the last num entries in the model.
//used by the serial worker to do batch updates so it doesn't
//have to send thousands of messages per second
int CANFrameModel::sendBulkRefresh()
{
    if (lastUpdateNumFrames <= 0 && !needBehaviorFilteredRebuild) return 0;

    if (needBehaviorFilteredRebuild)
    {
        const int num = lastUpdateNumFrames;
        sendRefresh();
        return num;
    }

    beginResetModel();
    endResetModel();

    int num = lastUpdateNumFrames;
    lastUpdateNumFrames = 0;

    return num;
}

void CANFrameModel::clearFrames()
{
    mutex.lock();
    this->beginResetModel();
    frames.clear();
    filteredFrames.clear();
    behaviorAnnotations.clear();
    behaviorAnalyzer.reset();
    needBehaviorFilteredRebuild = false;
    if(filtersPersistDuringClear == false)
    {
        filters.clear();
        busFilters.clear();
    }
    frames.reserve(preallocSize);
    filteredFrames.reserve(preallocSize);
    this->endResetModel();
    lastUpdateNumFrames = 0;
    mutex.unlock();

    emit updatedFiltersList();
}

/*
 * Since the getListReference function returns readonly
 * you can't insert frames with it. Instead this function
 * allows for a mass import of frames into the model
 */
void CANFrameModel::insertFrames(const QVector<CANFrame> &newFrames)
{
    mutex.lock();
    const bool wasEmpty = frames.isEmpty();

    if (wasEmpty)
    {
        for (int i = 0; i < newFrames.count(); i++)
        {
            CANFrame tempFrame = newFrames[i];
            tempFrame.originalIndex = frames.count(); ///< The frames original number --AI Helped Here
            frames.append(tempFrame);

            if (!filters.contains(tempFrame.frameId())) {
                filters.insert(tempFrame.frameId(), true);
                needFilterRefresh = true;
            }

            if (!busFilters.contains(tempFrame.bus)) {
                busFilters.insert(tempFrame.bus, true);
                needFilterRefresh = true;
            }
        }

        recomputeBehaviorAnnotationsLocked();

        filteredFrames.clear();
        for (int i = 0; i < frames.count(); i++)
        {
            if (passesFrameFilter(frames[i]))
                filteredFrames.append(frames[i]);
        }
    }
    else
    {
        bool anyRetroUpdated = false;
        for (int i = 0; i < newFrames.count(); i++)
        {
            CANFrame tempFrame = newFrames[i];
            tempFrame.originalIndex = frames.count(); ///< The frames original number --AI Helped Here
            frames.append(tempFrame);

            if (!filters.contains(tempFrame.frameId())) {
                filters.insert(tempFrame.frameId(), true);
                needFilterRefresh = true;
            }

            if (!busFilters.contains(tempFrame.bus)) {
                busFilters.insert(tempFrame.bus, true);
                needFilterRefresh = true;
            }

            const FrameBehavior::IngestResult res = behaviorAnalyzer.ingest(tempFrame);
            behaviorAnnotations.append(res.annotation);

            QVector<int> updatedIndices;
            const auto &analyzerAnnotations = behaviorAnalyzer.annotations();
            for (const int idx : res.retroactivelyUpdatedIndices)
            {
                if (idx >= 0 && idx < behaviorAnnotations.size() && idx < analyzerAnnotations.size())
                {
                    behaviorAnnotations[idx] = analyzerAnnotations[idx];
                    updatedIndices.append(idx);
                }
            }
            applyIncrementalContextLocked(tempFrame.originalIndex,
                                          res.retroactivelyUpdatedIndices,
                                          updatedIndices);
            if (!updatedIndices.isEmpty())
                anyRetroUpdated = true;

            if (!hasShowOnlyBehaviorDetector() && passesFrameFilter(tempFrame))
            {
                filteredFrames.append(tempFrame);
            }
        }

        if (hasShowOnlyBehaviorDetector() && (anyRetroUpdated || !newFrames.isEmpty()))
        {
            filteredFrames.clear();
            for (int i = 0; i < frames.count(); i++)
            {
                if (passesFrameFilter(frames[i]))
                    filteredFrames.append(frames[i]);
            }
        }
    }

    lastUpdateNumFrames = newFrames.count();
    mutex.unlock();

    if (needFilterRefresh) emit updatedFiltersList();
}

// Returns raw-frame row (same coordinate space as CANFrame::originalIndex),
// not a filtered/model row.
int CANFrameModel::getIndexFromTimeID(unsigned int ID, double timestamp)
{
    int bestIndex = -1;
    const int64_t intTimeStamp = static_cast<int64_t>(timestamp * 1000000.0);

    for (int i = 0; i < frames.count(); i++)
    {
        if (frames[i].frameId() != ID) continue;

        if (frameTimestampMicros(frames[i]) <= intTimeStamp)
            bestIndex = i;
        else
            break; //drop out of loop as soon as we pass the proper timestamp
    }

    return bestIndex;
}

int CANFrameModel::findFilteredRowByOriginalIndex(int originalIndex) const ///< The frames original number --AI Helped Here
{
    for (int i = 0; i < filteredFrames.count(); i++)
    {
        if (filteredFrames[i].originalIndex == originalIndex)
            return i;
    }
    return -1;
}

void CANFrameModel::loadFilterFile(QString filename)
{
    QFile inFile(filename);
    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
        return;

    filters.clear();
    busFilters.clear();

    QString loadedRuleText;
    QueryFilterMode loadedRuleMode = QueryFilterMode::Include;
    BehaviorDetectorMode loadedCadenceMode = BehaviorDetectorMode::Off;
    int loadedCadenceTolerance = 25;
    BehaviorDetectorMode loadedBurstMode = BehaviorDetectorMode::Off;
    int loadedBurstMin = 3;
    int loadedBurstMax = 3;
    bool loadedAutoIgnore = true;

    while (!inFile.atEnd())
    {
        const QByteArray line = inFile.readLine().simplified();
        if (line.startsWith("PAYLOAD_FILTER,"))
        {
            const QString lineStr = QString::fromUtf8(line);
            const QStringList tokens = lineStr.split(',');
            if (tokens.size() >= 3)
            {
                loadedRuleMode = queryModeFromToken(tokens[1]);
                loadedRuleText = tokens.mid(2).join(',');
            }
            continue;
        }
        if (line.startsWith("BEHAVIOR_CADENCE,"))
        {
            const QStringList tokens = QString::fromUtf8(line).split(',');
            if (tokens.size() >= 2)
                loadedCadenceMode = detectorModeFromToken(tokens[1]);
            if (tokens.size() >= 3)
            {
                bool ok = false;
                const int tol = tokens[2].trimmed().toInt(&ok);
                if (ok)
                    loadedCadenceTolerance = qBound(5, tol, 200);
            }
            continue;
        }
        if (line.startsWith("BEHAVIOR_BURST,"))
        {
            const QStringList tokens = QString::fromUtf8(line).split(',');
            if (tokens.size() >= 2)
                loadedBurstMode = detectorModeFromToken(tokens[1]);
            if (tokens.size() >= 3)
            {
                bool ok = false;
                const int minRep = tokens[2].trimmed().toInt(&ok);
                if (ok)
                    loadedBurstMin = qBound(1, minRep, 10);
            }
            if (tokens.size() >= 4)
            {
                bool ok = false;
                const int maxRep = tokens[3].trimmed().toInt(&ok);
                if (ok)
                    loadedBurstMax = qBound(loadedBurstMin, maxRep, 10);
            }
            else
            {
                loadedBurstMax = loadedBurstMin;
            }
            continue;
        }
        if (line.startsWith("BEHAVIOR_AUTO_IGNORE_COUNTERS,"))
        {
            const QStringList tokens = QString::fromUtf8(line).split(',');
            if (tokens.size() >= 2)
            {
                const QString val = tokens[1].trimmed().toUpper();
                loadedAutoIgnore = (val == QStringLiteral("T") ||
                                    val == QStringLiteral("1") ||
                                    val == QStringLiteral("TRUE"));
            }
            continue;
        }
        if (line.length() > 2)
        {
            const QList<QByteArray> tokens = line.split(',');
            if (tokens.size() >= 2)
            {
                bool ok = false;
                const int id = tokens[0].toInt(&ok, 16);
                if (ok)
                {
                    if (tokens[1].toUpper() == "T") filters.insert(id, true);
                    else filters.insert(id, false);
                }
            }
        }
    }
    inFile.close();

    setBehaviorFilterConfig(loadedRuleText,
                            loadedRuleMode,
                            loadedCadenceMode,
                            loadedCadenceTolerance,
                            loadedBurstMode,
                            loadedBurstMin,
                            loadedBurstMax,
                            loadedAutoIgnore);

    emit updatedFiltersList();
}

void CANFrameModel::saveFilterFile(QString filename)
{
    QFile outFile(filename);

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
        return;

    if (!payloadFilterText.isEmpty())
    {
        outFile.write("PAYLOAD_FILTER,");
        outFile.write(queryModeToToken(payloadFilterMode).toUtf8());
        outFile.putChar(',');
        outFile.write(payloadFilterText.toUtf8());
        outFile.write("\n");
    }

    outFile.write("BEHAVIOR_CADENCE,");
    outFile.write(detectorModeToToken(cadenceShiftMode).toUtf8());
    outFile.putChar(',');
    outFile.write(QByteArray::number(cadenceShiftTolerancePercent));
    outFile.write("\n");

    outFile.write("BEHAVIOR_BURST,");
    outFile.write(detectorModeToToken(repeatBurstMode).toUtf8());
    outFile.putChar(',');
    outFile.write(QByteArray::number(repeatBurstMinRepeats));
    outFile.putChar(',');
    outFile.write(QByteArray::number(repeatBurstMaxRepeats));
    outFile.write("\n");

    outFile.write("BEHAVIOR_AUTO_IGNORE_COUNTERS,");
    outFile.putChar(autoIgnoreCounters ? 'T' : 'F');
    outFile.write("\n");

    QMap<int, bool>::const_iterator it;
    for (it = filters.begin(); it != filters.end(); ++it)
    {
        outFile.write(QString::number(it.key(), 16).toUtf8());
        outFile.putChar(',');
        if (it.value()) outFile.putChar('T');
        else outFile.putChar('F');
        outFile.write("\n");
    }
    outFile.close();
}

bool CANFrameModel::needsFilterRefresh()
{
    bool temp = needFilterRefresh;
    needFilterRefresh = false;
    return temp;
}

QByteArray CANFrameModel::getRawPayloadForRow(int filteredRow) const
{
    if (filteredRow < 0 || filteredRow >= filteredFrames.count()) return QByteArray();
    return filteredFrames[filteredRow].payload();
}

QByteArray CANFrameModel::getChangedByteMaskForRow(int filteredRow) const
{
    if (filteredRow < 0 || filteredRow >= filteredFrames.count())
        return QByteArray();

    const CANFrame &current = filteredFrames[filteredRow];
    const int dataLen = current.payload().size();
    if (dataLen <= 0)
        return QByteArray();

    const FrameBehavior::FrameAnnotation *ann = annotationForFilteredRow(filteredRow);
    if (ann == nullptr)
        return QByteArray(dataLen, '\0');

    return FrameBehavior::FrameBehaviorAnalyzer::bitmaskToByteArray(
        ann->effectiveChangedByteMask, dataLen);
}

/*
 *This used to not be const correct but it is now. So, there's little harm in
 * allowing external code to peek at our frames. There's just no touching.
 * This ability to get a direct read-only reference speeds up a variety of
 * external code that needs to access frames directly and doesn't care about
 * this model's normal output mechanism.
 */
const QVector<CANFrame>* CANFrameModel::getListReference() const
{
    return &frames;
}

const CANFrame* CANFrameModel::getFilteredFrameRef(int row) const
{
    if (row < 0 || row >= filteredFrames.count()) return nullptr;
    return &filteredFrames[row];
}

const QVector<CANFrame>* CANFrameModel::getFilteredListReference() const
{
    return &filteredFrames;
}

const QMap<int, bool>* CANFrameModel::getFiltersReference() const
{
    return &filters;
}

const QMap<int, bool>* CANFrameModel::getBusFiltersReference() const
{
    return &busFilters;
}
