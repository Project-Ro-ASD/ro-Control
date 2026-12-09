pragma ComponentBehavior: Bound

import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }
    required property var processMonitor
    required property var diskMonitor
    required property var networkMonitor
    property var uiPreferences: null
    property var deviceManagement: null

    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0

    component DevicePanel: Dialog {
        id: panel
        required property bool storageView
        modal: true
        title: storageView ? qsTr("Storage Devices") : qsTr("Network Profiles")
        anchors.centerIn: parent
        width: Math.min(page.width, 740)
        height: Math.min(page.height, 550)
        standardButtons: Dialog.Close

        readonly property var snapshot: page.deviceManagement
            ? (storageView ? page.deviceManagement.storage : page.deviceManagement.network) : ({})
        property string targetId: ""
        property string targetName: ""
        property string targetAction: ""

        function refresh() {
            if (!page.deviceManagement)
                return;
            if (storageView)
                page.deviceManagement.refreshStorage();
            else
                page.deviceManagement.refreshNetwork(false);
        }

        onAboutToShow: refresh()

        Dialog {
            id: confirmation
            anchors.centerIn: parent
            modal: true
            width: Math.max(0, Math.min(panel.width - Math.round(48 * page.uiScale), Math.round(420 * page.uiScale)))
            title: qsTr("Confirm %1").arg(panel.targetAction)
            standardButtons: Dialog.Ok | Dialog.Cancel
            contentItem: Label {
                text: panel.targetAction === qsTr("Disconnect")
                    ? qsTr("Disconnect %1? Active connections may be interrupted.").arg(panel.targetName)
                    : qsTr("%1 %2?").arg(panel.targetAction).arg(panel.targetName)
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
            property string actionCode: ""
            onAccepted: {
                if (panel.storageView)
                    page.deviceManagement.storageAction(panel.targetId, actionCode);
                else if (actionCode === "wifi")
                    page.deviceManagement.connectOpenWifi(panel.targetId);
                else
                    page.deviceManagement.networkAction(panel.targetId, actionCode === "connect");
            }
        }

        ColumnLayout {
            anchors.fill: parent

            RowLayout {
                Button {
                    text: qsTr("Refresh")
                    enabled: !panel.snapshot.busy
                    onClicked: panel.refresh()
                }
                Button {
                    visible: !panel.storageView
                    text: qsTr("Scan Wi-Fi")
                    enabled: !panel.snapshot.busy
                    onClicked: page.deviceManagement.refreshNetwork(true)
                }
                BusyIndicator { running: !!panel.snapshot.busy; visible: running }
            }

            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: panel.snapshot.error || panel.snapshot.message || ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }

            ListView {
                id: inventoryList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: panel.snapshot.rows || []
                ScrollBar.vertical: ScrollBar {}
                Label {
                    anchors.centerIn: parent
                    visible: !panel.snapshot.busy && !panel.snapshot.error && inventoryList.count === 0
                    text: panel.storageView ? qsTr("No block devices found.") : qsTr("No saved profiles found.")
                }
                delegate: RowLayout {
                    id: deviceRow
                    required property var modelData
                    width: ListView.view.width
                    readonly property bool active: panel.storageView ? modelData.mounted
                        : !!modelData.device && modelData.device !== "--"

                    ColumnLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            leftPadding: panel.storageView ? Math.min(4, deviceRow.modelData.depth || 0) * 14 : 0
                            text: panel.storageView ? deviceRow.modelData.path : deviceRow.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            text: panel.storageView
                               ? [deviceRow.modelData.model, deviceRow.modelData.size, deviceRow.modelData.type,
                                  deviceRow.modelData.tran, deviceRow.modelData.fstype, deviceRow.modelData.encryption,
                                  deviceRow.modelData.ro ? qsTr("Read-only") : "",
                                  deviceRow.modelData.mounts.join(", ")].filter(value => !!value).join("  •  ")
                               : deviceRow.modelData.type + "  •  " + (deviceRow.active ? deviceRow.modelData.device : qsTr("Disconnected"))
                        }
                    }
                    Button {
                        visible: panel.storageView && !!deviceRow.modelData.smartDevice
                        enabled: !panel.snapshot.busy
                        text: qsTr("SMART")
                        onClicked: page.deviceManagement.storageAction(deviceRow.modelData.id, "smart")
                    }
                    Button {
                        visible: panel.storageView && !!deviceRow.modelData.canPowerOff
                        enabled: !panel.snapshot.busy
                        text: qsTr("Safely Remove")
                        onClicked: {
                            panel.targetId = deviceRow.modelData.id;
                            panel.targetName = deviceRow.modelData.path;
                            panel.targetAction = text;
                            confirmation.actionCode = "power-off";
                            confirmation.open();
                        }
                    }
                    Button {
                        visible: !panel.storageView || !!deviceRow.modelData.mountable
                        enabled: !panel.snapshot.busy
                        text: panel.storageView
                            ? (deviceRow.active ? qsTr("Unmount") : qsTr("Mount"))
                            : (deviceRow.active ? qsTr("Disconnect") : qsTr("Connect"))
                        onClicked: {
                            panel.targetId = panel.storageView ? deviceRow.modelData.id : deviceRow.modelData.uuid;
                            panel.targetName = panel.storageView ? deviceRow.modelData.path : deviceRow.modelData.name;
                            panel.targetAction = text;
                            confirmation.actionCode = panel.storageView
                                ? (deviceRow.active ? "unmount" : "mount")
                                : (deviceRow.active ? "disconnect" : "connect");
                            confirmation.open();
                        }
                    }
                }
            }

            Label {
                visible: !panel.storageView && panel.snapshot.wifi !== undefined
                text: qsTr("Nearby Wi-Fi networks")
            }
            ListView {
                visible: !panel.storageView && panel.snapshot.wifi !== undefined
                Layout.fillWidth: true
                Layout.preferredHeight: 120
                clip: true
                model: panel.snapshot.wifi || []
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    id: wifiRow
                    required property var modelData
                    width: ListView.view.width
                    Label {
                        Layout.fillWidth: true
                        text: "%1  •  %2  •  %3%".arg(wifiRow.modelData.ssid)
                            .arg(wifiRow.modelData.open ? qsTr("Open") : wifiRow.modelData.security)
                            .arg(wifiRow.modelData.signal)
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    Button {
                        visible: wifiRow.modelData.open && !wifiRow.modelData.active
                        enabled: !panel.snapshot.busy
                        text: qsTr("Connect")
                        onClicked: {
                            panel.targetId = wifiRow.modelData.bssid;
                            panel.targetName = wifiRow.modelData.ssid;
                            panel.targetAction = qsTr("Connect to open Wi-Fi");
                            confirmation.actionCode = "wifi";
                            confirmation.open();
                        }
                    }
                }
            }
        }
    }

    DevicePanel { id: storageDevices; storageView: true }
    DevicePanel { id: networkProfiles; storageView: false }

    signal openServiceRequested(string serviceId)

    readonly property int processLimit: (uiPreferences && uiPreferences.processListLimit)
                                        ? uiPreferences.processListLimit
                                        : 50
    readonly property int processSortMode: page.processMonitor ? page.processMonitor.sortMode : 0
    readonly property bool hasSelection: page.processMonitor ? page.processMonitor.hasSelection : false
    readonly property var selectedProc: page.processMonitor ? page.processMonitor.selectedProcess : ({})
    readonly property string selectedServiceState: page.processMonitor ? page.processMonitor.selectedServiceState : "idle"
    readonly property string selectedServiceId: page.processMonitor ? page.processMonitor.selectedServiceId : ""
    readonly property string selectedServiceScope: page.processMonitor ? page.processMonitor.selectedServiceScope : ""
    readonly property string selectedServiceName: page.processMonitor ? page.processMonitor.selectedServiceName : ""
    readonly property string selectedServiceMessage: page.processMonitor ? page.processMonitor.selectedServiceMessage : ""

    property var pendingNice: null
    property int pendingKillPid: -1
    property real pendingKillStartTimeTicks: 0
    property string pendingKillName: ""
    property string actionFeedback: ""
    property bool actionFailed: false

    readonly property color bgColor: theme.card
    readonly property color cardColor: theme.cardStrong
    readonly property color borderColor: theme && theme.border ? theme.border : (page.darkMode ? theme.border : theme.textMuted)
    readonly property color textColor: theme.text
    readonly property color softTextColor: theme && theme.textSoft ? theme.textSoft : theme.textMuted
    readonly property color accentColor: theme.accentA
    readonly property color infoBg: theme.infoBg
    readonly property color successColor: theme.success
    readonly property color warningColor: theme.warning
    readonly property color dangerColor: theme.danger

    Timer {
        id: feedbackTimer
        interval: 5000
        repeat: false
        onTriggered: page.actionFeedback = ""
    }

    function syncMonitorLimit() {
        if (page.processMonitor)
            page.processMonitor.setListLimit(page.processLimit);
    }

    onProcessLimitChanged: syncMonitorLimit()
    Component.onCompleted: syncMonitorLimit()

    function formatBytes(bytes) {
        if (bytes === undefined || bytes === null)
            return "—";

        var b = Number(bytes);
        if (b < 1024)
            return b + " B";
        if (b < 1024 * 1024)
            return (b / 1024).toFixed(1) + " KiB";
        if (b < 1024 * 1024 * 1024)
            return (b / (1024 * 1024)).toFixed(1) + " MiB";
        return (b / (1024 * 1024 * 1024)).toFixed(2) + " GiB";
    }

    function processState(state) {
        switch (state) {
        case "R": return qsTr("Running");
        case "S": return qsTr("Sleeping");
        case "D": return qsTr("Uninterruptible sleep");
        case "T": return qsTr("Stopped");
        case "t": return qsTr("Tracing stop");
        case "Z": return qsTr("Zombie");
        case "I": return qsTr("Idle");
        case "X": case "x": return qsTr("Dead");
        case "P": return qsTr("Parked");
        default: return qsTr("Unknown");
        }
    }

    function sortProcesses(mode) {
        if (page.uiPreferences?.processSortMode !== undefined)
            page.uiPreferences.processSortMode = mode;
        else if (page.processMonitor)
            page.processMonitor.setSortMode(mode);
    }

    function processCountSummary() {
        if (!page.processMonitor || !page.processMonitor.available)
            return qsTr("Process telemetry unavailable");

        const displayed = page.processMonitor.displayedProcessCount;
        const matched = page.processMonitor.matchedProcessCount;
        const total = page.processMonitor.processCount;
        const searching = !!page.processMonitor.userFilter || !!page.processMonitor.searchText?.trim();

        if (searching) {
            if (matched > displayed) {
                return qsTr("Showing first %1 of %2 matches (searched all %3 processes)")
                    .arg(displayed).arg(matched).arg(total);
            }
            return qsTr("Showing %1 matching processes (searched all %2)")
                .arg(matched).arg(total);
        }
        return qsTr("Showing %1 of %2 processes").arg(displayed).arg(total);
    }

    function requestProcessConfirmation(pid, startTimeTicks, name, niceValue) {
        if (!page.processMonitor?.verifyIdentity?.(pid, startTimeTicks)) {
            page.showActionOutcome(null, "", qsTr("Process identity could not be verified."));
            return;
        }
        page.pendingNice = niceValue === undefined ? null : Math.max(-20, Math.min(19, niceValue));
        page.pendingKillPid = pid;
        page.pendingKillStartTimeTicks = startTimeTicks;
        page.pendingKillName = name && name.length > 0 ? name : qsTr("process");
        killConfirmDialog.open();
    }

    function showActionOutcome(result, fallbackSuccess, fallbackError) {
        if (!result) {
            page.actionFailed = true;
            page.actionFeedback = fallbackError;
            feedbackTimer.restart();
            return;
        }
        page.actionFailed = !result.ok;
        if (result.message && result.message.length > 0) {
            page.actionFeedback = result.message;
        } else {
            page.actionFeedback = result.ok ? fallbackSuccess : fallbackError;
        }
        feedbackTimer.restart();
    }

    function performKill() {
        if (!page.processMonitor || page.pendingKillPid <= 0 || page.pendingKillStartTimeTicks <= 0)
            return;

        const pid = page.pendingKillPid;
        const startTicks = page.pendingKillStartTimeTicks;
        const name = page.pendingKillName;
        const result = page.processMonitor.killProcessVerified(pid, startTicks, 15);
        showActionOutcome(
            result,
            qsTr("SIGTERM sent to PID %1 (%2).").arg(pid).arg(name),
            qsTr("Failed to terminate PID %1 (%2).").arg(pid).arg(name)
        );
    }

    function performRenice(pid, startTimeTicks, niceValue) {
        if (!page.processMonitor || pid <= 0 || startTimeTicks <= 0)
            return;

        const result = page.processMonitor.setProcessPriorityVerified(pid, startTimeTicks, niceValue);
        showActionOutcome(
            result,
            qsTr("PID %1 priority set to nice %2.").arg(pid).arg(niceValue),
            qsTr("Failed to change priority of PID %1.").arg(pid)
        );
    }

    ScrollView {
        id: pageScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: pageScroll.availableWidth
            spacing: Style.RoTokens.spaceMd

            // ─── System Overview Cards ─────────────────────────────
            Components.SectionPanel {
                theme: page.theme
                Layout.fillWidth: true
                title: qsTr("System Resources")
                subtitle: qsTr("Live overview of processes, disk, and network")

                GridLayout {
                    Layout.fillWidth: true
                    columns: width > 900 ? 4 : (width > 520 ? 2 : 1)
                    columnSpacing: Style.RoTokens.spaceSm
                    rowSpacing: Style.RoTokens.spaceSm

                    Components.StatCard {
                        theme: page.theme
                        Layout.fillWidth: true
                        title: qsTr("Processes")
                        value: page.processMonitor && page.processMonitor.available
                               ? String(page.processMonitor.processCount)
                               : "—"
                        subtitle: page.processMonitor && page.processMonitor.available
                                  ? qsTr("running") : qsTr("unavailable")
                        accentColor: page.accentColor
                    }

                    Components.StatCard {
                        theme: page.theme
                        Layout.fillWidth: true
                        title: qsTr("Disks")
                        value: page.diskMonitor && page.diskMonitor.available
                               ? String(page.diskMonitor.diskCount)
                               : "—"
                        subtitle: page.diskMonitor && page.diskMonitor.available
                                  ? qsTr("mounted block devices")
                                  : qsTr("unavailable")
                        accentColor: page.accentColor
                    }

                    Components.StatCard {
                        theme: page.theme
                        Layout.fillWidth: true
                        title: qsTr("Network")
                        value: page.networkMonitor && page.networkMonitor.available
                               ? String(page.networkMonitor.interfaceCount)
                               : "—"
                        subtitle: page.networkMonitor && page.networkMonitor.available
                                  ? qsTr("active interfaces")
                                  : qsTr("unavailable")
                        accentColor: page.accentColor
                    }

                    Components.StatCard {
                        theme: page.theme
                        Layout.fillWidth: true
                        title: qsTr("Throughput")
                        value: page.networkMonitor && page.networkMonitor.available
                               ? page.formatBytes(page.networkMonitor.totalRxBytesPerSec + page.networkMonitor.totalTxBytesPerSec) + "/s"
                               : "—"
                        subtitle: qsTr("combined rx+tx")
                        accentColor: page.accentColor
                    }
                }
            }

            // ─── Action Feedback Banner ────────────────────────────
            Rectangle {
                objectName: "processActionFeedbackBanner"
                Layout.fillWidth: true
                visible: page.actionFeedback.length > 0
                implicitHeight: feedbackLabel.implicitHeight + 18
                radius: Style.RoTokens.radiusSm
                color: page.actionFailed ? page.theme.warningBg : page.infoBg
                border.width: 1
                border.color: page.actionFailed ? page.warningColor : page.accentColor

                Label {
                    id: feedbackLabel
                    anchors.fill: parent
                    anchors.margins: 9
                    text: page.actionFeedback
                    color: page.actionFailed ? page.warningColor : page.textColor
                    wrapMode: Text.WordWrap
                }
            }

            // ─── Selected Process Detail & Service Link ────────────
            Components.SectionPanel {
                objectName: "processDetailPanel"
                theme: page.theme
                Layout.fillWidth: true
                visible: page.hasSelection
                title: page.hasSelection
                       ? qsTr("Selected Process: %1 (PID %2)")
                             .arg(page.selectedProc.name || qsTr("unknown"))
                             .arg(page.selectedProc.pid || 0)
                       : qsTr("Selected Process")
                subtitle: page.selectedProc.cmdline ? String(page.selectedProc.cmdline) : ""

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Style.RoTokens.spaceSm

                    Flow {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Components.InfoBadge {
                            theme: page.theme
                            text: qsTr("User: %1").arg(page.selectedProc.user || "?")
                            backgroundColor: page.theme.cardStrong
                            foregroundColor: page.textColor
                        }
                        Components.InfoBadge {
                            theme: page.theme
                            text: page.selectedProc.cpuValid === false ? qsTr("CPU sample unavailable")
                                : qsTr("CPU: %1%").arg((Number(page.selectedProc.cpuPercent || 0)).toFixed(1))
                            backgroundColor: page.theme.cardStrong
                            foregroundColor: page.textColor
                        }
                        Components.InfoBadge {
                            theme: page.theme
                            text: qsTr("Memory: %1").arg(page.formatBytes(page.selectedProc.memoryBytes || 0))
                            backgroundColor: page.theme.cardStrong
                            foregroundColor: page.textColor
                        }
                        Components.InfoBadge {
                            theme: page.theme
                            text: qsTr("Nice: %1").arg(page.selectedProc.nice !== undefined ? page.selectedProc.nice : 0)
                            backgroundColor: page.theme.cardStrong
                            foregroundColor: page.textColor
                        }
                        Components.InfoBadge {
                            theme: page.theme
                            text: qsTr("Threads: %1").arg(page.selectedProc.threadCount ?? qsTr("Unavailable"))
                            backgroundColor: page.theme.cardStrong
                            foregroundColor: page.textColor
                        }
                        Components.InfoBadge {
                            theme: page.theme
                            text: qsTr("Disk I/O: read %1 · written %2")
                                .arg(page.selectedProc.readBytes >= 0 ? page.formatBytes(page.selectedProc.readBytes) : qsTr("Unavailable"))
                                .arg(page.selectedProc.writeBytes >= 0 ? page.formatBytes(page.selectedProc.writeBytes) : qsTr("Unavailable"))
                            backgroundColor: page.theme.cardStrong
                            foregroundColor: page.textColor
                        }
                        Components.InfoBadge {
                            theme: page.theme
                            text: qsTr("State: %1").arg(page.processState(page.selectedProc.state))
                            backgroundColor: page.theme.cardStrong
                            foregroundColor: page.softTextColor
                        }
                    }

                    // Related systemd service resolution bar
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: serviceRow.implicitHeight + 16
                        radius: Style.RoTokens.radiusSm
                        color: page.bgColor
                        border.width: 1
                        border.color: page.selectedServiceState === "found"
                                      ? page.accentColor
                                      : page.borderColor

                        RowLayout {
                            id: serviceRow
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: Style.RoTokens.spaceSm

                            Label {
                                text: qsTr("Systemd Service:")
                                color: page.softTextColor
                                font.weight: Font.DemiBold
                            }

                            Components.InfoBadge {
                                visible: page.selectedServiceState === "found"
                                theme: page.theme
                                text: page.selectedServiceScope === "user" ? qsTr("User") : qsTr("System")
                                backgroundColor: page.theme.infoBg
                                foregroundColor: page.accentColor
                            }

                            Label {
                                objectName: "processServiceStatusLabel"
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: (page.selectedServiceState === "disconnected" ||
                                        page.selectedServiceState === "access_denied" ||
                                        page.selectedServiceState === "error")
                                       ? page.warningColor
                                       : (page.selectedServiceState === "found"
                                          ? page.textColor
                                          : page.softTextColor)
                                font.family: page.selectedServiceState === "found" ? "monospace" : ""
                                text: {
                                    if (page.selectedServiceState === "loading")
                                        return qsTr("Checking systemd unit...");
                                    if (page.selectedServiceState === "found")
                                        return page.selectedServiceName;
                                    if (page.selectedServiceMessage && page.selectedServiceMessage.length > 0)
                                        return page.selectedServiceMessage;
                                    return qsTr("No related systemd service found.");
                                }
                            }

                            Button {
                                objectName: "retryServiceLookupButton"
                                visible: page.selectedServiceState === "disconnected" ||
                                         page.selectedServiceState === "error"
                                text: qsTr("Retry")
                                onClicked: if (page.processMonitor) page.processMonitor.refreshSelectedService()
                            }

                            Button {
                                objectName: "openRelatedServiceButton"
                                visible: page.selectedServiceState === "found" && page.selectedServiceId.length > 0
                                text: qsTr("Open related service")
                                highlighted: true
                                onClicked: page.openServiceRequested(page.selectedServiceId)
                            }
                        }
                    }

                    // Action buttons for the selected process
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Button {
                            objectName: "selectedTerminateButton"
                            text: qsTr("Terminate (SIGTERM)")
                            enabled: page.hasSelection
                            onClicked: page.requestProcessConfirmation(
                                page.selectedProc.pid,
                                page.selectedProc.startTimeTicks,
                                page.selectedProc.name
                            )
                        }

                        Button {
                            objectName: "selectedLowerPriorityButton"
                            text: qsTr("Lower priority (+1 nice)")
                            enabled: page.hasSelection && Number(page.selectedProc.nice || 0) < 19
                            onClicked: page.requestProcessConfirmation(
                                page.selectedProc.pid,
                                page.selectedProc.startTimeTicks,
                                page.selectedProc.name,
                                Number(page.selectedProc.nice || 0) + 1
                            )
                        }

                        Button {
                            objectName: "selectedRaisePriorityButton"
                            text: qsTr("Raise priority (-1 nice)")
                            enabled: page.hasSelection && Number(page.selectedProc.nice || 0) > -20
                            onClicked: page.requestProcessConfirmation(
                                page.selectedProc.pid,
                                page.selectedProc.startTimeTicks,
                                page.selectedProc.name,
                                Number(page.selectedProc.nice || 0) - 1
                            )
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            text: qsTr("Clear selection")
                            onClicked: if (page.processMonitor) page.processMonitor.clearSelection()
                        }
                    }
                }
            }

            // ─── Process List ──────────────────────────────────────
            Components.SectionPanel {
                theme: page.theme
                Layout.fillWidth: true
                title: qsTr("Processes")
                subtitle: qsTr("Search all processes by name or PID. Click a process to inspect its details and systemd service.")

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Style.RoTokens.spaceSm

                    // Search bar
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        TextField {
                            id: processSearchField
                            objectName: "processSearchField"
                            Layout.fillWidth: true
                            implicitHeight: Math.round(36 * page.uiScale)
                            placeholderText: qsTr("Search by process name or PID...")
                            Accessible.name: placeholderText
                            text: page.processMonitor ? page.processMonitor.searchText : ""
                            color: page.textColor
                            placeholderTextColor: page.theme.textMuted
                            onTextChanged: {
                                if (page.processMonitor && page.processMonitor.searchText !== text)
                                    page.processMonitor.setSearchText(text);
                            }
                            background: Rectangle {
                                radius: Style.RoTokens.radiusSm
                                color: page.bgColor
                                border.width: processSearchField.activeFocus ? 2 : 1
                                border.color: processSearchField.activeFocus ? page.accentColor : page.borderColor
                            }
                        }

                        Button {
                            visible: processSearchField.text.length > 0
                            text: qsTr("Clear")
                            implicitHeight: Math.round(36 * page.uiScale)
                            onClicked: processSearchField.text = ""
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            text: qsTr("Sort by:")
                            color: page.softTextColor
                        }

                        RowLayout {
                            spacing: Style.RoTokens.spaceXs

                            RadioButton {
                                text: qsTr("CPU %")
                                checked: page.processSortMode === 0
                                onClicked: page.sortProcesses(0)
                            }
                            RadioButton {
                                text: qsTr("Memory")
                                checked: page.processSortMode === 1
                                onClicked: page.sortProcesses(1)
                            }
                            RadioButton {
                                text: qsTr("PID")
                                checked: page.processSortMode === 2
                                onClicked: page.sortProcesses(2)
                            }
                        }

                        Item { Layout.fillWidth: true }

                        Label {
                            objectName: "processCountSummaryLabel"
                            text: page.processCountSummary()
                            color: page.softTextColor
                        }

                        Button {
                            text: qsTr("Refresh")
                            enabled: page.processMonitor && page.processMonitor.available
                            onClicked: if (page.processMonitor) {
                                if (page.processMonitor.refreshAsync) page.processMonitor.refreshAsync();
                                else page.processMonitor.refresh();
                            }
                        }
                    }

                    TextField {
                        Layout.fillWidth: true
                        placeholderText: qsTr("Filter by exact user name")
                        Accessible.name: placeholderText
                        maximumLength: 128
                        text: page.processMonitor?.userFilter ?? ""
                        onEditingFinished: if (page.uiPreferences?.processUserFilter !== undefined)
                                               page.uiPreferences.processUserFilter = text.trim()
                    }

                    // Header row
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        radius: Style.RoTokens.radiusSm
                        color: page.bgColor
                        border.width: 1
                        border.color: page.borderColor

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 12

                            Label { text: qsTr("PID");     Layout.preferredWidth: 64;  color: page.softTextColor; font.weight: Font.DemiBold }
                            Label { text: qsTr("NAME");    Layout.fillWidth: true;  color: page.softTextColor; font.weight: Font.DemiBold }
                            Label { text: qsTr("CPU %");   visible: page.width > 420; Layout.preferredWidth: 72;  horizontalAlignment: Text.AlignRight; color: page.softTextColor; font.weight: Font.DemiBold }
                            Label { text: qsTr("MEM");     visible: page.width > 500; Layout.preferredWidth: 84;  horizontalAlignment: Text.AlignRight; color: page.softTextColor; font.weight: Font.DemiBold }
                            Label { text: qsTr("STATE");   visible: page.width > 560; Layout.preferredWidth: 48;  horizontalAlignment: Text.AlignHCenter; color: page.softTextColor; font.weight: Font.DemiBold }
                            Item   { Layout.preferredWidth: 96 }
                        }
                    }

                    ListView {
                        id: processList
                        objectName: "processList"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(340, count * 38)
                        clip: true
                        focus: true
                        reuseItems: true
                        ScrollBar.vertical: ScrollBar {}
                        model: page.processMonitor?.processModel ?? page.processMonitor?.filteredProcesses ?? []

                        delegate: Rectangle {
                            id: processRow
                            required property var model
                            readonly property var modelData: model.processData ?? model.modelData
                            width: processList.width
                            height: 38
                            activeFocusOnTab: true
                            Accessible.role: Accessible.ListItem
                            Accessible.name: qsTr("%1, PID %2, %3").arg(modelData.name).arg(modelData.pid)
                                .arg(page.processState(modelData.state))
                            function select() {
                                page.processMonitor.selectProcess(modelData.pid, modelData.startTimeTicks);
                            }
                            Accessible.onPressAction: select()
                            Keys.onReturnPressed: select()
                            Keys.onSpacePressed: select()
                            required property int index
                            readonly property bool isSelected: page.hasSelection &&
                                                               page.processMonitor.selectedPid === modelData.pid &&
                                                               page.processMonitor.selectedStartTimeTicks === modelData.startTimeTicks

                            Layout.fillWidth: true
                            implicitHeight: 38
                            radius: Style.RoTokens.radiusSm
                            color: isSelected
                                   ? page.infoBg
                                   : (index % 2 === 0 ? "transparent" : page.bgColor)
                            border.width: isSelected || activeFocus ? 1 : 0
                            border.color: page.accentColor

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (page.processMonitor) {
                                        page.processMonitor.selectProcess(
                                            processRow.modelData.pid,
                                            processRow.modelData.startTimeTicks
                                        );
                                    }
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 12

                                Label {
                                    Layout.preferredWidth: 64
                                    text: String(processRow.modelData.pid || 0)
                                    color: page.textColor
                                    font.family: "monospace"
                                    font.weight: processRow.isSelected ? Font.DemiBold : Font.Normal
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: processRow.modelData.name || qsTr("unknown")
                                    color: page.textColor
                                    elide: Text.ElideRight
                                    font.weight: processRow.isSelected ? Font.DemiBold : Font.Normal
                                }
                                Label {
                                    visible: page.width > 420
                                    Layout.preferredWidth: 72
                                    text: processRow.modelData.cpuValid === false ? "—" : (processRow.modelData.cpuPercent || 0).toFixed(1)
                                    horizontalAlignment: Text.AlignRight
                                    color: (processRow.modelData.cpuPercent || 0) > 50 ? page.dangerColor : page.textColor
                                    font.family: "monospace"
                                }
                                Label {
                                    visible: page.width > 500
                                    Layout.preferredWidth: 84
                                    text: page.formatBytes(processRow.modelData.memoryBytes || 0)
                                    horizontalAlignment: Text.AlignRight
                                    color: page.textColor
                                    font.family: "monospace"
                                }
                                Label {
                                    visible: page.width > 560
                                    Layout.preferredWidth: 48
                                    text: processRow.modelData.state || "?"
                                    ToolTip.visible: stateHover.hovered
                                    ToolTip.text: page.processState(processRow.modelData.state)
                                    HoverHandler { id: stateHover }
                                    horizontalAlignment: Text.AlignHCenter
                                    color: page.softTextColor
                                    font.family: "monospace"
                                }
                                RowLayout {
                                    Layout.preferredWidth: 96
                                    spacing: 4

                                    Button {
                                        text: qsTr("Kill")
                                        Layout.preferredWidth: 46
                                        onClicked: page.requestProcessConfirmation(
                                            processRow.modelData.pid,
                                            processRow.modelData.startTimeTicks,
                                            processRow.modelData.name
                                        )
                                    }
                                    Button {
                                        text: qsTr("+")
                                        Layout.preferredWidth: 38
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Increase nice by 1")
                                        onClicked: page.requestProcessConfirmation(
                                            processRow.modelData.pid,
                                            processRow.modelData.startTimeTicks,
                                            processRow.modelData.name,
                                            (processRow.modelData.nice || 0) + 1
                                        )
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: page.processMonitor && page.processMonitor.available &&
                                 page.processMonitor.displayedProcessCount === 0
                        text: qsTr("No processes match the current search filter.")
                        color: page.softTextColor
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !page.processMonitor || !page.processMonitor.available
                        text: qsTr("Process telemetry is not available. The /proc filesystem is not mounted or readable.")
                        color: page.softTextColor
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // ─── Disks ─────────────────────────────────────────────
            Components.SectionPanel {
                theme: page.theme
                Layout.fillWidth: true
                title: qsTr("Disks")
                subtitle: qsTr("Block device I/O counters and filesystem usage")

                Button {
                    visible: page.deviceManagement !== null
                    text: qsTr("Manage Storage")
                    onClicked: storageDevices.open()
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: page.softTextColor
                    visible: text.length > 0
                    text: {
                        const snapshot = page.diskMonitor?.metrics;
                        if (!snapshot?.meta?.valid)
                            return "";
                        const devices = Array.from(snapshot.blockDevices);
                        const physical = devices.filter(d => d.kind === "physical");
                        const logical = devices.filter(d => d.kind === "logical" || d.kind === "virtual");
                        const fields = [qsTr("%1 physical · %2 logical or virtual")
                            .arg(physical.length).arg(logical.length)];
                        for (const device of physical) {
                            if (device.temperatureC !== undefined)
                                fields.push(qsTr("%1 %2 °C").arg(device.name).arg(device.temperatureC.toFixed(1)));
                        }
                        return fields.join("  •  ");
                    }
                }

                Button {
                    id: blockDetails
                    text: checked ? qsTr("Hide block devices") : qsTr("Show block devices")
                    checkable: true
                }

                Loader {
                    Layout.fillWidth: true
                    active: page.visible && blockDetails.checked
                    visible: active
                    sourceComponent: ColumnLayout {
                        Repeater {
                            model: page.diskMonitor?.metrics?.meta?.valid
                                ? page.diskMonitor.metrics.blockDevices : []
                            delegate: Label {
                                required property var modelData
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: page.textColor
                                text: {
                                    const kinds = {physical: qsTr("Physical"), logical: qsTr("Logical"),
                                                   virtual: qsTr("Virtual"), partition: qsTr("Partition")};
                                    const d = modelData;
                                    const io = d.io;
                                    const missing = qsTr("Unavailable");
                                    const formatted = (n) => Number.isFinite(n) ? n.toFixed(1) : missing;
                                    return qsTr("%1 · %2 · Capacity %3 · Read/write %4 / %5 IOPS · Latency %6 / %7 ms")
                                        .arg(d.name).arg(kinds[d.kind] ?? missing).arg(page.formatBytes(d.capacityBytes))
                                        .arg(formatted(io?.readIops)).arg(formatted(io?.writeIops))
                                        .arg(formatted(io?.readLatencyMs)).arg(formatted(io?.writeLatencyMs));
                                }
                            }
                        }
                    }
                }

                Repeater {
                    model: page.diskMonitor && page.diskMonitor.available ? page.diskMonitor.diskStats : []

                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: detailsLayout.implicitHeight + 24
                        radius: Style.RoTokens.radiusSm
                        color: page.bgColor
                        border.width: 1
                        border.color: page.borderColor

                        ColumnLayout {
                            id: detailsLayout
                            anchors.fill: parent
                            anchors.margins: 12
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                Label {
                                    Layout.preferredWidth: 160
                                    text: modelData.device || ""
                                    color: page.textColor
                                    font.family: "monospace"
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: (modelData.mountPoint || "") + "  •  " + (modelData.fsType || "")
                                    color: page.softTextColor
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.preferredWidth: 140
                                    text: modelData.capacityAvailable
                                          ? page.formatBytes(Number(modelData.usedBytes || 0)) + " / " + page.formatBytes(Number(modelData.totalBytes || 0))
                                          : qsTr("Capacity unavailable")
                                    horizontalAlignment: Text.AlignRight
                                    color: page.textColor
                                    font.family: "monospace"
                                }
                                Label {
                                    Layout.preferredWidth: 60
                                    text: modelData.capacityAvailable ? (Number(modelData.usagePercent || 0)).toFixed(1) + "%" : "—"
                                    horizontalAlignment: Text.AlignRight
                                    color: (modelData.usagePercent || 0) > 90 ? page.dangerColor : page.textColor
                                    font.family: "monospace"
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: page.softTextColor
                                text: {
                                    const fields = [modelData.readOnlyMount ? qsTr("Read-only") : qsTr("Read/write")];
                                    if (modelData.parentDevice)
                                        fields.push(qsTr("Parent device: %1").arg(modelData.parentDevice));
                                    if (modelData.encryption)
                                        fields.push(qsTr("Encrypted: %1").arg(modelData.encryption === "luks" ? "LUKS" : "dm-crypt"));
                                    if (modelData.capacityAvailable)
                                        fields.push(qsTr("Available: %1").arg(page.formatBytes(modelData.availableBytes)));
                                    fields.push(modelData.io?.rateValid
                                        ? qsTr("Read: %1/s   Write: %2/s").arg(page.formatBytes(modelData.readBytesPerSec)).arg(page.formatBytes(modelData.writeBytesPerSec))
                                        : qsTr("I/O rates unavailable"));
                                    if (modelData.io?.rateValid)
                                        fields.push(qsTr("Read/write IOPS %1 / %2")
                                                    .arg(modelData.io.readIops.toFixed(1))
                                                    .arg(modelData.io.writeIops.toFixed(1)));
                                    return fields.join("  •  ");
                                }
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: !page.diskMonitor || !page.diskMonitor.available || page.diskMonitor.diskStats.length === 0
                    text: qsTr("No block devices to display.")
                    color: page.softTextColor
                    wrapMode: Text.WordWrap
                }
            }

            // ─── Network Interfaces ────────────────────────────────
            Components.SectionPanel {
                theme: page.theme
                Layout.fillWidth: true
                title: qsTr("Network Interfaces")
                subtitle: qsTr("Per-interface receive/transmit throughput and error counters")

                Button {
                    visible: page.deviceManagement !== null
                    text: qsTr("Manage Network")
                    onClicked: networkProfiles.open()
                }

                Repeater {
                    model: page.networkMonitor && page.networkMonitor.available ? page.networkMonitor.interfaces : []

                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: networkDetailsLayout.implicitHeight + 24
                        radius: Style.RoTokens.radiusSm
                        color: page.bgColor
                        border.width: 1
                        border.color: page.borderColor

                        ColumnLayout {
                            id: networkDetailsLayout
                            anchors.fill: parent
                            anchors.margins: 12
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                Label {
                                    Layout.preferredWidth: 140
                                    text: modelData.name || ""
                                    color: page.textColor
                                    font.family: "monospace"
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: !modelData.rateValid ? "—" : qsTr("rx") + ": " + page.formatBytes(modelData.rxBytesPerSec) + "/s    "
                                          + qsTr("tx") + ": " + page.formatBytes(modelData.txBytesPerSec || 0) + "/s"
                                    horizontalAlignment: Text.AlignRight
                                    color: page.textColor
                                    font.family: "monospace"
                                }
                                Label {
                                    Layout.preferredWidth: 180
                                    text: qsTr("err rx/tx") + ": " + (modelData.rxErrors || 0) + "/" + (modelData.txErrors || 0)
                                          + "    " + qsTr("drop") + ": " + (modelData.rxDropped || 0) + "/" + (modelData.txDropped || 0)
                                    horizontalAlignment: Text.AlignRight
                                    color: (modelData.rxErrors || 0) + (modelData.txErrors || 0) > 0 ? page.warningColor : page.softTextColor
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: page.softTextColor
                                text: {
                                    const states = {up: qsTr("Up"), down: qsTr("Down"), no_carrier: qsTr("No carrier")};
                                    const fields = [states[modelData.linkState] || qsTr("Link state unavailable")];
                                    const kinds = {loopback: qsTr("Loopback"), tunnel: qsTr("Tunnel"),
                                                   wifi: qsTr("Wi-Fi"), physical: qsTr("Physical"), virtual: qsTr("Virtual")};
                                    if (kinds[modelData.kind])
                                        fields.push(kinds[modelData.kind]);
                                    if (modelData.linkSpeedMbps !== undefined)
                                        fields.push(qsTr("%1 Mb/s").arg(modelData.linkSpeedMbps));
                                    fields.push(qsTr("Received %1 • Sent %2").arg(page.formatBytes(modelData.rxBytes))
                                                .arg(page.formatBytes(modelData.txBytes)));
                                    if (modelData.mtu > 0)
                                        fields.push(qsTr("MTU: %1").arg(modelData.mtu));
                                    if (modelData.addresses && modelData.addresses.length > 0)
                                        fields.push(modelData.addresses.join(", "));
                                    return fields.join("  •  ");
                                }
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: !page.networkMonitor || !page.networkMonitor.available || page.networkMonitor.interfaces.length === 0
                    text: qsTr("No network interfaces to display.")
                    color: page.softTextColor
                    wrapMode: Text.WordWrap
                }
            }

            Item { height: 24 }
        }
    }

    // ─── Kill Confirmation Popup ──────────────────────────────────
    Popup {
        id: killConfirmDialog
        onClosed: {
            page.pendingKillPid = -1;
            page.pendingKillStartTimeTicks = 0;
            page.pendingKillName = "";
            page.pendingNice = null;
        }
        objectName: "killConfirmDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(parent ? parent.width - 40 : 420, Math.round(420 * page.uiScale))
        padding: Math.round(Style.RoTokens.spaceLg * page.uiScale)
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: Style.RoTokens.radiusMd
            color: page.cardColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ColumnLayout {
            spacing: Style.RoTokens.spaceMd

            Label {
                Layout.fillWidth: true
                text: page.pendingNice === null ? qsTr("Terminate process?") : qsTr("Change process priority?")
                color: page.textColor
                font.pixelSize: Math.round(17 * page.uiScale)
                font.weight: Font.DemiBold
            }
            Label {
                objectName: "killConfirmDetailLabel"
                Layout.fillWidth: true
                text: page.pendingNice === null ? qsTr("Send SIGTERM to process '%1' (PID %2)? Process identity will be re-verified before the signal is sent.")
                      .arg(page.pendingKillName).arg(page.pendingKillPid)
                    : qsTr("Set %1 (PID %2) to nice %3?")
                        .arg(page.pendingKillName).arg(page.pendingKillPid).arg(page.pendingNice)
                color: page.softTextColor
                wrapMode: Text.WordWrap
                font.pixelSize: Math.round(12 * page.uiScale)
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Cancel")
                    onClicked: killConfirmDialog.close()
                }
                Button {
                    objectName: "killConfirmAcceptButton"
                    text: page.pendingNice === null ? qsTr("End process") : qsTr("Change priority")
                    enabled: page.pendingKillPid > 0 && page.pendingKillStartTimeTicks > 0
                    onClicked: {
                        if (page.pendingNice === null)
                            page.performKill();
                        else
                            page.performRenice(page.pendingKillPid, page.pendingKillStartTimeTicks, page.pendingNice);
                        killConfirmDialog.close();
                    }
                }
            }
        }
    }
}
