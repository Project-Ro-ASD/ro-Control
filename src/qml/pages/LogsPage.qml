pragma ComponentBehavior: Bound

import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }

    required property var logManager
    property var serviceManager: null
    property var systemInfo: null
    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0

    signal backToServicesRequested()

    readonly property string logState: logManager ? logManager.state : "idle"
    readonly property bool hasService: logManager ? logManager.hasService : false

    readonly property var bootFilters: [
        { code: "current", label: qsTr("Current Boot") },
        { code: "previous", label: qsTr("Previous Boot") },
        { code: "all", label: qsTr("All Boots") }
    ]

    readonly property var timeRanges: [
        { code: "all", label: qsTr("All Time") },
        { code: "15m", label: qsTr("15 min") },
        { code: "1h", label: qsTr("1 hour") },
        { code: "24h", label: qsTr("24 hours") },
        { code: "7d", label: qsTr("7 days") }
    ]

    readonly property var priorityFilters: [
        { level: 7, label: qsTr("All") },
        { level: 6, label: qsTr("Info+") },
        { level: 5, label: qsTr("Notice+") },
        { level: 4, label: qsTr("Warning+") },
        { level: 3, label: qsTr("Error+") }
    ]

    function scopeLabel(scope) {
        return scope === "user" ? qsTr("User") : qsTr("System");
    }

    function priorityBgColor(prio) {
        if (prio <= 3)
            return page.theme.dangerBg;
        if (prio === 4)
            return page.theme.warningBg;
        if (prio === 5)
            return page.theme.infoBg;
        return page.theme.card;
    }

    function priorityFgColor(prio) {
        if (prio <= 3)
            return page.theme.danger;
        if (prio === 4)
            return page.theme.warning;
        if (prio === 5)
            return page.theme.accentA;
        return page.theme.textSoft;
    }

    Dialog {
        id: supportDialog
        title: qsTr("Support Report")
        modal: true
        anchors.centerIn: parent
        width: Math.min(page.width, 660)
        height: Math.min(page.height, 520)
        standardButtons: Dialog.Close

        property string report: ""
        property string copyStatus: ""

        function updateReport() {
            const snapshot = JSON.parse(page.logManager.supportReport(includeEntries.checked));
            if (page.serviceManager) {
                snapshot.serviceProviderState = page.serviceManager.providerState;
                const detail = page.serviceManager.detail;
                if (detail && detail.state === "ready" && detail.serviceId === snapshot.serviceId) {
                    snapshot.service = {
                        activeState: detail.activeState,
                        subState: detail.subState,
                        unitFileState: detail.unitFileState,
                        result: detail.result
                    };
                }
            }
            report = JSON.stringify(snapshot, null, 2);
            copyStatus = "";
        }

        onAboutToShow: {
            includeEntries.checked = false;
            updateReport();
        }

        Dialogs.FileDialog {
            id: saveSupportDialog
            property string pendingReport: ""
            title: qsTr("Save Support Report")
            fileMode: Dialogs.FileDialog.SaveFile
            defaultSuffix: "json"
            nameFilters: [qsTr("JSON files (*.json)")]
            onAccepted: {
                supportDialog.copyStatus = page.logManager.saveSupportReport(selectedFile, pendingReport)
                    ? qsTr("Report saved.") : qsTr("Could not save the report.");
                pendingReport = "";
            }
            onRejected: pendingReport = ""
        }

        ColumnLayout {
            anchors.fill: parent

            CheckBox {
                id: includeEntries
                enabled: page.logManager.entryCount > 0
                text: qsTr("Include up to 200 loaded messages from the visible filters")
                onToggled: supportDialog.updateReport()
            }

            Label {
                Layout.fillWidth: true
                visible: includeEntries.checked
                wrapMode: Text.Wrap
                text: qsTr("Review the messages for personal or sensitive information before sharing.")
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    objectName: "supportReportPreview"
                    readOnly: true
                    selectByMouse: true
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    text: supportDialog.report
                }
            }

            RowLayout {
                Button {
                    text: qsTr("Copy Report")
                    enabled: page.systemInfo !== null && supportDialog.report.length > 0
                    onClicked: {
                        supportDialog.copyStatus = page.systemInfo.copyToClipboard(supportDialog.report)
                            ? qsTr("Report copied.") : qsTr("Could not copy the report.");
                    }
                }

                Button {
                    text: qsTr("Save Report")
                    enabled: supportDialog.report.length > 0
                    onClicked: {
                        saveSupportDialog.pendingReport = supportDialog.report;
                        saveSupportDialog.open();
                    }
                }

                Label { text: supportDialog.copyStatus }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

        Components.PageHeader {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Logs")
        }

        // ─── Header & Filters ────────────────────────────────────────────
        Components.SectionPanel {
            theme: page.theme
            Layout.fillWidth: true
            title: page.hasService && page.logManager
                   ? qsTr("Logs: %1").arg(page.logManager.unitName)
                   : qsTr("Service Logs")
            subtitle: page.hasService && page.logManager && page.logManager.accessScopeMessage.length > 0
                      ? page.logManager.accessScopeMessage
                      : qsTr("Inspect systemd journal entries for a selected service (read-only)")

            // Top action & scope bar
            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                Button {
                    id: backBtn
                    objectName: "logsBackToServicesButton"
                    text: qsTr("Services")
                    implicitHeight: Math.round(32 * page.uiScale)
                    implicitWidth: Math.max(Math.round(84 * page.uiScale), backBtnText.implicitWidth + Math.round(20 * page.uiScale))
                    onClicked: page.backToServicesRequested()

                    contentItem: Text {
                        id: backBtnText
                        text: backBtn.text
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        color: page.theme.text
                        font.pixelSize: Math.round(12 * page.uiScale)
                        font.weight: Font.Medium
                    }

                    background: Rectangle {
                        radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                        color: backBtn.hovered ? page.theme.cardStrong : page.theme.card
                        border.width: 1
                        border.color: page.theme.border
                    }
                }

                Components.InfoBadge {
                    objectName: "logsScopeBadge"
                    visible: page.hasService
                    theme: page.theme
                    text: page.logManager ? qsTr("Scope: %1").arg(page.scopeLabel(page.logManager.scope)) : ""
                    backgroundColor: page.theme.infoBg
                    foregroundColor: page.theme.accentA
                }

                Components.InfoBadge {
                    visible: page.hasService
                    theme: page.theme
                    text: qsTr("Loaded: %1").arg(page.logManager ? page.logManager.entryCount : 0)
                    backgroundColor: page.theme.cardStrong
                    foregroundColor: page.theme.text
                }

                Item { Layout.fillWidth: true }

                Button {
                    objectName: "openSupportReportButton"
                    text: qsTr("Support Report")
                    enabled: page.hasService
                    onClicked: supportDialog.open()
                }

                Components.RefreshToolButton {
                    id: refreshButton
                    objectName: "logsRefreshButton"
                    theme: page.theme
                    darkMode: page.darkMode
                    uiScale: page.uiScale
                    enabled: page.hasService
                    busy: page.logManager ? page.logManager.loading : false
                    tooltip: qsTr("Refresh logs")
                    onClicked: {
                        if (page.logManager)
                            page.logManager.refresh();
                    }
                }
            }

            // Filter controls (boot session, time range, priority)
            Flow {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                visible: page.hasService

                // Boot filter
                RowLayout {
                    spacing: Math.round(4 * page.uiScale)

                    Label {
                        text: qsTr("Boot:")
                        color: page.theme.textSoft
                        font.pixelSize: Math.round(11 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.bootFilters

                        delegate: Button {
                            id: bootChip
                            required property var modelData
                            readonly property bool selected: page.logManager && page.logManager.bootFilter === modelData.code
                            text: modelData.label
                            implicitHeight: Math.round(28 * page.uiScale)
                            implicitWidth: Math.max(Math.round(68 * page.uiScale), bootChipText.implicitWidth + Math.round(16 * page.uiScale))
                            onClicked: {
                                if (page.logManager)
                                    page.logManager.setBootFilter(modelData.code);
                            }

                            contentItem: Text {
                                id: bootChipText
                                text: bootChip.text
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: bootChip.selected ? page.theme.onAccent : page.theme.textMuted
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: bootChip.selected ? Font.DemiBold : Font.Medium
                            }

                            background: Rectangle {
                                radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                                color: bootChip.selected ? page.theme.accentA : (bootChip.hovered ? page.theme.cardStrong : page.theme.card)
                                border.width: 1
                                border.color: bootChip.selected ? page.theme.accentA : page.theme.border
                            }
                        }
                    }
                }

                // Time range filter
                RowLayout {
                    spacing: Math.round(4 * page.uiScale)

                    Label {
                        text: qsTr("Range:")
                        color: page.theme.textSoft
                        font.pixelSize: Math.round(11 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.timeRanges

                        delegate: Button {
                            id: rangeChip
                            required property var modelData
                            readonly property bool selected: page.logManager && page.logManager.timeRange === modelData.code
                            text: modelData.label
                            implicitHeight: Math.round(28 * page.uiScale)
                            implicitWidth: Math.max(Math.round(52 * page.uiScale), rangeChipText.implicitWidth + Math.round(16 * page.uiScale))
                            onClicked: {
                                if (page.logManager)
                                    page.logManager.setTimeRange(modelData.code);
                            }

                            contentItem: Text {
                                id: rangeChipText
                                text: rangeChip.text
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: rangeChip.selected ? page.theme.onAccent : page.theme.textMuted
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: rangeChip.selected ? Font.DemiBold : Font.Medium
                            }

                            background: Rectangle {
                                radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                                color: rangeChip.selected ? page.theme.accentA : (rangeChip.hovered ? page.theme.cardStrong : page.theme.card)
                                border.width: 1
                                border.color: rangeChip.selected ? page.theme.accentA : page.theme.border
                            }
                        }
                    }
                }

                // Priority filter
                RowLayout {
                    spacing: Math.round(4 * page.uiScale)

                    Label {
                        text: qsTr("Priority:")
                        color: page.theme.textSoft
                        font.pixelSize: Math.round(11 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.priorityFilters

                        delegate: Button {
                            id: prioChip
                            required property var modelData
                            readonly property bool selected: page.logManager && page.logManager.maxPriority === modelData.level
                            text: modelData.label
                            implicitHeight: Math.round(28 * page.uiScale)
                            implicitWidth: Math.max(Math.round(52 * page.uiScale), prioChipText.implicitWidth + Math.round(16 * page.uiScale))
                            onClicked: {
                                if (page.logManager)
                                    page.logManager.setMaxPriority(modelData.level);
                            }

                            contentItem: Text {
                                id: prioChipText
                                text: prioChip.text
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: prioChip.selected ? page.theme.onAccent : page.theme.textMuted
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: prioChip.selected ? Font.DemiBold : Font.Medium
                            }

                            background: Rectangle {
                                radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                                color: prioChip.selected ? page.theme.accentA : (prioChip.hovered ? page.theme.cardStrong : page.theme.card)
                                border.width: 1
                                border.color: prioChip.selected ? page.theme.accentA : page.theme.border
                            }
                        }
                    }
                }
            }

            // Cursor invalidated / pagination warning banner
            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                visible: page.logManager && (page.logManager.cursorInvalidated || page.logManager.cursorErrorMessage.length > 0)

                Components.StatusBanner {
                    objectName: "logsCursorBanner"
                    theme: page.theme
                    Layout.fillWidth: true
                    tone: page.logManager && page.logManager.cursorInvalidated ? "warning" : "error"
                    text: page.logManager ? page.logManager.cursorErrorMessage : ""
                }

                Button {
                    objectName: "logsCursorRefreshButton"
                    visible: page.logManager && page.logManager.cursorInvalidated
                    text: qsTr("Refresh")
                    implicitHeight: Math.round(34 * page.uiScale)
                    onClicked: {
                        if (page.logManager)
                            page.logManager.refresh();
                    }
                }
            }
        }

        // ─── Log Entries Container ───────────────────────────────────────
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
            color: page.theme.cardStrong
            border.width: 1
            border.color: page.theme.border
            clip: true

            Item {
                anchors.fill: parent
                anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                ListView {
                    id: logsListView
                    objectName: "logsListView"
                    anchors.fill: parent
                    clip: true
                    spacing: Math.round(4 * page.uiScale)
                    model: page.logManager ? page.logManager.entriesModel : null
                    visible: page.logState === "ready" && count > 0

                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: logRow
                        required property string formattedTime
                        required property int priority
                        required property string priorityLabel
                        required property string message

                        width: logsListView.width - Math.round(10 * page.uiScale)
                        implicitHeight: entryLayout.implicitHeight + Math.round(12 * page.uiScale)
                        radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                        color: page.theme.shellAlt
                        border.width: 1
                        border.color: page.theme.border

                        RowLayout {
                            id: entryLayout
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Math.round(6 * page.uiScale)
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                            // Timestamp
                            Label {
                                Layout.alignment: Qt.AlignTop
                                Layout.preferredWidth: Math.round(142 * page.uiScale)
                                text: logRow.formattedTime
                                color: page.theme.textMuted
                                font.family: "monospace"
                                font.pixelSize: Math.round(11 * page.uiScale)
                            }

                            // Priority badge
                            Rectangle {
                                Layout.alignment: Qt.AlignTop
                                radius: Math.round(4 * page.uiScale)
                                color: page.priorityBgColor(logRow.priority)
                                border.width: 1
                                border.color: page.priorityFgColor(logRow.priority)
                                implicitHeight: Math.round(20 * page.uiScale)
                                implicitWidth: Math.round(62 * page.uiScale)

                                Label {
                                    anchors.centerIn: parent
                                    text: logRow.priorityLabel.toUpperCase()
                                    color: page.priorityFgColor(logRow.priority)
                                    font.pixelSize: Math.round(10 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }
                            }

                            // Selectable, copyable, wrapping message
                            TextEdit {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignTop
                                readOnly: true
                                selectByMouse: true
                                wrapMode: TextEdit.Wrap
                                text: logRow.message
                                color: page.theme.text
                                selectionColor: page.theme.accentA
                                selectedTextColor: page.theme.onAccent
                                font.family: "monospace"
                                font.pixelSize: Math.round(12 * page.uiScale)
                            }
                        }
                    }

                    footer: Item {
                        width: logsListView.width
                        height: Math.round(52 * page.uiScale)

                        RowLayout {
                            anchors.centerIn: parent
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                            Button {
                                id: loadOlderBtn
                                objectName: "logsLoadOlderButton"
                                visible: page.logManager && (page.logManager.hasMore || page.logManager.loadingOlder)
                                enabled: page.logManager && !page.logManager.loadingOlder && !page.logManager.loading && !page.logManager.cursorInvalidated
                                text: page.logManager && page.logManager.loadingOlder
                                      ? qsTr("Loading older entries...")
                                      : qsTr("Load older entries")
                                implicitHeight: Math.round(34 * page.uiScale)
                                implicitWidth: Math.max(Math.round(160 * page.uiScale), loadOlderText.implicitWidth + Math.round(24 * page.uiScale))
                                onClicked: {
                                    if (page.logManager)
                                        page.logManager.loadOlder();
                                }

                                contentItem: Text {
                                    id: loadOlderText
                                    text: loadOlderBtn.text
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    color: loadOlderBtn.enabled ? page.theme.onAccent : page.theme.textMuted
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }

                                background: Rectangle {
                                    radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                                    color: loadOlderBtn.enabled ? page.theme.accentA : page.theme.card
                                    border.width: 1
                                    border.color: loadOlderBtn.enabled ? page.theme.accentA : page.theme.border
                                }
                            }

                            Label {
                                visible: page.logManager && !page.logManager.hasMore && !page.logManager.loadingOlder && !page.logManager.cursorInvalidated
                                text: qsTr("End of available logs for the active filters.")
                                color: page.theme.textMuted
                                font.pixelSize: Math.round(11 * page.uiScale)
                            }
                        }
                    }
                }

                // State placeholder (idle / loading / empty / access_denied / error)
                ColumnLayout {
                    objectName: "logsPlaceholder"
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 32, 420)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                    visible: !logsListView.visible

                    Label {
                        objectName: "logsPlaceholderTitle"
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        font.pixelSize: Math.round(14 * page.uiScale)
                        font.weight: Font.DemiBold
                        color: page.theme.text
                        text: {
                            if (page.logState === "idle")
                                return qsTr("No service selected");
                            if (page.logState === "loading")
                                return qsTr("Loading journal entries...");
                            if (page.logState === "access_denied")
                                return qsTr("Access denied");
                            if (page.logState === "error")
                                return qsTr("Failed to query systemd journal");
                            return qsTr("No log entries found");
                        }
                    }

                    Label {
                        objectName: "logsPlaceholderBody"
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        font.pixelSize: Math.round(12 * page.uiScale)
                        color: page.theme.textSoft
                        text: {
                            if (page.logState === "idle")
                                return qsTr("Select a service in the Services tab and choose Open Logs to inspect its journal entries.");
                            if (page.logState === "loading")
                                return qsTr("Reading newest matching records asynchronously with your current account permissions.");
                            if (page.logState === "access_denied")
                                return page.logManager && page.logManager.errorMessage.length > 0
                                       ? page.logManager.errorMessage
                                       : qsTr("Your account does not have permission to read logs for this scope.");
                            if (page.logState === "error")
                                return page.logManager && page.logManager.errorMessage.length > 0
                                       ? page.logManager.errorMessage
                                       : qsTr("An error occurred while reading from systemd-journald.");
                            return qsTr("No matching records were found for this unit in the selected boot, time range, and priority filter.");
                        }
                    }

                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        visible: page.logState === "idle"
                        text: qsTr("Go to Services")
                        onClicked: page.backToServicesRequested()
                    }

                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        visible: page.logState === "access_denied" || page.logState === "error" || page.logState === "empty"
                        text: qsTr("Retry")
                        onClicked: {
                            if (page.logManager)
                                page.logManager.refresh();
                        }
                    }
                }
            }
        }
    }
}
