#ifndef LIVECHANGEEXPLORERMODEL_H
#define LIVECHANGEEXPLORERMODEL_H

// SavvyLens headers
#include "frameaggregatestore.h"
#include "query/canqueryrule.h"
#include "selectioncontext.h"

// Qt headers
#include <QAbstractTableModel>
#include <QByteArray>
#include <QString>
#include <QVariantMap>
#include <QVector>

// C++ standard-library headers
#include <cstdint>

class AnalysisSession;

class LiveChangeExplorerModel final : public QAbstractTableModel
{
    Q_OBJECT

    Q_PROPERTY(
        QString filterText
        READ filterText
        WRITE setFilterText
        NOTIFY filterTextChanged)

    Q_PROPERTY(
        bool filterValid
        READ filterValid
        NOTIFY filterValidationChanged)

    Q_PROPERTY(
        QString filterErrorText
        READ filterErrorText
        NOTIFY filterValidationChanged)

    Q_PROPERTY(
        int cadenceFilterMode
        READ cadenceFilterModeInt
        WRITE setCadenceFilterModeInt
        NOTIFY cadenceFilterModeChanged)

    Q_PROPERTY(
        int burstFilterMode
        READ burstFilterModeInt
        WRITE setBurstFilterModeInt
        NOTIFY burstFilterModeChanged)

    Q_PROPERTY(
        bool autoIgnoreCounters
        READ autoIgnoreCounters
        WRITE setAutoIgnoreCounters
        NOTIFY autoIgnoreCountersChanged)

public:
    enum BehaviorFilterMode
    {
        Off = 0,
        Highlight = 1,
        Filter = 2
    };
    Q_ENUM(BehaviorFilterMode)

    enum Column
    {
        BusColumn = 0,
        CanIdColumn,
        DirectionColumn,
        FormatColumn,
        FrameTypeColumn,
        CountColumn,
        RateColumn,
        LastSeenColumn,
        LatestPayloadColumn,
        ChangedBytesColumn,
        ColumnCount
    };
    Q_ENUM(Column)

    enum Role
    {
        BusRole = Qt::UserRole + 1,
        CanIdRole,
        CanIdTextRole,
        DirectionRole,
        DirectionTextRole,
        IsExtendedRole,
        FormatTextRole,
        FrameTypeRole,
        FrameTypeTextRole,
        OccurrenceCountRole,
        RateHzRole,
        RateTextRole,
        LastSeenAgeMillisecondsRole,
        LastSeenAgeTextRole,
        LatestPayloadRole,
        LatestPayloadTextRole,
        ChangedByteMaskRole,
        ChangedBitMaskRole,
        ChangedByteIndexesRole,
        HasPreviousRole,
        PayloadLengthChangedRole,
        PreviousPayloadLengthRole,
        LatestPayloadLengthRole,
        ChangedBytesTextRole,
        HasCadenceShiftRole,
        HasRepeatBurstRole
    };
    Q_ENUM(Role)

    struct Row
    {
        FrameAggregateKey key;
        quint64 occurrenceCount = 0;

        double rateHz = 0.0;
        bool hasRate = false;

        qint64 lastSeenAgeMilliseconds = -1;

        QByteArray latestPayload;

        QByteArray changedByteMask;
        QByteArray changedBitMask;

        bool hasPrevious = false;
        bool payloadLengthChanged = false;
        int previousPayloadLength = 0;
        int latestPayloadLength = 0;

        bool hasCadenceShift = false;
        bool hasRepeatBurst = false;
    };

    explicit LiveChangeExplorerModel(
        const AnalysisSession &session,
        QObject *parent = nullptr);

    int rowCount(
        const QModelIndex &parent = QModelIndex()) const override;

    int columnCount(
        const QModelIndex &parent = QModelIndex()) const override;

    QVariant data(
        const QModelIndex &index,
        int role = Qt::DisplayRole) const override;

    QVariant headerData(
        int section,
        Qt::Orientation orientation,
        int role = Qt::DisplayRole) const override;

    QHash<int, QByteArray> roleNames() const override;

    SelectionContext selectionContextForRow(int row) const;

    bool aggregateKeyForRow(
        int row,
        FrameAggregateKey *key) const;

    Q_INVOKABLE QVariantMap aggregateKeyMapForRow(int row) const;

    int rowForAggregateKey(
        const FrameAggregateKey &key) const;

    QString filterText() const;
    void setFilterText(const QString &filterText);

    bool filterValid() const;
    QString filterErrorText() const;

    BehaviorFilterMode cadenceFilterMode() const;
    void setCadenceFilterMode(BehaviorFilterMode mode);
    int cadenceFilterModeInt() const;
    void setCadenceFilterModeInt(int mode);
    Q_INVOKABLE void cycleCadenceFilterMode();

    BehaviorFilterMode burstFilterMode() const;
    void setBurstFilterMode(BehaviorFilterMode mode);
    int burstFilterModeInt() const;
    void setBurstFilterModeInt(int mode);
    Q_INVOKABLE void cycleBurstFilterMode();

    bool autoIgnoreCounters() const;
    void setAutoIgnoreCounters(bool enabled);

signals:
    void filterTextChanged();
    void filterValidationChanged();
    void cadenceFilterModeChanged();
    void burstFilterModeChanged();
    void autoIgnoreCountersChanged();

public slots:
    void refresh();
    void refreshActivityAges();
    void clear();

private:
    QString filterText_;
    bool filterValid_ = true;
    QString filterErrorText_;
    CanQuery::RuleSet parsedRuleSet_;

    BehaviorFilterMode cadenceFilterMode_ = Off;
    BehaviorFilterMode burstFilterMode_ = Off;
    bool autoIgnoreCounters_ = true;

    const AnalysisSession &session_;
    QVector<Row> rows_;
};

#endif // LIVECHANGEEXPLORERMODEL_H
