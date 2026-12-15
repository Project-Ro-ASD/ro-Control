pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style" as Style
import "../components" as Components

Item {
    id: page
    required property var theme
    property string currentView: "device"
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0
    property bool active: false
    property var oemCenter: null
    property var deviceManagement: null
    property var systemInfo: null

    readonly property var identity: (page.oemCenter && page.oemCenter.identity) ? page.oemCenter.identity : ({})
    readonly property var provider: (page.oemCenter && page.oemCenter.activeProvider) ? page.oemCenter.activeProvider : ({})
    readonly property var capabilities: (page.oemCenter && page.oemCenter.capabilities) ? page.oemCenter.capabilities : []
    readonly property var tools: (page.oemCenter && page.oemCenter.tools) ? page.oemCenter.tools : []
    readonly property var packageRecommendations: (page.oemCenter && page.oemCenter.packageRecommendations) ? page.oemCenter.packageRecommendations : []
    readonly property var roStoreBoundary: (page.oemCenter && page.oemCenter.roStoreBoundary) ? page.oemCenter.roStoreBoundary : ({})
    readonly property var performanceProfile: (page.oemCenter && page.oemCenter.performanceProfile) ? page.oemCenter.performanceProfile : ({})
    readonly property var batteryManagement: (page.oemCenter && page.oemCenter.batteryManagement) ? page.oemCenter.batteryManagement : ({})
    readonly property var keyboardBacklight: (page.oemCenter && page.oemCenter.keyboardBacklight) ? page.oemCenter.keyboardBacklight : ({})
    readonly property var cooling: (page.oemCenter && page.oemCenter.cooling) ? page.oemCenter.cooling : ({})
    readonly property var graphics: (page.oemCenter && page.oemCenter.graphics) ? page.oemCenter.graphics : ({})
    readonly property var lastActionResult: (page.oemCenter && page.oemCenter.lastActionResult) ? page.oemCenter.lastActionResult : ({})
    readonly property bool actionBusy: (page.oemCenter && page.oemCenter.actionBusy === true)
    readonly property bool hasActionFeedback: Boolean(page.actionBusy || (page.lastActionResult && page.lastActionResult.message && String(page.lastActionResult.message).length > 0))

    // Pending explicit user confirmation state
    property string pendingActionKind: ""
    property string pendingActionTitle: ""
    property string pendingActionDescription: ""
    property var pendingActionArg: null

    function statusLabel(status) {
        if (status === "supported" || status === "ready" || status === "compatible" || status === "installed" || status === "active" || status === "applied" || status === "launched")
            return qsTr("Supported");
        if (status === "read_only")
            return qsTr("Read-Only");
        if (status === "tool_handoff")
            return qsTr("Vendor Tool");
        if (status === "native_control")
            return qsTr("Controlled");
        if (status === "limited" || status === "degraded" || status === "launch_app_only")
            return qsTr("Limited");
        if (status === "mismatch" || status === "update_available")
            return qsTr("Version Mismatch");
        if (status === "unavailable" || status === "missing_driver" || status === "not_installed" || status === "inactive" || status === "not_integrated")
            return qsTr("Unavailable");
        if (status === "unsupported" || status === "incompatible_hardware" || status === "rejected" || status === "failed" || status === "verification_failed")
            return qsTr("Unsupported");
        return qsTr("Unknown");
    }

    function statusColor(status) {
        if (status === "supported" || status === "ready" || status === "compatible" || status === "active" || status === "applied" || status === "launched" || status === "native_control")
            return page.theme.success;
        if (status === "read_only" || status === "limited" || status === "degraded" || status === "tool_handoff" || status === "launch_app_only")
            return page.theme.accentA;
        if (status === "unavailable" || status === "missing_driver" || status === "incompatible_hardware" || status === "mismatch" || status === "rejected" || status === "failed" || status === "verification_failed")
            return page.theme.warning;
        return page.theme.textMuted;
    }

    function canControlPerformanceProfile() {
        return !page.actionBusy
               && page.performanceProfile
               && page.performanceProfile.canControl === true
               && ((page.oemCenter && typeof page.oemCenter.setPerformanceProfileAsync === "function")
                   || (page.deviceManagement !== null && page.deviceManagement !== undefined));
    }

    function canControlBatteryLimit() {
        return !page.actionBusy
               && page.batteryManagement
               && page.batteryManagement.batteryPresent === true
               && page.batteryManagement.canControlChargeLimit === true
               && page.oemCenter !== null
               && typeof page.oemCenter.setBatteryChargeLimitAsync === "function";
    }

    function canControlKeyboardBacklight() {
        return !page.actionBusy
               && page.keyboardBacklight
               && page.keyboardBacklight.canControl === true
               && page.keyboardBacklight.maxLevel > 0
               && page.oemCenter !== null
               && typeof page.oemCenter.setKeyboardBacklightLevelAsync === "function";
    }

    function findToolById(toolId) {
        if (!toolId || !page.tools)
            return null;
        for (let i = 0; i < page.tools.length; ++i) {
            if (page.tools[i].id === toolId)
                return page.tools[i];
        }
        return null;
    }

    function canLaunchToolId(toolId) {
        const tool = findToolById(toolId);
        return !page.actionBusy
               && tool !== null
               && tool.canLaunch === true
               && page.oemCenter !== null
               && typeof page.oemCenter.launchVendorTool === "function";
    }

    function keyboardLevels() {
        if (!page.keyboardBacklight || !page.keyboardBacklight.maxLevel || page.keyboardBacklight.maxLevel <= 0)
            return [];
        const maxLvl = Math.min(page.keyboardBacklight.maxLevel, 6);
        const list = [];
        for (let i = 0; i <= maxLvl; ++i)
            list.push(i);
        return list;
    }

    function requestConfirmation(kind, title, description, arg) {
        page.pendingActionKind = kind;
        page.pendingActionTitle = title;
        page.pendingActionDescription = description;
        page.pendingActionArg = arg;
        vendorActionConfirmDialog.open();
    }

    function executeConfirmedAction() {
        const kind = page.pendingActionKind;
        const arg = page.pendingActionArg;
        page.pendingActionKind = "";
        page.pendingActionArg = null;

        if (kind === "performance_profile") {
            if (page.oemCenter && typeof page.oemCenter.setPerformanceProfileAsync === "function") {
                page.oemCenter.setPerformanceProfileAsync(String(arg), true);
            } else if (page.deviceManagement) {
                page.deviceManagement.setPowerProfile(String(arg));
            }
        } else if (kind === "battery_limit") {
            if (page.oemCenter && typeof page.oemCenter.setBatteryChargeLimitAsync === "function") {
                page.oemCenter.setBatteryChargeLimitAsync(Number(arg), true);
            }
        } else if (kind === "keyboard_backlight") {
            if (page.oemCenter && typeof page.oemCenter.setKeyboardBacklightLevelAsync === "function") {
                page.oemCenter.setKeyboardBacklightLevelAsync(Number(arg), true);
            }
        } else if (kind === "launch_tool") {
            if (page.oemCenter && typeof page.oemCenter.launchVendorTool === "function") {
                page.oemCenter.launchVendorTool(String(arg), true);
            }
        } else if (kind === "ro_store_handoff") {
            if (page.oemCenter && typeof page.oemCenter.requestRoStorePackageHandoff === "function") {
                page.oemCenter.requestRoStorePackageHandoff(String(arg), true, true);
            }
        }
    }

    function displayValue(value, fallbackText) {
        if (value === undefined || value === null)
            return fallbackText;
        const text = String(value).trim();
        return text.length > 0 ? text : fallbackText;
    }

    component VendorAction: Components.ActionButton {
        theme: page.theme
        uiScale: page.uiScale
        compact: true
    }

    Components.ThemedDialog {
        theme: page.theme
        uiScale: page.uiScale
        id: vendorActionConfirmDialog
        objectName: "vendorActionConfirmDialog"
        modal: true
        width: Math.min(460, Math.max(280, page.width - 48))
        anchors.centerIn: Overlay.overlay
        title: page.pendingActionTitle
        standardButtons: Dialog.Ok | Dialog.Cancel

        onAccepted: page.executeConfirmedAction()
        onRejected: {
            page.pendingActionKind = "";
            page.pendingActionArg = null;
        }

        contentItem: Label {
            text: page.pendingActionDescription
            wrapMode: Text.WordWrap
            color: page.theme.text
        }
    }

    ScrollView {
        id: pageScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: pageScroll.availableWidth
            spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            Components.PageHeader {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Device Center")
            }

            Components.ViewSelector {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                currentView: page.currentView
                views: [
                    {id: "device", label: qsTr("Device and controls")},
                    {id: "capabilities", label: qsTr("Capabilities and tools")}
                ]
                onActivated: id => {
                    page.currentView = id;
                    pageScroll.contentItem.contentY = 0;
                }
            }

            // Device identity and provider status
            Rectangle {
                objectName: "vendorHeaderCard"
                Layout.fillWidth: true
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                implicitHeight: headerCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                ColumnLayout {
                    id: headerCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                objectName: "vendorPageTitle"
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: page.displayValue(page.provider.displayName, qsTr("Vendor Device Center"))
                                color: page.theme.text
                                font.pixelSize: Math.round(18 * page.uiScale)
                                font.weight: Font.DemiBold
                            }

                            Label {
                                objectName: "vendorModelSubtitle"
                                text: page.displayValue(page.identity.canonicalVendorName, qsTr("Generic Linux"))
                                      + " • " + page.displayValue(page.identity.productModel, qsTr("Unknown Model"))
                                      + " (" + page.displayValue(page.identity.deviceClass, qsTr("unknown")) + ")"
                                color: page.theme.textMuted
                                font.pixelSize: Math.round(12 * page.uiScale)
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }

                        Rectangle {
                            radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                            color: page.theme.card
                            border.width: 1
                            border.color: page.statusColor(page.provider.status)
                            implicitHeight: Math.round(28 * page.uiScale)
                            implicitWidth: providerStatusBadge.implicitWidth + Math.round(18 * page.uiScale)

                            Label {
                                id: providerStatusBadge
                                objectName: "providerStatusBadge"
                                anchors.centerIn: parent
                                text: page.statusLabel(page.provider.status)
                                color: page.statusColor(page.provider.status)
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.DemiBold
                            }
                        }

                        VendorAction {
                            objectName: "vendorRefreshButton"
                            text: (page.oemCenter && page.oemCenter.busy) ? qsTr("Refreshing…") : qsTr("Refresh")
                            enabled: page.oemCenter !== null && !page.oemCenter.busy && !page.actionBusy
                            Accessible.name: qsTr("Refresh vendor hardware detection")
                            onClicked: if (page.oemCenter) page.oemCenter.refreshAsync(true)
                        }
                    }

                    Label {
                        objectName: "providerStatusSummary"
                        text: page.displayValue(page.provider.statusSummary, qsTr("OEM hardware detection active."))
                        color: page.theme.textSoft
                        font.pixelSize: Math.round(12 * page.uiScale)
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    // Action progress / result banner
                    Rectangle {
                        objectName: "vendorActionFeedbackBanner"
                        visible: page.hasActionFeedback
                        Layout.fillWidth: true
                        radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                        color: page.theme.card
                        border.width: 1
                        border.color: page.actionBusy
                                      ? page.theme.accentA
                                      : (page.lastActionResult.success === true ? page.theme.success : page.theme.warning)
                        implicitHeight: feedbackLabel.implicitHeight + Math.round(Style.RoTokens.spaceSm * 2 * page.uiScale)

                        Label {
                            id: feedbackLabel
                            objectName: "vendorActionFeedbackLabel"
                            anchors.fill: parent
                            anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            text: page.actionBusy
                                  ? qsTr("Applying verified OEM action and reading back hardware state…")
                                  : page.displayValue(page.lastActionResult.message, "")
                                    + (page.lastActionResult.errorDetail ? (" — " + page.lastActionResult.errorDetail) : "")
                            color: page.actionBusy
                                   ? page.theme.text
                                   : (page.lastActionResult.success === true ? page.theme.success : page.theme.warning)
                            font.pixelSize: Math.round(11 * page.uiScale)
                            wrapMode: Text.WordWrap
                        }
                    }

                    Components.DisclosureButton {
                        id: identityDetails
                        theme: page.theme
                        caption: qsTr("Technical evidence")
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        visible: identityDetails.checked
                        columns: width > 680 * page.uiScale ? 2 : 1
                        columnSpacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        rowSpacing: Math.round(Style.RoTokens.spaceXs * page.uiScale)

                        Label {
                            text: qsTr("System Vendor: %1").arg(page.displayValue(page.identity.sysVendorNormalized, qsTr("Unknown")))
                            color: page.theme.text
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                        Label {
                            text: qsTr("Product Family: %1").arg(page.displayValue(page.identity.productFamily, qsTr("Unknown")))
                            color: page.theme.text
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                        Label {
                            text: qsTr("Motherboard: %1 %2").arg(page.displayValue(page.identity.boardVendorNormalized, qsTr("Unknown"))).arg(page.displayValue(page.identity.boardName, ""))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                        Label {
                            text: qsTr("BIOS/UEFI: %1 %2").arg(page.displayValue(page.identity.biosVendor, qsTr("Unknown"))).arg(page.displayValue(page.identity.biosVersion, ""))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                        Label {
                            text: qsTr("Kernel Driver: %1").arg(page.displayValue(page.provider.activeKernelDriver, qsTr("None loaded")))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                        Label {
                            text: qsTr("Detection: %1 (%2)").arg(page.displayValue(page.identity.detectionSource, qsTr("unknown"))).arg(page.displayValue(page.identity.detectionConfidence, qsTr("unverified")))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            // 2. Performance Profile & Battery Management Row
            RowLayout {
                visible: !page.active || page.currentView === "device"
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                Rectangle {
                    objectName: "vendorPerformanceCard"
                    Layout.fillWidth: true
                    radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                    color: page.theme.cardStrong
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: perfCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                    ColumnLayout {
                        id: perfCol
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            text: qsTr("Performance Profile")
                            color: page.theme.text
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Label {
                            objectName: "vendorCurrentProfileLabel"
                            text: qsTr("Current: %1 (%2)")
                                  .arg(page.displayValue(page.performanceProfile.currentProfile, qsTr("Unavailable")))
                                  .arg(page.statusLabel(page.performanceProfile.status))
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Math.round(Style.RoTokens.spaceXs * page.uiScale)
                            visible: page.performanceProfile.availableProfiles && page.performanceProfile.availableProfiles.length > 0

                            Repeater {
                                model: page.performanceProfile.availableProfiles ? page.performanceProfile.availableProfiles : []
                                delegate: VendorAction {
                                    required property string modelData
                                    text: modelData
                                    selected: modelData === page.performanceProfile.currentProfile
                                    enabled: page.canControlPerformanceProfile()
                                    Accessible.name: qsTr("Set performance profile %1").arg(modelData)
                                    onClicked: {
                                        if (page.canControlPerformanceProfile()) {
                                            page.requestConfirmation(
                                                "performance_profile",
                                                qsTr("Confirm Performance Profile"),
                                                qsTr("Switch platform performance profile to '%1'? The setting will be verified after applying.").arg(modelData),
                                                modelData
                                            );
                                        }
                                    }
                                }
                            }
                        }

                        Label {
                            text: page.displayValue(page.performanceProfile.reason, "")
                            visible: text.length > 0
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(11 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                Rectangle {
                    objectName: "vendorBatteryCard"
                    Layout.fillWidth: true
                    radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                    color: page.theme.cardStrong
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: batCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                    ColumnLayout {
                        id: batCol
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            text: qsTr("Battery Management")
                            color: page.theme.text
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Label {
                            objectName: "vendorBatteryChargeLimitLabel"
                            text: page.batteryManagement.chargeEndThreshold >= 0
                                  ? qsTr("Charge Limit: %1% (%2)").arg(page.batteryManagement.chargeEndThreshold).arg(page.statusLabel(page.batteryManagement.chargeLimitStatus))
                                  : qsTr("Charge Limit: %1").arg(page.statusLabel(page.batteryManagement.chargeLimitStatus))
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Math.round(Style.RoTokens.spaceXs * page.uiScale)
                            visible: page.batteryManagement.batteryPresent === true && page.batteryManagement.chargeLimitStatus !== "unsupported"

                            Repeater {
                                model: [60, 80, 100]
                                delegate: VendorAction {
                                    required property int modelData
                                    objectName: "batteryLimitButton_" + modelData
                                    text: modelData + "%"
                                    selected: page.batteryManagement.chargeEndThreshold === modelData
                                    enabled: page.canControlBatteryLimit()
                                    Accessible.name: qsTr("Set battery charge limit to %1 percent").arg(modelData)
                                    onClicked: {
                                        if (page.canControlBatteryLimit()) {
                                            page.requestConfirmation(
                                                "battery_limit",
                                                qsTr("Confirm Battery Charge Limit"),
                                                qsTr("Set charge threshold on %1 to %2%? The value will be verified after applying.")
                                                    .arg(page.displayValue(page.batteryManagement.batteryName, "BAT0"))
                                                    .arg(modelData),
                                                modelData
                                            );
                                        }
                                    }
                                }
                            }
                        }

                        Label {
                            text: page.batteryManagement.protectionMode && page.batteryManagement.protectionMode.length > 0
                                  ? qsTr("Protection: %1").arg(page.batteryManagement.protectionMode)
                                  : qsTr("Protection: %1").arg(page.statusLabel(page.batteryManagement.protectionStatus))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Label {
                            text: page.displayValue(page.batteryManagement.reason, qsTr("Read-only kernel telemetry."))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(11 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            // 3. Keyboard Backlight & Cooling/Graphics Row
            RowLayout {
                visible: !page.active || page.currentView === "device"
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                Rectangle {
                    objectName: "vendorKeyboardCard"
                    Layout.fillWidth: true
                    radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                    color: page.theme.cardStrong
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: kbdCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                    ColumnLayout {
                        id: kbdCol
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            text: qsTr("Keyboard Backlight")
                            color: page.theme.text
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Label {
                            objectName: "vendorKeyboardBacklightLabel"
                            text: page.keyboardBacklight.maxLevel > 0
                                  ? qsTr("Level: %1 / %2 (%3)")
                                        .arg(page.keyboardBacklight.currentLevel >= 0 ? page.keyboardBacklight.currentLevel : 0)
                                        .arg(page.keyboardBacklight.maxLevel)
                                        .arg(page.statusLabel(page.keyboardBacklight.status))
                                  : qsTr("Status: %1").arg(page.statusLabel(page.keyboardBacklight.status))
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Math.round(Style.RoTokens.spaceXs * page.uiScale)
                            visible: page.keyboardLevels().length > 0

                            Repeater {
                                model: page.keyboardLevels()
                                delegate: VendorAction {
                                    required property int modelData
                                    objectName: "kbdLevelButton_" + modelData
                                    text: modelData === 0 ? qsTr("Off") : String(modelData)
                                    selected: page.keyboardBacklight.currentLevel === modelData
                                    enabled: page.canControlKeyboardBacklight()
                                    Accessible.name: qsTr("Set keyboard backlight level %1").arg(modelData)
                                    onClicked: {
                                        if (page.canControlKeyboardBacklight()) {
                                            page.requestConfirmation(
                                                "keyboard_backlight",
                                                qsTr("Confirm Keyboard Backlight"),
                                                qsTr("Set keyboard backlight level on %1 to %2?")
                                                    .arg(page.displayValue(page.keyboardBacklight.deviceId, "kbd_backlight"))
                                                    .arg(modelData),
                                                modelData
                                            );
                                        }
                                    }
                                }
                            }
                        }

                        Label {
                            text: page.displayValue(page.keyboardBacklight.reason, "")
                            visible: text.length > 0
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(11 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                Rectangle {
                    objectName: "vendorCoolingCard"
                    Layout.fillWidth: true
                    radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                    color: page.theme.cardStrong
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: coolingCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                    ColumnLayout {
                        id: coolingCol
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            text: qsTr("Cooling & Thermals")
                            color: page.theme.text
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Label {
                            text: qsTr("OEM Fan Profile: %1 (%2)")
                                  .arg(page.displayValue(page.cooling.currentFanProfile, qsTr("Unavailable")))
                                  .arg(page.statusLabel(page.cooling.fanProfileStatus))
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Label {
                            text: qsTr("Temperature Sensors: %1").arg(page.displayValue(page.cooling.sensorSummary, qsTr("Unavailable")))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        VendorAction {
                            objectName: "coolingToolHandoffButton"
                            visible: page.cooling.recommendedToolId && String(page.cooling.recommendedToolId).length > 0
                            enabled: page.canLaunchToolId(page.cooling.recommendedToolId)
                            text: qsTr("Open %1 for Fan Profiles").arg(page.displayValue(page.cooling.recommendedToolId, ""))
                            onClicked: {
                                page.requestConfirmation(
                                    "launch_tool",
                                    qsTr("Open Vendor Application"),
                                    qsTr("Launch verified vendor application '%1' to manage fan profiles?").arg(page.cooling.recommendedToolId),
                                    page.cooling.recommendedToolId
                                );
                            }
                        }

                        Label {
                            text: page.displayValue(page.cooling.fanControllerBoundaryNote, "")
                            visible: text.length > 0
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(11 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            // 4. Graphics Configuration Card
            Rectangle {
                objectName: "vendorGraphicsCard"
                visible: !page.active || page.currentView === "device"
                Layout.fillWidth: true
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                implicitHeight: gfxCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                ColumnLayout {
                    id: gfxCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Graphics & MUX Configuration")
                            color: page.theme.text
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                        }
                        VendorAction {
                            objectName: "graphicsToolHandoffButton"
                            visible: page.graphics.recommendedToolId && String(page.graphics.recommendedToolId).length > 0
                            enabled: page.canLaunchToolId(page.graphics.recommendedToolId)
                            text: qsTr("Open %1").arg(page.displayValue(page.graphics.recommendedToolId, ""))
                            onClicked: {
                                page.requestConfirmation(
                                    "launch_tool",
                                    qsTr("Open Vendor Graphics Tool"),
                                    qsTr("Launch verified vendor application '%1' for hybrid graphics or MUX settings?").arg(page.graphics.recommendedToolId),
                                    page.graphics.recommendedToolId
                                );
                            }
                        }
                    }

                    Label {
                        text: qsTr("Topology: %1 • Session: %2 • MUX/Offload: %3")
                              .arg(page.displayValue(page.graphics.topology, qsTr("Unknown")))
                              .arg(page.displayValue(page.graphics.sessionType, qsTr("unknown")))
                              .arg(page.displayValue(page.graphics.muxMode, page.statusLabel(page.graphics.muxStatus)))
                        color: page.theme.textSoft
                        font.pixelSize: Math.round(12 * page.uiScale)
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Label {
                        text: page.displayValue(page.graphics.controlBoundaryNote, "")
                        visible: text.length > 0
                        color: page.theme.textMuted
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }

            // 5. Hardware Capabilities Card
            Rectangle {
                objectName: "vendorCapabilitiesCard"
                visible: !page.active || page.currentView === "capabilities"
                Layout.fillWidth: true
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                implicitHeight: capCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                ColumnLayout {
                    id: capCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    Label {
                        text: qsTr("Detected Hardware Capabilities")
                        color: page.theme.text
                        font.pixelSize: Math.round(14 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.capabilities
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                            color: page.theme.card
                            border.width: 1
                            border.color: page.theme.border
                            implicitHeight: capRowCol.implicitHeight + Math.round(Style.RoTokens.spaceSm * 2 * page.uiScale)

                            ColumnLayout {
                                id: capRowCol
                                anchors.fill: parent
                                anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                spacing: 2

                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: width >= 400 * page.uiScale ? 3 : 1
                                    columnSpacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                    rowSpacing: Style.RoTokens.spaceXs

                                    Label {
                                        wrapMode: Text.Wrap
                                        text: page.displayValue(modelData.label, modelData.id)
                                        color: page.theme.text
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WrapAnywhere
                                        text: page.displayValue(modelData.currentValue, "")
                                        visible: text.length > 0
                                        color: page.theme.textSoft
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                        readonly property string capabilityState: ["unsupported", "unavailable", "missing_driver",
                                            "incompatible_hardware"].includes(modelData.status)
                                            ? modelData.status : modelData.controlMode || modelData.status
                                        text: page.statusLabel(capabilityState)
                                        color: page.statusColor(capabilityState)
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }
                                }

                                Label {
                                    text: page.displayValue(modelData.reason, modelData.source ? qsTr("Source: %1").arg(modelData.source) : "")
                                    visible: text.length > 0
                                    color: page.theme.textMuted
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }
            }

            // 6. Community Tools Card
            Rectangle {
                objectName: "vendorToolsCard"
                    visible: !page.active || page.currentView === "capabilities"
                Layout.fillWidth: true
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                implicitHeight: toolsCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                ColumnLayout {
                    id: toolsCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    Label {
                        text: qsTr("Linux Community Tools & Integrations")
                        color: page.theme.text
                        font.pixelSize: Math.round(14 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.tools
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                            color: page.theme.card
                            border.width: 1
                            border.color: page.theme.border
                            implicitHeight: toolRowCol.implicitHeight + Math.round(Style.RoTokens.spaceSm * 2 * page.uiScale)

                            ColumnLayout {
                                id: toolRowCol
                                anchors.fill: parent
                                anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                    Label {
                                        text: page.displayValue(modelData.displayName, modelData.id)
                                        color: page.theme.text
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: modelData.installStatus === "installed"
                                              ? qsTr("Installed (%1)").arg(page.displayValue(modelData.version, qsTr("unknown")))
                                              : qsTr("Not installed")
                                        color: page.theme.textSoft
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                    }

                                    Label {
                                        text: modelData.versionMismatch === true
                                              ? qsTr("Version Mismatch")
                                              : page.statusLabel(modelData.compatibilityStatus)
                                        color: modelData.versionMismatch === true
                                               ? page.theme.warning
                                               : page.statusColor(modelData.compatibilityStatus)
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }

                                    VendorAction {
                                        objectName: "launchToolButton_" + modelData.id
                                        visible: modelData.canLaunch === true
                                        enabled: !page.actionBusy && modelData.canLaunch === true
                                        text: qsTr("Open App")
                                        Accessible.name: qsTr("Open %1").arg(page.displayValue(modelData.displayName, modelData.id))
                                        onClicked: {
                                            page.requestConfirmation(
                                                "launch_tool",
                                                qsTr("Open Vendor Application"),
                                                qsTr("Launch verified vendor application '%1'?").arg(page.displayValue(modelData.displayName, modelData.id)),
                                                modelData.id
                                            );
                                        }
                                    }
                                }

                                Label {
                                    text: qsTr("Service: %1 • %2")
                                          .arg(page.displayValue(modelData.serviceStatus, qsTr("unknown")))
                                          .arg(page.displayValue(modelData.compatibilityReason, ""))
                                    color: page.theme.textMuted
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Label {
                                    visible: Boolean(modelData.sessionAvailabilityReason && String(modelData.sessionAvailabilityReason).length > 0)
                                    text: qsTr("Session: %1").arg(page.displayValue(modelData.sessionAvailabilityReason, ""))
                                    color: page.theme.textMuted
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }

                    Label {
                        visible: page.provider.missingDependencies && page.provider.missingDependencies.length > 0
                        text: qsTr("Missing dependencies: %1").arg(page.provider.missingDependencies ? page.provider.missingDependencies.join(", ") : "")
                        color: page.theme.warning
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }

            // 7. Package & RO-Store Recommendations Card
            Rectangle {
                objectName: "vendorPackagesCard"
                visible: !page.active || page.currentView === "capabilities"
                Layout.fillWidth: true
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                implicitHeight: pkgCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                ColumnLayout {
                    id: pkgCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    Label {
                        text: qsTr("Package & RO-Repo Recommendations")
                        color: page.theme.text
                        font.pixelSize: Math.round(14 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.packageRecommendations
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                            color: page.theme.card
                            border.width: 1
                            border.color: page.theme.border
                            implicitHeight: pkgRowCol.implicitHeight + Math.round(Style.RoTokens.spaceSm * 2 * page.uiScale)

                            ColumnLayout {
                                id: pkgRowCol
                                anchors.fill: parent
                                anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                    Label {
                                        text: qsTr("%1 (Package: %2)")
                                              .arg(page.displayValue(modelData.toolId, qsTr("unknown")))
                                              .arg(page.displayValue(modelData.packageId, qsTr("unknown")))
                                        color: page.theme.text
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }

                                    VendorAction {
                                        objectName: "roStoreHandoffButton_" + modelData.toolId
                                        text: page.roStoreBoundary.status === "package_handoff_supported" && modelData.canOpenPackage === true
                                              ? qsTr("View in Ro-Store") : qsTr("Open Ro-Store")
                                        enabled: !page.actionBusy
                                                 && modelData.packageIdValid === true
                                                 && page.roStoreBoundary
                                                 && page.roStoreBoundary.available === true
                                        Accessible.name: qsTr("Open Ro-Store for package %1").arg(page.displayValue(modelData.packageId, ""))
                                        onClicked: {
                                            page.requestConfirmation(
                                                "ro_store_handoff",
                                                qsTr("Open Ro-Store"),
                                                qsTr("Open Ro-Store to review package '%1'? Installation always requires your approval inside Ro-Store.").arg(modelData.packageId),
                                                modelData.packageId
                                            );
                                        }
                                    }
                                }

                                Label {
                                    text: qsTr("Repo: %1 • RO-Repo: %2 • License: %3")
                                          .arg(page.displayValue(modelData.distroRepoAvailability, qsTr("unknown")))
                                          .arg(modelData.roRepoRequired === true ? qsTr("Packaging required") : qsTr("See source"))
                                          .arg(page.displayValue(modelData.license, qsTr("unknown")))
                                    color: page.theme.textMuted
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: page.displayValue(modelData.reason, "")
                                    visible: text.length > 0
                                    color: page.theme.textMuted
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: page.displayValue(modelData.handoffReason, "")
                                    visible: text.length > 0
                                    color: page.theme.textMuted
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }

                    Label {
                        objectName: "vendorRoStoreNote"
                        text: page.roStoreBoundary && page.roStoreBoundary.reason
                              ? qsTr("RO Store handoff (%1): %2").arg(page.displayValue(page.roStoreBoundary.status, "not_integrated")).arg(page.roStoreBoundary.reason)
                              : qsTr("RO Store package handoff is not yet integrated; tools are never installed automatically.")
                        color: page.theme.textMuted
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
}
