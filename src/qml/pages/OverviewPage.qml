pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components
import "../style" as Style
import "../style/StatusText.js" as Status

ScrollView {
    id: page
    objectName: "overviewPage"
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }

    property var cpuMonitor: null
    property var gpuMonitor: null
    property var ramMonitor: null
    property var diskMonitor: null
    property var networkMonitor: null
    property var processMonitor: null
    property var healthGuard: null
    property var diagnostics: null
    property var fanController: null
    property var powerController: null
    property string verifiedPowerProfile: powerController?.systemPowerProfileSupported
        ? powerController.systemPowerProfile : ""
    property var serviceManager: null
    property var systemInfo: null
    property var ecosystemCenter: null
    property var aiRuntimeCenter: null
    property var controlClient: null
    property var preferences: null
    property var history: null
    property var gpuTelemetry: gpuMonitor?.metrics ?? ({})
    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property bool driverUpdatesAvailable: false
    property bool windowVisible: true
    property real uiScale: 1
    readonly property bool samplingVisible: visible && windowVisible
    readonly property var cpu: cpuMonitor?.metrics ?? ({})
    readonly property var ram: ramMonitor?.metrics ?? ({})
    readonly property var storageMeta: diskMonitor?.metrics?.meta
    readonly property var networkMeta: networkMonitor?.metrics?.meta
    readonly property var storage: primaryDisk()
    readonly property var interfaces: Array.from(networkMonitor?.interfaces ?? []).filter(row => row.kind !== "loopback")
    readonly property int monitorMs: preferences?.monitorRefreshInterval ?? 1000
    readonly property real latestTime: history?.now ?? Date.now()
    readonly property var cpuUsage: reading(cpu.meta, cpu.usagePercent, monitorMs * 3)
    readonly property var gpuUsage: reading(gpuTelemetry.meta, gpuTelemetry.utilizationPercent, monitorMs * 1.5)
    readonly property var ramUsage: reading(ram.meta, ram.usagePercent, monitorMs * 3)
    readonly property var storageUsage: reading(storageMeta, storage?.usagePercent, Math.max(monitorMs, 2000) * 3)
    readonly property var cpuTemperature: reading(cpu.temperatureMeta, cpu.temperatureC, 15000)
    readonly property var gpuTemperature: reading(gpuTelemetry.meta, gpuTelemetry.temperatureC, monitorMs * 1.5)
    readonly property var connectedInterfaces: interfaces.filter(row => !["down", "no_carrier", "lowerlayerdown", "dormant"].includes(row.linkState))
    readonly property bool networkRatesValid: sampleState(networkMeta, Math.max(monitorMs, 2000) * 3) === "ready"
        && connectedInterfaces.length > 0 && connectedInterfaces.every(iface => iface.rateValid
            && Number.isFinite(iface.rxBytesPerSec) && Number.isFinite(iface.txBytesPerSec))
    readonly property string thermalState: {
        if (diagnostics)
            return diagnostics.thermalState;
        return healthGuard?.alertActive ? (healthGuard.lastAlertSeverity === "critical" ? "critical" : "warning")
            : fanController?.safetyOverrideActive ? "override"
            : !healthGuard || (!Number.isFinite(cpuTemperature) && !Number.isFinite(gpuTemperature)) ? "unknown" : "clear";
    }
    readonly property string serviceState: serviceManager?.providerState ?? "unavailable"
    readonly property bool controlConnected: controlClient?.serviceAvailable === true
    readonly property var ecosystemComponents: Array.from(ecosystemCenter?.components ?? [])

    signal openDiagnosticsRequested()
    signal openMonitorRequested(string view)
    signal openResourcesRequested(string view)
    signal openServicesRequested(string statusFilter)
    signal openLogsRequested()
    signal openSystemRequested()
    signal openDriversRequested()
    signal openPowerRequested()
    signal openEcosystemRequested()

    clip: true
    contentWidth: availableWidth

    function sampleState(meta, maxAge) {
        if (!meta)
            return "unavailable";
        if (meta.status === "stale" ||
                (meta.valid && meta.capturedAtUtcMs > 0 && latestTime - meta.capturedAtUtcMs >= maxAge))
            return "stale";
        return meta.valid ? "ready" : (meta.status || "missing");
    }

    function reading(meta, value, maxAge) {
        return sampleState(meta, maxAge) === "ready" && Number.isFinite(value) ? value : NaN;
    }

    function metricState(provider, meta, value, maxAge, absent) {
        if (!provider)
            return Status.label("unavailable");
        const status = sampleState(meta, maxAge);
        if (status === "ready")
            return Number.isFinite(value) ? "" : Status.label(absent);
        return Status.label(status === "missing" && provider.running ? "loading" : status);
    }

    function primaryDisk() {
        const disks = Array.from(diskMonitor?.diskStats ?? []).filter(row => row.capacityAvailable && row.totalBytes > 0);
        return disks.find(row => row.mountPoint === "/") ?? disks[0] ?? null;
    }

    function formatBytes(bytes) {
        if (!Number.isFinite(bytes))
            return "—";
        const units = [qsTr("B"), qsTr("KiB"), qsTr("MiB"), qsTr("GiB"), qsTr("TiB")];
        let unit = 0;
        while (bytes >= 1024 && unit < units.length - 1) {
            bytes /= 1024;
            ++unit;
        }
        return qsTr("%1 %2").arg(bytes.toLocaleString(Qt.locale(), "f", unit > 0 ? 1 : 0)).arg(units[unit]);
    }

    function percentText(value) {
        return Status.percent(value, 1);
    }

    function cpuValueText() { return percentText(cpuUsage); }

    function cpuSubtitleText() {
        const parts = [];
        if (Number.isFinite(cpuTemperature))
            parts.push(qsTr("%1 °C").arg(cpuTemperature));
        const battery = cpuMonitor?.batteryMetrics;
        if (battery?.meta?.valid) {
            const charges = Array.from(battery.batteries ?? []).map(row => row.chargePercent).filter(Number.isFinite);
            if (charges.length)
                parts.push(qsTr("Battery %1").arg(charges.map(charge => Status.percent(charge, charge % 1 ? 1 : 0)).join(" / ")));
        }
        return parts.join(" · ") || systemInfo?.cpuModel || qsTr("Processor utilization");
    }

    function networkRate(direction) {
        const total = connectedInterfaces.reduce((sum, iface) => sum + iface[direction], 0);
        return qsTr("%1/s").arg(formatBytes(total));
    }

    function networkValueText() {
        if (!networkRatesValid)
            return "—";
        const total = connectedInterfaces.reduce((sum, iface) => sum + iface.rxBytesPerSec + iface.txBytesPerSec, 0);
        return qsTr("%1/s").arg(formatBytes(total));
    }

    function temperatureText(value, meta, provider, raw, maxAge, absent) {
        if (Number.isFinite(value))
            return qsTr("%1 °C").arg(value.toLocaleString(Qt.locale(), "f", 0));
        if (provider === cpuMonitor && cpu.meta?.capturedAtUtcMs > 0 && meta?.status === "missing")
            return Status.label("unavailable");
        return metricState(provider, meta, raw, maxAge, absent);
    }

    function thermalLabel() {
        switch (thermalState) {
        case "critical": return qsTr("Critical thermal alert");
        case "warning": return qsTr("Thermal warning");
        case "override": return qsTr("Fan safety override active");
        case "clear": return qsTr("No active thermal alerts");
        default: return qsTr("Thermal status could not be verified");
        }
    }

    function serviceLabel() {
        if (serviceState !== "ready")
            return Status.label(serviceState);
        return qsTr("%1 failed out of %2 services").arg(serviceManager.failedCount).arg(serviceManager.totalCount);
    }

    function fanLabel() {
        if (!fanController)
            return Status.label("unavailable");
        if (fanController.safetyOverrideActive)
            return qsTr("Safety override active");
        if (!fanController.supported)
            return qsTr("Fan telemetry unavailable");
        return qsTr("%n detected fan(s)", "", fanController.systemFanCount || fanController.fanCount);
    }

    function ecosystemLabel(id) {
        const component = ecosystemComponents.find(row => row.id === id);
        if (id === "sentinel") {
            const connection = aiRuntimeCenter?.sentinelConnection?.connectionState;
            if (connection === "reachable" || connection === "capabilities_available")
                return qsTr("IPC connection verified");
            if (connection && (connection !== "not_installed" || component?.installed !== true))
                return Status.label(connection);
            return component?.running ? qsTr("Service detected · IPC unverified")
                 : component?.installed ? qsTr("Installed · IPC unverified") : Status.integration(component?.availabilityState);
        }
        if (id === "ro-store" && component?.fullyIntegrated)
            return qsTr("Package handoff verified");
        if (id === "ro-kernel") {
            const kernel = ecosystemCenter?.kernelInfo ?? {};
            if (kernel.roKernelStatus === "verified")
                return qsTr("Running RO-Kernel verified");
            if (kernel.roKernelStatus === "not_detected" && kernel.verificationLevel === "verified")
                return qsTr("Standard kernel running");
        }
        if (id === "ro-repo" && component?.reachable)
            return component.providerStatus === "ready" ? qsTr("Local channels configured")
                 : qsTr("Channel configuration needs attention");
        return component?.availabilityState ? Status.integration(component.availabilityState)
             : ecosystemCenter?.busy ? Status.label("loading") : Status.label("unknown");
    }

    Component.onCompleted: {
        if (serviceState === "idle")
            serviceManager.refresh();
    }

    component OverviewAction: Components.ActionButton {
        theme: page.theme
        compact: true
        uiScale: page.uiScale
    }

    component HealthRow: Item {
        id: row
        property string label
        property string value
        Layout.fillWidth: true
        implicitHeight: Math.max(key.implicitHeight, result.implicitHeight)

        Label {
            id: key
            anchors.left: parent.left
            width: Math.max(0, row.width * 0.43 - page.theme.tokens.spaceSm)
            text: row.label
            color: page.theme.textMuted
            wrapMode: Text.Wrap
        }

        Label {
            id: result
            anchors.left: key.right
            anchors.leftMargin: page.theme.tokens.spaceSm
            anchors.right: parent.right
            text: row.value
            textFormat: Text.PlainText
            color: page.theme.text
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.Wrap
        }
    }

    ColumnLayout {
        id: dashboard
        width: page.availableWidth
        spacing: Math.round(page.theme.tokens.spaceLg * page.uiScale)

        GridLayout {
            Layout.fillWidth: true
            columns: width >= 640 * page.uiScale ? 2 : 1
            columnSpacing: page.theme.tokens.spaceLg
            rowSpacing: page.theme.tokens.spaceSm

            Components.PageHeader {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("System Overview")
                subtitle: [page.systemInfo?.osName, page.showAdvancedInfo ? page.systemInfo?.kernelVersion : ""]
                    .filter(Boolean).join(" · ") || qsTr("Live resources, system health and device status")
            }

            Components.StatusIndicator {
                Layout.alignment: Qt.AlignRight | Qt.AlignTop
                Layout.maximumWidth: Math.min(dashboard.width, 280 * page.uiScale)
                theme: page.theme
                tone: page.controlConnected ? "success" : "warning"
                text: page.controlConnected ? qsTr("Control service connected") : qsTr("Control service unavailable")
            }
        }

        Components.StatusBanner {
            Layout.fillWidth: true
            theme: page.theme
            tone: ["critical", "override"].includes(page.thermalState) ? "error" : "warning"
            text: ["critical", "warning", "override"].includes(page.thermalState)
                ? (page.diagnostics ? qsTr("%1. Open System Health for details.")
                    : qsTr("%1. Open Live Telemetry for details.")).arg(page.thermalLabel()) : ""
        }

        GridLayout {
            id: metrics
            objectName: "overviewMetricGrid"
            Layout.fillWidth: true
            columns: width >= 880 * page.uiScale ? 4 : width >= 420 * page.uiScale ? 2 : 1
            columnSpacing: page.theme.tokens.spaceMd
            rowSpacing: page.theme.tokens.spaceMd
            uniformCellWidths: true
            uniformCellHeights: true

            Components.MetricCard {
                objectName: "overviewCpuCard"
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("CPU")
                iconName: "cpu"
                metricColor: page.theme.cpu
                percent: page.cpuUsage
                reading: page.cpuValueText()
                detail: page.cpuSubtitleText()
                stateText: page.metricState(page.cpuMonitor, page.cpu.meta, page.cpu.usagePercent, page.monitorMs * 3, "missing")
                history: page.history
                alwaysShowFill: true
                historyKey: "cpu"
                historyActive: page.samplingVisible && !resourceHistory.checked
                onClicked: page.openMonitorRequested("cpu")
            }

            Components.MetricCard {
                objectName: "overviewGpuCard"
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("GPU")
                iconName: "video-display"
                metricColor: page.theme.gpu
                percent: page.gpuUsage
                detail: [page.gpuTelemetry.name,
                         Number.isFinite(page.gpuTemperature) ? qsTr("%1 °C").arg(page.gpuTemperature) : "",
                         Number.isFinite(page.gpuUsage) && page.gpuTelemetry.graphicsClockMHz > 0
                             ? qsTr("%1 MHz").arg(page.gpuTelemetry.graphicsClockMHz) : ""]
                    .filter(Boolean).join(" · ")
                stateText: page.metricState(page.gpuMonitor, page.gpuTelemetry.meta, page.gpuTelemetry.utilizationPercent,
                                            page.monitorMs * 1.5, "unsupported")
                history: page.history
                historyKey: "gpu"
                historyActive: page.samplingVisible && !resourceHistory.checked
                onClicked: page.openMonitorRequested("gpu")
            }

            Components.MetricCard {
                objectName: "overviewMemoryCard"
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Memory")
                iconName: "media-memory"
                metricColor: page.theme.memory
                percent: page.ramUsage
                detail: Number.isFinite(page.ram.usedBytes) && Number.isFinite(page.ram.totalBytes)
                    ? qsTr("%1 of %2 used").arg(page.formatBytes(page.ram.usedBytes))
                         .arg(page.formatBytes(page.ram.totalBytes)) : ""
                stateText: page.metricState(page.ramMonitor, page.ram.meta, page.ram.usagePercent, page.monitorMs * 3, "missing")
                history: page.history
                alwaysShowFill: true
                historyKey: "ram"
                historyActive: page.samplingVisible && !resourceHistory.checked
                onClicked: page.openMonitorRequested("memory")
            }

            Components.MetricCard {
                objectName: "overviewStorageCard"
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Storage")
                iconName: "drive-harddisk"
                metricColor: page.theme.storage
                percent: page.storageUsage
                detail: page.storage ? qsTr("%1 of %2 used · %3").arg(page.formatBytes(page.storage.usedBytes))
                    .arg(page.formatBytes(page.storage.totalBytes)).arg(page.storage.mountPoint) : ""
                stateText: !page.storage ? qsTr("Filesystem capacity unavailable")
                    : page.metricState(page.diskMonitor, page.storageMeta, page.storage?.usagePercent,
                                       Math.max(page.monitorMs, 2000) * 3, "missing")
                history: page.history
                alwaysShowFill: true
                historyKey: "disk"
                historyLabel: qsTr("Physical disk activity")
                historyActive: page.samplingVisible
                onClicked: page.openResourcesRequested("storage")
            }
        }

        GridLayout {
            id: overviewSections
            objectName: "overviewSectionGrid"
            Layout.fillWidth: true
            columns: width >= 780 * page.uiScale ? 2 : 1
            columnSpacing: page.theme.tokens.spaceLg
            rowSpacing: page.theme.tokens.spaceLg

            Components.SurfaceCard {
                Layout.fillWidth: true
                Layout.preferredWidth: overviewSections.columns === 2 ? overviewSections.width * 0.60 : overviewSections.width
                Layout.minimumWidth: 0
                Layout.alignment: Qt.AlignTop
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Resource Activity")

                Components.DisclosureButton {
                    id: resourceHistory
                    checked: true
                    theme: page.theme
                    caption: qsTr("Inspect resource history")
                }

                Components.TelemetryChart {
                    plotHeight: 100
                    compactWhenEmpty: true
                    accessibleTitle: qsTr("Resource Activity")
                    visible: resourceHistory.checked
                    Layout.fillWidth: true
                    theme: page.theme
                    buffer: page.history
                    preferences: page.preferences
                    active: page.samplingVisible && visible
                    uiScale: page.uiScale
                    series: [
                        {key: "cpu", label: qsTr("CPU"), tint: page.theme.cpu},
                        {key: "gpu", label: qsTr("GPU"), tint: page.theme.gpu},
                        {key: "ram", label: qsTr("Memory"), tint: page.theme.memory}
                    ]
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                Layout.preferredWidth: overviewSections.columns === 2 ? overviewSections.width * 0.40 : overviewSections.width
                Layout.minimumWidth: 0
                Layout.alignment: Qt.AlignTop
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("System Health")

                Components.StatusIndicator {
                    Layout.fillWidth: true
                    theme: page.theme
                    text: page.diagnostics
                        ? qsTr("%1 normal · %2 warnings · %3 critical · %4 unknown")
                            .arg((page.diagnostics.counts.normal ?? 0).toLocaleString(Qt.locale(), "f", 0))
                            .arg((page.diagnostics.counts.warning ?? 0).toLocaleString(Qt.locale(), "f", 0))
                            .arg((page.diagnostics.counts.critical ?? 0).toLocaleString(Qt.locale(), "f", 0))
                            .arg((page.diagnostics.counts.unknown ?? 0).toLocaleString(Qt.locale(), "f", 0))
                        : page.thermalLabel()
                    tone: page.diagnostics?.counts.critical > 0 ? "error"
                        : page.diagnostics?.counts.warning > 0 ? "warning" : "neutral"
                }

                HealthRow {
                    label: qsTr("CPU temperature")
                    value: page.temperatureText(page.cpuTemperature, page.cpu.temperatureMeta, page.cpuMonitor,
                                                page.cpu.temperatureC, 15000, "missing")
                }
                HealthRow {
                    label: qsTr("GPU temperature")
                    value: page.temperatureText(page.gpuTemperature, page.gpuTelemetry.meta, page.gpuMonitor,
                                                page.gpuTelemetry.temperatureC, page.monitorMs * 1.5, "unsupported")
                }
                HealthRow { label: qsTr("Power profile"); value: Status.profile(page.verifiedPowerProfile) }
                HealthRow { label: qsTr("Fans"); value: page.fanLabel() }
                HealthRow { label: qsTr("System services"); value: page.serviceLabel() }

                Flow {
                    Layout.fillWidth: true
                    spacing: page.theme.tokens.spaceSm

                    OverviewAction {
                        visible: !!page.diagnostics
                        text: qsTr("Open System Health")
                        onClicked: page.openDiagnosticsRequested()
                    }
                    OverviewAction {
                        objectName: "overviewFailedServicesCard"
                        text: page.serviceState === "ready" && page.serviceManager.failedCount > 0
                            ? qsTr("Inspect failed services") : qsTr("Open services")
                        signal activated()
                        onActivated: page.openServicesRequested("failed")
                        onClicked: {
                            if (page.serviceState === "ready" && page.serviceManager.failedCount > 0)
                                activated();
                            else
                                page.openServicesRequested("all");
                        }
                    }
                    OverviewAction { text: qsTr("Power details"); onClicked: page.openPowerRequested() }
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.fillHeight: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("RO-ASD Ecosystem")

                Components.StatusIndicator {
                    Layout.fillWidth: true
                    visible: page.ecosystemCenter?.rebootRequired === true
                    theme: page.theme
                    tone: "warning"
                    text: qsTr("Restart required")
                }
                HealthRow { label: "Ro-Store"; value: page.ecosystemLabel("ro-store") }
                HealthRow { label: "RO-Kernel"; value: page.ecosystemLabel("ro-kernel") }
                HealthRow { label: "Sentinel"; value: page.ecosystemLabel("sentinel") }
                HealthRow { label: "RO-Repo"; value: page.ecosystemLabel("ro-repo") }
                OverviewAction { text: qsTr("Ecosystem details"); onClicked: page.openEcosystemRequested() }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.fillHeight: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Network Activity")

                HealthRow {
                    label: qsTr("Download")
                    value: page.networkRatesValid ? page.networkRate("rxBytesPerSec") : "—"
                }
                HealthRow {
                    label: qsTr("Upload")
                    value: page.networkRatesValid ? page.networkRate("txBytesPerSec") : "—"
                }
                Label {
                    Layout.fillWidth: true
                    color: page.theme.textMuted
                    wrapMode: Text.Wrap
                    text: page.networkRatesValid ? qsTr("%n measured interface(s)", "", page.connectedInterfaces.length)
                        : page.sampleState(page.networkMeta, Math.max(page.monitorMs, 2000) * 3) === "ready"
                            ? page.connectedInterfaces.length ? Status.label("loading")
                                : page.interfaces.length ? Status.label("disconnected") : qsTr("No network interfaces to measure")
                            : page.metricState(page.networkMonitor, page.networkMeta, NaN, Math.max(page.monitorMs, 2000) * 3, "missing")
                }
                Components.TelemetryChart {
                    Layout.fillWidth: true
                    theme: page.theme
                    uiScale: page.uiScale
                    title: qsTr("Network throughput")
                    buffer: page.history
                    preferences: page.preferences
                    active: page.samplingVisible && page.networkRatesValid && visible
                    showRangeSelector: false
                    visible: page.networkRatesValid
                    plotHeight: 86
                    unit: qsTr("MiB/s")
                    ceiling: 0
                    series: [
                        {key: "networkRx", label: qsTr("Receive (RX)"), tint: page.theme.network},
                        {key: "networkTx", label: qsTr("Transmit (TX)"), tint: page.theme.memory}
                    ]
                }
                OverviewAction { text: qsTr("Network details"); onClicked: page.openResourcesRequested("network") }
            }
        }

        Components.SurfaceCard {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Quick Access")

            Flow {
                Layout.fillWidth: true
                spacing: page.theme.tokens.spaceSm

                OverviewAction {
                    objectName: "overviewOpenProcessesButton"
                    text: qsTr("Processes")
                    onClicked: page.openResourcesRequested("processes")
                }
                OverviewAction {
                    objectName: "overviewOpenAllServicesButton"
                    text: qsTr("All services")
                    onClicked: page.openServicesRequested("all")
                }
                OverviewAction {
                    objectName: "overviewOpenLogsButton"
                    text: qsTr("System Logs")
                    onClicked: page.openLogsRequested()
                }
                OverviewAction {
                    visible: page.driverUpdatesAvailable
                    text: qsTr("Driver updates available")
                    onClicked: page.openDriversRequested()
                }
                OverviewAction {
                    objectName: "overviewOpenSystemButton"
                    text: qsTr("System Information")
                    onClicked: page.openSystemRequested()
                }
            }
        }
    }
}
