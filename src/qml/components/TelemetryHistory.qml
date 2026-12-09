import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SectionPanel {
    id: history
    title: qsTr("Telemetry history")
    property var preferences: null
    property var cpuMonitor: null
    property var gpuMonitor: null
    property var ramMonitor: null
    property var diskMonitor: null
    property var networkMonitor: null
    property string gpuIdentity: ""
    property bool active: visible
    readonly property var windows: [30, 60, 300]
    property int windowSeconds: preferences?.chartWindowSeconds ?? 60
    property int metricMask: preferences?.chartMetricMask ?? 31
    property double now: Date.now()
    readonly property int maxSamples: 1202
    readonly property int retentionMs: 300000
    property var buffers: ({})
    property var breaks: ({})
    property int revision: 0

    readonly property var metrics: [
        {key: "cpu", label: qsTr("CPU usage"), unit: "%", ceiling: 100},
        {key: "gpu", label: qsTr("GPU usage"), unit: "%", ceiling: 100},
        {key: "ram", label: qsTr("RAM usage"), unit: "%", ceiling: 100},
        {key: "disk", label: qsTr("Busiest physical disk"), unit: "%", ceiling: 100},
        {key: "network", label: qsTr("Network receive + transmit"), unit: qsTr("MiB/s")},
        {key: "cpuTemp", label: qsTr("CPU temperature"), unit: "°C"},
        {key: "gpuTemp", label: qsTr("GPU temperature"), unit: "°C"},
        {key: "gpuPower", label: qsTr("GPU power"), unit: "W"},
        {key: "cpuPower", label: qsTr("CPU package power"), unit: "W"},
        {key: "batteryPower", label: qsTr("Total battery power"), unit: "W"},
        {key: "diskTemp", label: qsTr("Highest disk temperature"), unit: "°C"}
    ]

    function append(key, meta, value, absentStatus) {
        const time = meta?.capturedAtUtcMs;
        if (!active || !Number.isFinite(time) || time <= 0)
            return;
        const rows = buffers[key] ?? (buffers[key] = []);
        const previous = rows[rows.length - 1];
        if (previous && time === previous.time)
            return;
        if (previous && time < previous.time)
            rows.length = 0;
        const status = !meta.valid ? (meta.status ?? "unavailable")
                     : Number.isFinite(value) ? "ready" : (absentStatus ?? "unsupported");
        rows.push({time: time, value: status === "ready" ? value : null,
                   status: status, gap: !!breaks[key]});
        delete breaks[key];
        while (rows.length > maxSamples || rows[0].time < time - retentionMs)
            rows.shift();
        now = Math.max(Date.now(), time);
        ++revision;
    }

    function points(key, end, seconds, version) {
        const rows = buffers[key] ?? [];
        const start = end - seconds * 1000;
        return rows.filter(row => row.time >= start && row.time <= end);
    }

    function sum(rows, key) {
        if (!rows?.length)
            return undefined;
        let total = 0;
        for (const row of rows) {
            if (!Number.isFinite(row[key]))
                return undefined;
            total += row[key];
        }
        return total;
    }

    function captureCpu() {
        if (!active || !cpuMonitor)
            return;
        const cpu = cpuMonitor.metrics;
        const battery = cpuMonitor.batteryMetrics;
        const domains = Array.from(cpu.hardware?.energyDomains ?? []).filter(domain =>
            /^package[-_ ]?\d*$/.test(domain.name));
        append("cpu", cpu.meta, cpu.usagePercent, "missing");
        const temperatureMeta = cpu.temperatureMeta;
        append("cpuTemp", temperatureMeta?.valid ? temperatureMeta
            : {capturedAtUtcMs: cpu.meta?.capturedAtUtcMs, valid: false,
               status: temperatureMeta?.status}, cpu.temperatureC);
        append("cpuPower", cpu.hardware?.meta, sum(domains, "powerW"));
        append("batteryPower", battery?.meta, sum(battery?.batteries, "powerW"));
    }

    function captureGpu() {
        if (!active || !gpuMonitor)
            return;
        const gpu = gpuIdentity.length ? gpuMonitor.monitoringMetrics(gpuIdentity) : gpuMonitor.metrics;
        const device = gpuIdentity || gpu.hardwareId || "";
        if (sampledGpu !== device) {
            sampledGpu = device;
            resetGpuHistory();
        }
        append("gpu", gpu.meta, gpu.utilizationPercent);
        append("gpuTemp", gpu.meta, gpu.temperatureC);
        append("gpuPower", gpu.meta, gpu.powerDrawW);
    }

    function captureRam() {
        if (active && ramMonitor) {
            const ram = ramMonitor.metrics;
            append("ram", ram.meta, ram.usagePercent);
        }
    }

    function captureDisk() {
        if (!active || !diskMonitor)
            return;
        const disk = diskMonitor.metrics;
        const physical = Array.from(disk.blockDevices ?? []).filter(device => device.kind === "physical");
        const rates = physical.map(device => device.io?.ioBusyPercent);
        const temperatures = physical.map(device => device.temperatureC).filter(Number.isFinite);
        append("diskTemp", disk.meta, temperatures.length ? Math.max(...temperatures) : undefined);
        append("disk", disk.meta, rates.length && rates.every(Number.isFinite)
                                  ? Math.max(...rates) : undefined, physical.length ? "missing" : "unsupported");
    }

    function captureNetwork() {
        if (!active || !networkMonitor)
            return;
        const interfaces = Array.from(networkMonitor.interfaces ?? []).filter(row => row.kind !== "loopback");
        const valid = interfaces.length && interfaces.every(row => row.rateValid);
        append("network", networkMonitor.metrics.meta, valid
            ? (sum(interfaces, "rxBytesPerSec") + sum(interfaces, "txBytesPerSec")) / 1048576
            : undefined, interfaces.length ? "missing" : "unsupported");
    }

    function capture() {
        captureCpu();
        captureGpu();
        captureRam();
        captureDisk();
        captureNetwork();
    }

    onActiveChanged: {
        if (active) {
            now = Date.now();
            capture();
        } else {
            for (const key of Object.keys(buffers))
                breaks[key] = true;
        }
    }

    onGpuIdentityChanged: {
        resetGpuHistory();
        captureGpu();
    }

    Component.onCompleted: capture()

    property string sampledGpu: ""
    function resetGpuHistory() {
        delete buffers.gpu;
        delete buffers.gpuTemp;
        delete buffers.gpuPower;
        ++revision;
    }

    Connections {
        target: history.active ? history.cpuMonitor : null
        function onMetricsChanged() { history.captureCpu(); }
    }
    Connections {
        target: history.active ? history.gpuMonitor : null
        function onMetricsChanged() { history.captureGpu(); }
    }
    Connections {
        target: history.active ? history.ramMonitor : null
        function onMetricsChanged() { history.captureRam(); }
    }
    Connections {
        target: history.active ? history.diskMonitor : null
        function onDiskStatsChanged() { history.captureDisk(); }
    }
    Connections {
        target: history.active ? history.networkMonitor : null
        function onNetworkStatsChanged() { history.captureNetwork(); }
    }

    Timer {
        running: history.active
        interval: 1000
        repeat: true
        onTriggered: {
            history.now = Date.now();
            for (const rows of Object.values(history.buffers)) {
                while (rows.length && rows[0].time < history.now - history.retentionMs)
                    rows.shift();
            }
        }
    }

    ComboBox {
        Accessible.name: qsTr("History time range")
        textRole: "label"
        model: [
            {label: qsTr("Last 30 seconds")},
            {label: qsTr("Last minute")},
            {label: qsTr("Last 5 minutes")}
        ]
        currentIndex: history.windows.indexOf(history.windowSeconds)
        onActivated: {
            if (history.preferences)
                history.preferences.chartWindowSeconds = history.windows[currentIndex];
            else
                history.windowSeconds = history.windows[currentIndex];
        }
    }

    ToolButton {
        id: showMetrics
        text: checked ? qsTr("Hide metric choices") : qsTr("Choose metrics")
        checkable: true
    }

    Flow {
        Layout.fillWidth: true
        visible: showMetrics.checked
        Repeater {
            model: history.metrics
            CheckBox {
                required property var modelData
                required property int index
                text: modelData.label
                checked: !!(history.metricMask & (1 << index))
                onToggled: {
                    const mask = history.metricMask ^ (1 << index);
                    if (history.preferences)
                        history.preferences.chartMetricMask = mask;
                    else
                        history.metricMask = mask;
                }
            }
        }
    }

    GridLayout {
        id: chartGrid
        Layout.fillWidth: true
        columns: width >= 600 ? 2 : 1

        Repeater {
            model: history.metrics
            delegate: ColumnLayout {
                id: plot
                required property var modelData
                required property int index
                visible: !!(history.metricMask & (1 << index))
                Layout.fillWidth: true
                Layout.minimumWidth: 0

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("%1 (%2)").arg(plot.modelData.label).arg(plot.modelData.unit)
                    color: history.theme.text
                }
                TelemetrySparkline {
                    id: chart
                    Layout.fillWidth: true
                    Layout.preferredHeight: 54
                    active: history.active && plot.visible
                    points: active ? history.points(plot.modelData.key, history.now,
                                                    history.windowSeconds, history.revision) : []
                    endTime: history.now
                    windowMs: history.windowSeconds * 1000
                    maxValue: plot.modelData.ceiling ?? 0
                    lineColor: history.theme.accentA
                    inspectionLabel: plot.modelData.label
                    unit: plot.modelData.unit
                }
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: history.theme.textMuted
                    text: chart.inspectionText
                }
            }
        }
    }
}
