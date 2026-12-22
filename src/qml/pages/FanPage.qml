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
    // There is never more than one: the fan of the graphics card.
    readonly property var settableFan: policyVerified && fanController.controlSupported
        ? orderedFans.find(fan => fan.controllable) ?? null : null
    // The one sentence that says why no fan can be set; empty when one can.
    readonly property string readOnlyReason: {
        if (!fanController?.serviceAvailable)
            return qsTr("The control service is not answering. Fans can only be shown and set while it runs.");
        if (settableFan)
            return "";
        if (!hasDetectedFans)
            return fanController.lastOperationCode === "" ? qsTr("Reading the fans…")
                : qsTr("This computer does not report any fans.");
        return fanController.capability === "permission_denied"
            ? qsTr("The graphics driver does not allow the fan speed to be changed.")
            : qsTr("The hardware of this computer runs its fans itself, so their speeds cannot be set here.");
    }
    readonly property bool supportsBatteryFanSync: settableFan
                                                   && (systemInfo?.onBattery || systemInfo?.deviceType === "Laptop")

    readonly property color bgColor: theme.card
    readonly property color cardColor: theme.cardStrong
    readonly property color borderColor: theme && theme.border ? theme.border : (page.darkMode ? theme.border : theme.textMuted)
    readonly property color textColor: theme.text
    readonly property color softTextColor: theme && theme.textSoft ? theme.textSoft : (theme.textMuted)
    readonly property color accentColor: theme.accentA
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
                            text: page.hasDetectedFans ? qsTr("Fans (%1)").arg(page.orderedFans.length) : qsTr("Fans")
                            color: page.textColor
                            font.pixelSize: Math.round(15 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Components.ActionButton {
                            objectName: "fanWizardButton"
                            // The wizard tests a fan, so it needs one that can be set.
                            visible: !!page.settableFan
                            theme: page.theme
                            uiScale: page.uiScale
                            compact: true
                            tone: "primary"
                            text: qsTr("Fan Setup Wizard")
                            onClicked: fanRescanPopup.openWizard()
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
                        // The fan that can be set also shows its speed in percent.
                        readonly property real cardWidth: Math.round((page.settableFan ? 360 : 275) * page.uiScale)
                        columns: Math.max(1, Math.min(3, Math.floor((width + columnSpacing) / (cardWidth + columnSpacing))))
                        columnSpacing: Math.round(10 * page.uiScale)
                        rowSpacing: Math.round(10 * page.uiScale)

                        Repeater {
                            model: page.orderedFans.length > 0 ? page.orderedFans : (page.fanController ? page.fanController.systemFans : [])

                            delegate: Rectangle {
                                id: fanCard
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                implicitHeight: fanCardContent.implicitHeight + 2 * fanCardContent.anchors.margins
                                radius: Style.RoTokens.radiusMd
                                // Most fans only report how fast they turn.
                                readonly property bool percentKnown: modelData.speedAvailable === true
                                    && Number.isFinite(modelData.speedPercent)
                                readonly property bool settable: page.settableFan?.id === modelData.id
                                // The service only has a GPU temperature for a fan that it controls.
                                readonly property real temperature: modelData.temperatureC > 0 ? modelData.temperatureC
                                    : modelData.type === "GPU" ? page.gpuTemperature : NaN
                                color: fanCardAction.hovered
                                    ? (page.darkMode ? theme.hover : theme.accentC) : page.bgColor
                                border.width: fanCardAction.visualFocus ? 2 : 1
                                border.color: fanCardAction.visualFocus ? page.accentColor : page.borderColor

                                AbstractButton {
                                    id: fanCardAction
                                    anchors.fill: parent
                                    visible: fanCard.settable
                                    hoverEnabled: true
                                    activeFocusOnTab: true
                                    Accessible.name: Status.fanName(fanCard.modelData) + " — " + qsTr("Open fan settings")
                                    onClicked: fanSettingsPopup.openForFan(fanCard.modelData)
                                }

                                ColumnLayout {
                                    id: fanCardContent
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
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
                                            text: Status.fanName(fanCard.modelData)
                                            textFormat: Text.PlainText
                                            color: page.textColor
                                            font.pixelSize: Math.round(14 * page.uiScale)
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        ToolButton {
                                            id: fanSettingsButton
                                            objectName: "fanSettingsButton"
                                            visible: fanCard.settable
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
                                            visible: fanCard.percentKnown
                                            Layout.fillWidth: true
                                            spacing: 2

                                            Label {
                                                text: qsTr("SPEED")
                                                color: page.softTextColor
                                                font.pixelSize: Math.round(11 * page.uiScale)
                                                font.weight: Font.DemiBold
                                            }

                                            Label {
                                                text: Status.percent(fanCard.modelData.speedPercent, 0)
                                                color: page.textColor
                                                font.pixelSize: Math.round(18 * page.uiScale)
                                                font.weight: Font.Bold
                                            }
                                        }

                                        // Vertical divider
                                        Rectangle {
                                            visible: fanCard.percentKnown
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
                                        visible: fanCard.percentKnown
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: Math.round(28 * page.uiScale)
                                        values: (page.perFanHistories && fanCard.modelData && page.perFanHistories[fanCard.modelData.id])
                                                ? page.perFanHistories[fanCard.modelData.id]
                                                : []
                                        lineColor: theme.accentA
                                    }

                                }
                            }
                        }
                    }

                    Components.EmptyState {
                        objectName: "fansReadOnlyReason"
                        Layout.fillWidth: true
                        theme: page.theme
                        visible: text.length > 0
                        text: page.readOnlyReason
                    }

                    Components.ControlServiceStatus {
                        Layout.fillWidth: true
                        visible: !!page.controlClient && !page.fanController?.serviceAvailable
                        theme: page.theme
                        uiScale: page.uiScale
                        client: page.controlClient
                    }
                }
            }

            // Section 2: Fan Control & Profile Settings Section
            Rectangle {
                objectName: "fanProfiles"
                Layout.fillWidth: true
                visible: !!page.settableFan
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
                            text: qsTr("Fan speed")
                            color: page.textColor
                            font.pixelSize: Math.round(16 * page.uiScale)
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            readonly property bool overheated: page.fanController?.safetyOverrideActive === true
                            implicitWidth: statusBadgeText.implicitWidth + 18
                            implicitHeight: Math.round(28 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: overheated ? page.warningBg : page.successBg
                            border.width: 1
                            border.color: statusBadgeText.color

                            Label {
                                id: statusBadgeText
                                anchors.centerIn: parent
                                text: parent.overheated ? qsTr("Full speed")
                                    : page.fanController?.requestInFlight ? qsTr("Applying…")
                                    : qsTr("Active profile: %1").arg(page.modeTitle(page.fanController?.appliedMode))
                                color: parent.overheated ? page.warningText : page.successText
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.DemiBold
                            }
                        }
                    }

                    Components.StatusBanner {
                        objectName: "fanChangeResult"
                        Layout.fillWidth: true
                        theme: page.theme
                        tone: "warning"
                        text: page.fanController?.safetyOverrideActive
                            ? qsTr("The graphics card reached %1 °C (limit: %2 °C). Its fan runs at full speed until it cools down.")
                                .arg(page.fanController.gpuTemperatureC).arg(page.fanController.thermalThresholdC)
                            : Status.fanChangeFailure(page.fanController?.lastOperationCode)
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
                                { mode: "auto", icon: "configure", label: qsTr("Auto"), desc: qsTr("The card decides") },
                                { mode: "silent", icon: "weather-windy", label: qsTr("Silent"), desc: qsTr("Quieter, warmer") },
                                { mode: "balanced", icon: "preferences-system", label: qsTr("Balanced"), desc: qsTr("In between") },
                                { mode: "performance", icon: "office-chart-line", label: qsTr("Performance"), desc: qsTr("Cooler, louder") },
                                { mode: "manual", icon: "system-run", label: qsTr("Manual"), desc: qsTr("One fixed speed") },
                                { mode: "custom", icon: "applications-science", label: qsTr("Custom"), desc: qsTr("Your own curve") }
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

                    // What the manual speed or the custom curve is set to
                    Rectangle {
                        id: ownSettings
                        readonly property bool curve: page.fanController?.fanMode === "custom"
                        Layout.fillWidth: true
                        radius: Style.RoTokens.radiusMd
                        color: page.bgColor
                        border.width: 1
                        border.color: page.borderColor
                        implicitHeight: customSummaryLayout.implicitHeight + Math.round(24 * page.uiScale)
                        visible: curve || page.fanController?.fanMode === "manual"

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
                                        text: ownSettings.curve ? qsTr("Your fan curve")
                                            : qsTr("Fixed speed: %1").arg(Status.percent(page.fanController?.manualFanSpeedPercent, 0))
                                        color: page.textColor
                                        font.pixelSize: Math.round(14 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                        text: ownSettings.curve ? qsTr("How fast the fan turns at each temperature.")
                                            : qsTr("The fan keeps this speed at every temperature below the limit.")
                                        color: page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                    }
                                }

                                Components.ActionButton {
                                    theme: page.theme
                                    uiScale: page.uiScale
                                    compact: true
                                    tone: "primary"
                                    objectName: "editOwnFanSettings"
                                    enabled: page.canChangePolicy
                                    text: ownSettings.curve ? qsTr("Edit curve") : qsTr("Change speed")
                                    onClicked: fanSettingsPopup.openForFan(page.settableFan)
                                }
                            }

                            // 4 Equal Sized Control Point Cards
                            GridLayout {
                                visible: ownSettings.curve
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
                                visible: ownSettings.curve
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

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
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
        objectName: "fanSettingsPopup"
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
