#include "livechangeexplorermodel.h"

// SavvyLens headers
#include "analysis/analysissession.h"
#include "analysis/framebehavioranalyzer.h"
#include "analysis/framecomparison.h"

// Qt headers
#include <QCanBusFrame>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVariantList>

// C++ standard-library headers
#include <algorithm>

namespace
{

    QString canIdText(std::uint32_t frameId)
    {
        return QStringLiteral("0x%1")
            .arg(frameId, 0, 16)
            .toUpper();
    }

    QString payloadText(const QByteArray &payload)
    {
        if (payload.isEmpty())
        {
            return QStringLiteral("—");
        }

        return QString::fromLatin1(payload.toHex(' ')).toUpper();
    }

    QString directionText(bool isReceived)
    {
        return isReceived
                   ? QStringLiteral("Rx")
                   : QStringLiteral("Tx");
    }

    QString formatText(bool hasExtendedFrameFormat)
    {
        return hasExtendedFrameFormat
                   ? QStringLiteral("Ext")
                   : QStringLiteral("Std");
    }

    QString frameTypeText(QCanBusFrame::FrameType frameType)
    {
        switch (frameType)
        {
        case QCanBusFrame::DataFrame:
            return QStringLiteral("Data");

        case QCanBusFrame::RemoteRequestFrame:
            return QStringLiteral("RTR");

        case QCanBusFrame::ErrorFrame:
            return QStringLiteral("Error");

        case QCanBusFrame::InvalidFrame:
            return QStringLiteral("Invalid");

        case QCanBusFrame::UnknownFrame:
        default:
            return QStringLiteral("Unknown");
        }
    }

    QString rateText(const LiveChangeExplorerModel::Row &row)
    {
        if (!row.hasRate)
        {
            return QStringLiteral("—");
        }

        if (row.rateHz >= 1000.0)
        {
            return QStringLiteral("%1 kHz")
                .arg(row.rateHz / 1000.0, 0, 'f', 1);
        }

        if (row.rateHz >= 100.0)
        {
            return QStringLiteral("%1 Hz")
                .arg(row.rateHz, 0, 'f', 0);
        }

        return QStringLiteral("%1 Hz")
            .arg(row.rateHz, 0, 'f', 1);
    }

    QString lastSeenAgeText(const LiveChangeExplorerModel::Row &row)
    {
        if (row.lastSeenAgeMilliseconds < 0)
        {
            return QStringLiteral("—");
        }

        if (row.lastSeenAgeMilliseconds < 1000)
        {
            return QStringLiteral("<1s");
        }

        const qint64 totalSeconds =
            row.lastSeenAgeMilliseconds / 1000;

        const qint64 minutes = totalSeconds / 60;
        const qint64 seconds = totalSeconds % 60;

        if (minutes > 0)
        {
            return QStringLiteral("%1m %2s")
                .arg(minutes)
                .arg(seconds);
        }

        return QStringLiteral("%1s")
            .arg(seconds);
    }

    QString changedBytesText(const LiveChangeExplorerModel::Row &row)
    {
        if (!row.hasPrevious)
        {
            return QStringLiteral("—");
        }

        QStringList changedByteIndexes;

        for (int byteIndex = 0;
             byteIndex < row.changedByteMask.size();
             ++byteIndex)
        {
            if (row.changedByteMask.at(byteIndex) != 0)
            {
                changedByteIndexes.append(
                    QStringLiteral("%1")
                        .arg(byteIndex, 2, 16, QLatin1Char('0'))
                        .toUpper());
            }
        }

        QString result;

        if (row.payloadLengthChanged)
        {
            result = QStringLiteral("LEN %1→%2")
                         .arg(row.previousPayloadLength)
                         .arg(row.latestPayloadLength);
        }

        if (!changedByteIndexes.isEmpty())
        {
            if (!result.isEmpty())
            {
                result += QStringLiteral(" · ");
            }

            result += changedByteIndexes.join(
                QLatin1Char(' '));
        }

        if (result.isEmpty())
        {
            return QStringLiteral("None");
        }

        return result;
    }

    bool rowLessThan(
        const LiveChangeExplorerModel::Row &left,
        const LiveChangeExplorerModel::Row &right)
    {
        if (left.key.bus != right.key.bus)
        {
            return left.key.bus < right.key.bus;
        }

        if (left.key.frameId != right.key.frameId)
        {
            return left.key.frameId < right.key.frameId;
        }

        if (left.key.hasExtendedFrameFormat !=
            right.key.hasExtendedFrameFormat)
        {
            return left.key.hasExtendedFrameFormat <
                   right.key.hasExtendedFrameFormat;
        }

        if (left.key.frameType != right.key.frameType)
        {
            return static_cast<int>(left.key.frameType) <
                   static_cast<int>(right.key.frameType);
        }

        return left.key.isReceived < right.key.isReceived;
    }

    void populateActivity(
        LiveChangeExplorerModel::Row *row,
        const FrameAggregate &aggregate,
        const AnalysisSession &session)
    {
        if (row == nullptr)
        {
            return;
        }

        if (aggregate.occurrenceCount >= 2 &&
            aggregate.lastObservedActivityMilliseconds >
                aggregate.firstObservedActivityMilliseconds)
        {
            const qint64 elapsedMilliseconds =
                aggregate.lastObservedActivityMilliseconds -
                aggregate.firstObservedActivityMilliseconds;

            row->rateHz =
                (static_cast<double>(
                     aggregate.occurrenceCount - 1) *
                 1000.0) /
                static_cast<double>(elapsedMilliseconds);

            row->hasRate = row->rateHz > 0.0;
        }

        row->lastSeenAgeMilliseconds =
            session.activityAgeMilliseconds(aggregate.key);
    }

    bool tryParseSimpleCanIdList(const QString &trimmed, CanQuery::RuleSet *outRuleSet)
    {
        if (outRuleSet == nullptr || trimmed.isEmpty())
        {
            return false;
        }

        for (const QChar ch : trimmed)
        {
            const bool allowed =
                ch.isSpace() ||
                ch == QLatin1Char(',') ||
                (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) ||
                (ch >= QLatin1Char('a') && ch <= QLatin1Char('f')) ||
                (ch >= QLatin1Char('A') && ch <= QLatin1Char('F')) ||
                ch == QLatin1Char('x') ||
                ch == QLatin1Char('X');
            if (!allowed)
            {
                return false;
            }
        }

        const QStringList terms = trimmed.split(
            QRegularExpression(QStringLiteral("[,\\s]+")),
            Qt::SkipEmptyParts);
        if (terms.isEmpty())
        {
            return false;
        }

        CanQuery::RuleSet ruleSet;
        ruleSet.rules.reserve(terms.size());

        for (const QString &term : terms)
        {
            QString hex = term;
            if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
            {
                hex = hex.mid(2);
            }
            if (hex.isEmpty() || hex.length() > 8)
            {
                return false;
            }
            for (const QChar ch : hex)
            {
                const bool isHexDigit =
                    (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) ||
                    (ch >= QLatin1Char('a') && ch <= QLatin1Char('f')) ||
                    (ch >= QLatin1Char('A') && ch <= QLatin1Char('F'));
                if (!isHexDigit)
                {
                    return false;
                }
            }

            bool ok = false;
            const quint64 value = hex.toULongLong(&ok, 16);
            if (!ok || value > 0x1FFFFFFFu)
            {
                return false;
            }

            CanQuery::Rule rule;
            rule.canId = static_cast<std::uint32_t>(value);
            ruleSet.rules.append(rule);
        }

        *outRuleSet = std::move(ruleSet);
        return true;
    }

    bool hasPositiveIncludeRule(const CanQuery::RuleSet &ruleSet) noexcept
    {
        if (ruleSet.isEmpty())
        {
            return false;
        }

        const bool invertAll = ruleSet.queryNegated;
        for (const CanQuery::Rule &rule : ruleSet.rules)
        {
            if (!(rule.negated ^ invertAll))
            {
                return true;
            }
        }
        return false;
    }

    LiveChangeExplorerModel::BehaviorFilterMode clampBehaviorFilterMode(int mode) noexcept
    {
        switch (mode)
        {
        case LiveChangeExplorerModel::Highlight:
            return LiveChangeExplorerModel::Highlight;
        case LiveChangeExplorerModel::Filter:
            return LiveChangeExplorerModel::Filter;
        case LiveChangeExplorerModel::Off:
        default:
            return LiveChangeExplorerModel::Off;
        }
    }

    LiveChangeExplorerModel::BehaviorFilterMode nextBehaviorFilterMode(
        LiveChangeExplorerModel::BehaviorFilterMode mode) noexcept
    {
        switch (mode)
        {
        case LiveChangeExplorerModel::Off:
            return LiveChangeExplorerModel::Highlight;
        case LiveChangeExplorerModel::Highlight:
            return LiveChangeExplorerModel::Filter;
        case LiveChangeExplorerModel::Filter:
        default:
            return LiveChangeExplorerModel::Off;
        }
    }

} // namespace

LiveChangeExplorerModel::LiveChangeExplorerModel(
    const AnalysisSession &session,
    QObject *parent)
    : QAbstractTableModel(parent), session_(session)
{
}

QString LiveChangeExplorerModel::filterText() const
{
    return filterText_;
}

void LiveChangeExplorerModel::setFilterText(
    const QString &filterText)
{
    if (filterText_ == filterText)
    {
        return;
    }

    filterText_ = filterText;

    const QString trimmed = filterText_.trimmed();
    bool newValid = true;
    QString newError;
    CanQuery::RuleSet newRuleSet;

    if (!trimmed.isEmpty())
    {
        const CanQuery::ParseResult parsed = CanQuery::parseRules(trimmed);
        if (parsed.ok)
        {
            newRuleSet = parsed.ruleSet;
        }
        else if (!tryParseSimpleCanIdList(trimmed, &newRuleSet))
        {
            newValid = false;
            newError = parsed.error.message;
        }
    }

    const bool validationChanged =
        (filterValid_ != newValid) || (filterErrorText_ != newError);
    filterValid_ = newValid;
    filterErrorText_ = newError;

    emit filterTextChanged();
    if (validationChanged)
    {
        emit filterValidationChanged();
    }

    if (newValid)
    {
        parsedRuleSet_ = std::move(newRuleSet);
        refresh();
    }
}

bool LiveChangeExplorerModel::filterValid() const
{
    return filterValid_;
}

QString LiveChangeExplorerModel::filterErrorText() const
{
    return filterErrorText_;
}

LiveChangeExplorerModel::BehaviorFilterMode LiveChangeExplorerModel::cadenceFilterMode() const
{
    return cadenceFilterMode_;
}

void LiveChangeExplorerModel::setCadenceFilterMode(BehaviorFilterMode mode)
{
    if (cadenceFilterMode_ == mode)
    {
        return;
    }

    cadenceFilterMode_ = mode;
    emit cadenceFilterModeChanged();
    refresh();
}

int LiveChangeExplorerModel::cadenceFilterModeInt() const
{
    return static_cast<int>(cadenceFilterMode_);
}

void LiveChangeExplorerModel::setCadenceFilterModeInt(int mode)
{
    setCadenceFilterMode(clampBehaviorFilterMode(mode));
}

void LiveChangeExplorerModel::cycleCadenceFilterMode()
{
    setCadenceFilterMode(nextBehaviorFilterMode(cadenceFilterMode_));
}

LiveChangeExplorerModel::BehaviorFilterMode LiveChangeExplorerModel::burstFilterMode() const
{
    return burstFilterMode_;
}

void LiveChangeExplorerModel::setBurstFilterMode(BehaviorFilterMode mode)
{
    if (burstFilterMode_ == mode)
    {
        return;
    }

    burstFilterMode_ = mode;
    emit burstFilterModeChanged();
    refresh();
}

int LiveChangeExplorerModel::burstFilterModeInt() const
{
    return static_cast<int>(burstFilterMode_);
}

void LiveChangeExplorerModel::setBurstFilterModeInt(int mode)
{
    setBurstFilterMode(clampBehaviorFilterMode(mode));
}

void LiveChangeExplorerModel::cycleBurstFilterMode()
{
    setBurstFilterMode(nextBehaviorFilterMode(burstFilterMode_));
}

bool LiveChangeExplorerModel::autoIgnoreCounters() const
{
    return autoIgnoreCounters_;
}

void LiveChangeExplorerModel::setAutoIgnoreCounters(bool enabled)
{
    if (autoIgnoreCounters_ == enabled)
    {
        return;
    }

    autoIgnoreCounters_ = enabled;
    emit autoIgnoreCountersChanged();
    refresh();
}

int LiveChangeExplorerModel::rowCount(
    const QModelIndex &parent) const
{
    if (parent.isValid())
    {
        return 0;
    }

    return rows_.size();
}

int LiveChangeExplorerModel::columnCount(
    const QModelIndex &parent) const
{
    if (parent.isValid())
    {
        return 0;
    }

    return ColumnCount;
}

SelectionContext LiveChangeExplorerModel::selectionContextForRow(
    int row) const
{
    SelectionContext context;

    if (row < 0 || row >= rows_.size())
    {
        return context;
    }

    const Row &selectedRow = rows_.at(row);

    context.setCanId(selectedRow.key.frameId);
    context.setBus(selectedRow.key.bus);

    return context;
}

bool LiveChangeExplorerModel::aggregateKeyForRow(
    int row,
    FrameAggregateKey *key) const
{
    if (key == nullptr ||
        row < 0 ||
        row >= rows_.size())
    {
        return false;
    }

    *key = rows_.at(row).key;
    return true;
}

QVariantMap LiveChangeExplorerModel::aggregateKeyMapForRow(
    int row) const
{
    if (row < 0 || row >= rows_.size())
    {
        return QVariantMap();
    }

    const FrameAggregateKey &key = rows_.at(row).key;

    QVariantMap result;
    result.insert(QStringLiteral("bus"), key.bus);
    result.insert(QStringLiteral("canId"), key.frameId);
    result.insert(QStringLiteral("isExtended"),
                  key.hasExtendedFrameFormat);
    result.insert(QStringLiteral("frameType"),
                  static_cast<int>(key.frameType));
    result.insert(QStringLiteral("isReceived"), key.isReceived);
    return result;
}

int LiveChangeExplorerModel::rowForAggregateKey(
    const FrameAggregateKey &key) const
{
    for (int row = 0; row < rows_.size(); ++row)
    {
        if (rows_.at(row).key == key)
        {
            return row;
        }
    }

    return -1;
}

QVariant LiveChangeExplorerModel::data(
    const QModelIndex &index,
    int role) const
{
    if (!index.isValid() ||
        index.row() < 0 ||
        index.row() >= rows_.size())
    {
        return QVariant();
    }

    const Row &row = rows_.at(index.row());

    switch (role)
    {
    case Qt::DisplayRole:
        switch (index.column())
        {
        case BusColumn:
            return row.key.bus;

        case CanIdColumn:
            return canIdText(row.key.frameId);

        case DirectionColumn:
            return directionText(row.key.isReceived);

        case FormatColumn:
            return formatText(row.key.hasExtendedFrameFormat);

        case FrameTypeColumn:
            return frameTypeText(row.key.frameType);

        case CountColumn:
            return QVariant::fromValue(row.occurrenceCount);

        case RateColumn:
            return rateText(row);

        case LastSeenColumn:
            return lastSeenAgeText(row);

        case LatestPayloadColumn:
            return payloadText(row.latestPayload);

        case ChangedBytesColumn:
            return changedBytesText(row);

        default:
            return QVariant();
        }

    case BusRole:
        return row.key.bus;

    case CanIdRole:
        return row.key.frameId;

    case CanIdTextRole:
        return canIdText(row.key.frameId);

    case DirectionRole:
        return row.key.isReceived;

    case DirectionTextRole:
        return directionText(row.key.isReceived);

    case IsExtendedRole:
        return row.key.hasExtendedFrameFormat;

    case FormatTextRole:
        return formatText(row.key.hasExtendedFrameFormat);

    case FrameTypeRole:
        return static_cast<int>(row.key.frameType);

    case FrameTypeTextRole:
        return frameTypeText(row.key.frameType);

    case OccurrenceCountRole:
        return QVariant::fromValue(row.occurrenceCount);

    case RateHzRole:
        return row.hasRate
                   ? QVariant::fromValue(row.rateHz)
                   : QVariant();

    case RateTextRole:
        return rateText(row);

    case LastSeenAgeMillisecondsRole:
        return row.lastSeenAgeMilliseconds;

    case LastSeenAgeTextRole:
        return lastSeenAgeText(row);

    case LatestPayloadRole:
        return row.latestPayload;

    case LatestPayloadTextRole:
        return payloadText(row.latestPayload);

    case ChangedByteMaskRole:
        return row.changedByteMask;

    case ChangedBitMaskRole:
        return row.changedBitMask;

    case ChangedByteIndexesRole:
    {
        QVariantList indexes;

        for (int byteIndex = 0;
             byteIndex < row.changedByteMask.size();
             ++byteIndex)
        {
            if (row.changedByteMask.at(byteIndex) != 0)
            {
                indexes.append(byteIndex);
            }
        }

        return indexes;
    }

    case HasPreviousRole:
        return row.hasPrevious;

    case PayloadLengthChangedRole:
        return row.payloadLengthChanged;

    case PreviousPayloadLengthRole:
        return row.previousPayloadLength;

    case LatestPayloadLengthRole:
        return row.latestPayloadLength;

    case ChangedBytesTextRole:
        return changedBytesText(row);

    case HasCadenceShiftRole:
        return row.hasCadenceShift;

    case HasRepeatBurstRole:
        return row.hasRepeatBurst;

    default:
        return QVariant();
    }
}

QVariant LiveChangeExplorerModel::headerData(
    int section,
    Qt::Orientation orientation,
    int role) const
{
    if (orientation != Qt::Horizontal ||
        role != Qt::DisplayRole)
    {
        return QVariant();
    }

    switch (section)
    {
    case BusColumn:
        return QStringLiteral("Bus");

    case CanIdColumn:
        return QStringLiteral("CAN ID");

    case DirectionColumn:
        return QStringLiteral("Direction");

    case FormatColumn:
        return QStringLiteral("Format");

    case FrameTypeColumn:
        return QStringLiteral("Type");

    case CountColumn:
        return QStringLiteral("Count");

    case RateColumn:
        return QStringLiteral("Rate");

    case LastSeenColumn:
        return QStringLiteral("Last Seen");

    case LatestPayloadColumn:
        return QStringLiteral("Latest Payload");

    case ChangedBytesColumn:
        return QStringLiteral("Changed Bytes");

    default:
        return QVariant();
    }
}

QHash<int, QByteArray> LiveChangeExplorerModel::roleNames() const
{
    QHash<int, QByteArray> roles;

    roles.insert(BusRole, "bus");
    roles.insert(CanIdRole, "canId");
    roles.insert(CanIdTextRole, "canIdText");
    roles.insert(DirectionRole, "isReceived");
    roles.insert(DirectionTextRole, "directionText");
    roles.insert(IsExtendedRole, "isExtended");
    roles.insert(FormatTextRole, "formatText");
    roles.insert(FrameTypeRole, "frameType");
    roles.insert(FrameTypeTextRole, "frameTypeText");
    roles.insert(OccurrenceCountRole, "occurrenceCount");
    roles.insert(RateHzRole, "rateHz");
    roles.insert(RateTextRole, "rateText");
    roles.insert(
        LastSeenAgeMillisecondsRole,
        "lastSeenAgeMilliseconds");
    roles.insert(LastSeenAgeTextRole, "lastSeenAgeText");
    roles.insert(LatestPayloadRole, "latestPayload");
    roles.insert(LatestPayloadTextRole, "latestPayloadText");
    roles.insert(ChangedByteMaskRole, "changedByteMask");
    roles.insert(ChangedBitMaskRole, "changedBitMask");
    roles.insert(ChangedByteIndexesRole, "changedByteIndexes");
    roles.insert(HasPreviousRole, "hasPrevious");
    roles.insert(PayloadLengthChangedRole, "payloadLengthChanged");
    roles.insert(PreviousPayloadLengthRole, "previousPayloadLength");
    roles.insert(LatestPayloadLengthRole, "latestPayloadLength");
    roles.insert(ChangedBytesTextRole, "changedBytesText");
    roles.insert(HasCadenceShiftRole, "hasCadenceShift");
    roles.insert(HasRepeatBurstRole, "hasRepeatBurst");

    return roles;
}

void LiveChangeExplorerModel::refresh()
{
    QVector<Row> refreshedRows;

    const QVector<FrameAggregateKey> keys =
        session_.aggregateKeys();

    refreshedRows.reserve(keys.size());

    const bool hasQueryRules = !parsedRuleSet_.isEmpty();
    const bool requireRuleMatch = hasPositiveIncludeRule(parsedRuleSet_);
    const bool cadenceFilterActive = (cadenceFilterMode_ == Filter);
    const bool burstFilterActive = (burstFilterMode_ == Filter);

    for (const FrameAggregateKey &key : keys)
    {
        const FrameAggregate *aggregate =
            session_.findAggregate(key);

        if (aggregate == nullptr)
        {
            continue;
        }

        const FrameBehavior::FrameAnnotation behaviorAnn =
            session_.evaluateLatestBehavior(
                key,
                autoIgnoreCounters_,
                parsedRuleSet_,
                FrameBehavior::RuleMode::Include);

        if (hasQueryRules)
        {
            if (behaviorAnn.hasFlag(FrameBehavior::AnnotationFlag::ExcludedByRule))
            {
                continue;
            }
            if (requireRuleMatch &&
                !behaviorAnn.hasFlag(FrameBehavior::AnnotationFlag::RuleMatched))
            {
                continue;
            }
        }

        const bool rawCadenceShift = session_.hasCadenceShift(key);
        const bool rawRepeatBurst = session_.hasRepeatBurst(key, autoIgnoreCounters_);

        if (cadenceFilterActive || burstFilterActive)
        {
            const bool matchedDetector =
                (cadenceFilterActive && rawCadenceShift) ||
                (burstFilterActive && rawRepeatBurst);
            if (!matchedDetector)
            {
                continue;
            }
        }

        Row row;
        row.key = aggregate->key;
        row.occurrenceCount = aggregate->occurrenceCount;
        row.latestPayload = aggregate->lastIngested.payload;
        row.latestPayloadLength = row.latestPayload.size();
        row.hasCadenceShift = (cadenceFilterMode_ != Off) && rawCadenceShift;
        row.hasRepeatBurst = (burstFilterMode_ != Off) && rawRepeatBurst;

        populateActivity(&row, *aggregate, session_);

        FrameComparison comparison;

        if (session_.compareLatest(key, &comparison))
        {
            row.hasPrevious = true;
            row.changedByteMask =
                comparison.payloadDiff.changedByteMask;
            row.changedBitMask =
                comparison.payloadDiff.changedBitMask;
            row.payloadLengthChanged =
                comparison.payloadDiff.lengthChanged;
            row.previousPayloadLength =
                comparison.payloadDiff.previousLength;
            row.latestPayloadLength =
                comparison.payloadDiff.currentLength;

            const int maskLimit = std::min(64, row.changedByteMask.size());
            for (int byteIndex = 0; byteIndex < maskLimit; ++byteIndex)
            {
                if ((behaviorAnn.effectiveChangedByteMask & (1ULL << byteIndex)) == 0ULL)
                {
                    row.changedByteMask[byteIndex] = 0;
                    if (byteIndex < row.changedBitMask.size())
                    {
                        row.changedBitMask[byteIndex] = 0;
                    }
                }
            }
        }

        refreshedRows.append(row);
    }

    std::sort(
        refreshedRows.begin(),
        refreshedRows.end(),
        rowLessThan);

    bool structureChanged = refreshedRows.size() != rows_.size();

    if (!structureChanged)
    {
        for (int rowIndex = 0;
             rowIndex < refreshedRows.size();
             ++rowIndex)
        {
            if (!(refreshedRows.at(rowIndex).key ==
                  rows_.at(rowIndex).key))
            {
                structureChanged = true;
                break;
            }
        }
    }

    if (structureChanged)
    {
        beginResetModel();
        rows_ = std::move(refreshedRows);
        endResetModel();
        return;
    }

    for (int rowIndex = 0;
         rowIndex < refreshedRows.size();
         ++rowIndex)
    {
        const Row &refreshedRow = refreshedRows.at(rowIndex);
        Row &currentRow = rows_[rowIndex];

        const bool rowChanged =
            currentRow.occurrenceCount !=
                refreshedRow.occurrenceCount ||
            currentRow.hasRate != refreshedRow.hasRate ||
            currentRow.rateHz != refreshedRow.rateHz ||
            currentRow.lastSeenAgeMilliseconds !=
                refreshedRow.lastSeenAgeMilliseconds ||
            currentRow.latestPayload != refreshedRow.latestPayload ||
            currentRow.changedByteMask !=
                refreshedRow.changedByteMask ||
            currentRow.changedBitMask !=
                refreshedRow.changedBitMask ||
            currentRow.hasPrevious != refreshedRow.hasPrevious ||
            currentRow.payloadLengthChanged !=
                refreshedRow.payloadLengthChanged ||
            currentRow.previousPayloadLength !=
                refreshedRow.previousPayloadLength ||
            currentRow.latestPayloadLength !=
                refreshedRow.latestPayloadLength ||
            currentRow.hasCadenceShift !=
                refreshedRow.hasCadenceShift ||
            currentRow.hasRepeatBurst !=
                refreshedRow.hasRepeatBurst;

        if (!rowChanged)
        {
            continue;
        }

        currentRow = refreshedRow;

        const QModelIndex first = index(rowIndex, 0);
        const QModelIndex last = index(
            rowIndex,
            ColumnCount - 1);

        emit dataChanged(first, last);
    }
}

void LiveChangeExplorerModel::refreshActivityAges()
{
    for (int rowIndex = 0; rowIndex < rows_.size(); ++rowIndex)
    {
        Row &row = rows_[rowIndex];

        const qint64 refreshedAgeMilliseconds =
            session_.activityAgeMilliseconds(row.key);

        if (row.lastSeenAgeMilliseconds ==
            refreshedAgeMilliseconds)
        {
            continue;
        }

        row.lastSeenAgeMilliseconds =
            refreshedAgeMilliseconds;

        const QModelIndex first = index(
            rowIndex,
            LastSeenColumn);

        const QModelIndex last = index(
            rowIndex,
            LastSeenColumn);

        emit dataChanged(
            first,
            last,
            {
                LastSeenAgeMillisecondsRole,
                LastSeenAgeTextRole
            });
    }
}

void LiveChangeExplorerModel::clear()
{
    beginResetModel();
    rows_.clear();
    endResetModel();
}
