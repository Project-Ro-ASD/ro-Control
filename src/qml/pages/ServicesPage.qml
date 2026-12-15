pragma ComponentBehavior: Bound

import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    property var controlClient: null
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }

    required property var serviceManager
    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0

    signal openLogsRequested(string serviceId)

    readonly property var detailObj: serviceManager ? serviceManager.detail : null
    readonly property bool hasServiceCounts: providerState === "ready" || providerState === "empty"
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

    readonly property bool canRetry: ["unavailable", "not_found", "disconnected", "access_denied", "error"].includes(providerState)

    function providerBannerText() {
        const scope = page.serviceManager?.activeScope === "user"
            ? qsTr("User services") : qsTr("System services");
        switch (page.providerState) {
        case "connecting": return qsTr("%1: connecting to systemd…").arg(scope);
        case "reconnecting": return qsTr("%1: reconnecting to systemd…").arg(scope);
        case "unavailable": return qsTr("%1: could not connect to systemd. Check the D-Bus connection and retry.").arg(scope);
        case "not_found": return qsTr("%1: no systemd manager was found on this bus.").arg(scope);
        case "disconnected":
            return qsTr("Connection to systemd was lost. The list will reload automatically when systemd reconnects.");
        case "access_denied":
            return qsTr("%1: system policy denied permission to list units.").arg(scope);
        case "error":
            return page.serviceManager?.errorMessage
                ? qsTr("Unable to load services: %1").arg(page.serviceManager.errorMessage)
                : qsTr("Unable to load services from systemd.");
        default: return "";
        }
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

    Components.ThemedDialog {
        theme: page.theme
        uiScale: page.uiScale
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
            textFormat: Text.PlainText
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
            return page.providerState === "disconnected"
                ? qsTr("Connection to systemd was lost while loading service details.")
                : qsTr("Connection to systemd is unavailable.");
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

        Components.ControlServiceStatus {
            Layout.fillWidth: true
            visible: !!page.controlClient
            theme: page.theme
            uiScale: page.uiScale
            client: page.controlClient
        }

        // ─── Header & Summary ────────────────────────────────────────────
        Components.SectionPanel {
            theme: page.theme
            Layout.fillWidth: true

            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                Components.ViewSelector {
                    Layout.fillWidth: true
                    theme: page.theme
                    uiScale: page.uiScale
                    currentView: page.serviceManager?.activeScope ?? "system"
                    views: [
                        {id: "system", label: qsTr("System")},
                        {id: "user", label: qsTr("User")}
                    ]
                    enabled: !!page.serviceManager
                    onActivated: id => page.serviceManager.setActiveScope(id)
                }

                Components.RefreshToolButton {
                    id: refreshButton
                    objectName: "servicesRefreshButton"
                    theme: page.theme
                    darkMode: page.darkMode
                    uiScale: page.uiScale
                    busy: page.serviceManager ? page.serviceManager.loading : false
                    enabled: !!page.serviceManager && !busy
                    tooltip: qsTr("Refresh services")
                    onClicked: {
                        if (page.serviceManager)
                            page.serviceManager.refresh();
                    }
                }
            }

            Flow {
                visible: page.hasServiceCounts
                Layout.fillWidth: true
                spacing: page.theme.tokens.spaceXs

                Repeater {
                    model: page.hasServiceCounts ? [
                        {text: qsTr("Total: %1").arg(page.serviceManager.totalCount), tint: page.theme.text},
                        {text: qsTr("Active: %1").arg(page.serviceManager.activeCount), tint: page.theme.success},
                        {text: qsTr("Failed: %1").arg(page.serviceManager.failedCount), tint: page.theme.danger},
                        {text: qsTr("Inactive: %1").arg(page.serviceManager.inactiveCount), tint: page.theme.textMuted}
                    ] : []
                    Components.InfoBadge {
                        required property var modelData
                        theme: page.theme
                        text: modelData.text
                        backgroundColor: page.theme.cardStrong
                        foregroundColor: modelData.tint
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true

                Components.ThemedTextField {
                    id: searchField
                    objectName: "servicesSearchField"
                    theme: page.theme
                    uiScale: page.uiScale
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search by service name or description...")
                    text: page.serviceManager?.searchText ?? ""
                    onTextChanged: {
                        if (page.serviceManager && page.serviceManager.searchText !== text)
                            page.serviceManager.setSearchText(text);
                    }
                }

                Components.ActionButton {
                    theme: page.theme
                    compact: true
                    tone: "tertiary"
                    visible: searchField.text.length > 0
                    text: qsTr("Clear")
                    onClicked: {
                        searchField.clear();
                        searchField.forceActiveFocus();
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: Math.round(6 * page.uiScale)

                Repeater {
                    model: page.statusFilters

                    delegate: Components.ActionButton {
                        required property var modelData
                        theme: page.theme
                        uiScale: page.uiScale
                        compact: true
                        tone: "tertiary"
                        selected: page.serviceManager?.statusFilter === modelData.code
                        enabled: !!page.serviceManager
                        text: modelData.label
                        onClicked: page.serviceManager.setStatusFilter(modelData.code)
                    }
                }
            }

            Components.StatusBanner {
                objectName: "servicesProviderBanner"
                theme: page.theme
                Layout.fillWidth: true
                tone: page.canRetry ? "error" : "info"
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
                            visible: page.hasServiceCounts
                            text: page.hasServiceCounts ? qsTr("Showing %1 of %2 services")
                                .arg(page.serviceManager.filteredCount).arg(page.serviceManager.totalCount) : ""
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            font.weight: Font.Medium
                            Layout.fillWidth: true
                        }

                        Label {
                            visible: page.serviceManager?.loading === true && !page.providerBannerText()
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

                            ScrollBar.vertical: Components.ThemedScrollBar { theme: page.theme }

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
                                border.width: selected || activeFocus ? 2 : 1
                                border.color: selected || activeFocus ? page.theme.accentA : page.theme.border
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Button
                                Accessible.name: serviceRow.name
                                Accessible.description: serviceRow.description
                                Accessible.selected: serviceRow.selected
                                Accessible.onPressAction: serviceRow.selectUnit()
                                Keys.onReturnPressed: serviceRow.selectUnit()
                                Keys.onSpacePressed: serviceRow.selectUnit()

                                function selectUnit() {
                                    page.serviceManager?.selectService(serviceRow.serviceId);
                                }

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
                                        serviceRow.forceActiveFocus(Qt.MouseFocusReason);
                                        serviceRow.selectUnit();
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            anchors.centerIn: parent
                            width: Math.max(0, Math.min(parent.width - page.theme.metrics.spaceXXl, 360))
                            spacing: page.theme.tokens.spaceSm
                            visible: !servicesListView.visible && (page.canRetry || page.hasServiceCounts)

                            Label {
                                Layout.fillWidth: true
                                visible: page.hasServiceCounts
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                font.pixelSize: Math.round(page.theme.metrics.body * page.uiScale)
                                font.weight: Font.DemiBold
                                color: page.theme.text
                                text: page.providerState === "empty" ? qsTr("No services reported") : qsTr("No matching services")
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: page.hasServiceCounts
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                font.pixelSize: Math.round(page.theme.metrics.caption * page.uiScale)
                                color: page.theme.textSoft
                                text: page.providerState === "empty"
                                    ? qsTr("systemd returned an empty service list for this scope.")
                                    : qsTr("Try clearing the search query or selecting a different status filter.")
                            }

                            Components.ActionButton {
                                Layout.alignment: Qt.AlignHCenter
                                theme: page.theme
                                uiScale: page.uiScale
                                compact: true
                                visible: page.canRetry
                                enabled: !!page.serviceManager && !page.serviceManager.loading
                                text: qsTr("Retry")
                                onClicked: page.serviceManager.refresh()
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

                            Components.ActionButton {
                                objectName: "openServiceLogsButton"
                                theme: page.theme
                                uiScale: page.uiScale
                                compact: true
                                visible: page.detailObj !== null && page.detailObj.serviceId.length > 0 && page.detailState !== "idle"
                                text: qsTr("Open Logs")
                                onClicked: page.openLogsRequested(page.detailObj.serviceId)
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: page.theme.tokens.spaceXs
                            visible: page.detailState === "ready" && page.detailObj !== null
                                && page.serviceManager.canManageService(page.detailObj.serviceId)
                            enabled: page.serviceManager !== null && page.serviceManager.selectedAction.result !== "pending"

                            Repeater {
                                model: [
                                    { action: "start", label: qsTr("Start") },
                                    { action: "stop", label: qsTr("Stop") },
                                    { action: "restart", label: qsTr("Restart") }
                                ]
                                Components.ActionButton {
                                    required property var modelData
                                    theme: page.theme
                                    uiScale: page.uiScale
                                    compact: true
                                    tone: modelData.action === "stop" ? "danger" : "neutral"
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

                        Components.ActionButton {
                            theme: page.theme
                            uiScale: page.uiScale
                            compact: true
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
