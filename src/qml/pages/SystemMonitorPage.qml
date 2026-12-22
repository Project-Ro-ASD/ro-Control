pragma ComponentBehavior: Bound

import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components
import "../style/StatusText.js" as Status

Item {
    id: page
    objectName: "systemMonitorPage"
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }
    required property var processMonitor
    required property var diskMonitor
    required property var networkMonitor
    property var uiPreferences: null
    property var deviceManagement: null
    property var gameModeStatus: null
    property var applicationProfileManager: null
    property bool gameModeVisible: false
    readonly property int observedProcessPid: page.processMonitor?.selectedPid ?? 0
    readonly property var observedProcessStart: page.processMonitor?.selectedStartTimeTicks ?? 0
    property var selectedAppIdentity: ({identityVerified: false})
    function refreshSelectedAppIdentity() {
        if (page.gameModeVisible && page.applicationProfileManager
                && page.observedProcessPid > 0 && page.selectedProc.ownedByCurrentUser === true) {
            page.selectedAppIdentity = page.applicationProfileManager.describeProcess(
                page.observedProcessPid, page.observedProcessStart, page.selectedProc.name || "");
        } else {
            page.selectedAppIdentity = ({identityVerified: false});
        }
    }
    onObservedProcessPidChanged: {
        gameModeStatus?.clear();
        page.refreshSelectedAppIdentity();
    }
    onObservedProcessStartChanged: {
        gameModeStatus?.clear();
        page.refreshSelectedAppIdentity();
    }
    onGameModeVisibleChanged: {
        if (!gameModeVisible)
            gameModeStatus?.clear();
        else
            page.applicationProfileManager?.refreshProvider();
        page.refreshSelectedAppIdentity();
    }

    Connections {
        target: typeof page.applicationProfileManager?.describeProcess === "function"
            ? page.applicationProfileManager : null
        function onPreferencesChanged() { page.refreshSelectedAppIdentity(); }
        function onStateChanged() { page.refreshSelectedAppIdentity(); }
    }

    function selectedGameModeLabel() {
        switch (page.gameModeStatus?.state) {
        case "checking": return qsTr("Checking GameMode…");
        case "registered": return qsTr("Process registered");
        case "available":
        case "external": return qsTr("Process not registered");
        case "not_detected":
        case "unreachable": return qsTr("GameMode unavailable");
        case "denied": return qsTr("GameMode access denied");
        case "incompatible": return qsTr("Process status unsupported");
        case "error": return qsTr("GameMode query failed");
        default: return qsTr("Unknown");
        }
    }


    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0

    component DevicePanel: Components.ThemedDialog {
        theme: page.theme
        uiScale: page.uiScale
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

        Components.ThemedDialog {
            theme: page.theme
            uiScale: page.uiScale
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
                Components.ActionButton {
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    text: qsTr("Refresh")
                    enabled: !panel.snapshot.busy
                    onClicked: panel.refresh()
                }
                Components.ActionButton {
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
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
                ScrollBar.vertical: Components.ThemedScrollBar { theme: page.theme }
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
                    Components.ActionButton {
                        theme: page.theme
                        uiScale: page.uiScale
                        compact: true
                        visible: panel.storageView && !!deviceRow.modelData.smartDevice
                        enabled: !panel.snapshot.busy
                        text: qsTr("SMART")
                        onClicked: page.deviceManagement.storageAction(deviceRow.modelData.id, "smart")
                    }
                    Components.ActionButton {
                        theme: page.theme
                        uiScale: page.uiScale
                        compact: true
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
                    Components.ActionButton {
                        theme: page.theme
                        uiScale: page.uiScale
                        compact: true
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
                ScrollBar.vertical: Components.ThemedScrollBar { theme: page.theme }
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
                    Components.ActionButton {
                        theme: page.theme
                        uiScale: page.uiScale
                        compact: true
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

    property string currentView: "processes"
    property bool windowVisible: true
    readonly property string visibleView: windowVisible ? currentView : ""
    readonly property bool canActOnSelection: hasSelection && selectedProc.processActionTarget !== false
    signal openLogsRequested(string serviceId)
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

    // What the confirmation dialog is about: {group, name} or
    // {pid, startTimeTicks, name, session, nice}.
    property var pendingAction: null
    readonly property var processGroups: page.processMonitor?.groupSummary ?? ({})
    readonly property var selectedGroup: page.processMonitor?.selectedGroup ?? ({})
    readonly property var endRequest: page.processMonitor?.endRequest ?? ({})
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

    function formatBytes(bytes) { return Status.bytes(bytes); }

    function sortProcesses(mode) {
        if (page.uiPreferences?.processSortMode !== undefined)
            page.uiPreferences.processSortMode = mode;
        else if (page.processMonitor)
            page.processMonitor.setSortMode(mode);
    }

    function processCountSummary() {
        if (page.processMonitor?.scanCompleted === false)
            return qsTr("Waiting for the first process scan…");
        if (page.processMonitor?.scanPermissionDenied)
            return qsTr("Permission required");
        if (!page.processMonitor || !page.processMonitor.available)
            return qsTr("Process telemetry unavailable");

        const shown = page.processGroups;
        const processes = qsTr("%n process(es)", "", shown.processes ?? 0);
        if (page.processMonitor.searchText || page.processMonitor.userFilter)
            return qsTr("%n match(es)", "", shown.groups ?? 0) + " · " + processes;
        return qsTr("%n application(s)", "", shown.sections?.applications?.groups ?? 0) + " · " + processes;
    }

    // Ends what is selected: a whole application, or one process.
    function requestEnd() {
        if (!processDetails.canEnd)
            return;
        if (page.hasSelection)
            page.requestProcessConfirmation(page.selectedProc.pid, page.selectedProc.startTimeTicks,
                                            processDetails.title);
        else
            page.openConfirmation({group: page.selectedGroup, name: processDetails.title});
    }

    function openConfirmation(action) {
        page.pendingAction = action;
        killConfirmDialog.previousFocus = page.Window.window?.activeFocusItem ?? null;
        killConfirmDialog.open();
    }

    function requestProcessConfirmation(pid, startTimeTicks, name, niceValue) {
        if (!page.processMonitor?.verifyIdentity?.(pid, startTimeTicks)) {
            page.showActionOutcome(null, "", qsTr("Process identity could not be verified."));
            return;
        }
        const selected = page.hasSelection && page.selectedProc.pid === pid ? page.selectedProc : ({});
        page.openConfirmation({
            pid: pid,
            startTimeTicks: startTimeTicks,
            name: name && name.length > 0 ? name : qsTr("process"),
            session: selected.sessionProcess === true,
            nice: niceValue === undefined || niceValue === null
                ? null : Math.max(-20, Math.min(19, niceValue))
        });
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

    function performPending() {
        const action = page.pendingAction;
        if (!page.processMonitor || !action)
            return;
        if (Number.isInteger(action.nice)) {
            page.performRenice(action.pid, action.startTimeTicks, action.nice);
            return;
        }
        const result = action.group ? page.processMonitor.endGroup(action.group.key)
                                    : page.processMonitor.endProcess(action.pid, action.startTimeTicks);
        // Success is reported by the progress of the request.
        if (!result?.ok)
            page.showActionOutcome(result, "", qsTr("%1 could not be ended.").arg(action.name));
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

            Components.PageHeader {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("System Monitor")
            }

            Components.ViewSelector {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                currentView: page.currentView
                views: [
                    {id: "processes", label: qsTr("Processes"), icon: "view-processes"},
                    {id: "storage", label: qsTr("Storage"), icon: "drive-harddisk"},
                    {id: "network", label: qsTr("Network"), icon: "office-chart-line"}
                ]
                onActivated: id => {
                    page.currentView = id;
                    pageScroll.contentItem.contentY = 0;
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

            GridLayout {
                id: processArea
                Layout.fillWidth: true
                visible: page.currentView === "processes"
                readonly property bool detailsOpen: page.hasSelection || !!page.selectedGroup.key
                readonly property bool sideBySide: width >= 900 * page.uiScale
                readonly property int detailsWidth: Math.round(Math.max(300 * page.uiScale,
                    Math.min(360 * page.uiScale, width * 0.32)))
                columns: sideBySide ? 2 : 1
                columnSpacing: Style.RoTokens.spaceMd
                rowSpacing: Style.RoTokens.spaceMd

                Components.SectionPanel {
                    theme: page.theme
                    uiScale: page.uiScale
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    subtitle: qsTr("Every application is listed with the processes it started. Open it with the arrow to see them.")

                    GridLayout {
                        id: processFilters
                        Layout.fillWidth: true
                        readonly property bool stacked: width < 440 * page.uiScale
                        columns: stacked ? 1 : 2
                        columnSpacing: Style.RoTokens.spaceSm
                        rowSpacing: Style.RoTokens.spaceSm

                        Components.ThemedTextField {
                            id: processSearchField
                            objectName: "processSearchField"
                            theme: page.theme
                            uiScale: page.uiScale
                            Layout.fillWidth: true
                            rightPadding: clearProcessSearch.visible ? clearProcessSearch.width + 4 : leftPadding
                            placeholderText: qsTr("Search by name, command or PID")
                            Accessible.name: placeholderText
                            text: page.processMonitor?.searchText ?? ""
                            onTextChanged: {
                                if (page.processMonitor && page.processMonitor.searchText !== text) {
                                    page.processMonitor.setSearchText(text);
                                    processTable.scrollToTop();
                                }
                            }
                            Keys.onDownPressed: processTable.focusList()
                            Keys.onEscapePressed: event => {
                                event.accepted = text.length > 0;
                                clear();
                            }

                            ToolButton {
                                id: clearProcessSearch
                                anchors.right: parent.right
                                anchors.rightMargin: 2
                                anchors.verticalCenter: parent.verticalCenter
                                height: parent.height - 4
                                width: height
                                visible: processSearchField.text.length > 0
                                text: "✕"
                                Accessible.name: qsTr("Clear search")
                                onClicked: {
                                    processSearchField.clear();
                                    processSearchField.forceActiveFocus();
                                }
                                contentItem: Label {
                                    text: clearProcessSearch.text
                                    color: page.softTextColor
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: Rectangle {
                                    radius: Style.RoTokens.radiusXs
                                    color: clearProcessSearch.hovered ? page.theme.hover : "transparent"
                                    border.width: clearProcessSearch.visualFocus ? 2 : 0
                                    border.color: page.accentColor
                                }
                            }
                        }

                        Components.ThemedComboBox {
                            id: processUserFilter
                            objectName: "processUserFilter"
                            theme: page.theme
                            uiScale: page.uiScale
                            Layout.fillWidth: processFilters.stacked
                            implicitContentWidthPolicy: ComboBox.ContentItemImplicitWidth
                            readonly property string current: page.processMonitor?.userFilter ?? ""
                            readonly property var users: {
                                const found = Array.from(page.processGroups.users ?? []);
                                if (current && !found.includes(current))
                                    found.unshift(current);
                                return found;
                            }
                            model: [qsTr("All users")].concat(users)
                            currentIndex: current ? users.indexOf(current) + 1 : 0
                            Accessible.name: qsTr("Show the processes of")
                            onActivated: index => {
                                const user = index > 0 ? users[index - 1] : "";
                                if (page.uiPreferences?.processUserFilter !== undefined)
                                    page.uiPreferences.processUserFilter = user;
                                else if (page.processMonitor)
                                    page.processMonitor.userFilter = user;
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        objectName: "processCountSummaryLabel"
                        text: page.processCountSummary()
                        wrapMode: Text.Wrap
                        color: page.softTextColor
                    }

                    Components.ProcessTable {
                        id: processTable
                        Layout.fillWidth: true
                        visible: page.processMonitor?.available === true && view.count > 0
                        theme: page.theme
                        uiScale: page.uiScale
                        // The list scrolls by itself and leaves the page still.
                        // Details below it have to come into view as well.
                        listHeight: !processArea.sideBySide && processArea.detailsOpen
                            ? Math.max(200 * page.uiScale, page.height * 0.38)
                            : Math.max(280 * page.uiScale, page.height - y - 214 * page.uiScale)
                        model: page.visibleView === "processes" ? (page.processMonitor?.groupModel ?? []) : []
                        summary: page.processGroups
                        sortMode: page.processSortMode
                        selectedGroup: page.selectedGroup.key ?? ""
                        selectedPid: page.hasSelection ? page.processMonitor.selectedPid : -1
                        selectedStart: page.hasSelection ? page.processMonitor.selectedStartTimeTicks : 0
                        onSortRequested: mode => page.sortProcesses(mode)
                        onGroupToggled: (key, expanded) => page.processMonitor.setGroupExpanded(key, expanded)
                        onGroupSelected: key => page.processMonitor.selectGroup(key)
                        onProcessSelected: (pid, start) => page.processMonitor.selectProcess(pid, start)
                        onEndRequested: page.requestEnd()
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: page.processMonitor?.available === true && !processTable.visible
                                 && page.processGroups.groups === 0
                        text: page.processMonitor?.searchText || page.processMonitor?.userFilter
                            ? qsTr("Nothing matches your search.") : qsTr("The completed scan returned no process records.")
                        color: page.softTextColor
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !!page.processMonitor && page.processMonitor.scanCompleted !== false && !page.processMonitor.available
                        text: page.processMonitor?.scanPermissionDenied
                            ? qsTr("Permission denied while reading the process filesystem.")
                            : qsTr("Process telemetry is not available. The /proc filesystem is not mounted or readable.")
                        color: page.softTextColor
                        wrapMode: Text.WordWrap
                    }
                }

                // ─── Selected application or process ───────────────
                Components.SectionPanel {
                    objectName: "processDetailPanel"
                    theme: page.theme
                    uiScale: page.uiScale
                    visible: processArea.detailsOpen
                    Layout.fillWidth: !processArea.sideBySide
                    Layout.preferredWidth: processArea.sideBySide ? processArea.detailsWidth : -1
                    Layout.maximumWidth: processArea.sideBySide ? processArea.detailsWidth : Infinity
                    Layout.alignment: Qt.AlignTop

                    Components.ProcessDetails {
                        id: processDetails
                        Layout.fillWidth: true
                        theme: page.theme
                        uiScale: page.uiScale
                        process: page.hasSelection ? page.selectedProc : null
                        group: page.hasSelection ? page.selectedProc.group : page.selectedGroup
                        onEndRequested: page.requestEnd()
                        onResumeRequested: page.showActionOutcome(
                            page.processMonitor.resumeProcess(page.selectedProc.pid, page.selectedProc.startTimeTicks),
                            "", qsTr("The process could not be resumed."))
                        onGroupRequested: key => page.processMonitor.selectGroup(key)
                        onOpenServiceRequested: id => page.openServiceRequested(id)
                        onOpenLogsRequested: id => page.openLogsRequested(id)
                        onCloseRequested: {
                            page.processMonitor.clearSelection();
                            processTable.focusList();
                        }
                    }

                    Components.DisclosureButton {
                        id: processTechnical
                        objectName: "processTechnicalButton"
                        theme: page.theme
                        uiScale: page.uiScale
                        visible: page.hasSelection
                        caption: qsTr("Technical details")
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: page.hasSelection && processTechnical.checked
                        spacing: Style.RoTokens.spaceSm

                        Repeater {
                            model: [
                                {label: qsTr("Program"), value: page.selectedProc.name || "—"},
                                {label: qsTr("Command"), value: page.selectedProc.cmdline || "—"},
                                {label: qsTr("User"), value: page.selectedProc.user || "—"},
                                {label: qsTr("State in the kernel"), value: page.selectedProc.state || "—"},
                                {label: qsTr("Started by"), value: qsTr("PID %1").arg(page.selectedProc.ppid ?? "—")},
                                {label: qsTr("Threads"), value: String(page.selectedProc.threadCount ?? "—")},
                                {label: qsTr("Priority (nice)"), value: String(page.selectedProc.nice ?? 0)},
                                {label: qsTr("Read from disk"), value: page.selectedProc.readBytes >= 0
                                    ? page.formatBytes(page.selectedProc.readBytes) : qsTr("Unavailable")},
                                {label: qsTr("Written to disk"), value: page.selectedProc.writeBytes >= 0
                                    ? page.formatBytes(page.selectedProc.writeBytes) : qsTr("Unavailable")}
                            ]
                            delegate: ColumnLayout {
                                id: technicalRow
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 0
                                Label {
                                    text: technicalRow.modelData.label
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(page.theme.metrics.caption * page.uiScale)
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: technicalRow.modelData.value
                                    textFormat: Text.PlainText
                                    color: page.textColor
                                    wrapMode: Text.WrapAnywhere
                                    maximumLineCount: 6
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                text: qsTr("systemd service")
                                color: page.softTextColor
                                font.pixelSize: Math.round(page.theme.metrics.caption * page.uiScale)
                            }
                            Label {
                                objectName: "processServiceStatusLabel"
                                Layout.fillWidth: true
                                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                textFormat: Text.PlainText
                                color: ["disconnected", "access_denied", "error"].includes(page.selectedServiceState)
                                    ? page.warningColor : page.textColor
                                text: page.selectedServiceState === "loading" ? qsTr("Checking systemd unit...")
                                    : page.selectedServiceState === "found" ? page.selectedServiceName
                                    : page.selectedServiceMessage || qsTr("No related systemd service found.")
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: Style.RoTokens.spaceSm

                            Components.ActionButton {
                                theme: page.theme
                                uiScale: page.uiScale
                                compact: true
                                objectName: "retryServiceLookupButton"
                                visible: ["disconnected", "error"].includes(page.selectedServiceState)
                                text: qsTr("Retry")
                                onClicked: page.processMonitor.refreshSelectedService()
                            }

                            Components.ActionButton {
                                theme: page.theme
                                uiScale: page.uiScale
                                compact: true
                                objectName: "openRelatedServiceButton"
                                visible: page.selectedServiceState === "found" && page.selectedServiceId.length > 0
                                         && page.selectedProc.group?.kind !== "service"
                                text: qsTr("Open related service")
                                onClicked: page.openServiceRequested(page.selectedServiceId)
                            }

                            Components.ActionButton {
                                theme: page.theme
                                uiScale: page.uiScale
                                compact: true
                                objectName: "selectedLowerPriorityButton"
                                text: qsTr("Lower priority")
                                enabled: page.canActOnSelection && page.selectedProc.ownedByCurrentUser !== false && page.selectedProc.nice < 19
                                onClicked: page.requestProcessConfirmation(
                                    page.selectedProc.pid,
                                    page.selectedProc.startTimeTicks,
                                    page.selectedProc.displayName || page.selectedProc.name,
                                    Number(page.selectedProc.nice || 0) + 1
                                )
                            }

                            Components.ActionButton {
                                theme: page.theme
                                uiScale: page.uiScale
                                compact: true
                                objectName: "selectedRaisePriorityButton"
                                text: qsTr("Raise priority")
                                enabled: page.canActOnSelection && page.selectedProc.canRaisePriority === true && page.selectedProc.nice > -20
                                onClicked: page.requestProcessConfirmation(
                                    page.selectedProc.pid,
                                    page.selectedProc.startTimeTicks,
                                    page.selectedProc.displayName || page.selectedProc.name,
                                    Number(page.selectedProc.nice || 0) - 1
                                )
                            }
                        }
                    }

                    Components.DisclosureButton {
                        id: processProfile
                        objectName: "processProfileButton"
                        theme: page.theme
                        uiScale: page.uiScale
                        visible: page.hasSelection && page.selectedProc.ownedByCurrentUser === true
                                 && (!!page.gameModeStatus || !!page.applicationProfileManager)
                        caption: qsTr("Game mode and power profile")
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: processProfile.visible && processProfile.checked
                        spacing: Style.RoTokens.spaceSm

                        RowLayout {
                            visible: !!page.gameModeStatus && page.selectedProc.ownedByCurrentUser === true
                            Layout.fillWidth: true

                            Components.InfoRow {
                                Layout.fillWidth: true
                                theme: page.theme
                                label: "GameMode"
                                value: page.selectedGameModeLabel()
                            }
                            Components.ActionButton {
                                theme: page.theme
                                uiScale: page.uiScale
                                compact: true
                                text: qsTr("Check GameMode")
                                enabled: page.gameModeStatus?.state !== "checking"
                                onClicked: page.gameModeStatus?.inspectProcess(
                                    page.observedProcessPid, page.observedProcessStart)
                            }
                        }

                        ColumnLayout {
                            visible: !!page.applicationProfileManager && page.selectedProc.ownedByCurrentUser === true
                            Layout.fillWidth: true
                            spacing: Style.RoTokens.spaceXs

                            Components.InfoRow {
                                Layout.fillWidth: true
                                theme: page.theme
                                objectName: "selectedProcessAppIdentityRow"
                                label: qsTr("Application identity")
                                value: page.selectedAppIdentity?.identityVerified === true
                                    ? page.selectedAppIdentity.appId
                                    : qsTr("Unverified process identity (read-only)")
                            }

                            Flow {
                                Layout.fillWidth: true
                                visible: page.selectedAppIdentity?.identityVerified === true
                                spacing: Style.RoTokens.spaceSm

                                Components.ThemedComboBox {
                                    id: selectedProcessIntentBox
                                    objectName: "selectedProcessIntentBox"
                                    theme: page.theme
                                    uiScale: page.uiScale
                                    readonly property var options: [
                                        {id: "system_default", label: qsTr("System Default")},
                                        {id: "balanced", label: qsTr("Balanced")},
                                        {id: "gaming", label: qsTr("Gaming")},
                                        {id: "performance", label: qsTr("Performance")},
                                        {id: "development", label: qsTr("Development")},
                                        {id: "power_saver", label: qsTr("Power Saver")},
                                        {id: "ai_workload", label: qsTr("AI Workload")}
                                    ]
                                    model: options
                                    textRole: "label"
                                    valueRole: "id"
                                    Accessible.name: qsTr("Application profile intent")
                                    currentIndex: Math.max(0, options.findIndex(
                                        o => o.id === (page.selectedAppIdentity?.rule?.intent ?? "gaming")))
                                }

                                Components.ActionButton {
                                    theme: page.theme
                                    uiScale: page.uiScale
                                    compact: true
                                    objectName: "saveProcessProfileRuleButton"
                                    text: qsTr("Save profile")
                                    onClicked: {
                                        page.applicationProfileManager?.setApplicationRule(
                                            page.selectedAppIdentity.appId,
                                            page.selectedAppIdentity.displayName || page.selectedProc.name || page.selectedAppIdentity.appId,
                                            selectedProcessIntentBox.currentValue,
                                            "",
                                            true,
                                            selectedProcessIntentBox.currentValue !== "system_default",
                                            false
                                        );
                                    }
                                }

                                Components.ActionButton {
                                    theme: page.theme
                                    uiScale: page.uiScale
                                    compact: true
                                    tone: page.selectedAppIdentity?.hasOwnedHold === true ? "neutral" : "primary"
                                    objectName: "holdProcessProfileButton"
                                    enabled: !page.applicationProfileManager?.requestInFlight
                                        && (page.selectedAppIdentity?.hasOwnedHold === true
                                            || (page.applicationProfileManager?.holdActionsEnabled === true && page.applicationProfileManager?.holdSupported === true
                                                && selectedProcessIntentBox.currentValue !== "system_default"))
                                    text: page.selectedAppIdentity?.hasOwnedHold === true
                                        ? qsTr("Release hold") : qsTr("Hold profile")
                                    onClicked: {
                                        if (page.selectedAppIdentity?.hasOwnedHold === true) {
                                            page.applicationProfileManager?.releaseHoldForApplication(page.selectedAppIdentity.appId);
                                        } else {
                                            page.applicationProfileManager?.setApplicationRule(
                                                page.selectedAppIdentity.appId,
                                                page.selectedAppIdentity.displayName || page.selectedProc.name || page.selectedAppIdentity.appId,
                                                selectedProcessIntentBox.currentValue,
                                                "",
                                                true,
                                                false,
                                                false
                                            );
                                            page.applicationProfileManager?.requestHoldForApplication(
                                                page.selectedAppIdentity.appId,
                                                page.observedProcessPid,
                                                page.observedProcessStart
                                            );
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ─── Disks ─────────────────────────────────────────────
            Components.SectionPanel {
                theme: page.theme
                Layout.fillWidth: true
                visible: page.currentView === "storage"
                title: qsTr("Storage")
                subtitle: qsTr("Block device I/O counters and filesystem usage")

                Components.ActionButton {
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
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
                                fields.push(qsTr("%1 %2 °C").arg(device.name).arg(Status.number(device.temperatureC, 1)));
                        }
                        return fields.join("  •  ");
                    }
                }

                Components.DisclosureButton {
                    id: blockDetails
                    theme: page.theme
                    caption: qsTr("Block device details")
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
                                    const formatted = (n) => Number.isFinite(n) ? Status.number(n, 1) : missing;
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
                        implicitHeight: detailsLayout.implicitHeight + 2 * page.theme.tokens.spaceSm
                        radius: Style.RoTokens.radiusSm
                        color: page.bgColor
                        border.width: 1
                        border.color: page.borderColor

                        ColumnLayout {
                            id: detailsLayout
                            anchors.fill: parent
                            anchors.margins: page.theme.tokens.spaceSm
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
                                    text: modelData.capacityAvailable ? Status.percent(modelData.usagePercent, 1) : "—"
                                    horizontalAlignment: Text.AlignRight
                                    color: (modelData.usagePercent || 0) > 90 ? page.dangerColor : page.textColor
                                    font.family: "monospace"
                                }
                            }
                            Components.ThemedProgressBar {
                                Layout.fillWidth: true
                                theme: page.theme
                                tint: modelData.usagePercent > 90 ? page.dangerColor : page.theme.storage
                                visible: modelData.capacityAvailable && Number.isFinite(modelData.usagePercent)
                                from: 0
                                to: 100
                                value: visible ? modelData.usagePercent : 0
                                Accessible.name: qsTr("Filesystem capacity")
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
                                                    .arg(Status.number(modelData.io.readIops, 1))
                                                    .arg(Status.number(modelData.io.writeIops, 1)));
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
                visible: page.currentView === "network"
                title: qsTr("Network Interfaces")
                subtitle: qsTr("Per-interface receive/transmit throughput and error counters")

                Components.DisclosureButton {
                    id: networkTechnical
                    theme: page.theme
                    caption: qsTr("Show network addresses")
                }

                Components.ActionButton {
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    visible: page.deviceManagement !== null
                    text: qsTr("Manage Network")
                    onClicked: networkProfiles.open()
                }

                Repeater {
                    model: page.networkMonitor && page.networkMonitor.available ? page.networkMonitor.interfaces : []

                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: networkDetailsLayout.implicitHeight + 2 * page.theme.tokens.spaceSm
                        radius: Style.RoTokens.radiusSm
                        color: page.bgColor
                        border.width: 1
                        border.color: page.borderColor

                        ColumnLayout {
                            id: networkDetailsLayout
                            anchors.fill: parent
                            anchors.margins: page.theme.tokens.spaceSm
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
                                    text: modelData.rateValid
                                        ? qsTr("Receive %1/s · Transmit %2/s").arg(page.formatBytes(modelData.rxBytesPerSec))
                                            .arg(page.formatBytes(modelData.txBytesPerSec))
                                        : qsTr("Rates unavailable")
                                    wrapMode: Text.Wrap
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
                                    if (networkTechnical.checked && modelData.addresses && modelData.addresses.length > 0)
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

            Item { implicitHeight: 24 }
        }
    }

    // ─── Progress of ending an application ────────────────────────
    Rectangle {
        id: endBanner
        objectName: "endRequestBanner"
        readonly property string phase: page.endRequest.state ?? ""
        readonly property string subject: page.endRequest.name || qsTr("unknown")
        readonly property bool stuck: phase === "stuck"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Style.RoTokens.spaceLg
        width: Math.min(parent.width - 2 * Style.RoTokens.spaceLg, Math.round(620 * page.uiScale))
        height: endBannerLayout.implicitHeight + 2 * Style.RoTokens.spaceMd
        visible: phase.length > 0 && page.currentView === "processes"
        z: 10
        radius: Style.RoTokens.radiusMd
        color: page.theme.card
        border.width: 1
        border.color: phase === "closed" ? page.successColor
            : stuck ? page.warningColor : phase === "failed" ? page.dangerColor : page.accentColor

        Timer {
            interval: 5000
            running: endBanner.visible && ["closed", "failed"].includes(endBanner.phase)
            onTriggered: page.processMonitor.dismissEndRequest()
        }

        GridLayout {
            id: endBannerLayout
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: Style.RoTokens.spaceLg
            columns: width >= 480 * page.uiScale || !endBanner.stuck ? 2 : 1
            columnSpacing: Style.RoTokens.spaceMd
            rowSpacing: Style.RoTokens.spaceSm

            Label {
                objectName: "endRequestLabel"
                Layout.fillWidth: true
                color: page.textColor
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
                text: {
                    switch (endBanner.phase) {
                    case "closing": return qsTr("Closing %1…").arg(endBanner.subject);
                    case "closed": return qsTr("%1 was closed.").arg(endBanner.subject);
                    case "stuck":
                        return qsTr("%1 has not closed yet. It may be saving your work or waiting for an answer in its window.").arg(endBanner.subject);
                    case "failed":
                        return qsTr("%1 could not be closed, not even by force. It is probably waiting for a device. Restarting the computer will end it.").arg(endBanner.subject);
                    default: return "";
                    }
                }
            }
            Row {
                spacing: Style.RoTokens.spaceSm
                visible: endBanner.stuck
                Components.ActionButton {
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    tone: "danger"
                    objectName: "forceQuitButton"
                    text: qsTr("Force quit")
                    onClicked: {
                        const result = page.processMonitor.forceQuitRemaining();
                        if (!result.ok)
                            page.showActionOutcome(result, "", "");
                    }
                }
                Components.ActionButton {
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    text: qsTr("Keep it open")
                    onClicked: page.processMonitor.dismissEndRequest()
                }
            }
        }
    }

    // ─── Confirmation ─────────────────────────────────────────────
    Components.ThemedDialog {
        theme: page.theme
        uiScale: page.uiScale
        id: killConfirmDialog
        property Item previousFocus
        readonly property var action: page.pendingAction ?? ({})
        readonly property bool priority: Number.isInteger(action.nice)
        readonly property var group: action.group ?? null
        onOpened: cancelProcessAction.forceActiveFocus()
        onClosed: {
            page.pendingAction = null;
            if (previousFocus?.visible && previousFocus.enabled)
                previousFocus.forceActiveFocus();
            else
                processTable.focusList();
            previousFocus = null;
        }
        objectName: "killConfirmDialog"
        modal: true
        header: null
        footer: null
        anchors.centerIn: parent
        width: Math.min(parent ? parent.width - 40 : 440, Math.round(440 * page.uiScale))
        padding: Math.round(Style.RoTokens.spaceLg * page.uiScale)
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        // "firefox ×12, crashhelper and 3 more"
        function programList(programs) {
            const names = Array.from(programs ?? []);
            const shown = names.slice(0, 5).join(", ");
            return names.length > 5 ? qsTr("%1 and %n more", "", names.length - 5).arg(shown) : shown;
        }

        contentItem: ColumnLayout {
            spacing: Style.RoTokens.spaceMd

            Label {
                Layout.fillWidth: true
                text: killConfirmDialog.priority ? qsTr("Change process priority?")
                    : qsTr("End %1?").arg(killConfirmDialog.action.name ?? "")
                textFormat: Text.PlainText
                color: page.textColor
                wrapMode: Text.Wrap
                font.pixelSize: Math.round(17 * page.uiScale)
                font.weight: Font.DemiBold
            }
            Label {
                objectName: "killConfirmDetailLabel"
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: {
                    const action = killConfirmDialog.action;
                    if (killConfirmDialog.priority)
                        return qsTr("Set %1 (PID %2) to nice %3? A higher number gives way to other processes.")
                            .arg(action.name).arg(action.pid).arg(action.nice);
                    if (killConfirmDialog.group)
                        return qsTr("%n process(es) will be asked to close: %1. Unsaved work may be lost.", "",
                                    killConfirmDialog.group.endableCount)
                            .arg(killConfirmDialog.programList(killConfirmDialog.group.programs));
                    return qsTr("The process with PID %1 will be asked to close. Unsaved work may be lost.").arg(action.pid ?? "");
                }
                color: page.softTextColor
                wrapMode: Text.WordWrap
                font.pixelSize: Math.round(page.theme.metrics.body * page.uiScale)
            }
            Rectangle {
                objectName: "sessionWarning"
                Layout.fillWidth: true
                visible: killConfirmDialog.action.session === true && !killConfirmDialog.priority
                implicitHeight: sessionWarningLabel.implicitHeight + 2 * Style.RoTokens.spaceMd
                radius: Style.RoTokens.radiusSm
                color: page.theme.dangerBg
                border.width: 1
                border.color: page.dangerColor
                Label {
                    id: sessionWarningLabel
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Style.RoTokens.spaceMd
                    text: qsTr("This process runs your desktop. Ending it closes every open application and signs you out.")
                    color: page.textColor
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Components.ActionButton {
                    id: cancelProcessAction
                    objectName: "cancelProcessAction"
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    text: qsTr("Cancel")
                    onClicked: killConfirmDialog.close()
                }
                Components.ActionButton {
                    objectName: "killConfirmAcceptButton"
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    tone: killConfirmDialog.priority ? "primary" : "danger"
                    text: killConfirmDialog.priority ? qsTr("Change priority")
                        : killConfirmDialog.action.session === true ? qsTr("End anyway and sign out")
                        : killConfirmDialog.group?.kind === "application" ? qsTr("End application")
                        : killConfirmDialog.group ? qsTr("End program") : qsTr("End process")
                    enabled: !!page.pendingAction
                    onClicked: {
                        page.performPending();
                        killConfirmDialog.close();
                    }
                }
            }
        }
    }
}
