import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components
import "../style/StatusText.js" as Status

Item {
    id: page
    objectName: "coolingPage"
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }
    required property var systemInfo
    required property var cpuMonitor
    required property var gpuMonitor
    required property var fanController

    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0
    property bool windowVisible: true
    property var history: null
    readonly property bool presenting: visible && windowVisible
    property var controlClient: null
    readonly property bool policyVerified: fanController?.serviceAvailable === true
        && fanController.sampleAvailable === true && !!fanController.appliedMode
    readonly property bool canChangePolicy: policyVerified && fanController.controlSupported
        && !fanController.requestInFlight && !fanController.safetyOverrideActive
    property bool refreshAnimating: false
    property var fanSpeedHistory: []
    property var fanRpmHistory: []
    property var perFanHistories: ({})
    property var orderedFans: []
    readonly property real gpuTemperature: gpuMonitor?.metrics?.meta?.valid
        ? gpuMonitor.metrics.temperatureC ?? NaN : NaN
    readonly property bool hasDetectedFans: orderedFans.length > 0 || (fanController?.systemFans?.length ?? 0) > 0
    readonly property bool hasControllableFan: {
        for (var i = 0; i < orderedFans.length; ++i) {
            if (orderedFans[i].controllable)
                return true;
        }
        return false;
    }
    readonly property bool supportsBatteryFanSync: hasControllableFan
                                                   && (systemInfo?.onBattery || systemInfo?.deviceType === "Laptop")

    readonly property color bgColor: theme.card
    readonly property color cardColor: theme.cardStrong
    readonly property color borderColor: theme && theme.border ? theme.border : (page.darkMode ? theme.border : theme.textMuted)
    readonly property color textColor: theme.text
    readonly property color softTextColor: theme && theme.textSoft ? theme.textSoft : (theme.textMuted)
    readonly property color accentColor: theme.accentA
    readonly property color infoBg: theme.infoBg
    readonly property color warningBg: theme.warningBg
    readonly property color warningText: theme.warning
    readonly property color successBg: theme.successBg
    readonly property color successText: theme.success

    function syncOrderedFans() {
        if (!page.fanController)
            return;
        var raw = page.fanController.systemFans || [];
        if (raw.length === 0) {
            page.orderedFans = [];
            return;
        }
        var result = raw.slice();
        result.sort(function(a, b) {
            function priority(fan) {
                if (fan.type === "CPU") return 0;
                if (fan.type === "GPU") return 1;
                return 2;
            }
            return priority(a) - priority(b);
        });
        page.orderedFans = result;
    }

    onPresentingChanged: {
        if (presenting) {
            syncOrderedFans();
            pushFanHistory();
        }
    }

    function pushFanHistory() {
        if (!page.presenting)
            return;
        const spd = page.policyVerified ? page.fanController.currentFanSpeedPercent : NaN;
        const rpm = page.policyVerified ? page.fanController.currentRpm : NaN;

        var spdArr = page.fanSpeedHistory.slice();
        spdArr.push(spd);
        if (spdArr.length > 30) spdArr.shift();
        page.fanSpeedHistory = spdArr;

        var rpmArr = page.fanRpmHistory.slice();
        rpmArr.push(rpm);
        if (rpmArr.length > 30) rpmArr.shift();
        page.fanRpmHistory = rpmArr;

        if (page.fanController && page.fanController.systemFans) {
            var map = Object.assign({}, page.perFanHistories);
            var fans = page.fanController.systemFans;
            for (var i = 0; i < fans.length; ++i) {
                var fId = fans[i].id;
                var fSpd = fans[i].speedAvailable === true ? (fans[i].speedPercent ?? NaN) : NaN;
                var fArr = map[fId] ? map[fId].slice() : [];
                fArr.push(fSpd);
                if (fArr.length > 30) fArr.shift();
                map[fId] = fArr;
            }
            page.perFanHistories = map;
        }
    }

    Connections {
        target: page.fanController
        enabled: page.presenting
        function onSystemFansChanged() {
            if (page.visible) {
                page.syncOrderedFans();
            }
        }

    }

    function modeTitle(mode) {
        switch (mode) {
        case "silent": return qsTr("Silent");
        case "balanced": return qsTr("Balanced");
        case "performance": return qsTr("Performance");
        case "manual": return qsTr("Manual");
        case "custom": return qsTr("Custom");
        case "auto":
        default: return qsTr("Auto");
        }
    }

    function modeDescription(mode) {
        switch (mode) {
        case "silent":
            return qsTr("Acoustic priority profile. Keeps fans quiet and delays ramp-up for quiet operation.");
        case "balanced":
            return qsTr("Optimized profile dynamically balancing thermal dissipation and acoustic comfort.");
        case "performance":
            return qsTr("Aggressive cooling profile providing maximum sustained airflow for heavy workloads.");
        case "manual":
            return qsTr("Fixed fan speed percentage defined directly by the user slider.");
        case "custom":
            return qsTr("Custom temperature-to-speed curve with hysteresis and response smoothing.");
        case "auto":
        default:
            return qsTr("Default automatic profile managed natively by hardware VBIOS and kernel drivers.");
        }
    }

    function refreshAll() {
        if (page.refreshAnimating)
            return;
        page.refreshAnimating = true;
        if (page.fanController) {
            page.fanController.start();
            page.fanController.refresh();
        }
        if (page.gpuMonitor)
            page.gpuMonitor.refresh();
        if (page.cpuMonitor)
            page.cpuMonitor.refresh();
        refreshPulse.restart();
    }

    Timer {
        id: refreshPulse
        interval: 400
        repeat: false
        onTriggered: page.refreshAnimating = false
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
                title: qsTr("Cooling and Thermals")
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Thermal monitoring")

                Components.InfoRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("CPU temperature")
                    value: page.cpuMonitor?.metrics?.temperatureMeta?.valid
                        ? qsTr("%1 °C").arg(page.cpuMonitor.metrics.temperatureC) : qsTr("No valid temperature sample")
                }
                Components.InfoRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("GPU temperature")
                    value: Number.isFinite(page.gpuTemperature)
                        ? qsTr("%1 °C").arg(page.gpuTemperature) : qsTr("No valid temperature sample")
                }
                Components.InfoRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("Fan control target")
                    value: page.policyVerified && page.fanController.controlSupported
                        ? page.fanController.primaryDeviceId : qsTr("No verified control target")
                }
                Components.EmptyState {
                    Layout.fillWidth: true
                    theme: page.theme
                    visible: page.policyVerified && (!page.fanController.sampleAvailable || !page.hasDetectedFans)
                    text: !page.fanController?.sampleAvailable ? qsTr("Waiting for a valid fan controller sample.")
                        : qsTr("No supported fan channels were detected.")
                }
                Components.DisclosureButton {
                    id: thermalHistory
                    theme: page.theme
                    caption: qsTr("Thermal history")
                    visible: !!page.history
                }
                Components.TelemetryChart {
                    Layout.fillWidth: true
                    visible: thermalHistory.visible && thermalHistory.checked
                    theme: page.theme
                    uiScale: page.uiScale
                    title: qsTr("Temperature history")
                    plotHeight: 140
                    buffer: page.history
                    active: visible && page.presenting
                    ceiling: 120
                    unit: "°C"
                    series: [{key: "cpuTemp", label: qsTr("CPU"), tint: page.theme.cpu},
                             {key: "gpuTemp", label: qsTr("GPU"), tint: page.theme.gpu}]
                }
            }

            // Section 1: Detected System Fans Grid
            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: fansSectionLayout.implicitHeight + Math.round(24 * page.uiScale)

                ColumnLayout {
                    id: fansSectionLayout
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            Layout.fillWidth: true
                            text: page.hasDetectedFans ? qsTr("Cooling Channels (%1)").arg(page.orderedFans.length) : qsTr("Cooling Channels")
                            color: page.textColor
                            font.pixelSize: Math.round(15 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Components.ActionButton {
                            theme: page.theme
                            uiScale: page.uiScale
                            compact: true
                            tone: "primary"
                            id: rescanBtn
                            visible: true
                            text: qsTr("Fan Setup Wizard")


                            onClicked: {
                                fanRescanPopup.openWizard();
                            }
                        }

                        Components.RefreshToolButton {
                            visible: true
                            busy: page.refreshAnimating
                            theme: page.theme
                            darkMode: page.darkMode
                            uiScale: page.uiScale
                            tooltip: qsTr("Refresh fan telemetry")
                            enabled: !page.refreshAnimating
                            onClicked: page.refreshAll()
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        // Match the Monitor summary-card breakpoints: CPU first,
                        // GPU second, then the remaining discovered channels.
                        columns: width > 900 ? 3 : (width > 560 ? 2 : 1)
                        columnSpacing: Math.round(10 * page.uiScale)
                        rowSpacing: Math.round(10 * page.uiScale)

                        Repeater {
                            model: page.orderedFans.length > 0 ? page.orderedFans : (page.fanController ? page.fanController.systemFans : [])

                            delegate: Rectangle {
                                id: fanCard
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                implicitHeight: Math.round(152 * page.uiScale)
                                radius: Style.RoTokens.radiusMd
                                readonly property bool selected: page.fanController?.selectedFanIndex === index
                                // The service only has a GPU temperature for a fan that it controls.
                                readonly property real temperature: modelData.temperatureC > 0 ? modelData.temperatureC
                                    : modelData.type === "GPU" ? page.gpuTemperature : NaN
                                color: selected || fanCardAction.hovered
                                    ? (page.darkMode ? theme.hover : theme.accentC) : page.bgColor
                                border.width: selected || fanCardAction.visualFocus ? 2 : 1
                                border.color: selected || fanCardAction.visualFocus ? page.accentColor : page.borderColor

                                AbstractButton {
                                    id: fanCardAction
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    activeFocusOnTab: true
                                    Accessible.name: (fanCard.modelData.name || qsTr("Fan Device")) + " — " + qsTr("Open fan settings")
                                    Accessible.selected: fanCard.selected
                                    onClicked: {
                                        if (page.fanController)
                                            page.fanController.selectFan(fanCard.index);
                                        fanSettingsPopup.openForFan(fanCard.modelData);
                                    }
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Style.RoTokens.spaceSm

                                        Rectangle {
                                            implicitWidth: Math.round(54 * page.uiScale)
                                            implicitHeight: Math.round(24 * page.uiScale)
                                            radius: Style.RoTokens.radiusSm
                                            color: page.darkMode ? theme.hover : theme.cardStrong

                                            Row {
                                                anchors.centerIn: parent
                                                spacing: Math.round(5 * page.uiScale)

                                                Label {
                                                    text: fanCard.modelData.type === "CPU" ? "▦"
                                                          : (fanCard.modelData.type === "GPU" ? "▰" : "✣")
                                                    color: page.accentColor
                                                    font.pixelSize: Math.round(13 * page.uiScale)
                                                    font.weight: Font.Bold
                                                }

                                                Label {
                                                    text: fanCard.modelData.type || "SYS"
                                                    color: page.textColor
                                                    font.pixelSize: Math.round(11 * page.uiScale)
                                                    font.weight: Font.Bold
                                                }
                                            }
                                        }

                                        Label {
                                            text: fanCard.modelData.name || qsTr("Fan Device")
                                            textFormat: Text.PlainText
                                            color: page.textColor
                                            font.pixelSize: Math.round(14 * page.uiScale)
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        ToolButton {
                                            id: fanSettingsButton
                                            text: "⚙"
                                            implicitWidth: Math.round(28 * page.uiScale)
                                            implicitHeight: Math.round(28 * page.uiScale)
                                            hoverEnabled: true
                                            background: Rectangle {
                                                radius: width / 2
                                                color: fanSettingsButton.down ? theme.pressed
                                                    : fanSettingsButton.hovered ? theme.hover : "transparent"
                                                border.width: fanSettingsButton.visualFocus ? 2 : 0
                                                border.color: page.accentColor
                                            }
                                            contentItem: Label {
                                                text: fanSettingsButton.text
                                                color: fanSettingsButton.hovered ? page.accentColor : page.softTextColor
                                                font.pixelSize: Math.round(15 * page.uiScale)
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            Accessible.name: qsTr("Open fan settings")
                                            ToolTip.visible: hovered
                                            ToolTip.text: Accessible.name
                                            onClicked: fanCardAction.clicked()
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                                        // Speed Metric
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2

                                            Label {
                                                text: qsTr("SPEED")
                                                color: page.softTextColor
                                                font.pixelSize: Math.round(11 * page.uiScale)
                                                font.weight: Font.DemiBold
                                            }

                                            Label {
                                                text: fanCard.modelData.speedAvailable === true && Number.isFinite(fanCard.modelData.speedPercent)
                                                      ? Status.percent(fanCard.modelData.speedPercent, 0)
                                                      : qsTr("--")
                                                color: page.textColor
                                                font.pixelSize: Math.round(18 * page.uiScale)
                                                font.weight: Font.Bold
                                            }
                                        }

                                        // Vertical divider
                                        Rectangle {
                                            implicitWidth: 1
                                             implicitHeight: Math.round(28 * page.uiScale)
                                            color: page.borderColor
                                            opacity: 0.6
                                        }

                                        // RPM Metric
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2

                                            Label {
                                                text: qsTr("RPM")
                                                color: page.softTextColor
                                                font.pixelSize: Math.round(11 * page.uiScale)
                                                font.weight: Font.DemiBold
                                            }

                                            Label {
                                                text: {
                                                    const rpm = fanCard.modelData.rpm;
                                                    return Number.isFinite(rpm) && rpm >= 0
                                                        ? qsTr("%1 RPM").arg(rpm.toLocaleString(Qt.locale(), "f", 0))
                                                        : qsTr("Unavailable");
                                                }
                                                color: page.textColor
                                                font.pixelSize: Math.round(18 * page.uiScale)
                                                font.weight: Font.Bold
                                                elide: Text.ElideRight
                                            }
                                        }

                                        // Vertical divider
                                        Rectangle {
                                            implicitWidth: 1
                                            implicitHeight: Math.round(28 * page.uiScale)
                                            color: page.borderColor
                                            opacity: 0.6
                                        }

                                        // Temperature Metric
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2

                                            Label {
                                                text: qsTr("TEMPERATURE")
                                                color: page.softTextColor
                                                font.pixelSize: Math.round(11 * page.uiScale)
                                                font.weight: Font.DemiBold
                                            }

                                            Label {
                                                text: Number.isFinite(fanCard.temperature) ? (fanCard.temperature + " °C") : qsTr("--")
                                                color: fanCard.temperature > 80 ? page.warningText : page.textColor
                                                font.pixelSize: Math.round(18 * page.uiScale)
                                                font.weight: Font.Bold
                                                elide: Text.ElideRight
                                            }
                                        }
                                    }

                                    // Real-time sparkline telemetry (per-fan live stream)
                                    Components.TelemetrySparkline {
                            theme: page.theme
                                        active: page.visible
                                        visible: page.visible
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: Math.round(28 * page.uiScale)
                                        values: (page.perFanHistories && fanCard.modelData && page.perFanHistories[fanCard.modelData.id])
                                                ? page.perFanHistories[fanCard.modelData.id]
                                                : []
                                        lineColor: (page.fanController && page.fanController.selectedFanIndex === fanCard.index)
                                                   ? page.accentColor
                                                   : (theme.accentA)
                                    }

                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        visible: page.hasDetectedFans && page.orderedFans.length === 1
                        implicitHeight: singleChannelInfo.implicitHeight + Math.round(20 * page.uiScale)
                        radius: Style.RoTokens.radiusSm
                        color: page.infoBg
                        border.width: 1
                        border.color: page.borderColor

                        Label {
                            id: singleChannelInfo
                            anchors.fill: parent
                            anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                            text: qsTr("Only one RPM channel is exposed by Linux. CPU and chassis fans will appear automatically when the motherboard firmware or kernel sensor driver publishes their RPM telemetry.")
                            color: page.softTextColor
                            wrapMode: Text.WordWrap
                            font.pixelSize: Math.round(11 * page.uiScale)
                        }
                    }
                }
            }

            // Section 2: Fan Control & Profile Settings Section
            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: profileSectionLayout.implicitHeight + Math.round(28 * page.uiScale)

                ColumnLayout {
                    id: profileSectionLayout
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceLg * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            wrapMode: Text.Wrap
                            text: qsTr("Optimization Profiles & Control")
                            color: page.textColor
                            font.pixelSize: Math.round(16 * page.uiScale)
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            visible: page.policyVerified || page.fanController?.safetyOverrideActive === true
                            implicitWidth: statusBadgeText.implicitWidth + 18
                            implicitHeight: Math.round(28 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: (page.fanController && !page.fanController.serviceAvailable)
                                   ? page.warningBg
                                   : (page.fanController && page.fanController.safetyOverrideActive
                                      ? page.warningBg
                                      : (page.fanController && page.fanController.controlSupported ? page.successBg : page.infoBg))
                            border.width: 1
                            border.color: (page.fanController && (!page.fanController.serviceAvailable || page.fanController.safetyOverrideActive))
                                          ? page.warningText
                                          : (page.fanController && page.fanController.controlSupported ? page.successText : (page.darkMode ? theme.border : theme.accentA))

                            Label {
                                id: statusBadgeText
                                anchors.centerIn: parent
                                text: {
                                    if (page.fanController?.safetyOverrideActive)
                                        return qsTr("THERMAL OVERRIDE (100%)");
                                    if (page.fanController?.requestInFlight)
                                        return qsTr("APPLYING...");
                                    if (page.policyVerified && page.fanController.controlSupported)
                                        return qsTr("Active profile: %1").arg(page.modeTitle(page.fanController.appliedMode));
                                    return qsTr("Profile not verified");
                                }
                                color: (page.fanController && (!page.fanController.serviceAvailable || page.fanController.safetyOverrideActive))
                                       ? page.warningText
                                       : (page.fanController && page.fanController.controlSupported ? page.successText : page.accentColor)
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.DemiBold
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        visible: page.fanController && (!page.fanController.serviceAvailable
                                                        || page.fanController.safetyOverrideActive
                                                        || (page.fanController.lastOperationCode !== "" && page.fanController.lastOperationCode !== "ok"))
                        implicitHeight: serviceStatusLabel.implicitHeight + Math.round(18 * page.uiScale)
                        radius: Style.RoTokens.radiusSm
                        color: page.warningBg
                        border.width: 1
                        border.color: page.warningText

                        Label {
                            id: serviceStatusLabel
                            anchors.fill: parent
                            anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            color: page.warningText
                            wrapMode: Text.WordWrap
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: {
                                if (!page.fanController)
                                    return "";
                                if (page.fanController.safetyOverrideActive)
                                    return qsTr("Thermal safety override is active (%1 °C >= %2 °C). Fan speed is locked at 100% until temperature recovers.")
                                           .arg(page.fanController.gpuTemperatureC)
                                           .arg(page.fanController.thermalThresholdC);
                                if (!page.fanController.serviceAvailable)
                                    return qsTr("Fan policy controls require a Control1 connection. Temperature monitoring remains available where sensors are detected.");
                                if (page.fanController.lastOperationCode === "unauthorized")
                                    return qsTr("Authorization denied: %1").arg(page.fanController.statusMessage);
                                return page.fanController.statusMessage;
                            }
                        }
                    }

                    Components.ControlServiceStatus {
                        Layout.fillWidth: true
                        visible: !!page.controlClient && !page.fanController?.serviceAvailable
                        theme: page.theme
                        uiScale: page.uiScale
                        client: page.controlClient
                    }

                    // Profile Selector Buttons
                    GridLayout {
                        Layout.fillWidth: true
                        columns: width >= 880 * page.uiScale ? 6 : width >= 490 * page.uiScale ? 3
                                 : width >= 320 * page.uiScale ? 2 : 1
                        uniformCellWidths: true
                        uniformCellHeights: true
                        columnSpacing: Math.round(10 * page.uiScale)
                        rowSpacing: Math.round(10 * page.uiScale)

                        Repeater {
                            model: [
                                { mode: "auto", icon: "configure", label: qsTr("Auto"), desc: qsTr("Hardware dynamic") },
                                { mode: "silent", icon: "weather-windy", label: qsTr("Silent"), desc: qsTr("Acoustic priority") },
                                { mode: "balanced", icon: "preferences-system", label: qsTr("Balanced"), desc: qsTr("Optimized blend") },
                                { mode: "performance", icon: "office-chart-line", label: qsTr("Performance"), desc: qsTr("Maximum airflow") },
                                { mode: "manual", icon: "system-run", label: qsTr("Manual"), desc: qsTr("Locked speed") },
                                { mode: "custom", icon: "applications-science", label: qsTr("Custom"), desc: qsTr("User curve") }
                            ]

                            delegate: AbstractButton {
                                id: modeBtn
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: Math.max(Math.round(52 * page.uiScale),
                                                         contentItem.implicitHeight + topPadding + bottomPadding)
                                padding: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                hoverEnabled: true

                                readonly property bool isCurrent: page.policyVerified && page.fanController.controlSupported
                                    && page.fanController.appliedMode === modeBtn.modelData.mode
                                Accessible.name: modelData.label
                                Accessible.description: modelData.desc
                                opacity: enabled || isCurrent ? 1 : 0.72
                                Accessible.selected: isCurrent
                                enabled: page.canChangePolicy
                                         && page.fanController.availableModes.includes(modeBtn.modelData.mode)

                                background: Rectangle {
                                    radius: Style.RoTokens.radiusSm
                                    color: modeBtn.isCurrent
                                           ? (page.darkMode ? theme.cardStrong : theme.accentC)
                                           : (modeBtn.down ? theme.cardStrong : modeBtn.hovered ? theme.hover : page.bgColor)
                                    border.width: modeBtn.visualFocus || modeBtn.isCurrent ? 2 : 1
                                    border.color: modeBtn.visualFocus || modeBtn.isCurrent ? page.accentColor : page.borderColor

                                }

                                contentItem: ColumnLayout {
                                    spacing: Style.RoTokens.spaceXs

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Style.RoTokens.spaceSm

                                        Components.NavIcon {
                                            name: modeBtn.modelData.icon
                                            size: Math.round(theme.metrics.iconSize * page.uiScale)
                                            tint: modeBtn.isCurrent ? page.accentColor : page.softTextColor
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: modeBtn.modelData.label
                                            color: modeBtn.isCurrent ? page.accentColor : page.textColor
                                            font.pixelSize: Math.round(13 * page.uiScale)
                                            font.weight: modeBtn.isCurrent ? Font.Bold : Font.DemiBold
                                            wrapMode: Text.Wrap
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: modeBtn.modelData.desc
                                        color: page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        wrapMode: Text.Wrap
                                    }
                                }

                                onClicked: {
                                    if (page.fanController)
                                        page.fanController.setFanMode(modeBtn.modelData.mode);
                                }
                            }
                        }
                    }

                    // Modern Custom Curve Studio (when Custom mode selected)
                    Rectangle {
                        Layout.fillWidth: true
                        radius: Style.RoTokens.radiusMd
                        color: page.bgColor
                        border.width: 1
                        border.color: page.borderColor
                        implicitHeight: customSummaryLayout.implicitHeight + Math.round(24 * page.uiScale)
                        visible: page.fanController && page.fanController.fanMode === "custom"

                        ColumnLayout {
                            id: customSummaryLayout
                            anchors.fill: parent
                            anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                            spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Style.RoTokens.spaceMd

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Label {
                                        text: qsTr("Custom Fan Curve Dynamics & Control Points")
                                        color: page.textColor
                                        font.pixelSize: Math.round(14 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }

                                    Label {
                                        text: qsTr("Multi-point linear temperature ramp curve mapped to cooling PWM controllers.")
                                        color: page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                    }
                                }

                                Components.ActionButton {
                                    theme: page.theme
                                    uiScale: page.uiScale
                                    compact: true
                                    tone: "primary"
                                    id: configureStudioBtn
                                    enabled: page.canChangePolicy
                                    text: qsTr("Open Curve Studio & Live Tuner ↗")


                                    onClicked: {
                                        var fans = page.fanController ? page.fanController.systemFans : [];
                                        if (fans.length > 0)
                                            fanSettingsPopup.openForFan(fans[0]);
                                    }
                                }
                            }

                            // 4 Equal Sized Control Point Cards
                            GridLayout {
                                Layout.fillWidth: true
                                columns: width > 640 ? 4 : 2
                                columnSpacing: Math.round(8 * page.uiScale)
                                rowSpacing: Math.round(8 * page.uiScale)

                                Repeater {
                                    model: page.fanController?.customCurvePoints?.length ?? 0

                                    delegate: Rectangle {
                                        id: ptCard
                                        required property int index
                                        readonly property var ptData: {
                                            var pts = page.fanController ? page.fanController.customCurvePoints : [];
                                            if (pts && pts.length > ptCard.index)
                                                return pts[ptCard.index];
                                            return {temp: null, speed: null};
                                        }

                                        Layout.fillWidth: true
                                        implicitHeight: Math.round(64 * page.uiScale)
                                        radius: Style.RoTokens.radiusSm
                                        color: page.cardColor
                                        border.width: 1
                                        border.color: page.borderColor

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                            spacing: Style.RoTokens.spaceXs

                                            RowLayout {
                                                Layout.fillWidth: true

                                                Rectangle {
                                                    implicitWidth: Math.round(20 * page.uiScale)
                                                    implicitHeight: Math.round(18 * page.uiScale)
                                                    radius: Style.RoTokens.radiusXs
                                                    color: theme.cardStrong

                                                    Label {
                                                        anchors.centerIn: parent
                                                        text: "#" + (ptCard.index + 1)
                                                        color: page.accentColor
                                                        font.pixelSize: Math.round(11 * page.uiScale)
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Label {
                                                    text: (ptCard.ptData.temp || 0) + " °C"
                                                    color: page.textColor
                                                    font.pixelSize: Math.round(12 * page.uiScale)
                                                    font.weight: Font.DemiBold
                                                }

                                                Item { Layout.fillWidth: true }

                                                Label {
                                                    text: (ptCard.ptData.speed || 0) + "%"
                                                    color: page.accentColor
                                                    font.pixelSize: Math.round(13 * page.uiScale)
                                                    font.weight: Font.Bold
                                                }
                                            }

                                            // Mini Speed Progress Bar
                                            Rectangle {
                                                Layout.fillWidth: true
                                                implicitHeight: Math.round(6 * page.uiScale)
                                                radius: height / 2
                                                color: theme.cardStrong
                                                clip: true

                                                Rectangle {
                                                    anchors.left: parent.left
                                                    anchors.top: parent.top
                                                    anchors.bottom: parent.bottom
                                                    width: parent.width * Math.min(1.0, Math.max(0.0, (ptCard.ptData.speed || 0) / 100.0))
                                                    radius: height / 2
                                                    color: {
                                                        var s = ptCard.ptData.speed || 0;
                                                        if (s > 80) return page.warningText;
                                                        if (s > 50) return page.accentColor;
                                                        return theme.success;
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // Preset Pills Row
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                Label {
                                    text: qsTr("Curve Presets:")
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }

                                Repeater {
                                    model: [
                                        { id: "stealth", name: qsTr("Acoustic priority") },
                                        { id: "balanced", name: qsTr("Balanced") },
                                        { id: "aggressive", name: qsTr("Aggressive") },
                                        { id: "stepped", name: qsTr("Stepped") }
                                    ]

                                    delegate: Components.ActionButton {
                                        theme: page.theme
                                        uiScale: page.uiScale
                                        compact: true
                                        id: presetBtn
                                        enabled: page.canChangePolicy
                                        required property var modelData
                                        text: presetBtn.modelData.name
                                        leftPadding: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                        rightPadding: Math.round(Style.RoTokens.spaceMd * page.uiScale)


                                        onClicked: {
                                            if (page.fanController)
                                                page.fanController.applyCurvePreset(presetBtn.modelData.id);
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Bottom Row: FanControl Dynamics & Battery Switches (Equal size)
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        visible: page.hasControllableFan || page.supportsBatteryFanSync

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            visible: page.hasControllableFan
                            implicitHeight: Math.round(58 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: page.bgColor
                            border.width: 1
                            border.color: page.borderColor

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                spacing: Style.RoTokens.spaceMd

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Label {
                                        text: qsTr("Response Smoothing")
                                        color: page.textColor
                                        font.pixelSize: Math.round(13 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }

                                    Label {
                                        text: !page.fanController ? ""
                                              : (page.fanController.smoothingEnabled
                                                 ? qsTr("Active — GPU changes are rate-limited (%1°C hysteresis).").arg(page.fanController.hysteresisTempC)
                                                 : qsTr("Disabled — GPU changes apply immediately."))
                                        color: page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                    }
                                }

                                Components.ThemedSwitch {
                                    theme: page.theme
                                    id: smoothingSwitch
                                    enabled: page.canChangePolicy
                                    Accessible.name: qsTr("Response Smoothing")
                                    checked: page.fanController ? page.fanController.smoothingEnabled : false
                                    onToggled: {
                                        if (page.fanController)
                                            page.fanController.setSmoothingEnabled(checked);
                                    }
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            visible: page.supportsBatteryFanSync
                            implicitHeight: Math.round(58 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: page.bgColor
                            border.width: 1
                            border.color: page.borderColor

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                spacing: Style.RoTokens.spaceMd

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Label {
                                        text: qsTr("Battery Profile Sync")
                                        color: page.textColor
                                        font.pixelSize: Math.round(13 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }

                                    Label {
                                        text: !page.fanController ? ""
                                              : (!page.fanController.batteryProfileSyncEnabled
                                                 ? qsTr("Disabled — does not alter fan profiles on battery.")
                                                 : (page.systemInfo.onBattery
                                                    ? qsTr("Active — controllable GPU fan uses Silent on battery.")
                                                    : qsTr("Armed — uses Silent when battery power begins.")))
                                        color: page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                    }
                                }

                                Components.ThemedSwitch {
                                    theme: page.theme
                                    id: batterySyncSwitch
                                    enabled: page.canChangePolicy
                                    Accessible.name: qsTr("Battery Profile Sync")
                                    checked: page.fanController ? page.fanController.batteryProfileSyncEnabled : false
                                    onToggled: {
                                        if (page.fanController)
                                            page.fanController.batteryProfileSyncEnabled = checked;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Components.FanSettingsPopup {
        id: fanSettingsPopup
        fanController: page.fanController
        theme: page.theme
        darkMode: page.darkMode
        uiScale: page.uiScale
    }

    Components.FanRescanPopup {
        id: fanRescanPopup
        fanController: page.fanController
        theme: page.theme
        darkMode: page.darkMode
        uiScale: page.uiScale
    }

    Component.onCompleted: {
        // Keep history empty until genuine telemetry arrives.
        page.fanSpeedHistory = [];
        page.fanRpmHistory = [];

        if (page.fanController) {
            page.fanController.start();
            page.fanController.refresh();
        }
        page.syncOrderedFans();
        page.pushFanHistory();
    }

    Timer {
        id: historySampler
        interval: 400
        repeat: true
        running: page.presenting && page.hasDetectedFans
        onTriggered: page.pushFanHistory()
    }
}
