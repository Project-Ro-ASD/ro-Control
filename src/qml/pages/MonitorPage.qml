import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }
    required property var systemInfo
    required property var cpuMonitor
    required property var gpuMonitor
    required property var ramMonitor
    required property var fanController
    required property var nvidiaDetector
    property var powerController: null
    property var uiPreferences: null
    objectName: "liveTelemetryPage"
    property var sharedHistory: null
    property bool windowVisible: true
    property var diskMonitor: null
    property var networkMonitor: null
    property string currentView: "cpu"
    property string networkId: ""
    property string storageId: ""
    readonly property var historyBuffer: sharedHistory ?? standaloneHistory
    readonly property string storageHistoryKey: storageId && selectedStorage
        ? historyBuffer.diskIdentity(selectedStorage) : ""
    readonly property var resources: [
        {id: "cpu", label: qsTr("CPU"), icon: "cpu", key: "cpu", tint: theme.cpu},
        {id: "gpu", label: qsTr("GPU"), icon: "video-display", key: "gpu", tint: theme.gpu},
        {id: "memory", label: qsTr("Memory"), icon: "media-memory", key: "ram", tint: theme.memory},
        {id: "storage", label: qsTr("Storage"), icon: "drive-harddisk", key: "disk", tint: theme.storage},
        {id: "network", label: qsTr("Network"), icon: "office-chart-line", key: "network", tint: theme.network}
    ]
    readonly property var resource: resources.find(row => row.id === currentView) ?? resources[0]
    readonly property var networkRows: currentView === "network"
        ? Array.from(networkMonitor?.interfaces ?? []).filter(row => row.kind !== "loopback") : []
    readonly property var storageRows: currentView === "storage"
        ? Array.from(diskMonitor?.metrics?.blockDevices ?? []).filter(row => row.kind === "physical") : []
    readonly property var selectedNetwork: networkId ? networkRows.find(row => page.interfaceId(row) === networkId) : undefined
    readonly property var selectedStorage: storageRows.find(row => row.name === storageId)
        ?? (storageId ? undefined : storageRows[0])
    property string monitoredGpuId: ""
    property double pendingTerminationStart: 0
    property string pendingTerminationGpu: ""
    readonly property var controlGpuMetrics: page.gpuMonitor?.metrics ?? ({})
    readonly property var inventory: Array.from(page.gpuMonitor?.monitoringDevices ?? page.gpuMonitor?.gpuDevices ?? [])
        .filter(device => device.uuid && device.uuid !== "N/A" && device.name)
    readonly property string effectiveGpuId: inventory.some(row => row.uuid === monitoredGpuId) ? monitoredGpuId
        : (inventory.some(device => device.uuid === controlGpuMetrics.hardwareId)
            ? controlGpuMetrics.hardwareId : (inventory[0]?.uuid ?? ""))
    readonly property var monitoredGpu: {
        const current = controlGpuMetrics;
        return effectiveGpuId && gpuMonitor?.monitoringMetrics
            ? gpuMonitor.monitoringMetrics(effectiveGpuId) : current;
    }
    readonly property var hybridGraphics: page.gpuMonitor?.hybridGraphics ?? ({})
    readonly property var hardwareCompatibility: page.gpuMonitor?.hardwareCompatibility ?? ({})
    readonly property bool isMonitoringActive: page.visible && page.windowVisible
    onIsMonitoringActiveChanged: {
        if (page.gpuMonitor && typeof page.gpuMonitor.setMonitoringActive === "function")
            page.gpuMonitor.setMonitoringActive(page.isMonitoringActive && page.currentView === "gpu");
    }
    onCurrentViewChanged: {
        if (typeof page.gpuMonitor?.setMonitoringActive === "function")
            page.gpuMonitor.setMonitoringActive(page.isMonitoringActive && page.currentView === "gpu");
    }
    onEffectiveGpuIdChanged: {
        if (page.gpuMonitor && typeof page.gpuMonitor.setMonitoredGpuId === "function")
            page.gpuMonitor.setMonitoredGpuId(page.effectiveGpuId);
    }
    property var healthGuard: null

    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0
    property bool telemetryRefreshAnimating: false
    property int telemetryRefreshStep: 0
    readonly property var cpuMetrics: page.isMonitoringActive && page.cpuMonitor ? (page.cpuMonitor.metrics || {}) : ({})
    readonly property var ramMetrics: page.isMonitoringActive && page.ramMonitor ? (page.ramMonitor.metrics || {}) : ({})
    readonly property var gpuMetrics: page.gpuMonitor ? (page.gpuMonitor.metrics || {}) : ({})
    readonly property var batteryMetrics: page.isMonitoringActive && page.cpuMonitor ? (page.cpuMonitor.batteryMetrics || {}) : ({})
    property int pendingTerminationPid: -1
    property string pendingTerminationName: ""
    property bool showAllGpuProcesses: false
    property string terminationError: ""

    readonly property color bgColor: theme.card
    readonly property color cardColor: theme.cardStrong
    readonly property color borderColor: theme && theme.border ? theme.border : (page.darkMode ? theme.border : theme.textMuted)
    readonly property color textColor: theme.text
    readonly property color softTextColor: theme && theme.textSoft ? theme.textSoft : (theme.textMuted)
    readonly property color infoBg: theme.infoBg
    readonly property color accentColor: theme.accentA
    readonly property color successColor: theme.success
    readonly property color activeCardColor: theme.cardStrong
    readonly property int summaryCardHeight: Math.round(152 * page.uiScale)
    readonly property bool nvidiaGpuDetected: page.nvidiaDetector && page.nvidiaDetector.gpuFound
    readonly property bool gpuTelemetryAvailable: page.nvidiaGpuDetected && page.gpuMonitor && page.gpuMonitor.available

    function formatTemp(value) {
        if (value > 0)
            return value + " °C";
        if (page.systemInfo && page.systemInfo.virtualMachine)
            return qsTr("VM sensor unavailable");
        return qsTr("Unavailable");
    }

    function safeText(value) {
        return value && value.length > 0 ? value : qsTr("Unavailable");
    }

    function deviceTypeLabel() {
        if (!page.systemInfo)
            return qsTr("Unavailable");
        return page.systemInfo.deviceType && page.systemInfo.deviceType.length > 0
               ? page.systemInfo.deviceType
               : qsTr("Unavailable");
    }

    function localizeGpuName(name) {
        if (!name || name.toString().trim().length === 0)
            return "";
        return page.systemInfo ? page.systemInfo.localizeGpuName(name) : name;
    }

    function gpuUnavailableMessage() {
        if (!page.nvidiaGpuDetected)
            return qsTr("No NVIDIA GPU detected. CPU and memory monitoring remain available; NVIDIA telemetry, power controls, and process monitoring are disabled.");
        if (page.gpuMonitor && page.gpuMonitor.statusMessage.length > 0)
            return page.gpuMonitor.statusMessage;
        return qsTr("NVIDIA GPU telemetry is unavailable. Check the driver and session permissions, then refresh.");
    }

    function modeTitle(mode) {
        switch (mode) {
        case "silent": return qsTr("Silent (Acoustic)");
        case "balanced": return qsTr("Balanced (Optimized)");
        case "performance": return qsTr("Performance (High Cooling)");
        case "manual": return qsTr("Manual (Fixed Speed)");
        case "custom": return qsTr("Custom Curve");
        case "auto":
        default: return qsTr("Auto (VBIOS / Driver)");
        }
    }

    function modeBadgeText() {
        if (page.fanController && page.fanController.safetyOverrideActive)
            return qsTr("SAFETY OVERRIDE 100%");
        if (!page.fanController || !page.fanController.supported)
            return qsTr("HARDWARE AUTO");
        if (!page.fanController.controlSupported)
            return qsTr("HARDWARE MANAGED");
        return page.fanController.fanMode.toUpperCase();
    }

    function refreshTelemetry() {
        if (!page.visible || !page.windowVisible || page.telemetryRefreshAnimating)
            return;
        page.telemetryRefreshAnimating = true;
        page.telemetryRefreshStep = 0;
        telemetryRefreshQueue.restart();
    }

    function refreshTelemetryStep() {
        if (!page.visible || !page.windowVisible) {
            page.telemetryRefreshAnimating = false;
            return;
        }
        if (page.telemetryRefreshStep === 0 && page.ramMonitor) {
            page.ramMonitor.start();
            page.ramMonitor.refresh();
        } else if (page.telemetryRefreshStep === 1 && page.cpuMonitor) {
            page.cpuMonitor.start();
            page.cpuMonitor.refresh();
        } else if (page.telemetryRefreshStep === 2 && page.gpuMonitor) {
            page.gpuMonitor.start();
            page.gpuMonitor.requestRefresh();
        } else if (page.telemetryRefreshStep === 3 && page.fanController) {
            page.fanController.start();
            page.fanController.refresh();
        } else if (page.telemetryRefreshStep === 4 && page.diskMonitor) {
            page.diskMonitor.requestRefresh();
        } else if (page.telemetryRefreshStep === 5 && page.networkMonitor) {
            page.networkMonitor.refresh();
        }

        page.telemetryRefreshStep += 1;
        if (page.telemetryRefreshStep < 6) {
            telemetryRefreshQueue.restart();
        } else {
            telemetryRefreshPulse.restart();
        }
    }

    function mib(bytes) {
        return Number.isFinite(bytes) ? bytes / 1048576 : undefined;
    }

    function metric(meta, value, unit) {
        if (meta?.status === "suspended")
            return qsTr("Suspended");
        if (meta?.status === "stale")
            return qsTr("Stale");
        if (meta?.status === "loading")
            return qsTr("Waiting for data");
        if (!meta || meta.status === "missing")
            return qsTr("No sample");
        if (!meta.valid)
            return qsTr("Unavailable");
        if (!Number.isFinite(value))
            return qsTr("Unsupported");
        const formatted = value.toLocaleString(Qt.locale(), "f", value % 1 ? 1 : 0);
        return unit.length ? qsTr("%1 %2").arg(formatted).arg(unit) : formatted;
    }

    function gpuClassLabel(gpuClass) {
        if (gpuClass === "integrated")
            return qsTr("Integrated");
        if (gpuClass === "discrete")
            return qsTr("Discrete");
        if (gpuClass === "virtual")
            return qsTr("Virtual");
        return qsTr("Unknown");
    }

    function compatibilityStatusLabel(status) {
        if (status === "supported")
            return qsTr("Supported");
        if (status === "limited")
            return qsTr("Limited");
        if (status === "unavailable")
            return qsTr("Unavailable");
        if (status === "unsupported")
            return qsTr("Unsupported");
        return qsTr("Unknown");
    }

    function interfaceId(row) {
        return historyBuffer.interfaceIdentity(row);
    }

    function networkTrace() {
        if (networkId && !selectedNetwork)
            return [];
        const id = selectedNetwork ? interfaceId(selectedNetwork) : "";
        return [
            {key: id ? "rx:" + id : "networkRx", label: qsTr("Receive (RX)"), tint: theme.network},
            {key: id ? "tx:" + id : "networkTx", label: qsTr("Transmit (TX)"), tint: theme.memory}
        ];
    }

    Components.TelemetryBuffer {
        id: standaloneHistory
        active: !page.sharedHistory && page.isMonitoringActive
        cpuMonitor: page.cpuMonitor
        gpuMonitor: page.gpuMonitor
        ramMonitor: page.ramMonitor
        diskMonitor: page.diskMonitor
        networkMonitor: page.networkMonitor
        gpuIdentity: page.effectiveGpuId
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
                title: qsTr("Live Telemetry")
            }

            GridLayout {
                id: workspace
                Layout.fillWidth: true
                columns: width > 640 * page.uiScale ? 2 : 1
                columnSpacing: page.theme.tokens.spaceMd
                rowSpacing: page.theme.tokens.spaceMd

                GridLayout {
                    Layout.fillWidth: workspace.columns === 1
                    Layout.alignment: Qt.AlignTop
                    columns: workspace.columns === 2 ? 1 : Math.max(1, Math.floor(workspace.width / 135))
                    Repeater {
                        model: page.resources
                        Components.NavigationItem {
                            required property var modelData
                            objectName: "telemetry-resource-" + modelData.id
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            theme: page.theme
                            uiScale: page.uiScale
                            iconName: modelData.icon
                            title: modelData.label
                            selected: page.currentView === modelData.id
                            onClicked: page.currentView = modelData.id
                        }
                    }
                }

                Components.SurfaceCard {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    theme: page.theme
                    uiScale: page.uiScale

                    Components.ThemedComboBox {
                        Layout.fillWidth: true
                        visible: page.currentView === "gpu" && page.inventory.length > 0
                        theme: page.theme
                        uiScale: page.uiScale
                        Accessible.name: qsTr("GPU to monitor")
                        model: visible ? page.inventory : []
                        textRole: "name"
                        valueRole: "uuid"
                        currentIndex: count ? indexOfValue(page.effectiveGpuId) : -1
                        onActivated: page.monitoredGpuId = currentValue
                    }

                    Components.ThemedComboBox {
                        Layout.fillWidth: true
                        visible: page.currentView === "network" && count > 1
                        theme: page.theme
                        uiScale: page.uiScale
                        Accessible.name: qsTr("Network interface to monitor")
                        model: [{id: "", label: qsTr("All network interfaces")}].concat(
                            page.networkRows.filter(row => page.interfaceId(row)).map(row => ({id: page.interfaceId(row), label: row.name})))
                        textRole: "label"
                        valueRole: "id"
                        currentIndex: count ? indexOfValue(page.networkId) : -1
                        onActivated: page.networkId = currentValue
                    }

                    Components.TelemetryChart {
                        Layout.fillWidth: true
                        theme: page.theme
                        uiScale: page.uiScale
                        title: page.currentView !== "storage" ? page.resource.label : page.storageId
                            ? qsTr("Disk activity · %1").arg(page.storageId) : qsTr("Peak physical disk activity")
                        plotHeight: 220
                        buffer: page.sharedHistory ?? standaloneHistory
                        preferences: page.uiPreferences
                        active: page.isMonitoringActive
                        unit: page.currentView === "network" ? qsTr("MiB/s") : "%"
                        ceiling: page.currentView === "network" ? 0 : 100
                        series: !active ? [] : page.currentView === "network" ? page.networkTrace()
                            : page.currentView === "storage" && page.storageId
                                ? (page.storageHistoryKey ? [{key: "disk:" + page.storageHistoryKey, label: page.storageId, tint: page.theme.storage}] : [])
                                : [{key: page.resource.key, label: title, tint: page.resource.tint}]
                    }
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                visible: page.currentView === "cpu" || page.currentView === "memory"
                title: qsTr("Current measurements")

                Repeater {
                    model: !page.isMonitoringActive ? [] : page.currentView === "cpu" ? [
                        {label: qsTr("CPU usage"), value: page.metric(page.cpuMetrics.meta, page.cpuMetrics.usagePercent, "%")},
                        {label: qsTr("Clock frequency"), value: page.metric(page.cpuMetrics.hardware?.meta, page.cpuMetrics.hardware?.frequencyMHz, "MHz")},
                        {label: qsTr("Temperature"), value: page.metric(page.cpuMetrics.temperatureMeta, page.cpuMetrics.temperatureC, "°C")},
                        {label: qsTr("Load average (1 / 5 / 15 min)"), value: ["load1", "load5", "load15"].map(key =>
                            page.metric(page.cpuMetrics.meta, page.cpuMetrics[key], "")).join(" / ")},
                        {label: qsTr("CPU package power"), value: page.metric(page.cpuMetrics.hardware?.meta,
                            (page.sharedHistory ?? standaloneHistory).sum(
                                Array.from(page.cpuMetrics.hardware?.energyDomains ?? []).filter(row => /^package[-_ ]?\d*$/.test(row.name)), "powerW"), "W")}
                    ] : page.currentView === "memory" ? [
                        {label: qsTr("Usage"), value: page.metric(page.ramMetrics.meta, page.ramMetrics.usagePercent, "%")},
                        {label: qsTr("Used RAM"), value: page.metric(page.ramMetrics.meta, page.mib(page.ramMetrics.usedBytes), "MiB")},
                        {label: qsTr("Available RAM"), value: page.metric(page.ramMetrics.meta, page.mib(page.ramMetrics.availableBytes), "MiB")},
                        {label: qsTr("Cache"), value: page.metric(page.ramMetrics.meta, page.mib(page.ramMetrics.cacheBytes), "MiB")},
                        {label: qsTr("Buffers"), value: page.metric(page.ramMetrics.meta, page.mib(page.ramMetrics.bufferBytes), "MiB")},
                        {label: qsTr("Swap used / total"), value: ["swapUsedBytes", "swapTotalBytes"].map(key =>
                            page.metric(page.ramMetrics.meta, page.mib(page.ramMetrics[key]), "MiB")).join(" / ")},
                        {label: qsTr("ZRAM allocated"), value: page.metric(page.ramMetrics.meta, page.mib(page.ramMetrics.zram?.allocatedBytes), "MiB")},
                        {label: qsTr("ZRAM compression ratio"), value: page.metric(page.ramMetrics.meta, page.ramMetrics.zram?.compressionRatio, "×")},
                        {label: qsTr("zswap"), value: typeof page.ramMetrics.zswapEnabled === "boolean" ? (page.ramMetrics.zswapEnabled ? qsTr("Enabled") : qsTr("Inactive")) : qsTr("Unavailable")},
                        {label: qsTr("Memory pressure (10 s)"), value: page.metric(page.ramMetrics.meta, page.ramMetrics.pressure?.some?.avg10Percent, "%")}
                    ] : []
                    Components.InfoRow {
                        required property var modelData
                        Layout.fillWidth: true
                        theme: page.theme
                        label: modelData.label
                        value: modelData.value
                        numeric: true
                    }
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                visible: page.currentView === "storage"
                title: qsTr("Physical device details")

                Components.ThemedComboBox {
                    Layout.fillWidth: true
                    theme: page.theme
                    uiScale: page.uiScale
                    visible: page.storageRows.length > 0
                    Accessible.name: qsTr("Storage device")
                    valueRole: "name"
                    model: [{name: "", label: qsTr("All physical disks")}].concat(
                        page.storageRows.map(device => ({name: device.name, label: device.name})))
                    textRole: "label"
                    currentIndex: count ? indexOfValue(page.storageId) : -1
                    onActivated: page.storageId = currentValue
                }

                Components.EmptyState {
                    Layout.fillWidth: true
                    visible: !page.selectedStorage
                    theme: page.theme
                    text: qsTr("No physical disk telemetry is available.")
                }

                Components.InfoRow {
                    Layout.fillWidth: true
                    visible: !!page.selectedStorage
                    theme: page.theme
                    label: qsTr("Device measurements")
                    value: page.selectedStorage?.name ?? ""
                }
                Components.EmptyState {
                    Layout.fillWidth: true
                    visible: !!page.selectedStorage && !!page.storageId && !page.storageHistoryKey
                    theme: page.theme
                    text: qsTr("Device history requires a verified disk identity.")
                }

                Repeater {
                    model: !page.selectedStorage ? [] : [
                        {label: qsTr("Disk activity"), key: "ioBusyPercent", unit: "%"},
                        {label: qsTr("Read speed"), key: "readBytesPerSec", unit: "MiB/s", scale: 1048576},
                        {label: qsTr("Write speed"), key: "writeBytesPerSec", unit: "MiB/s", scale: 1048576},
                        {label: qsTr("Read IOPS"), key: "readIops", unit: "IOPS"},
                        {label: qsTr("Write IOPS"), key: "writeIops", unit: "IOPS"},
                        {label: qsTr("Read latency"), key: "readLatencyMs", unit: "ms"},
                        {label: qsTr("Write latency"), key: "writeLatencyMs", unit: "ms"},
                        {label: qsTr("Temperature"), key: "temperatureC", unit: "°C"}
                    ]
                    Components.InfoRow {
                        required property var modelData
                        Layout.fillWidth: true
                        theme: page.theme
                        label: modelData.label
                        value: {
                            const device = page.selectedStorage;
                            const raw = modelData.key === "temperatureC" ? device?.temperatureC : device?.io?.[modelData.key];
                            return page.metric(page.diskMonitor?.metrics?.meta, raw / (modelData.scale ?? 1), modelData.unit);
                        }
                        numeric: true
                    }
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                visible: page.currentView === "network"
                title: qsTr("Network interfaces")
                Components.EmptyState {
                    Layout.fillWidth: true
                    visible: !page.networkRows.length
                    theme: page.theme
                    text: qsTr("No network interface telemetry is available.")
                }
                Repeater {
                    model: page.selectedNetwork ? [page.selectedNetwork] : page.networkRows
                    Components.InfoRow {
                        required property var modelData
                        Layout.fillWidth: true
                        theme: page.theme
                        label: modelData.name
                        value: [
                            modelData.kind,
                            page.metric(page.networkMonitor?.metrics?.meta, modelData.linkSpeedMbps, "Mbit/s"),
                            qsTr("RX errors: %1 · TX errors: %2").arg(modelData.rxErrors).arg(modelData.txErrors)
                        ].filter(Boolean).join(" · ")
                    }
                }
            }

            Rectangle {
                visible: page.currentView === "gpu" && page.nvidiaGpuDetected && !page.gpuTelemetryAvailable
                Layout.fillWidth: true
                implicitHeight: unavailableGpuLabel.implicitHeight + 24
                radius: Style.RoTokens.radiusSm
                color: page.infoBg
                border.width: 1
                border.color: page.borderColor
                Label {
                    id: unavailableGpuLabel
                    anchors.fill: parent
                    anchors.margins: Style.RoTokens.spaceMd
                    text: page.gpuUnavailableMessage()
                    color: page.textColor
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.WordWrap
                }
            }

            Components.ActionButton {
                theme: page.theme
                compact: true
                text: page.telemetryRefreshAnimating ? qsTr("Refreshing telemetry…") : qsTr("Refresh telemetry")
                enabled: !page.telemetryRefreshAnimating
                onClicked: page.refreshTelemetry()
            }

            // GPU Performance & Power Telemetry Section (4 Tiles in 1 Row)
            Components.SectionPanel {
                Layout.fillWidth: true
                theme: page.theme
                title: qsTr("GPU devices")
                visible: page.currentView === "gpu"

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: page.textColor
                    text: {
                        const controlId = page.controlGpuMetrics.hardwareId || "";
                        const monitoredId = page.monitoredGpu.hardwareId || page.effectiveGpuId || "";
                        const sameTarget = controlId.length > 0 && controlId === monitoredId;
                        const controlLabel = page.controlGpuMetrics.pciAddress || controlId || qsTr("Unavailable");
                        const targetNote = sameTarget
                            ? qsTr(" (active fan/power control target)")
                            : qsTr(" (monitoring only; fan/power controls remain bound to control target)");
                        return qsTr("Monitoring: %1 [%2] · %3%4\nFan & power control target: %5")
                            .arg(page.monitoredGpu.name || qsTr("Unavailable"))
                            .arg(page.gpuClassLabel(page.monitoredGpu.gpuClass))
                            .arg([page.monitoredGpu.pciAddress, monitoredId].filter(id => !!id).join(" · ") || qsTr("Unavailable"))
                            .arg(targetNote)
                            .arg(controlLabel);
                    }
                }

                Label {
                    objectName: "gpuProviderTelemetry"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: page.softTextColor
                    text: {
                        const gpu = page.monitoredGpu;
                        const memoryKind = gpu.memoryKind === "framebuffer" ? qsTr("Framebuffer")
                                         : gpu.memoryKind === "shared" ? qsTr("Shared system memory")
                                         : gpu.memoryKind === "dedicated" ? qsTr("Dedicated GPU memory")
                                         : gpu.memoryKind === "driver-reported" ? qsTr("Driver-reported memory")
                                         : qsTr("Memory type unavailable");
                        const value = (reading, unit) => gpu.meta?.status === "suspended"
                            ? qsTr("Suspended")
                            : (gpu.inventoryOnly && gpu.meta?.status !== "stale"
                                ? qsTr("Unsupported") : page.metric(gpu.meta, reading, unit));
                        const items = [
                            qsTr("Vendor: %1").arg(gpu.vendor || qsTr("Unavailable")),
                            qsTr("Class: %1").arg(page.gpuClassLabel(gpu.gpuClass)),
                            qsTr("Provider: %1").arg(gpu.providerId || qsTr("Unavailable")),
                            qsTr("Driver: %1").arg(gpu.driver || qsTr("Unavailable")),
                            qsTr("Kernel module: %1").arg(gpu.kernelModule || qsTr("Unavailable")),
                            qsTr("Power state: %1").arg(gpu.runtimePowerStatus || qsTr("unknown")),
                            qsTr("Status: %1").arg(gpu.meta?.status === "suspended" ? qsTr("Suspended (power saving)")
                                : gpu.meta?.status === "stale" ? qsTr("Stale")
                                : gpu.providerStatus === "degraded" ? qsTr("Limited")
                                : gpu.inventoryOnly ? qsTr("Telemetry unsupported")
                                : gpu.meta?.valid ? qsTr("Available") : qsTr("Unavailable")),
                            qsTr("%1: %2 / %3").arg(gpu.memoryScope === "driver-vram" && gpu.memoryKind === "shared"
                                ? qsTr("Shared memory (driver-reported VRAM)") : memoryKind)
                                .arg(value(gpu.memoryUsedMiB ?? gpu.vramUsedMiB ?? gpu.driverVramUsedMiB, "MiB"))
                                .arg(value(gpu.memoryTotalMiB ?? gpu.vramTotalMiB ?? gpu.driverVramTotalMiB, "MiB")),
                            gpu.providerId === "intel.xe"
                                ? qsTr("GT0 active: %1").arg(value(gpu.graphicsActivePercent, "%"))
                                : qsTr("Utilization: %1").arg(value(gpu.utilizationPercent, "%")),
                            qsTr("Temperature: %1").arg(value(gpu.temperatureC, "°C")),
                            qsTr("Graphics clock: %1").arg(value(gpu.graphicsClockMHz, "MHz")),
                            qsTr("Memory clock: %1").arg(value(gpu.memoryClockMHz, "MHz")),
                            qsTr("Power: %1").arg(value(gpu.powerDrawW, "W")),
                            qsTr("Fan: %1 / %2").arg(value(gpu.fanSpeedPercent, "%")).arg(value(gpu.fanRpm, "RPM")),
                            ...Array.from(gpu.temperatureSensors ?? [], sensor => qsTr("%1 (%2): %3")
                                .arg(sensor.label || qsTr("Temperature sensor")).arg(sensor.source)
                                .arg(value(sensor.temperatureC, "°C")))
                        ];
                        if (gpu.providerError && gpu.providerError.length > 0)
                            items.push(qsTr("Note: %1").arg(gpu.providerError));
                        return items.join("\n");
                    }
                }

                Label {
                    objectName: "hybridGraphicsSummary"
                    visible: !!(page.hybridGraphics && page.hybridGraphics.topology && page.hybridGraphics.topology !== "none")
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: page.softTextColor
                    font.pixelSize: Math.round(12 * page.uiScale)
                    text: {
                        const h = page.hybridGraphics || {};
                        const opts = Array.from(h.operatingOptions || [])
                            .map(o => qsTr("%1: %2").arg(o.label || o.id).arg(page.compatibilityStatusLabel(o.status)))
                            .join(" · ");
                        const compat = page.hardwareCompatibility || {};
                        const parts = [
                            qsTr("Graphics topology: %1").arg(h.isHybrid ? qsTr("Hybrid (iGPU + dGPU)") : (h.topology || qsTr("unknown"))),
                            qsTr("Session: %1").arg(h.sessionType || qsTr("unknown")),
                            qsTr("Render offload: %1").arg(page.compatibilityStatusLabel(h.renderOffloadStatus)),
                            qsTr("MUX switch: %1").arg(h.muxSwitchState || qsTr("unknown"))
                        ];
                        if (compat.overallStatus)
                            parts.push(qsTr("Compatibility: %1").arg(page.compatibilityStatusLabel(compat.overallStatus)));
                        if (opts.length > 0)
                            parts.push(qsTr("Operating options (read-only): %1").arg(opts));
                        return parts.join("  •  ");
                    }
                }
            }

            Components.DisclosureButton {
                id: extraHistory
                visible: page.showAdvancedInfo
                theme: page.theme
                caption: qsTr("Additional metric histories")
            }

            Components.TelemetryHistory {
                Layout.fillWidth: true
                visible: extraHistory.visible && extraHistory.checked
                theme: page.theme
                preferences: page.uiPreferences
                sharedBuffer: page.sharedHistory
                cpuMonitor: page.cpuMonitor
                gpuMonitor: page.gpuMonitor
                ramMonitor: page.ramMonitor
                diskMonitor: page.diskMonitor
                networkMonitor: page.networkMonitor
                gpuIdentity: page.effectiveGpuId
                active: page.windowVisible && page.visible && visible
            }

            Components.SectionPanel {
                Layout.fillWidth: true
                theme: page.theme
                title: qsTr("Processor topology and per-core usage")
                visible: page.currentView === "cpu"

                Components.DisclosureButton {
                    id: showDetails
                    theme: page.theme
                    caption: qsTr("Logical processors")
                }

                Loader {
                    Layout.fillWidth: true
                    active: page.windowVisible && page.visible && showDetails.checked
                    visible: active
                    sourceComponent: ColumnLayout {
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.textColor
                            text: {
                                const cpu = page.cpuMetrics.hardware;
                                return [
                                    qsTr("Packages: %1 · Cores: %2 · Threads: %3")
                                        .arg(page.metric(cpu?.meta, cpu?.packageCount, ""))
                                        .arg(page.metric(cpu?.meta, cpu?.coreCount, ""))
                                        .arg(page.metric(cpu?.meta, cpu?.threadCount, "")),
                                    qsTr("CPU frequency: %1").arg(page.metric(cpu?.meta, cpu?.frequencyMHz, "MHz"))
                                ].join("\n");
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.softTextColor
                            text: {
                                const hardware = page.cpuMetrics.hardware;
                                const processors = Array.from(page.cpuMetrics.logicalProcessors ?? []);
                                const topology = new Map(Array.from(hardware?.processors ?? []).map(cpu => [cpu.id, cpu]));
                                if (!processors.length)
                                    return qsTr("Logical processors: %1").arg(page.metric(page.cpuMetrics.meta, undefined, ""));
                                return processors.map(cpu => qsTr("CPU %1: %2 · %3 · Package %4 / Core %5")
                                    .arg(cpu.id).arg(page.metric(page.cpuMetrics.meta, cpu.usagePercent, "%"))
                                    .arg(page.metric(hardware?.meta, topology.get(cpu.id)?.frequencyMHz, "MHz"))
                                    .arg(page.metric(hardware?.meta, topology.get(cpu.id)?.packageId, ""))
                                    .arg(page.metric(hardware?.meta, topology.get(cpu.id)?.coreId, ""))).join("  •  ");
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.textColor
                            text: {
                                const snapshot = page.batteryMetrics;
                                if (!snapshot.meta?.valid)
                                    return qsTr("Batteries: %1").arg(page.metric(snapshot.meta, undefined, ""));
                                const batteries = Array.from(snapshot.batteries ?? []);
                                const lines = batteries.map(battery => qsTr("%1 · Charge %2 · Power %3 · Energy %4 · Health %5 · Cycles %6")
                                    .arg(battery.id).arg(page.metric(snapshot.meta, battery.chargePercent, "%"))
                                    .arg(page.metric(snapshot.meta, battery.powerW, "W"))
                                    .arg(page.metric(snapshot.meta, battery.energyWh, "Wh"))
                                    .arg(page.metric(snapshot.meta, battery.healthPercent, "%"))
                                    .arg(page.metric(snapshot.meta, battery.cycleCount, "")));
                                if (!lines.length)
                                    lines.push(qsTr("No batteries detected"));
                                if (snapshot.acOnline !== undefined)
                                    lines.push(snapshot.acOnline ? qsTr("External power connected") : qsTr("External power disconnected"));
                                return lines.join("\n");
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: gpuPerfLayout.implicitHeight + 24
                visible: page.currentView === "gpu" && page.showAdvancedInfo && page.gpuTelemetryAvailable

                ColumnLayout {
                    id: gpuPerfLayout
                    anchors.fill: parent
                    anchors.margins: Style.RoTokens.spaceMd
                    spacing: Style.RoTokens.spaceMd

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Control target telemetry")
                            color: page.textColor
                            font.pixelSize: Math.round(18 * page.uiScale)
                            font.weight: Font.DemiBold
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: width > 920 ? 4 : (width > 560 ? 2 : 1)
                        columnSpacing: 8
                        rowSpacing: 8

                        Repeater {
                            model: [
                                {
                                    title: qsTr("Core / Memory Clocks"),
                                    value: (page.gpuMonitor && page.gpuMonitor.graphicsClockMHz > 0)
                                           ? (page.gpuMonitor.graphicsClockMHz + " MHz • " + page.gpuMonitor.memoryClockMHz + " MHz")
                                           : qsTr("Dynamic Clock")
                                },
                                {
                                    title: qsTr("Power Draw / TDP Limit"),
                                    value: (page.gpuMonitor && page.gpuMonitor.powerDrawW > 0)
                                           ? (page.gpuMonitor.powerDrawW.toFixed(1) + " W / " + page.gpuMonitor.powerLimitW.toFixed(0) + " W")
                                           : qsTr("Dynamic Power")
                                },
                                {
                                    title: qsTr("VRAM Allocation"),
                                    value: (page.gpuMonitor && page.gpuMonitor.memoryTotalMiB > 0)
                                           ? (page.gpuMonitor.memoryUsedMiB + " / " + page.gpuMonitor.memoryTotalMiB + " MiB (" + page.gpuMonitor.memoryUsagePercent + "%)")
                                           : qsTr("Unavailable")
                                },
                                {
                                    title: qsTr("Thermals & Hotspot"),
                                    value: (page.gpuMonitor && page.gpuMonitor.temperatureC > 0)
                                           ? (qsTr("Core: %1°C").arg(page.gpuMonitor.temperatureC) +
                                              (page.gpuMonitor.hotspotTemperatureC > 0 ? qsTr(" • Hotspot: %1°C").arg(page.gpuMonitor.hotspotTemperatureC) : "") +
                                              (page.gpuMonitor.memoryTemperatureC > 0 ? qsTr(" • VRAM: %1°C").arg(page.gpuMonitor.memoryTemperatureC) : ""))
                                           : (page.gpuMonitor && page.gpuMonitor.temperatureC > 0 ? page.formatTemp(page.gpuMonitor.temperatureC) : qsTr("Unavailable"))
                                }
                            ]

                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: Math.round(64 * page.uiScale)
                                radius: Style.RoTokens.radiusSm
                                color: page.bgColor
                                border.width: 1
                                border.color: page.borderColor

                                Column {
                                    anchors.fill: parent
                                    anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                    spacing: Math.round(3 * page.uiScale)

                                    Label {
                                        width: parent.width
                                        text: modelData.title
                                        color: page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }

                                    Label {
                                        width: parent.width
                                        text: modelData.value
                                        color: page.textColor
                                        font.pixelSize: Math.round(13 * page.uiScale)
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // GPU Power & TDP Management Section
            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: powerArea.implicitHeight + 24
                visible: page.powerController !== null && (page.powerController.supported
                                                           || page.powerController.systemPowerProfileSupported)

                ColumnLayout {
                    id: powerArea
                    anchors.fill: parent
                    anchors.margins: Style.RoTokens.spaceMd
                    spacing: Style.RoTokens.spaceMd

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            Layout.fillWidth: true
                            text: page.powerController && page.powerController.supported
                                  ? qsTr("GPU Power & Performance Management")
                                  : qsTr("Power & Performance Management")
                            color: page.textColor
                            font.pixelSize: Math.round(18 * page.uiScale)
                            font.weight: Font.DemiBold
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceMd

                        Rectangle {
                            visible: page.powerController && page.powerController.supported
                            Layout.maximumWidth: page.width <= 560 ? 0 : implicitWidth
                            implicitHeight: Math.round(30 * page.uiScale)
                            implicitWidth: currentDrawRow.implicitWidth + Math.round(16 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: page.bgColor
                            border.width: 1
                            border.color: page.borderColor

                            RowLayout {
                                id: currentDrawRow
                                anchors.centerIn: parent
                                spacing: Style.RoTokens.spaceXs

                                Label {
                                    text: qsTr("Draw:")
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    font.weight: Font.Medium
                                }

                                Label {
                                    text: (page.powerController ? page.powerController.currentPowerDrawW.toFixed(1) : "0.0") + " W"
                                    color: page.textColor
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        Rectangle {
                            visible: page.powerController && page.powerController.controlSupported
                            Layout.maximumWidth: page.width <= 560 ? 0 : implicitWidth
                            implicitHeight: Math.round(30 * page.uiScale)
                            implicitWidth: powerLimitRow.implicitWidth + Math.round(16 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: page.darkMode ? theme.infoBg : theme.accentC
                            border.width: 1
                            border.color: page.darkMode ? theme.accentA : theme.accentC

                            RowLayout {
                                id: powerLimitRow
                                anchors.centerIn: parent
                                spacing: Style.RoTokens.spaceXs

                                Label {
                                    text: qsTr("Limit:")
                                    color: page.accentColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    font.weight: Font.Medium
                                }

                                Label {
                                    text: (page.powerController ? page.powerController.powerLimitW.toFixed(0) : "N/A") + " W"
                                    color: page.accentColor
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }

                        RowLayout {
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            visible: page.powerController && (page.powerController.controlSupported
                                                               || page.powerController.systemPowerProfileSupported)

                            Repeater {
                                model: [
                                    { preset: "eco", label: qsTr("Eco") },
                                    { preset: "balanced", label: qsTr("Balanced") },
                                    { preset: "performance", label: qsTr("Performance") }
                                ]

                                delegate: Button {
                                    id: powerPresetBtn
                                    required property var modelData
                                    enabled: page.powerController?.serviceAvailable === true
                                        && !page.powerController.requestInFlight
                                        && (page.powerController.controlSupported || page.powerController.systemPowerProfileSupported)
                                    implicitHeight: Math.round(34 * page.uiScale)
                                    implicitWidth: page.width <= 560 ? Math.round(84 * page.uiScale) : Math.round(96 * page.uiScale)

                                    background: Rectangle {
                                        radius: Style.RoTokens.radiusSm
                                        color: (page.powerController && page.powerController.activePreset === powerPresetBtn.modelData.preset)
                                               ? page.accentColor
                                               : page.bgColor
                                        border.width: (page.powerController && page.powerController.activePreset === powerPresetBtn.modelData.preset) ? 2 : 1
                                        border.color: (page.powerController && page.powerController.activePreset === powerPresetBtn.modelData.preset)
                                                      ? page.accentColor
                                                      : page.borderColor
                                    }

                                    contentItem: Text {
                                        text: powerPresetBtn.modelData.label
                                        color: (page.powerController && page.powerController.activePreset === powerPresetBtn.modelData.preset)
                                               ? theme.card
                                               : page.textColor
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                        font.weight: (page.powerController && page.powerController.activePreset === powerPresetBtn.modelData.preset) ? Font.Bold : Font.DemiBold
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }

                                    onClicked: {
                                        if (page.powerController) {
                                            if (!page.powerController.applyPowerPreset(powerPresetBtn.modelData.preset))
                                                page.powerController.refresh();
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // GPU Task Manager Section
            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: taskManagerLayout.implicitHeight + 24
                visible: page.currentView === "gpu" && page.showAdvancedInfo && page.gpuTelemetryAvailable

                ColumnLayout {
                    id: taskManagerLayout
                    anchors.fill: parent
                    anchors.margins: Style.RoTokens.spaceMd
                    spacing: Style.RoTokens.spaceMd

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("GPU Task Manager & Active Processes")
                            color: page.textColor
                            font.pixelSize: Math.round(18 * page.uiScale)
                            font.weight: Font.DemiBold
                        }
                        Button {
                            id: processExpansionButton
                            visible: page.gpuMonitor && page.gpuMonitor.gpuProcessCount > 4
                            implicitWidth: processExpansionContent.implicitWidth + Math.round(28 * page.uiScale)
                            implicitHeight: Math.round(36 * page.uiScale)
                            hoverEnabled: true
                            scale: down ? 0.98 : 1.0
                            Behavior on scale { NumberAnimation { duration: Style.Motion.fastMs; easing.type: Easing.OutQuad } }
                            background: Rectangle {
                                radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                                color: processExpansionButton.down
                                       ? Qt.darker(page.accentColor, 1.16)
                                       : (processExpansionButton.hovered ? theme.accentA : page.accentColor)
                                border.width: 1
                                border.color: processExpansionButton.hovered ? theme.accentA : page.accentColor

                            }
                            contentItem: RowLayout {
                                id: processExpansionContent
                                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                Text {
                                    text: page.showAllGpuProcesses ? qsTr("Show less") : qsTr("All processes")
                                    color: theme.card
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }
                                Rectangle {
                                    implicitWidth: 1
                                    implicitHeight: Math.round(16 * page.uiScale)
                                    color: Qt.rgba(theme.text.r, theme.text.g, theme.text.b, 0.3333)
                                }
                                Text {
                                    text: page.showAllGpuProcesses ? "−" : (page.gpuMonitor ? page.gpuMonitor.gpuProcessCount : 0)
                                    color: theme.card
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    font.weight: Font.Bold
                                }
                                Text {
                                    text: page.showAllGpuProcesses ? "⌃" : "⌄"
                                    color: Qt.rgba(theme.text.r, theme.text.g, theme.text.b, 0.8667)
                                    font.pixelSize: Math.round(13 * page.uiScale)
                                }
                            }
                            onClicked: page.showAllGpuProcesses = !page.showAllGpuProcesses
                        }
                    }

                    // Empty state when no GPU processes are running
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: Math.round(72 * page.uiScale)
                        radius: Style.RoTokens.radiusSm
                        color: page.bgColor
                        border.width: 1
                        border.color: page.borderColor
                        visible: !page.gpuMonitor || page.gpuMonitor.gpuProcessCount === 0

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: Style.RoTokens.spaceLg
                            spacing: Style.RoTokens.spaceMd

                            Rectangle {
                                implicitWidth: Math.round(36 * page.uiScale)
                                implicitHeight: Math.round(36 * page.uiScale)
                                Layout.preferredWidth: Math.round(36 * page.uiScale)
                                Layout.preferredHeight: Math.round(36 * page.uiScale)
                                radius: Style.RoTokens.radiusSm
                                color: page.darkMode ? theme.text : theme.cardStrong

                                Label {
                                    anchors.centerIn: parent
                                    text: "✓"
                                    color: theme.success
                                    font.pixelSize: Math.round(18 * page.uiScale)
                                    font.weight: Font.Bold
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: qsTr("No Active GPU Processes")
                                    color: page.textColor
                                    font.pixelSize: Math.round(13 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    text: qsTr("No applications are currently allocating VRAM or compute resources on this GPU.")
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }

                    // Process list table when processes exist
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm
                        visible: page.gpuMonitor && page.gpuMonitor.gpuProcessCount > 0

                        // Table header
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: Style.RoTokens.spaceMd

                            Label {
                                Layout.preferredWidth: Math.round(60 * page.uiScale)
                                text: qsTr("PID")
                                color: page.softTextColor
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.Bold
                            }

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("PROCESS NAME")
                                color: page.softTextColor
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.Bold
                            }

                            Label {
                                visible: page.width > 560
                                Layout.preferredWidth: Math.round(110 * page.uiScale)
                                text: qsTr("TYPE")
                                color: page.softTextColor
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.Bold
                            }

                            Label {
                                visible: page.width > 560
                                Layout.preferredWidth: Math.round(140 * page.uiScale)
                                text: qsTr("VRAM ALLOCATION")
                                color: page.softTextColor
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.Bold
                                horizontalAlignment: Text.AlignHCenter
                            }

                            Label {
                                Layout.preferredWidth: Math.round(82 * page.uiScale)
                                text: qsTr("ACTION")
                                color: page.softTextColor
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.Bold
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            implicitHeight: Math.min(Math.round(280 * page.uiScale), processRowsColumn.implicitHeight)
                            clip: true
                            ScrollBar.vertical.policy: processRowsColumn.implicitHeight > (280 * page.uiScale) ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded

                            ColumnLayout {
                                id: processRowsColumn
                                width: parent.width
                                spacing: Style.RoTokens.spaceSm

                                Repeater {
                                    model: {
                                        var all = page.gpuMonitor ? page.gpuMonitor.gpuProcesses : [];
                                        return page.showAllGpuProcesses ? all : all.slice(0, 4);
                                    }

                                    delegate: Rectangle {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: Math.round(48 * page.uiScale)
                                        radius: Style.RoTokens.radiusSm
                                        color: page.bgColor
                                        border.width: 1
                                        border.color: page.borderColor

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: Style.RoTokens.spaceMd
                                            anchors.rightMargin: Style.RoTokens.spaceMd
                                            spacing: Style.RoTokens.spaceMd

                                            Rectangle {
                                                Layout.preferredWidth: Math.round(60 * page.uiScale)
                                                Layout.preferredHeight: Math.round(24 * page.uiScale)
                                                radius: Style.RoTokens.radiusXs
                                                color: page.darkMode ? theme.text : theme.cardStrong

                                                Label {
                                                    anchors.centerIn: parent
                                                    text: modelData.pid
                                                    color: page.textColor
                                                    font.pixelSize: Math.round(11 * page.uiScale)
                                                    font.weight: Font.DemiBold
                                                    font.family: (Qt.platform.os === "osx") ? "Menlo" : "Monospace"
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                text: modelData.name
                                                color: page.textColor
                                                font.pixelSize: Math.round(13 * page.uiScale)
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }

                                            Rectangle {
                                                visible: page.width > 560
                                                Layout.preferredWidth: Math.round(110 * page.uiScale)
                                                Layout.preferredHeight: Math.round(22 * page.uiScale)
                                                radius: Style.RoTokens.radiusXs
                                                color: (modelData.type && modelData.type.indexOf("Compute") !== -1)
                                                       ? (theme.accentC)
                                                       : (theme.successBg)

                                                Label {
                                                    anchors.centerIn: parent
                                                    text: modelData.type || qsTr("Compute")
                                                    color: (modelData.type && modelData.type.indexOf("Compute") !== -1)
                                                           ? (theme.accentA)
                                                           : (theme.success)
                                                    font.pixelSize: Math.round(11 * page.uiScale)
                                                    font.weight: Font.DemiBold
                                                }
                                            }

                                            Rectangle {
                                                visible: page.width > 560
                                                Layout.preferredWidth: Math.round(140 * page.uiScale)
                                                Layout.preferredHeight: Math.round(26 * page.uiScale)
                                                radius: Style.RoTokens.radiusSm
                                                color: theme.cardStrong
                                                border.width: 1
                                                border.color: theme.cardStrong
                                                clip: true

                                                Rectangle {
                                                    anchors.left: parent.left
                                                    anchors.top: parent.top
                                                    anchors.bottom: parent.bottom
                                                    width: {
                                                        var total = page.gpuMonitor ? page.gpuMonitor.memoryTotalMiB : 0;
                                                        var pct = total > 0 ? Math.min(1.0, Math.max(0.04, modelData.vramMiB / total)) : 0;
                                                        return parent.width * pct;
                                                    }
                                                    radius: Style.RoTokens.radiusXs
                                                    color: page.darkMode ? theme.accentA : theme.accentC
                                                    opacity: 0.7
                                                }

                                                Label {
                                                    anchors.centerIn: parent
                                                    text: {
                                                        var total = page.gpuMonitor ? page.gpuMonitor.memoryTotalMiB : 0;
                                                        if (total <= 0)
                                                            return modelData.vramMiB + " MiB";
                                                        var pct = ((modelData.vramMiB / total) * 100).toFixed(modelData.vramMiB > 1000 ? 0 : 1);
                                                        return modelData.vramMiB + " MiB (" + pct + "%)";
                                                    }
                                                    color: page.textColor
                                                    font.pixelSize: Math.round(11 * page.uiScale)
                                                    font.weight: Font.Bold
                                                }
                                            }

                                            Button {
                                                id: endProcessBtn
                                                text: qsTr("End Task")
                                                enabled: modelData.startTimeTicks > 0
                                                implicitWidth: Math.round(82 * page.uiScale)
                                                implicitHeight: Math.round(28 * page.uiScale)

                                                background: Rectangle {
                                                    radius: Style.RoTokens.radiusSm
                                                    color: endProcessBtn.down ? (theme.dangerBg)
                                                                              : (endProcessBtn.hovered ? (theme.dangerBg)
                                                                                                       : (page.darkMode ? theme.card : theme.text))
                                                    border.width: 1
                                                    border.color: endProcessBtn.hovered ? (theme.danger)
                                                                                        : page.borderColor
                                                }

                                                contentItem: Text {
                                                    text: endProcessBtn.text
                                                    color: endProcessBtn.hovered ? (theme.danger)
                                                                                 : page.textColor
                                                    font.pixelSize: Math.round(11 * page.uiScale)
                                                    font.weight: Font.DemiBold
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }

                                                onClicked: {
                                                    const gpuId = page.controlGpuMetrics.hardwareId || "";
                                                    if (!page.gpuMonitor.verifyGpuProcess(modelData.pid, modelData.startTimeTicks, gpuId))
                                                        return;
                                                    page.pendingTerminationStart = modelData.startTimeTicks;
                                                    page.pendingTerminationGpu = gpuId;
                                                    page.terminationError = "";
                                                    page.pendingTerminationPid = modelData.pid;
                                                    page.pendingTerminationName = modelData.name;
                                                    terminateProcessPopup.open();
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                        }
                    }
                }
            }
        }
    }

    Popup {
        id: terminateProcessPopup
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
                text: qsTr("End GPU process?")
                color: page.textColor
                font.pixelSize: Math.round(17 * page.uiScale)
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("%1 (PID %2) will be terminated. Unsaved work may be lost.")
                      .arg(page.pendingTerminationName).arg(page.pendingTerminationPid)
                color: page.softTextColor
                wrapMode: Text.WordWrap
                font.pixelSize: Math.round(12 * page.uiScale)
            }
            Label {
                visible: page.terminationError.length > 0
                Layout.fillWidth: true
                text: page.terminationError
                color: page.theme && page.theme.danger ? page.theme.danger : theme.danger
                wrapMode: Text.WordWrap
                font.pixelSize: Math.round(11 * page.uiScale)
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Cancel")
                    onClicked: terminateProcessPopup.close()
                }
                Button {
                    text: qsTr("End process")
                    enabled: page.pendingTerminationPid > 0
                    onClicked: {
                        page.terminationError = "";
                        if (page.gpuMonitor)
                            page.terminationError = page.gpuMonitor.killGpuProcessVerified(page.pendingTerminationPid,
                                page.pendingTerminationStart, page.pendingTerminationGpu)
                                    ? "" : page.gpuMonitor.statusMessage;
                        if (page.terminationError.length === 0)
                            terminateProcessPopup.close();
                    }
                }
            }
        }
    }

    Timer {
        id: telemetryRefreshPulse
        interval: 300
        repeat: false
        onTriggered: page.telemetryRefreshAnimating = false
    }

    Timer {
        id: telemetryRefreshQueue
        interval: 180
        repeat: false
        onTriggered: page.refreshTelemetryStep()
    }
}
