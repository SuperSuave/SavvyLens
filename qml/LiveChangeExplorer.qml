import QtQuick 2.15
import QtQuick.Controls 2.15
import SavvyLens 1.0

Rectangle {
    id: root

    implicitWidth: 1130
    implicitHeight: 640

    color: Theme.background

    property int selectedRow: -1
    property var selectedAggregateKey: null

    readonly property var columnHeaders: [
        "Bus",
        "CAN ID",
        "Direction",
        "Format",
        "Type",
        "Count",
        "Rate",
        "Last Seen",
        "Latest Payload",
        "Changed Bytes"
    ]

    readonly property var columnWidths: [
        64,
        108,
        88,
        76,
        88,
        110,
        104,
        98,
        320,
        230
    ]

    function cellText(column,
                      bus,
                      canIdText,
                      directionText,
                      formatText,
                      frameTypeText,
                      occurrenceCount,
                      rateText,
                      lastSeenAgeText,
                      latestPayloadText,
                      changedBytesText) {
        switch (column) {
        case 0:
            return bus
        case 1:
            return canIdText
        case 2:
            return directionText
        case 3:
            return formatText
        case 4:
            return frameTypeText
        case 5:
            return occurrenceCount
        case 6:
            return rateText
        case 7:
            return lastSeenAgeText
        case 8:
            return latestPayloadText
        case 9:
            return changedBytesText
        default:
            return ""
        }
    }

    function selectedRowKey() {
        if (liveChangeExplorerModel === null
                || selectedRow < 0
                || selectedRow >= liveChangeExplorerModel.rowCount())
        {
            return null
        }

        var aggregateKey =
                liveChangeExplorerModel.aggregateKeyMapForRow(selectedRow)

        return Object.keys(aggregateKey).length > 0
                ? aggregateKey
                : null
    }

    function restoreSelectedRow() {
        if (selectedAggregateKey === null)
            return

        for (var row = 0;
            row < liveChangeExplorerModel.rowCount();
            ++row)
        {
            var aggregateKey =
                    liveChangeExplorerModel.aggregateKeyMapForRow(row)

            if (Object.keys(aggregateKey).length === 0)
                continue

            var bus = aggregateKey.bus
            var canId = aggregateKey.canId
            var isExtended = aggregateKey.isExtended
            var frameType = aggregateKey.frameType
            var isReceived = aggregateKey.isReceived

            if (bus === selectedAggregateKey.bus
                    && canId === selectedAggregateKey.canId
                    && isExtended === selectedAggregateKey.isExtended
                    && frameType === selectedAggregateKey.frameType
                    && isReceived === selectedAggregateKey.isReceived)
            {
                selectedRow = row
                return
            }
        }

        selectedRow = -1
        selectedAggregateKey = null
    }

    AnalysisMarkersDialog {
        id: analysisMarkersDialog

        parent: root
        markersModel: []
    }

    Timer {
        interval: 1000
        repeat: true
        running: true

        onTriggered: liveChangeExplorerModel.refreshActivityAges()
    }

    Popup {
        id: markerLabelDialog

        property int markerRow: -1

        parent: root
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        padding: 0

        width: 420
        height: 214

        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - height) / 2)

        background: Rectangle {
            radius: Theme.radiusMedium
            color: Theme.popoverSurface
            border.color: Theme.tooltipBorder
            border.width: 1
        }

        contentItem: Rectangle {
            color: Theme.surface

            Column {
                anchors.fill: parent
                anchors.margins: Theme.spacingLarge
                spacing: Theme.spacingMedium

                Text {
                    text: "CREATE ANALYSIS MARKER"
                    color: Theme.textPrimary

                    font.bold: true
                    font.pixelSize: 14
                    font.letterSpacing: 1.0
                }

                Text {
                    width: parent.width
                    text: "Optionally label this session-only marker."
                    color: Theme.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                Text {
                    text: "LABEL"
                    color: Theme.textMuted

                    font.bold: true
                    font.pixelSize: 10
                    font.letterSpacing: 0.8
                }

                TextField {
                    id: markerLabelField

                    width: parent.width
                    placeholderText: "Optional marker label"
                    color: Theme.textPrimary
                    placeholderTextColor: Theme.textFaint
                    selectByMouse: true

                    background: Rectangle {
                        radius: Theme.radiusSmall
                        color: Theme.surfaceInset
                        border.color: markerLabelField.activeFocus
                                    ? Theme.focus
                                    : Theme.border
                        border.width: 1
                    }

                    onAccepted: {
                        liveChangeExplorerHost.createMarkerForRow(
                                    markerLabelDialog.markerRow,
                                    markerLabelField.text.trim())

                        markerLabelDialog.close()
                    }
                }

                Row {
                    anchors.right: parent.right
                    spacing: 8

                    Button {
                        id: cancelMarkerButton

                        text: "Cancel"

                        background: Rectangle {
                            radius: Theme.radiusSmall
                            color: cancelMarkerButton.down
                                   ? Theme.pressed
                                   : cancelMarkerButton.hovered
                                     ? Theme.hover
                                     : Theme.surfaceRaised
                            border.color: cancelMarkerButton.activeFocus
                                          ? Theme.focus
                                          : cancelMarkerButton.hovered
                                            ? Theme.borderStrong
                                            : Theme.border
                            border.width: 1
                        }

                        contentItem: Text {
                            text: cancelMarkerButton.text
                            color: Theme.textPrimary
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            font.pixelSize: 11
                        }

                        onClicked: markerLabelDialog.close()
                    }

                    Button {
                        id: confirmMarkerButton

                        text: "Create Marker"

                        background: Rectangle {
                            radius: Theme.radiusSmall
                            color: confirmMarkerButton.down
                                   ? Theme.pressed
                                   : confirmMarkerButton.hovered
                                     ? Theme.accent
                                     : Theme.accentSubtle
                            border.color: confirmMarkerButton.activeFocus
                                          ? Theme.focus
                                          : Theme.accent
                            border.width: 1
                        }

                        contentItem: Text {
                            text: confirmMarkerButton.text
                            color: Theme.textPrimary
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            font.pixelSize: 11
                        }

                        onClicked: {
                            liveChangeExplorerHost.createMarkerForRow(
                                        markerLabelDialog.markerRow,
                                        markerLabelField.text.trim())

                            markerLabelDialog.close()
                        }
                    }
                }
            }
        }

        onVisibleChanged: {
            if (!visible)
            {
                markerRow = -1
                markerLabelField.text = ""
            }
        }
    }

    function openAnalysisMarkersDialog(markers)
    {
        analysisMarkersDialog.markersModel = markers
        analysisMarkersDialog.open()
    }

    Rectangle {
        id: workspaceHeader

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right

        height: 70
        color: Theme.surface

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom

            width: 5
            color: Theme.accent
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom

            height: 1
            color: Theme.border
        }

        Column {
            anchors.left: parent.left
            anchors.leftMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4

            Text {
                text: "LIVE CHANGE EXPLORER"
                color: Theme.textPrimary

                font.bold: true
                font.pixelSize: 16
                font.letterSpacing: 1.6
            }

            Text {
                text: "CAN identity and payload-difference analysis"
                color: Theme.textMuted
                font.pixelSize: 12
            }
        }

        Rectangle {
            readonly property bool isLoadedCapture:
                typeof studioHost !== "undefined"
                && studioHost
                && studioHost.hasLoadedCapture

            anchors.right: parent.right
            anchors.rightMargin: 18
            anchors.verticalCenter: parent.verticalCenter

            width: 94
            height: 26
            radius: 13

            color: isLoadedCapture ? Theme.readOnlySubtle : Theme.successSubtle
            border.color: isLoadedCapture ? Theme.readOnlyBorder : Theme.successStrongBorder
            border.width: 1

            Row {
                anchors.centerIn: parent
                spacing: 6

                Rectangle {
                    width: 7
                    height: 7
                    radius: 4
                    color: parent.parent.isLoadedCapture ? Theme.readOnly : Theme.success
                }

                Text {
                    text: parent.parent.isLoadedCapture ? "CAPTURE" : "LIVE"
                    color: parent.parent.isLoadedCapture ? Theme.readOnly : Theme.success

                    font.bold: true
                    font.pixelSize: 10
                    font.letterSpacing: 1
                }
            }
        }
    }

    Rectangle {
        id: tableCard

        anchors.top: workspaceHeader.bottom
        anchors.topMargin: 16
        anchors.left: parent.left
        anchors.leftMargin: 16
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16

        radius: 6
        color: Theme.surface
        border.color: Theme.border
        border.width: 1

        Rectangle {
            id: tableAccentLine

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top

            height: 2
            color: Theme.accent
            opacity: 0.7
        }

        Row {
            id: headerRow

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.topMargin: tableAccentLine.height

            height: 36

            Repeater {
                model: root.columnHeaders.length

                Rectangle {
                    width: root.columnWidths[index]
                    height: headerRow.height

                    color: Theme.surfaceRaised
                    border.color: Theme.border
                    border.width: 1

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8

                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight

                        text: root.columnHeaders[index]
                        color: Theme.textMuted

                        font.bold: true
                        font.pixelSize: 11
                        font.letterSpacing: 0.6
                    }
                }
            }
        }

        TableView {
            id: tableView

            anchors.top: headerRow.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: selectionActions.height

            clip: true
            boundsBehavior: Flickable.StopAtBounds

            model: liveChangeExplorerModel

            columnWidthProvider: function(column) {
                return root.columnWidths[column]
            }

            rowHeightProvider: function(row) {
                return 32
            }

            delegate: Rectangle {
                implicitWidth: root.columnWidths[column]
                implicitHeight: 32

                property bool isSelected: row === root.selectedRow
                property bool isChangeColumn: column === 9
                property bool comparisonAvailable:
                    typeof hasPrevious !== "undefined"
                    && hasPrevious === true
                property bool lengthChanged:
                    comparisonAvailable
                    && typeof payloadLengthChanged !== "undefined"
                    && payloadLengthChanged === true
                property bool payloadChanged:
                    comparisonAvailable
                    && typeof changedBytesText !== "undefined"
                    && changedBytesText !== "None"
                    && !lengthChanged
                property bool showCadenceBadge:
                    column === 6
                    && typeof hasCadenceShift !== "undefined"
                    && hasCadenceShift === true
                property bool showBurstBadge:
                    column === 9
                    && typeof hasRepeatBurst !== "undefined"
                    && hasRepeatBurst === true

                color: {
                    if (isSelected)
                        return Theme.accentSubtle

                    if (isChangeColumn && lengthChanged)
                        return Theme.warningSubtle

                    if (isChangeColumn && payloadChanged)
                        return Theme.successSubtle

                    return row % 2 === 0
                            ? Theme.surface
                            : Theme.surfaceInset
                }

                border.color: {
                    if (isChangeColumn && lengthChanged)
                        return Theme.warningBorder

                    if (isChangeColumn && payloadChanged)
                        return Theme.successBorder

                    return Theme.border
                }

                border.width: isSelected ? 0 : 1

                Rectangle {
                    visible: !isSelected

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom

                    height: 1
                    color: Theme.border
                }

                Rectangle {
                    visible: isSelected

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top

                    height: 1
                    color: Theme.accent
                }

                Rectangle {
                    visible: isSelected

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom

                    height: 1
                    color: Theme.accent
                }

                Rectangle {
                    visible: isSelected && column === 0

                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom

                    width: 3
                    color: Theme.accent
                }

                Rectangle {
                    visible: isSelected
                             && column === root.columnHeaders.length - 1

                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom

                    width: 1
                    color: Theme.accent
                }
                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 8
                    spacing: 7

                    // Reserve dot space only for a Changed Bytes cell that has an actual change.
                    Item {
                        id: changeIndicatorSlot

                        readonly property bool active:
                            isChangeColumn
                            && comparisonAvailable
                            && (payloadChanged || lengthChanged)

                        width: active ? 7 : 0
                        height: parent.height
                        visible: active

                        Rectangle {
                            anchors.centerIn: parent

                            width: 7
                            height: 7
                            radius: width / 2

                            color: lengthChanged ? Theme.warning : Theme.success
                        }
                    }

                    Item {
                        id: payloadCell

                        width: column === 8 ? parent.width : 0
                        height: parent.height

                        visible: column === 8

                        readonly property bool payloadHasChanges:
                            typeof hasPrevious !== "undefined"
                            && hasPrevious === true
                            && typeof changedByteIndexes !== "undefined"
                            && changedByteIndexes !== null
                            && changedByteIndexes.length > 0

                        // Always-present fallback payload text.
                        Text {
                            id: plainPayloadText

                            anchors.fill: parent
                            anchors.rightMargin: 4

                            visible: !payloadCell.payloadHasChanges

                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight

                            text: latestPayloadText
                            color: Theme.textPrimary

                            font.family: "Consolas"
                            font.pixelSize: 12
                        }

                        // Used only for frames with an actual changed byte.
                        Row {
                            id: highlightedPayloadRow

                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3

                            visible: payloadCell.payloadHasChanges

                            Repeater {
                                model: payloadCell.payloadHasChanges
                                       ? latestPayloadText.split(" ")
                                       : []

                                Rectangle {
                                    readonly property bool isChangedByte:
                                        changedByteIndexes.indexOf(index) !== -1

                                    width: byteLabel.implicitWidth + 6
                                    height: 20
                                    radius: 3

                                    color: {
                                        if (!isChangedByte)
                                            return "transparent"

                                        return payloadLengthChanged
                                                ? Theme.warningSubtle
                                                : Theme.successSubtle
                                    }

                                    border.color: {
                                        if (!isChangedByte)
                                            return "transparent"

                                        return payloadLengthChanged
                                                ? Theme.warningBorder
                                                : Theme.successBorder
                                    }

                                    border.width: isChangedByte ? 1 : 0

                                    Text {
                                        id: byteLabel
                                        anchors.centerIn: parent

                                        text: modelData

                                        color: isChangedByte
                                               ? (payloadLengthChanged
                                                  ? Theme.warning
                                                  : Theme.success)
                                               : Theme.textPrimary

                                        font.family: "Consolas"
                                        font.pixelSize: 12
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        id: cellLabel

                        readonly property int badgeReserve:
                            (showCadenceBadge ? (cadenceBadge.width + 6) : 0)
                            + (showBurstBadge ? (burstBadge.width + 6) : 0)

                        width: Math.max(0,
                                        parent.width
                                        - (changeIndicatorSlot.visible ? (changeIndicatorSlot.width + parent.spacing) : 0)
                                        - badgeReserve)
                        height: parent.height

                        visible: column !== 8

                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignVCenter

                        text: root.cellText(
                                  column,
                                  typeof bus !== "undefined" ? bus : "",
                                  typeof canIdText !== "undefined"
                                      ? canIdText : "",
                                  typeof directionText !== "undefined"
                                      ? directionText : "",
                                  typeof formatText !== "undefined"
                                      ? formatText : "",
                                  typeof frameTypeText !== "undefined"
                                      ? frameTypeText : "",
                                  typeof occurrenceCount !== "undefined"
                                      ? occurrenceCount : "",
                                  typeof rateText !== "undefined"
                                      ? rateText : "—",
                                  typeof lastSeenAgeText !== "undefined"
                                      ? lastSeenAgeText : "—",
                                  typeof latestPayloadText !== "undefined"
                                      ? latestPayloadText : "—",
                                  typeof changedBytesText !== "undefined"
                                      ? changedBytesText : "—")

                        color: {
                            if (column === 0)
                                return Theme.textMuted

                            if (column === 1)
                                return Theme.accent

                            if (column === 2)
                                return directionText === "Rx"
                                        ? Theme.success
                                        : Theme.warning

                            if ((column === 6 && rateText === "—")
                                    || (column === 7
                                        && lastSeenAgeText === "—")
                                    || (column === 9
                                        && !comparisonAvailable))
                                return Theme.textFaint

                            if (column === 9 && lengthChanged)
                                return Theme.warning

                            if (column === 9 && payloadChanged)
                                return Theme.success

                            return Theme.textPrimary
                        }

                        font.family: "Consolas"
                        font.pixelSize: 12
                    }

                    Rectangle {
                        id: cadenceBadge

                        visible: showCadenceBadge
                        anchors.verticalCenter: parent.verticalCenter

                        width: cadenceBadgeText.implicitWidth + 10
                        height: 18
                        radius: 3
                        color: Theme.infoSubtle
                        border.color: Theme.infoBorder
                        border.width: 1

                        Text {
                            id: cadenceBadgeText
                            anchors.centerIn: parent
                            text: "Δt"
                            color: Theme.info
                            font.bold: true
                            font.pixelSize: 10
                        }
                    }

                    Rectangle {
                        id: burstBadge

                        visible: showBurstBadge
                        anchors.verticalCenter: parent.verticalCenter

                        width: burstBadgeText.implicitWidth + 10
                        height: 18
                        radius: 3
                        color: Theme.warningSubtle
                        border.color: Theme.warningBorder
                        border.width: 1

                        Text {
                            id: burstBadgeText
                            anchors.centerIn: parent
                            text: "3×"
                            color: Theme.warning
                            font.bold: true
                            font.pixelSize: 10
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        root.selectedRow = row
                        root.selectedAggregateKey = root.selectedRowKey()
                    }
                }
            }

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded

                contentItem: Rectangle {
                    implicitWidth: 8
                    radius: 4
                    color: Theme.borderStrong
                }
            }
        }

        Connections {
            target: liveChangeExplorerModel

            function onModelAboutToBeReset() {
                root.selectedAggregateKey = root.selectedRowKey()
            }

            function onModelReset() {
                root.restoreSelectedRow()
            }
        }

        Rectangle {
            id: selectionActions

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom

            height: 76
            color: Theme.surfaceRaised
            border.color: Theme.border
            border.width: 1

            Column {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                anchors.topMargin: 6
                anchors.bottomMargin: 6
                spacing: 6

                Row {
                    height: 28
                    spacing: 8

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Filter / Query:"
                        color: Theme.textMuted
                        font.pixelSize: 11
                    }

                    TextField {
                        id: filterIdsField

                        width: 250
                        height: 28

                        readonly property string errorText:
                            (liveChangeExplorerModel !== null
                             && liveChangeExplorerModel.filterErrorText)
                            ? liveChangeExplorerModel.filterErrorText
                            : ""
                        readonly property bool hasError: errorText.length > 0

                        text: liveChangeExplorerModel !== null
                              ? liveChangeExplorerModel.filterText
                              : ""
                        placeholderText: "e.g. 123, !0x448 D4:40->00, *->FF"
                        placeholderTextColor: Theme.textFaint
                        color: Theme.textPrimary
                        selectByMouse: true

                        ToolTip.visible: hovered || (activeFocus && hasError)
                        ToolTip.text: hasError
                                      ? ("Syntax error: " + errorText)
                                      : "CAN IDs or CanQuery (e.g. 123, !0x448 D4:40->00, *->FF)"

                        background: Rectangle {
                            radius: Theme.radiusSmall
                            color: filterIdsField.hasError
                                   ? Theme.warningSubtle
                                   : Theme.surfaceInset
                            border.color: filterIdsField.hasError
                                          ? Theme.warning
                                          : (filterIdsField.activeFocus
                                             ? Theme.accent
                                             : Theme.border)
                            border.width: 1
                        }

                        onTextEdited: {
                            root.selectedRow = -1

                            if (liveChangeExplorerModel !== null)
                                liveChangeExplorerModel.filterText = text
                        }
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 1
                        height: 18
                        color: Theme.border
                    }

                    Rectangle {
                        id: cadencePill

                        readonly property int mode:
                            liveChangeExplorerModel !== null
                            ? liveChangeExplorerModel.cadenceFilterMode
                            : 0

                        anchors.verticalCenter: parent.verticalCenter
                        width: cadencePillText.implicitWidth + 18
                        height: 24
                        radius: Theme.radiusPill

                        color: mode === 2
                               ? Theme.warningSubtle
                               : mode === 1
                                 ? Theme.infoSubtle
                                 : (cadencePillMouse.containsMouse
                                    ? Theme.surfaceOverlay
                                    : Theme.surfaceInset)
                        border.color: mode === 2
                                      ? Theme.warning
                                      : mode === 1
                                        ? Theme.info
                                        : (cadencePillMouse.containsMouse
                                           ? Theme.borderStrong
                                           : Theme.border)
                        border.width: 1

                        Text {
                            id: cadencePillText
                            anchors.centerIn: parent
                            text: cadencePill.mode === 2
                                  ? "Δt Cadence · Filter"
                                  : cadencePill.mode === 1
                                    ? "Δt Cadence · Highlight"
                                    : "Δt Cadence"
                            color: cadencePill.mode === 2
                                   ? Theme.warning
                                   : cadencePill.mode === 1
                                     ? Theme.info
                                     : Theme.textMuted
                            font.bold: cadencePill.mode !== 0
                            font.pixelSize: 11
                        }

                        ToolTip.visible: cadencePillMouse.containsMouse
                        ToolTip.text: "Steady-state cadence shift detector (click to cycle Off → Highlight → Filter)"

                        MouseArea {
                            id: cadencePillMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (liveChangeExplorerModel !== null)
                                    liveChangeExplorerModel.cycleCadenceFilterMode()
                            }
                        }
                    }

                    Rectangle {
                        id: burstPill

                        readonly property int mode:
                            liveChangeExplorerModel !== null
                            ? liveChangeExplorerModel.burstFilterMode
                            : 0

                        anchors.verticalCenter: parent.verticalCenter
                        width: burstPillText.implicitWidth + 18
                        height: 24
                        radius: Theme.radiusPill

                        color: mode === 2
                               ? Theme.warningSubtle
                               : mode === 1
                                 ? Theme.infoSubtle
                                 : (burstPillMouse.containsMouse
                                    ? Theme.surfaceOverlay
                                    : Theme.surfaceInset)
                        border.color: mode === 2
                                      ? Theme.warning
                                      : mode === 1
                                        ? Theme.info
                                        : (burstPillMouse.containsMouse
                                           ? Theme.borderStrong
                                           : Theme.border)
                        border.width: 1

                        Text {
                            id: burstPillText
                            anchors.centerIn: parent
                            text: burstPill.mode === 2
                                  ? "3× Burst · Filter"
                                  : burstPill.mode === 1
                                    ? "3× Burst · Highlight"
                                    : "3× Burst"
                            color: burstPill.mode === 2
                                   ? Theme.warning
                                   : burstPill.mode === 1
                                     ? Theme.info
                                     : Theme.textMuted
                            font.bold: burstPill.mode !== 0
                            font.pixelSize: 11
                        }

                        ToolTip.visible: burstPillMouse.containsMouse
                        ToolTip.text: "Repeat-burst detector: Change → 3× repeat → Change (click to cycle Off → Highlight → Filter)"

                        MouseArea {
                            id: burstPillMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (liveChangeExplorerModel !== null)
                                    liveChangeExplorerModel.cycleBurstFilterMode()
                            }
                        }
                    }

                    Rectangle {
                        id: autoIgnorePill

                        readonly property bool active:
                            liveChangeExplorerModel !== null
                            ? liveChangeExplorerModel.autoIgnoreCounters
                            : true

                        anchors.verticalCenter: parent.verticalCenter
                        width: autoIgnorePillRow.implicitWidth + 16
                        height: 24
                        radius: Theme.radiusPill

                        color: active
                               ? Theme.accentSubtle
                               : (autoIgnorePillMouse.containsMouse
                                  ? Theme.surfaceOverlay
                                  : Theme.surfaceInset)
                        border.color: active
                                      ? Theme.accent
                                      : (autoIgnorePillMouse.containsMouse
                                         ? Theme.borderStrong
                                         : Theme.border)
                        border.width: 1

                        Row {
                            id: autoIgnorePillRow
                            anchors.centerIn: parent
                            spacing: 5

                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 6
                                height: 6
                                radius: 3
                                color: autoIgnorePill.active
                                       ? Theme.accent
                                       : Theme.textFaint
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Ignore CRC/Cnt"
                                color: autoIgnorePill.active
                                       ? Theme.accent
                                       : Theme.textMuted
                                font.bold: autoIgnorePill.active
                                font.pixelSize: 11
                            }
                        }

                        ToolTip.visible: autoIgnorePillMouse.containsMouse
                        ToolTip.text: "Auto-ignore high-churn rolling counters and CRCs in Changed Bytes and wildcard transitions"

                        MouseArea {
                            id: autoIgnorePillMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (liveChangeExplorerModel !== null)
                                    liveChangeExplorerModel.autoIgnoreCounters = !liveChangeExplorerModel.autoIgnoreCounters
                            }
                        }
                    }
                }

                Row {
                    height: 28
                    spacing: 8

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.selectedRow >= 0
                              ? "Selected row " + (root.selectedRow + 1)
                              : "Select a frame to inspect"
                        color: root.selectedRow >= 0
                               ? Theme.textMuted
                               : Theme.textFaint
                        font.pixelSize: 11
                    }

                Button {
                    id: openFrameInfoButton

                    text: "Open Frame Info"
                    enabled: root.selectedRow >= 0

                    background: Rectangle {
                        radius: 3
                        color: openFrameInfoButton.enabled
                               ? Theme.accentSubtle
                               : Theme.surfaceInset
                        border.color: openFrameInfoButton.enabled
                                      ? Theme.accent
                                      : Theme.border
                        border.width: 1
                    }

                    contentItem: Text {
                        text: openFrameInfoButton.text
                        color: openFrameInfoButton.enabled
                               ? Theme.textPrimary
                               : Theme.textFaint
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: 11
                    }

                    onClicked: {
                        liveChangeExplorerHost.openFrameInfoForRow(
                                    root.selectedRow)
                    }
                }

                Button {
                    id: graphSelectedIdButton

                    text: "Graph Selected ID"
                    enabled: root.selectedRow >= 0

                    background: Rectangle {
                        radius: 3
                        color: graphSelectedIdButton.enabled
                               ? Theme.accentSubtle
                               : Theme.surfaceInset
                        border.color: graphSelectedIdButton.enabled
                                      ? Theme.accent
                                      : Theme.border
                        border.width: 1
                    }

                    contentItem: Text {
                        text: graphSelectedIdButton.text
                        color: graphSelectedIdButton.enabled
                               ? Theme.textPrimary
                               : Theme.textFaint
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: 11
                    }

                    onClicked: {
                        liveChangeExplorerHost.openGraphingForRow(
                                    root.selectedRow)
                    }
                }

                Button {
                    id: exploreInStateExplorerButton

                    text: "Explore in State Explorer"
                    enabled: root.selectedRow >= 0

                    background: Rectangle {
                        radius: 3
                        color: exploreInStateExplorerButton.enabled
                            ? Theme.accentSubtle
                            : Theme.surfaceInset
                        border.color: exploreInStateExplorerButton.enabled
                                    ? Theme.accent
                                    : Theme.border
                        border.width: 1
                    }

                    contentItem: Text {
                        text: exploreInStateExplorerButton.text
                        color: exploreInStateExplorerButton.enabled
                            ? Theme.textPrimary
                            : Theme.textFaint
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: 11
                    }

                    onClicked: {
                        if (typeof studioHost !== "undefined")
                        {
                            studioHost.exploreLiveChangeRowInStateExplorer(
                                    root.selectedRow)
                        }
                    }
                }

                Button {
                    id: createMarkerForRow

                    text: "Create Marker"
                    enabled: root.selectedRow >= 0

                    background: Rectangle {
                        radius: 3
                        color: createMarkerForRow.enabled
                               ? Theme.accentSubtle
                               : Theme.surfaceInset
                        border.color: createMarkerForRow.enabled
                                      ? Theme.accent
                                      : Theme.border
                        border.width: 1
                    }

                    contentItem: Text {
                        text: createMarkerForRow.text
                        color: createMarkerForRow.enabled
                               ? Theme.textPrimary
                               : Theme.textFaint
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: 11
                    }

                    onClicked: {
                        markerLabelDialog.markerRow = root.selectedRow
                        markerLabelField.text = ""
                        markerLabelDialog.open()
                        markerLabelField.forceActiveFocus()
                    }
                }

                Button {
                    id: openAnalysisMarkers

                    text: "Analysis Markers"

                    background: Rectangle {
                        radius: 3
                        color: openAnalysisMarkers.enabled
                               ? Theme.accentSubtle
                               : Theme.surfaceInset
                        border.color: openAnalysisMarkers.enabled
                                      ? Theme.accent
                                      : Theme.border
                        border.width: 1
                    }

                    contentItem: Text {
                        text: openAnalysisMarkers.text
                        color: openAnalysisMarkers.enabled
                               ? Theme.textPrimary
                               : Theme.textFaint
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: 11
                    }

                    onClicked: {
                        liveChangeExplorerHost.openAnalysisMarkers()
                    }
                }
                }
            }
        }

        Text {
            anchors.centerIn: tableView
            visible: tableView.rows === 0

            text: (filterIdsField.text.trim().length > 0
                   || (liveChangeExplorerModel !== null
                       && (liveChangeExplorerModel.cadenceFilterMode === 2
                           || liveChangeExplorerModel.burstFilterMode === 2)))
                  ? "No CAN aggregates match this filter"
                  : "Waiting for live CAN traffic"
            color: Theme.textMuted
            font.pixelSize: 16
        }
    }
}
