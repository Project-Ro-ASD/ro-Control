pragma ComponentBehavior: Bound

import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }

    required property var serviceManager
    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0

    signal openLogsRequested(string serviceId)

    readonly property var detailObj: serviceManager ? serviceManager.detail : null
    readonly property string providerState: serviceManager ? serviceManager.providerState : "idle"
    readonly property string detailState: detailObj ? detailObj.state : "idle"

    readonly property var statusFilters: [
        { code: "all", label: qsTr("All") },
        { code: "active", label: qsTr("Active") },
        { code: "failed", label: qsTr("Failed") },
        { code: "inactive", label: qsTr("Inactive") },
        { code: "enabled", label: qsTr("Enabled") },
        { code: "disabled", label: qsTr("Disabled") },
        { code: "static", label: qsTr("Static") },
        { code: "masked", label: qsTr("Masked") },
        { code: "unloaded", label: qsTr("Unloaded") }
    ]

    function runtimeBgColor(state) {
        if (state === "active" || state === "reloading" || state === "activating")
            return page.theme.successBg;
        if (state === "failed")
            return page.theme.dangerBg;
        return page.theme.infoBg;
    }

    function runtimeFgColor(state) {
        if (state === "active" || state === "reloading" || state === "activating")
            return page.theme.success;
        if (state === "failed")
            return page.theme.danger;
        return page.theme.textSoft;
    }

    function bootBgColor(state) {
        if (state === "enabled" || state === "enabled-runtime")
            return page.theme.infoBg;
        if (state === "masked" || state === "masked-runtime")
            return page.theme.warningBg;
        return page.theme.card;
    }

    function bootFgColor(state) {
        if (state === "enabled" || state === "enabled-runtime")
            return page.theme.accentA;
        if (state === "masked" || state === "masked-runtime")
            return page.theme.warning;
        return page.theme.textMuted;
    }

    function scopeLabel(scope) {
        return scope === "user" ? qsTr("User") : qsTr("System");
    }

    function providerBannerTone() {
        if (page.providerState === "disconnected" || page.providerState === "access_denied" || page.providerState === "error")
            return "error";
        return "info";
    }

    function providerBannerText() {
        if (page.providerState === "disconnected") {
            return qsTr("Connection to systemd was lost. The list will reload automatically when systemd reconnects.");
        }
        if (page.providerState === "access_denied") {
            return qsTr("Access to systemd services was denied by system policy.");
        }
        if (page.providerState === "error") {
            return page.serviceManager && page.serviceManager.errorMessage.length > 0
                ? qsTr("Unable to load services: %1").arg(page.serviceManager.errorMessage)
                : qsTr("Unable to load services from systemd.");
        }
        return "";
    }

    function actionMessage(action) {
        switch (action.result) {
        case "pending": return qsTr("Waiting for systemd…");
        case "ok": return action.action === "enable" || action.action === "disable"
            ? qsTr("Startup configuration verified.") : qsTr("The systemd job completed.");
        case "access_denied": return qsTr("Authorization was denied or cancelled.");
        case "not_found": return qsTr("The target service was not found.");
        case "outcome_unknown": return qsTr("The job outcome is unknown. Check the current service status.");
        case "disconnected": return qsTr("Connection to systemd is unavailable.");
        case "timeout": return qsTr("The connection to systemd timed out before submitting the job.");
        case "job_failed": return qsTr("The systemd job failed (%1).").arg(action.jobResult);
        case "unsupported_state": return qsTr("This startup state cannot be changed here (%1).").arg(action.error);
        case "verification_failed": return qsTr("The startup configuration did not match the request (%1).").arg(action.error);
        case "provider_error": return qsTr("systemd rejected the request. %1").arg(action.error);
        default: return "";
        }
    }

    Dialog {
        id: serviceActionDialog
        property string targetService: ""
        property string action: ""
        property string actionLabel: ""
        anchors.centerIn: parent
        modal: true
        width: Math.max(0, Math.min(page.width - Math.round(48 * page.uiScale), Math.round(420 * page.uiScale)))
        title: actionLabel
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Label {
            text: serviceActionDialog.action === "stop"
                ? qsTr("Stop %1? This interrupts the running service.").arg(serviceActionDialog.targetService)
                : qsTr("%1: %2").arg(serviceActionDialog.actionLabel).arg(serviceActionDialog.targetService)
            wrapMode: Text.Wrap
        }
        onAccepted: page.serviceManager.runServiceAction(targetService, action)
    }

    function detailBannerText() {
        if (page.detailState === "not_found")
            return qsTr("The selected service unit could not be found.");
        if (page.detailState === "access_denied")
            return qsTr("Access denied while reading service details.");
        if (page.detailState === "disconnected")
            return qsTr("Connection to systemd was lost while loading service details.");
        if (page.detailState === "error") {
            return page.detailObj && page.detailObj.errorMessage.length > 0
                ? qsTr("Failed to load service details: %1").arg(page.detailObj.errorMessage)
                : qsTr("Failed to load service details.");
        }
        return "";
    }

    Component.onCompleted: {
        if (page.serviceManager && page.serviceManager.providerState === "idle") {
            page.serviceManager.refresh();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

        Components.PageHeader {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Services")
        }

        // ─── Header & Summary ────────────────────────────────────────────
        Components.SectionPanel {
            theme: page.theme
            Layout.fillWidth: true
            title: qsTr("System Services")
            subtitle: qsTr("Inspect loaded and installed systemd service units (read-only)")

            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                // Scope selector (System default, User optional)
                RowLayout {
                    spacing: Math.round(4 * page.uiScale)

                    Repeater {
                        model: [
                            { code: "system", label: qsTr("System") },
                            { code: "user", label: qsTr("User") }
                        ]

                        delegate: Button {
                            id: scopeBtn
                            required property var modelData
                            readonly property bool selected: page.serviceManager && page.serviceManager.activeScope === modelData.code
                            text: modelData.label
                            implicitHeight: Math.round(34 * page.uiScale)
                            implicitWidth: Math.max(Math.round(76 * page.uiScale), scopeBtnText.implicitWidth + Math.round(20 * page.uiScale))
                            onClicked: {
                                if (page.serviceManager)
                                    page.serviceManager.setActiveScope(modelData.code);
                            }

                            contentItem: Text {
                                id: scopeBtnText
                                text: scopeBtn.text
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: scopeBtn.selected ? page.theme.onAccent : page.theme.text
                                font.pixelSize: Math.round(12 * page.uiScale)
                                font.weight: scopeBtn.selected ? Font.DemiBold : Font.Medium
                            }

                            background: Rectangle {
                                radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                                color: scopeBtn.selected ? page.theme.accentA : (scopeBtn.hovered ? page.theme.card : page.theme.cardStrong)
                                border.width: 1
                                border.color: scopeBtn.selected ? page.theme.accentA : page.theme.border
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Components.InfoBadge {
                    theme: page.theme
                    text: qsTr("Total: %1").arg(page.serviceManager ? page.serviceManager.totalCount : 0)
                    backgroundColor: page.theme.cardStrong
                    foregroundColor: page.theme.text
                }

                Components.InfoBadge {
                    theme: page.theme
                    text: qsTr("Active: %1").arg(page.serviceManager ? page.serviceManager.activeCount : 0)
                    backgroundColor: page.theme.successBg
                    foregroundColor: page.theme.success
                }

                Components.InfoBadge {
                    theme: page.theme
                    text: qsTr("Failed: %1").arg(page.serviceManager ? page.serviceManager.failedCount : 0)
                    backgroundColor: page.theme.dangerBg
                    foregroundColor: page.theme.danger
                }

                Components.InfoBadge {
                    theme: page.theme
                    text: qsTr("Inactive: %1").arg(page.serviceManager ? page.serviceManager.inactiveCount : 0)
                    backgroundColor: page.theme.infoBg
                    foregroundColor: page.theme.textSoft
                }

                Components.RefreshToolButton {
                    id: refreshButton
                    objectName: "servicesRefreshButton"
                    theme: page.theme
                    darkMode: page.darkMode
                    uiScale: page.uiScale
                    busy: page.serviceManager ? page.serviceManager.loading : false
                    tooltip: qsTr("Refresh services")
                    onClicked: {
                        if (page.serviceManager)
                            page.serviceManager.refresh();
                    }
                }
            }

            // Search and status filter controls
            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                TextField {
                    id: searchField
                    objectName: "servicesSearchField"
                    Layout.fillWidth: true
                    Layout.minimumWidth: Math.round(220 * page.uiScale)
                    implicitHeight: Math.round(36 * page.uiScale)
                    placeholderText: qsTr("Search by service name or description...")
                    text: page.serviceManager ? page.serviceManager.searchText : ""
                    color: page.theme.text
                    placeholderTextColor: page.theme.textMuted
                    font.pixelSize: Math.round(13 * page.uiScale)
                    onTextChanged: {
                        if (page.serviceManager && page.serviceManager.searchText !== text)
                            page.serviceManager.setSearchText(text);
                    }
                    background: Rectangle {
                        radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                        color: page.theme.card
                        border.width: searchField.activeFocus ? 2 : 1
                        border.color: searchField.activeFocus ? page.theme.accentA : page.theme.border
                    }
                }

                Button {
                    visible: searchField.text.length > 0
                    text: qsTr("Clear")
                    implicitHeight: Math.round(36 * page.uiScale)
                    onClicked: searchField.text = ""
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: Math.round(6 * page.uiScale)

                Repeater {
                    model: page.statusFilters

                    delegate: Button {
                        id: filterChip
                        required property var modelData
                        readonly property bool selected: page.serviceManager && page.serviceManager.statusFilter === modelData.code
                        text: modelData.label
                        implicitHeight: Math.round(30 * page.uiScale)
                        implicitWidth: Math.max(Math.round(64 * page.uiScale), chipText.implicitWidth + Math.round(20 * page.uiScale))
                        onClicked: {
                            if (page.serviceManager)
                                page.serviceManager.setStatusFilter(modelData.code);
                        }

                        contentItem: Text {
                            id: chipText
                            text: filterChip.text
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: filterChip.selected ? page.theme.onAccent : page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            font.weight: filterChip.selected ? Font.DemiBold : Font.Medium
                        }

                        background: Rectangle {
                            radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                            color: filterChip.selected ? page.theme.accentA : (filterChip.hovered ? page.theme.cardStrong : page.theme.card)
                            border.width: 1
                            border.color: filterChip.selected ? page.theme.accentA : page.theme.border
                        }
                    }
                }
            }

            Components.StatusBanner {
                objectName: "servicesProviderBanner"
                theme: page.theme
                Layout.fillWidth: true
                tone: page.providerBannerTone()
                text: page.providerBannerText()
            }
        }

        // ─── Master-Detail Content ───────────────────────────────────────
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            // Left: Service List
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: page.width * 0.56
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                        Layout.rightMargin: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            text: qsTr("Showing %1 of %2 services")
                                      .arg(page.serviceManager ? page.serviceManager.filteredCount : 0)
                                      .arg(page.serviceManager ? page.serviceManager.totalCount : 0)
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            font.weight: Font.Medium
                            Layout.fillWidth: true
                        }

                        Label {
                            visible: page.serviceManager && page.serviceManager.loading
                            text: qsTr("Loading...")
                            color: page.theme.accentA
                            font.pixelSize: Math.round(12 * page.uiScale)
                            font.weight: Font.DemiBold
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        ListView {
                            id: servicesListView
                            objectName: "servicesListView"
                            anchors.fill: parent
                            clip: true
                            spacing: Math.round(6 * page.uiScale)
                            model: page.serviceManager ? page.serviceManager.servicesModel : null
                            visible: page.providerState === "ready" && count > 0

                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                            delegate: Rectangle {
                                id: serviceRow
                                required property string serviceId
                                required property string scope
                                required property string name
                                required property string description
                                required property string activeState
                                required property string subState
                                required property string unitFileState
                                required property bool loaded

                                readonly property bool selected: page.serviceManager && page.serviceManager.selectedServiceId === serviceId

                                width: servicesListView.width - Math.round(8 * page.uiScale)
                                implicitHeight: rowContent.implicitHeight + Math.round(16 * page.uiScale)
                                radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                                color: serviceRow.selected ? page.theme.infoBg : (rowMouse.containsMouse ? page.theme.card : page.theme.shellAlt)
                                border.width: serviceRow.selected ? 2 : 1
                                border.color: serviceRow.selected ? page.theme.accentA : page.theme.border

                                RowLayout {
                                    id: rowContent
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: Math.round(10 * page.uiScale)
                                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: Math.round(2 * page.uiScale)

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Math.round(6 * page.uiScale)

                                            Label {
                                                text: serviceRow.name
                                                color: page.theme.text
                                                font.pixelSize: Math.round(13 * page.uiScale)
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                                Layout.maximumWidth: serviceRow.width * 0.55
                                            }

                                            Rectangle {
                                                radius: Math.round(4 * page.uiScale)
                                                color: page.theme.card
                                                border.width: 1
                                                border.color: page.theme.border
                                                implicitHeight: Math.round(20 * page.uiScale)
                                                implicitWidth: scopePillText.implicitWidth + Math.round(10 * page.uiScale)

                                                Label {
                                                    id: scopePillText
                                                    anchors.centerIn: parent
                                                    text: page.scopeLabel(serviceRow.scope)
                                                    color: page.theme.textMuted
                                                    font.pixelSize: Math.round(10 * page.uiScale)
                                                    font.weight: Font.Medium
                                                }
                                            }
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: serviceRow.description.length > 0
                                                  ? serviceRow.description
                                                  : (serviceRow.loaded ? qsTr("No description") : qsTr("Installed unit file (not loaded)"))
                                            color: page.theme.textSoft
                                            font.pixelSize: Math.round(11 * page.uiScale)
                                            elide: Text.ElideRight
                                        }
                                    }

                                    // Runtime state badge (active / failed / inactive)
                                    Rectangle {
                                        radius: Math.round(10 * page.uiScale)
                                        color: page.runtimeBgColor(serviceRow.activeState)
                                        border.width: 1
                                        border.color: page.runtimeFgColor(serviceRow.activeState)
                                        implicitHeight: Math.round(24 * page.uiScale)
                                        implicitWidth: runtimeBadgeLabel.implicitWidth + Math.round(14 * page.uiScale)

                                        Label {
                                            id: runtimeBadgeLabel
                                            anchors.centerIn: parent
                                            text: serviceRow.activeState
                                            color: page.runtimeFgColor(serviceRow.activeState)
                                            font.pixelSize: Math.round(11 * page.uiScale)
                                            font.weight: Font.DemiBold
                                        }
                                    }

                                    // Boot/enablement state badge (enabled / disabled / static / masked)
                                    Rectangle {
                                        radius: Math.round(10 * page.uiScale)
                                        color: page.bootBgColor(serviceRow.unitFileState)
                                        border.width: 1
                                        border.color: page.theme.border
                                        implicitHeight: Math.round(24 * page.uiScale)
                                        implicitWidth: bootBadgeLabel.implicitWidth + Math.round(14 * page.uiScale)

                                        Label {
                                            id: bootBadgeLabel
                                            anchors.centerIn: parent
                                            text: serviceRow.unitFileState
                                            color: page.bootFgColor(serviceRow.unitFileState)
                                            font.pixelSize: Math.round(11 * page.uiScale)
                                            font.weight: Font.Medium
                                        }
                                    }
                                }

                                MouseArea {
                                    id: rowMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        if (page.serviceManager)
                                            page.serviceManager.selectService(serviceRow.serviceId);
                                    }
                                }
                            }
                        }

                        // Empty / Disconnected / Access Denied / Loading placeholder
                        ColumnLayout {
                            anchors.centerIn: parent
                            width: Math.min(parent.width - 32, 360)
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            visible: !servicesListView.visible

                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                font.pixelSize: Math.round(14 * page.uiScale)
                                font.weight: Font.DemiBold
                                color: page.theme.text
                                text: {
                                    if (page.providerState === "loading")
                                        return qsTr("Loading systemd services...");
                                    if (page.providerState === "disconnected")
                                        return qsTr("systemd connection unavailable");
                                    if (page.providerState === "access_denied")
                                        return qsTr("Access denied");
                                    if (page.providerState === "error")
                                        return qsTr("Failed to query systemd");
                                    if (page.providerState === "empty")
                                        return qsTr("No services reported");
                                    return qsTr("No matching services");
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                font.pixelSize: Math.round(12 * page.uiScale)
                                color: page.theme.textSoft
                                text: {
                                    if (page.providerState === "loading")
                                        return qsTr("Fetching loaded units and installed unit files asynchronously.");
                                    if (page.providerState === "disconnected")
                                        return qsTr("Waiting for systemd to become available again.");
                                    if (page.providerState === "access_denied")
                                        return qsTr("Your account does not have permission to list units in this scope.");
                                    if (page.providerState === "error")
                                        return page.serviceManager ? page.serviceManager.errorMessage : "";
                                    if (page.providerState === "empty")
                                        return qsTr("systemd returned an empty service list for this scope.");
                                    return qsTr("Try clearing the search query or selecting a different status filter.");
                                }
                            }

                            Button {
                                Layout.alignment: Qt.AlignHCenter
                                visible: page.providerState === "disconnected" || page.providerState === "error" || page.providerState === "access_denied"
                                text: qsTr("Retry")
                                onClicked: {
                                    if (page.serviceManager)
                                        page.serviceManager.refresh();
                                }
                            }
                        }
                    }
                }
            }

            // Right: Service Detail Panel
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: page.width * 0.44
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                clip: true

                ScrollView {
                    id: detailScroll
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: detailScroll.availableWidth
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                            Label {
                                text: qsTr("Service Details")
                                color: page.theme.text
                                font.pixelSize: Math.round(16 * page.uiScale)
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            Button {
                                id: openLogsBtn
                                objectName: "openServiceLogsButton"
                                visible: page.detailObj !== null && page.detailObj.serviceId.length > 0 && page.detailState !== "idle"
                                text: qsTr("Open Logs")
                                implicitHeight: Math.round(32 * page.uiScale)
                                implicitWidth: Math.max(Math.round(96 * page.uiScale), openLogsBtnText.implicitWidth + Math.round(20 * page.uiScale))
                                onClicked: {
                                    if (page.detailObj && page.detailObj.serviceId.length > 0)
                                        page.openLogsRequested(page.detailObj.serviceId);
                                }

                                contentItem: Text {
                                    id: openLogsBtnText
                                    text: openLogsBtn.text
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    color: page.theme.onAccent
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }

                                background: Rectangle {
                                    radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                                    color: openLogsBtn.down ? page.theme.accentB : page.theme.accentA
                                    border.width: 1
                                    border.color: page.theme.accentA
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: page.detailState === "ready" && page.detailObj !== null
                                && page.serviceManager.canManageService(page.detailObj.serviceId)
                            enabled: page.serviceManager !== null && page.serviceManager.selectedAction.result !== "pending"

                            Repeater {
                                model: [
                                    { action: "start", label: qsTr("Start") },
                                    { action: "stop", label: qsTr("Stop") },
                                    { action: "restart", label: qsTr("Restart") }
                                ]
                                Button {
                                    required property var modelData
                                    text: modelData.label
                                    onClicked: {
                                        serviceActionDialog.targetService = page.detailObj.serviceId;
                                        serviceActionDialog.action = modelData.action;
                                        serviceActionDialog.actionLabel = modelData.label;
                                        serviceActionDialog.open();
                                    }
                                }
                            }
                        }

                        Button {
                            readonly property bool enableAtStartup: page.detailObj !== null
                                && page.detailObj.unitFileState === "disabled"
                            visible: page.detailState === "ready" && page.detailObj !== null
                                && page.serviceManager.canManageService(page.detailObj.serviceId)
                                && (enableAtStartup || page.detailObj.unitFileState === "enabled")
                            enabled: page.serviceManager !== null
                                && page.serviceManager.selectedAction.result !== "pending"
                            text: enableAtStartup ? qsTr("Enable at Startup") : qsTr("Disable at Startup")
                            onClicked: {
                                serviceActionDialog.targetService = page.detailObj.serviceId;
                                serviceActionDialog.action = enableAtStartup ? "enable" : "disable";
                                serviceActionDialog.actionLabel = text;
                                serviceActionDialog.open();
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            wrapMode: Text.Wrap
                            text: page.serviceManager ? page.actionMessage(page.serviceManager.selectedAction) : ""
                            color: page.theme.textSoft
                        }

                        Label {
                            visible: page.detailState === "idle"
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: qsTr("Select a service from the list to inspect its runtime state, boot configuration, last execution result, and main PID.")
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                        }

                        Label {
                            visible: page.detailState === "loading"
                            Layout.fillWidth: true
                            text: qsTr("Loading details for %1...").arg(page.detailObj ? page.detailObj.name : "")
                            color: page.theme.accentA
                            font.pixelSize: Math.round(13 * page.uiScale)
                            font.weight: Font.Medium
                        }

                        Components.StatusBanner {
                            objectName: "serviceDetailBanner"
                            theme: page.theme
                            Layout.fillWidth: true
                            tone: page.detailState === "not_found" ? "warning" : "error"
                            text: page.detailBannerText()
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            visible: page.detailState === "ready" && page.detailObj !== null

                            Components.DetailRow {
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Unit Name")
                                value: page.detailObj ? page.detailObj.name : ""
                            }

                            Components.DetailRow {
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Scope")
                                value: page.detailObj ? page.scopeLabel(page.detailObj.scope) : ""
                            }

                            Components.DetailRow {
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Description")
                                value: page.detailObj && page.detailObj.description.length > 0
                                       ? page.detailObj.description
                                       : qsTr("—")
                            }

                            Components.DetailRow {
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Runtime State")
                                value: page.detailObj
                                       ? (page.detailObj.subState.length > 0
                                          ? "%1 (%2)".arg(page.detailObj.activeState).arg(page.detailObj.subState)
                                          : page.detailObj.activeState)
                                       : ""
                            }

                            Components.DetailRow {
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Boot State")
                                value: page.detailObj
                                       ? (page.detailObj.unitFilePreset.length > 0
                                          ? "%1 (preset: %2)".arg(page.detailObj.unitFileState).arg(page.detailObj.unitFilePreset)
                                          : page.detailObj.unitFileState)
                                       : ""
                            }

                            Components.DetailRow {
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Load State")
                                value: page.detailObj ? page.detailObj.loadState : ""
                            }

                            Components.DetailRow {
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Last Result")
                                value: page.detailObj && page.detailObj.result.length > 0
                                       ? page.detailObj.result
                                       : qsTr("—")
                            }

                            Components.DetailRow {
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Main PID")
                                value: page.detailObj && page.detailObj.hasMainPid
                                       ? String(page.detailObj.mainPid)
                                       : qsTr("None")
                            }

                            Components.DetailRow {
                                visible: page.detailObj && page.detailObj.activeEnterTime.length > 0
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Active Since")
                                value: page.detailObj ? page.detailObj.activeEnterTime : ""
                            }

                            Components.DetailRow {
                                visible: page.showAdvancedInfo && page.detailObj && page.detailObj.fragmentPath.length > 0
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Unit File")
                                value: page.detailObj ? page.detailObj.fragmentPath : ""
                            }

                            Components.DetailRow {
                                visible: page.showAdvancedInfo && page.detailObj && page.detailObj.serviceId.length > 0
                                theme: page.theme
                                Layout.fillWidth: true
                                label: qsTr("Model ID")
                                value: page.detailObj ? page.detailObj.serviceId : ""
                            }
                        }
                    }
                }
            }
        }
    }
}
