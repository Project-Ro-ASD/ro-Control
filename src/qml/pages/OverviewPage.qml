pragma ComponentBehavior: Bound

import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }

    property var cpuMonitor: null
    property var gpuMonitor: null
    property var ramMonitor: null
    property var diskMonitor: null
    property var networkMonitor: null
    property var processMonitor: null
    property var healthGuard: null
    property var fanController: null
    property var serviceManager: null
    property var systemInfo: null
    property var ecosystemCenter: null

    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0

    signal openMonitorRequested()
    signal openResourcesRequested()
    signal openServicesRequested(string statusFilter)
    signal openLogsRequested()
    signal openSystemRequested()
    signal openDriversRequested()
    property bool driverUpdatesAvailable: false

    readonly property color bgColor: theme.card
    readonly property color cardColor: theme.cardStrong
    readonly property color borderColor: theme && theme.border ? theme.border : (page.darkMode ? theme.border : theme.textMuted)
    readonly property color textColor: theme.text
    readonly property color softTextColor: theme && theme.textSoft ? theme.textSoft : theme.textMuted
    readonly property color accentColor: theme.accentA
    readonly property color successColor: theme.success
    readonly property color warningColor: theme.warning
    readonly property color dangerColor: theme.danger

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

    function primaryDiskStat() {
        if (!page.diskMonitor || !page.diskMonitor.available)
            return null;
        var list = page.diskMonitor.diskStats;
        if (!list || list.length === 0)
            return null;
        var rootDisk = null;
        var busiest = null;
        for (var i = 0; i < list.length; ++i) {
            var item = list[i];
            if (item.capacityAvailable === false)
                continue;
            if (item.mountPoint === "/")
                rootDisk = item;
            if (!busiest || (item.usagePercent || 0) > (busiest.usagePercent || 0))
                busiest = item;
        }
        return rootDisk || busiest;
    }

    function cpuValueText() {
        if (!page.cpuMonitor || !page.cpuMonitor.available)
            return "—";
        const sample = page.cpuMonitor.metrics;
        if (sample?.meta?.status === "stale")
            return qsTr("Stale");
        const usage = sample?.usagePercent;
        return !Number.isFinite(usage) ? "—" : Number(usage).toFixed(1) + "%";
    }

    function cpuSubtitleText() {
        if (!page.cpuMonitor)
            return qsTr("Provider unavailable");
        if (!page.cpuMonitor.available)
            return page.cpuMonitor.statusMessage && page.cpuMonitor.statusMessage.length > 0
                   ? page.cpuMonitor.statusMessage
                   : qsTr("Waiting for initial sample...");
        const power = page.cpuMonitor.batteryMetrics;
        if (power?.meta?.valid && power.batteries.length > 0) {
            const charge = Array.from(power.batteries).filter(b => b.chargePercent !== undefined)
                                .map(b => b.chargePercent + "%");
            if (charge.length)
                return qsTr("Battery %1").arg(charge.join(" / "));
        }
        if (page.cpuMonitor.temperatureC > 0)
            return qsTr("%1 °C • Open monitor").arg(page.cpuMonitor.temperatureC);
        return qsTr("Live CPU usage • Open monitor");
    }

    function gpuValueText() {
        if (!page.gpuMonitor)
            return "—";
        const devices = Array.from(page.gpuMonitor.monitoringDevices || []);
        const hybrid = page.gpuMonitor.hybridGraphics || {};
        const count = hybrid.gpuCount || devices.length || (page.gpuMonitor.available ? 1 : 0);
        if (count <= 0)
            return "—";
        if (hybrid.isHybrid)
            return qsTr("Hybrid (%1)").arg(count);
        return count > 1 ? qsTr("%1 GPUs").arg(count) : qsTr("1 GPU");
    }

    function gpuSubtitleText() {
        if (!page.gpuMonitor)
            return qsTr("Provider unavailable");
        const hybrid = page.gpuMonitor.hybridGraphics || {};
        const compat = page.gpuMonitor.hardwareCompatibility || {};
        const parts = [];
        if (hybrid.isHybrid)
            parts.push(qsTr("%1 iGPU + %2 dGPU").arg(hybrid.integratedCount || 0).arg(hybrid.discreteCount || 0));
        else if (page.gpuMonitor.gpuName)
            parts.push(page.gpuMonitor.gpuName);
        if (compat.overallStatus)
            parts.push(qsTr("Compat: %1").arg(compat.overallStatus));
        if (parts.length === 0)
            return qsTr("Inspect detected GPUs • Open monitor");
        return parts.join(" • ") + " • " + qsTr("Open monitor");
    }

    function ramValueText() {
        if (!page.ramMonitor || !page.ramMonitor.available)
            return "—";
        return String(page.ramMonitor.usagePercent || 0) + "%";
    }

    function ramSubtitleText() {
        if (!page.ramMonitor)
            return qsTr("Provider unavailable");
        if (!page.ramMonitor.available)
            return qsTr("Waiting for initial sample...");
        return qsTr("%1 / %2 MiB • Open monitor")
            .arg(page.ramMonitor.usedMiB)
            .arg(page.ramMonitor.totalMiB);
    }

    function diskValueText() {
        if (!page.diskMonitor || !page.diskMonitor.available)
            return "—";
        var d = primaryDiskStat();
        if (!d)
            return String(page.diskMonitor.diskCount);
        return Number(d.usagePercent || 0).toFixed(1) + "%";
    }

    function diskSubtitleText() {
        if (!page.diskMonitor)
            return qsTr("Provider unavailable");
        if (!page.diskMonitor.available)
            return page.diskMonitor.statusMessage && page.diskMonitor.statusMessage.length > 0
                   ? page.diskMonitor.statusMessage
                   : qsTr("Waiting for disk telemetry...");
        var d = primaryDiskStat();
        if (!d)
            return qsTr("No mounted block devices • Open resources");
        return qsTr("%1 (%2 devices) • Open resources")
            .arg(d.mountPoint || d.device || "/")
            .arg(page.diskMonitor.diskCount);
    }

    function networkValueText() {
        if (!page.networkMonitor || !page.networkMonitor.available)
            return "—";
        if (!Array.from(page.networkMonitor.interfaces).some(iface => iface.rateValid))
            return "—";
        return page.formatBytes((page.networkMonitor.totalRxBytesPerSec || 0) +
                                (page.networkMonitor.totalTxBytesPerSec || 0)) + "/s";
    }

    function networkSubtitleText() {
        if (!page.networkMonitor)
            return qsTr("Provider unavailable");
        if (!page.networkMonitor.available)
            return page.networkMonitor.statusMessage && page.networkMonitor.statusMessage.length > 0
                   ? page.networkMonitor.statusMessage
                   : qsTr("Waiting for network telemetry...");
        return qsTr("%1 active interfaces • Open resources")
            .arg(page.networkMonitor.interfaceCount);
    }

    function alertsValueText() {
        if (!page.healthGuard)
            return "—";
        if (page.healthGuard.alertActive)
            return page.healthGuard.lastAlertSeverity === "critical"
                   ? qsTr("Critical")
                   : qsTr("Warning");
        if (page.fanController && page.fanController.safetyOverrideActive)
            return qsTr("Override");
        return qsTr("Normal");
    }

    function alertsSubtitleText() {
        if (!page.healthGuard)
            return qsTr("Health monitor unavailable");
        if (page.healthGuard.alertActive) {
            if (page.healthGuard.lastAlertTitle && page.healthGuard.lastAlertTitle.length > 0)
                return page.healthGuard.lastAlertTitle + " • " + qsTr("Open monitor");
            return qsTr("Active thermal alert • Open monitor");
        }
        if (page.fanController && page.fanController.safetyOverrideActive)
            return qsTr("Fan safety override active (100%) • Open monitor");
        return qsTr("No active hardware alerts • Open monitor");
    }

    function alertsAccentColor() {
        if (!page.healthGuard)
            return page.softTextColor;
        if (page.healthGuard.alertActive)
            return page.healthGuard.lastAlertSeverity === "critical" ? page.dangerColor : page.warningColor;
        if (page.fanController && page.fanController.safetyOverrideActive)
            return page.warningColor;
        return page.successColor;
    }

    function failedServicesValueText() {
        if (!page.serviceManager)
            return "—";
        var state = page.serviceManager.providerState;
        if (state === "idle" || state === "loading")
            return "…";
        if (state === "disconnected" || state === "access_denied" || state === "error")
            return "—";
        return String(page.serviceManager.failedCount);
    }

    function failedServicesSubtitleText() {
        if (!page.serviceManager)
            return qsTr("Systemd provider unavailable");
        var state = page.serviceManager.providerState;
        if (state === "idle" || state === "loading")
            return qsTr("Loading systemd services...");
        if (state === "disconnected")
            return qsTr("Systemd connection lost • Open services");
        if (state === "access_denied")
            return qsTr("Access denied by system policy • Open services");
        if (state === "error")
            return qsTr("Unable to query systemd • Open services");
        if (page.serviceManager.failedCount > 0)
            return qsTr("Click to inspect failed services");
        return qsTr("0 failed out of %1 services • Open services").arg(page.serviceManager.totalCount);
    }

    function failedServicesAccentColor() {
        if (!page.serviceManager)
            return page.softTextColor;
        var state = page.serviceManager.providerState;
        if (state === "disconnected" || state === "access_denied" || state === "error")
            return page.warningColor;
        if (state === "idle" || state === "loading")
            return page.accentColor;
        return page.serviceManager.failedCount > 0 ? page.dangerColor : page.successColor;
    }

    Component.onCompleted: {
        if (page.serviceManager && page.serviceManager.providerState === "idle") {
            page.serviceManager.refresh();
        }
    }

    component ClickableOverviewCard: Rectangle {
        id: card
        property string title: ""
        property string value: "—"
        property string subtitle: ""
        property color accentColor: page.accentColor
        signal activated()

        implicitHeight: Math.round(126 * page.uiScale)
        radius: Style.RoTokens.radiusMd
        color: cardMouse.containsMouse ? page.cardColor : page.bgColor
        border.width: cardMouse.containsMouse ? 2 : 1
        border.color: cardMouse.containsMouse ? card.accentColor : page.borderColor

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: 4
            width: 4
            radius: 2
            color: card.accentColor
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: Math.round(18 * page.uiScale)
            anchors.rightMargin: Math.round(14 * page.uiScale)
            anchors.topMargin: Math.round(12 * page.uiScale)
            anchors.bottomMargin: Math.round(12 * page.uiScale)
            spacing: Math.round(4 * page.uiScale)

            Label {
                Layout.fillWidth: true
                text: card.title
                color: page.softTextColor
                font.pixelSize: Math.round(12 * page.uiScale)
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            Label {
                Layout.fillWidth: true
                text: card.value
                color: page.textColor
                font.pixelSize: Math.round(24 * page.uiScale)
                font.weight: Font.Bold
                elide: Text.ElideRight
            }

            Label {
                Layout.fillWidth: true
                text: card.subtitle
                color: page.softTextColor
                font.pixelSize: Math.round(11 * page.uiScale)
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }

        MouseArea {
            id: cardMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: card.activated()
        }
    }

    ScrollView {
        id: overviewScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: overviewScroll.availableWidth
            spacing: Style.RoTokens.spaceMd

            // ─── System Health & Resource Summary ───────────────────
            Components.SectionPanel {
                theme: page.theme
                Layout.fillWidth: true
                title: qsTr("System Overview")
                subtitle: qsTr("Live status of system resources, hardware alerts, and systemd services. Click any card to inspect details.")

                GridLayout {
                    Layout.fillWidth: true
                    columns: width > 960 ? 3 : (width > 580 ? 2 : 1)
                    columnSpacing: Style.RoTokens.spaceMd
                    rowSpacing: Style.RoTokens.spaceMd

                    ClickableOverviewCard {
                        objectName: "overviewCpuCard"
                        Layout.fillWidth: true
                        title: qsTr("CPU")
                        value: page.cpuValueText()
                        subtitle: page.cpuSubtitleText()
                        accentColor: page.cpuMonitor && page.cpuMonitor.available
                                     ? (page.cpuMonitor.usagePercent > 85 ? page.dangerColor : page.accentColor)
                                     : page.softTextColor
                        onActivated: page.openMonitorRequested()
                    }

                    ClickableOverviewCard {
                        objectName: "overviewGpuCard"
                        Layout.fillWidth: true
                        title: qsTr("Graphics (GPU)")
                        value: page.gpuValueText()
                        subtitle: page.gpuSubtitleText()
                        accentColor: {
                            const compat = page.gpuMonitor ? (page.gpuMonitor.hardwareCompatibility || {}) : {};
                            if (compat.overallStatus === "supported")
                                return page.successColor;
                            if (compat.overallStatus === "limited")
                                return page.warningColor;
                            return page.gpuMonitor && page.gpuMonitor.available ? page.accentColor : page.softTextColor;
                        }
                        onActivated: page.openMonitorRequested()
                    }

                    ClickableOverviewCard {
                        objectName: "overviewRamCard"
                        Layout.fillWidth: true
                        title: qsTr("Memory (RAM)")
                        value: page.ramValueText()
                        subtitle: page.ramSubtitleText()
                        accentColor: page.ramMonitor && page.ramMonitor.available
                                     ? (page.ramMonitor.usagePercent > 90 ? page.dangerColor : page.accentColor)
                                     : page.softTextColor
                        onActivated: page.openMonitorRequested()
                    }

                    ClickableOverviewCard {
                        objectName: "overviewDiskCard"
                        Layout.fillWidth: true
                        title: qsTr("Disk")
                        value: page.diskValueText()
                        subtitle: page.diskSubtitleText()
                        accentColor: {
                            var d = page.primaryDiskStat();
                            if (!page.diskMonitor || !page.diskMonitor.available)
                                return page.softTextColor;
                            return d && (d.usagePercent || 0) > 90 ? page.dangerColor : page.accentColor;
                        }
                        onActivated: page.openResourcesRequested()
                    }

                    ClickableOverviewCard {
                        objectName: "overviewNetworkCard"
                        Layout.fillWidth: true
                        title: qsTr("Network")
                        value: page.networkValueText()
                        subtitle: page.networkSubtitleText()
                        accentColor: page.networkMonitor && page.networkMonitor.available
                                     ? page.accentColor
                                     : page.softTextColor
                        onActivated: page.openResourcesRequested()
                    }

                    ClickableOverviewCard {
                        objectName: "overviewAlertsCard"
                        Layout.fillWidth: true
                        title: qsTr("Hardware Alerts")
                        value: page.alertsValueText()
                        subtitle: page.alertsSubtitleText()
                        accentColor: page.alertsAccentColor()
                        onActivated: page.openMonitorRequested()
                    }

                    ClickableOverviewCard {
                        objectName: "overviewFailedServicesCard"
                        Layout.fillWidth: true
                        title: qsTr("Failed Services")
                        value: page.failedServicesValueText()
                        subtitle: page.failedServicesSubtitleText()
                        accentColor: page.failedServicesAccentColor()
                        onActivated: page.openServicesRequested("failed")
                    }

                    ClickableOverviewCard {
                        objectName: "overviewEcosystemCard"
                        visible: !!page.ecosystemCenter
                        Layout.fillWidth: true
                        title: qsTr("RO-ASD Ecosystem")
                        value: {
                            if (!page.ecosystemCenter) return "—";
                            if (page.ecosystemCenter.rebootRequired) return qsTr("Reboot Needed");
                            const ki = page.ecosystemCenter.kernelInfo || {};
                            if (ki.roKernelStatus === "verified") return qsTr("RO-Kernel");
                            return page.ecosystemCenter.attentionCount > 0
                                   ? qsTr("%1 Attention").arg(page.ecosystemCenter.attentionCount)
                                   : qsTr("Ready");
                        }
                        subtitle: {
                            if (!page.ecosystemCenter) return qsTr("Ecosystem status");
                            const ki = page.ecosystemCenter.kernelInfo || {};
                            const store = page.ecosystemCenter.roStoreBoundary || {};
                            return qsTr("Kernel: %1 • Ro-Store: %2")
                                .arg(ki.runningKernel || qsTr("unknown"))
                                .arg(store.status || qsTr("unknown"));
                        }
                        accentColor: {
                            if (!page.ecosystemCenter) return page.softTextColor;
                            if (page.ecosystemCenter.rebootRequired || page.ecosystemCenter.attentionCount > 0)
                                return page.warningColor;
                            return page.successColor;
                        }
                        onActivated: page.openSystemRequested()
                    }
                }
            }

            // ─── Quick Navigation & Summary ─────────────────────────
            Components.SectionPanel {
                theme: page.theme
                Layout.fillWidth: true
                title: qsTr("Quick Access")
                subtitle: page.systemInfo && page.systemInfo.osName
                          ? page.systemInfo.osName + (page.systemInfo.kernelVersion ? " • " + page.systemInfo.kernelVersion : "")
                          : qsTr("Jump directly to processes, services, or system logs")

                Flow {
                    Layout.fillWidth: true
                    spacing: Style.RoTokens.spaceSm

                    Button {
                        objectName: "overviewOpenProcessesButton"
                        text: page.processMonitor && page.processMonitor.available
                              ? qsTr("Processes (%1)").arg(page.processMonitor.processCount)
                              : qsTr("Processes")
                        onClicked: page.openResourcesRequested()
                    }

                    Button {
                        objectName: "overviewOpenAllServicesButton"
                        text: page.serviceManager && page.serviceManager.providerState === "ready"
                              ? qsTr("All Services (%1)").arg(page.serviceManager.totalCount)
                              : qsTr("Services")
                        onClicked: page.openServicesRequested("all")
                    }

                    Button {
                        objectName: "overviewOpenLogsButton"
                        text: qsTr("System Logs")
                        onClicked: page.openLogsRequested()
                    }

                    Button {
                        visible: page.driverUpdatesAvailable
                        text: qsTr("Driver updates available")
                        onClicked: page.openDriversRequested()
                    }

                    Button {
                        objectName: "overviewOpenSystemButton"
                        text: qsTr("System Information")
                        onClicked: page.openSystemRequested()
                    }
                }
            }
        }
    }
}
