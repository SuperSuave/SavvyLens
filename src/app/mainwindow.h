#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "config.h"

// SavvyLens headers
#include "analysis/analysissession.h"
#include "analysis/livechangeexplorermodel.h"
#include "analysis/selectioncontext.h"
#include "app/mainsettingsdialog.h"
#include "bookmarks/bookmarkmanager.h"
#include "bookmarks/bookmarkmanagerdialog.h"
#include "bus_protocols/isotp_handler.h"
#include "can/can_structs.h"
#include "connections/canbridgewindow.h"
#include "dbc/dbchandler.h"
#include "dbc/dbcloadsavewindow.h"
#include "dbc/dbcmaineditor.h"
#include "dbc/signalviewerwindow.h"
#include "frames/canframemodel.h"
#include "io/framefileio.h"
#include "playback/frameplaybackwindow.h"
#include "re/bisectwindow.h"
#include "re/bookmarkeventanalyzer.h"
#include "re/controlanalysisdialog.h"
#include "re/dbccomparatorwindow.h"
#include "re/discretestatewindow.h"
#include "re/filecomparatorwindow.h"
#include "re/flowviewwindow.h"
#include "re/frameinfowindow.h"
#include "re/fuzzingwindow.h"
#include "re/graphingwindow.h"
#include "re/isotp_interpreterwindow.h"
#include "re/rangestatewindow.h"
#include "re/sniffer/snifferwindow.h"
#include "re/temporalgraphwindow.h"
#include "re/udsfirmwareuploaderwindow.h"
#include "re/udsscanwindow.h"
#include "scripting/scriptingwindow.h"
#include "sender/framesenderobject.h"
#include "sender/framesenderwindow.h"

// Qt headers
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QMainWindow>
#include <QMap>
#include <QPushButton>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QSet>
#include <QSplitter>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>

// C++ standard-library headers
#include <algorithm>
#include <array>
#include <limits>

class BookmarkEventAnalyzer;
class BookmarkManager;
class BookmarkManagerDialog;
class CANConnection;
class ConnectionWindow;
class ControlAnalysisDialog;
class ControlCandidateModel;
class ControlStateDetector;
class ISOTP_InterpreterWindow;
class LiveChangeExplorerHost;
class ScriptingWindow;
class StudioHost;

class QAction;
class QDockWidget;
class QGroupBox;
class QLabel;
class QListWidgetItem;
class QPlainTextEdit;
class QWidget;

namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = 0);
    static QString loadedFileName;
    static MainWindow *getReference();
    CANFrameModel *getCANFrameModel();
    ~MainWindow();

    void handleDroppedFile(const QString &filename);

public slots:
    void handleLoadFile();
    void handleSaveFile();
    void handleSaveFilteredFile();
    void handleSaveFilters();
    void handleLoadFilters();
    void handleContinousLogging();
    void showGraphingWindow();
    void showGraphingWindow(const SelectionContext &context);
    void showStudio();
    void showLiveChangeExplorer();
    void showFrameDataAnalysis();
    void clearFrames();
    void expandAllRows();
    void collapseAllRows();
    void showPlaybackWindow();
    void showFlowViewWindow();
    void showFrameSenderWindow();
    void showSingleMultiWindow();
    void showRangeWindow();
    void showFuzzyScopeWindow();
    void showComparisonWindow();
    void showSettingsDialog();
    void showUDSFirmwareUploaderWindow();
    void showConnectionSettingsWindow();
    void showScriptingWindow();
    void showDBCFileWindow();
    void showFuzzingWindow();
    void showUDSScanWindow();
    void showISOInterpreterWindow();
    void showSnifferWindow();
    void showBisectWindow();
    void showSignalViewer();
    void showTemporalGraphWindow();
    void showDBCComparisonWindow();
    void showCANBridgeWindow();
    void exitApp();
    void handleSaveDecoded();
    void handleSaveDecodedCsv();
    void connectionStatusUpdated(int conns);
    void gridClicked(QModelIndex);
    void gridDoubleClicked(const QModelIndex &idx);
    void gridContextMenuRequest(QPoint pos);
    void copyFromTable();
    void setupAddToNewGraph();
    void setupSendToLatestGraphWindow();
    void interpretToggled(bool);
    void overwriteToggled(bool);
    void presistentFiltersToggled(bool state);
    void logReceivedFrame(CANConnection*, QVector<CANFrame>);
    void tickGUIUpdate();
    void toggleCapture();
    void normalizeTiming();
    void updateFilterList();
    void filterListItemChanged(QListWidgetItem *item);
    void busFilterListItemChanged(QListWidgetItem *item);
    void filterSetAll();
    void filterClearAll();
    void on_btnFilterSearch_clicked();
    void applyPayloadFilter();
    void clearPayloadFilter();
    void applyBehaviorDetectorSettings();
    void validatePayloadFilterInput(const QString &text);
    void headerClicked (int logicalIndex);
    void DBCSettingsUpdated();
    void showBookmarksWindow();

    void deleteBookmarkByIndex(int bookmarkIndex);
    void jumpToBookmark(int bookmarkIndex);
    void jumpToOriginalIndex(int originalIndex);
    void copyOriginalIndex();
    void filterFrameFilterList(const QString &text);
    void setAutoBookmarkNewIdsActive(bool enabled);
    void autoBookmarkTimeoutExpired();
    void triggerTimedDiscoveryBookmark();
    void analyzeCurrentBookmarkOrSelection();
    void analyzeControlStatesForLoadedLog();
    void analyzeControlStatesForSelectedFrame();
    void showControlAnalysisWindow();
    void jumpToControlCandidate(int candidateIndex);
    void bookmarkControlCandidate(int candidateIndex);
    void updateEmbeddedControlDetailsForCurrentRow(const QModelIndex &current, const QModelIndex &previous);
    void jumpToSelectedEmbeddedControlCandidate();
    void bookmarkSelectedEmbeddedControlCandidate();

    void jumpToSelectedEventCorrelationCandidate();
    void bookmarkSelectedEventCorrelationCandidate();
    void refreshAnalysisTabsForCurrentSelection();

public slots:
    void analyzeFrameData(QString frameId);
    void analyzeSelectedFrameData();
    void updateCopilotStatus(int count);
    FrameInfoWindow* getFrameInfoWindow();
    SnifferWindow* getSnifferWindow() const;
    BisectWindow* getBisectWindow() const;
    FlowViewWindow* getFlowViewWindow() const;
    FuzzingWindow* getFuzzingWindow() const;
    UDSScanWindow* getUDSScanWindow() const;
    ISOTP_InterpreterWindow* getISOTPWindow() const;
    FrameSenderWindow* getFrameSenderWindow() const;
    SignalViewerWindow* getSignalViewerWindow() const;
    GraphingWindow* getGraphingWindow() const;
    FramePlaybackWindow* getPlaybackWindow() const;
    ConnectionWindow* getConnectionWindow() const;
    void gotFrames(int);
    void updateSettings();
    void readUpdateableSettings();
    void gotCenterTimeID(uint32_t ID, double timestamp);
    void updateConnectionSettings(QString connectionType, QString port, int speed0, int speed1);

signals:
    void sendCANFrame(const CANFrame *, int);
    void suspendCapturing(bool);

    //-1 = frames cleared, -2 = a new file has been loaded (so all frames are different), otherwise # of new frames
    void framesUpdated(int numFrames); //something has updated the frame list (send at gui update frequency)
    void frameUpdateRapid(int numFrames);
    void settingsUpdated();
    void sendCenterTimeID(uint32_t ID, double timestamp);

private:
    Ui::MainWindow *ui;
    QAction *copyAct;
    static MainWindow *selfRef;

    AnalysisSession analysisSession;
    LiveChangeExplorerModel *liveChangeExplorerModel = nullptr;
    LiveChangeExplorerHost *liveChangeExplorerHost_ = nullptr;
    StudioHost *studioHost_ = nullptr;

    //canbus related data
    CANFrameModel *model;
    DBCHandler *dbcHandler;

    QMap<int, bool> displayedCanFilters;
    QMap<int, bool> displayedBusFilters;

    void filterToFrameIds(const QSet<uint32_t> &ids);
    void syncBehaviorFilterUiFromModel();
    void saveBehaviorFilterSettings() const;
    QString payloadFilterDefaultToolTip;
    void removeFrameIdsFromFilterList(const QSet<uint32_t> &ids);

    QByteArray inputBuffer;
    QTimer updateTimer;
    QElapsedTimer *elapsedTime;
    QLabel *copilotStatusLabel;
    FrameSenderObject *frameSender;
    int framesPerSec;
    int rxFrames;
    bool inhibitFilterUpdate;
    bool useHex;
    bool useColorsByCanId;
    bool allowCapture;
    bool ignoreDBCColors;
    bool CSVAbsTime;
    bool bDirty; //have frames been added or subtracted since the last save/load?
    bool useFiltered; //should sub-windows use the unfiltered or filtered frames list?

    bool continuousLogging;
    int continuousLogFlushCounter;

    //References to other windows we can display

    //Graph window is allowed to instantiate more than once. All the rest are not (yet).
    GraphingWindow *lastGraphingWindow;
    QList<GraphingWindow *> graphWindows;

    FrameInfoWindow *frameInfoWindow;
    FramePlaybackWindow *playbackWindow;
    FlowViewWindow *flowViewWindow;
    FrameSenderWindow *frameSenderWindow;
    DBCMainEditor *dbcMainEditor;
    FileComparatorWindow *comparatorWindow;
    MainSettingsDialog *settingsDialog;
    DiscreteStateWindow *discreteStateWindow;
    UDSFirmwareUploaderWindow *udsFirmwareUploaderWindow;
    ConnectionWindow *connectionWindow;
    ScriptingWindow *scriptingWindow;
    RangeStateWindow *rangeWindow;
    DBCLoadSaveWindow *dbcFileWindow;
    FuzzingWindow *fuzzingWindow;
    UDSScanWindow *udsScanWindow;
    ISOTP_InterpreterWindow *isoWindow;
    SnifferWindow* snifferWindow;
    BisectWindow* bisectWindow;
    SignalViewerWindow *signalViewerWindow;
    TemporalGraphWindow *temporalGraphWindow;
    DBCComparatorWindow *dbcComparatorWindow;
    CANBridgeWindow *canBridgeWindow;

    //various private storage
    QLabel lbStatusConnected;
    QLabel lbStatusFilename;
    QLabel lbStatusDatabase;
    QLabel lbHelp;
    int normalRowHeight;
    bool isConnected;
    QPoint contextMenuPosition;
    bool rowExpansionActive = false;

    //bookmarking -- Helped by AI
    BookmarkManager *bookmarkManager;
    BookmarkManagerDialog *bookmarkDialog;
    BookmarkEventAnalyzer *bookmarkEventAnalyzer = nullptr;
    ControlStateDetector *controlStateDetector = nullptr;
    ControlCandidateModel *controlCandidateModel = nullptr;
    ControlAnalysisDialog *controlAnalysisDialog = nullptr;

    QString quickBookmarkLabel = "Bookmark";
    QString quickBookmarkAlternateLabel = "Alternate Bookmark";
    bool quickBookmarkUseAlternatingLabels = false;
    bool quickBookmarkAlternateState = false; // false = A next, true = B next

    void triggerQuickBookmark();
    void resetQuickBookmarkToggle();

    void addBookmarkSmart(const QString &tag);
    void addBookmarkAtTail(const QString &tag);
    void addBookmarkAtCurrentSelection();
    void addBookmarkAtCurrentSelection(const QString &tag);

    quint64 makeAutoBookmarkKey(const CANFrame &frame) const;
    void processAutoBookmarks(const QVector<CANFrame> &frames);
    bool findLatestFrameByBusIdAndFormat(int bus, uint32_t frameId, bool extended, CANFrame &outFrame) const;
    void armAutoBookmarkWindow(int durationMs);

    bool autoBookmarkNewIdsActive = false;
    QSet<quint64> autoBookmarkKnownIds;
    QSet<quint64> autoBookmarkSeenIds;
    QTimer *autoBookmarkTimer = nullptr;
    int autoBookmarkDurationMs = 2000;

    BookmarkEventAnalyzer::BookmarkAnalysisResult analyzeBookmarkEvent(
            int originalIndex,
            int sameIdRadius,
            int crossIdWindowBefore,
            int crossIdWindowAfter) const;

    bool resolveFrameByOriginalIndex(int originalIndex, CANFrame &outFrame) const;
    bool bookmarkFrameByOriginalIndex(int originalIndex, const QString &label, const QString &note);

    void showBookmarkAnalysisDialog(
            const BookmarkEventAnalyzer::BookmarkAnalysisResult &result);
    void jumpToAnalysisFrameKey(
            const BookmarkEventAnalyzer::FrameKey &key);
    void jumpToAnalysisFrameIndex(int originalIndex);
    void graphAnalysisFrameKey(
            const BookmarkEventAnalyzer::FrameKey &key);
    void graphFrameByOriginalIndex(int originalIndex);

    BookmarkEventAnalyzer::BookmarkAnalysisResult lastBookmarkAnalysisResult;

    // byteinspector
    QDockWidget *inspectDock = nullptr;
    QWidget *inspectPaneWidget = nullptr;
    QSortFilterProxyModel *proxyModel = nullptr;
    void clearInspectDock();
    void updateInspectDock(const QModelIndex &current, const QModelIndex &previous);
    void populateInspectDock(const QModelIndex &sourceIndex);

    QString formatPayloadHex(const CANFrame &frame) const;
    QString formatPayloadBits(const CANFrame &frame) const;
    QString formatChangedSummary(const CANFrame &frame, const CANFrame &previousFrame) const;
    QString formatNeighborhoodText(const QModelIndex &sourceIndex, int radius = 2) const;
    QVector<int> findSameIdNeighborRows(const QModelIndex &sourceIndex, int radius) const;
    bool findPreviousFrameWithSameId(const QModelIndex &sourceIndex, CANFrame &outFrame) const;

    void setupEmbeddedAnalysisViews();
    void refreshEmbeddedControlAnalysis();
    void refreshEmbeddedEventCorrelation(
            const BookmarkEventAnalyzer::BookmarkAnalysisResult &result);
    void clearEmbeddedEventCorrelation();
    void updateEmbeddedControlDetailsTextForRow(int row);
    int currentEventCorrelationCandidateIndex() const;

    QString describeFlipStrength(double score) const;
    QString describeIdleNoise(double idleNoise) const;


    //private methods
    QString getSignalNameFromPosition(QPoint pos);
    uint32_t getMessageIDFromPosition(QPoint pos);
    bool getSelectedFrameInfo(CANFrame &outFrame, QModelIndex *outIndex = nullptr);
    SelectionContext currentSelectionContext() const;
    bool selectFrameByOriginalIndex(int originalIndex);
    void copySelection();
    void handleSaveDecodedMethod(bool csv);
    void saveDecodedTextFile(QString);
    void saveDecodedTextFileAsColumns(QString);
    void addFrameToDisplay(CANFrame &, bool);
    void updateFileStatus();
    void syncLoadedCaptureToStudio(const QVector<CANFrame> &frames);
    void syncStudioCaptureStatus();
    bool buildStateExplorerSnapshot(
        const FrameAggregateKey &key,
        QVector<CANFrame> *snapshot,
        bool *fromLoadedCapture,
        bool *snapshotBounded) const;
    void closeEvent(QCloseEvent *event);
    void onDbcNeedsRefresh(int idx);

private slots:
    void openExplorerFrameInfo(int row);
    void openExplorerGraphing(int row);
    void createExplorerMarker(int row, const QString &label);
    void exploreLiveChangeRowInStateExplorer(int row);
    void refreshStateExplorerSnapshot(const FrameAggregateKey &key);
    void showAnalysisMarkers();
    void killEmAll();
    void killWindow(QDialog *win);
    void readSettings();
    void writeSettings();
    bool eventFilter(QObject *obj, QEvent *event);
    void manageRowExpansion();
    void disableAutoRowExpansion();
    int64_t selectedFrameTimestamp();
    void scrollToNearestTimestamp(int64_t timestamp);
    void actionFilterToSelectedIds();
};

#endif // MAINWINDOW_H
