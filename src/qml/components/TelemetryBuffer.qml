import QtQuick

Item {
    id: history
    visible: false
    property var cpuMonitor: null
    property var gpuMonitor: null
    property var ramMonitor: null
    property var diskMonitor: null
    property var networkMonitor: null
    property string gpuIdentity: ""
    property bool active: false
    property double now: Date.now()
    readonly property int maxSamples: 1202
    readonly property int retentionMs: 300000
    property var buffers: ({})
    property var breaks: ({})
    property int revision: 0

    function append(key, meta, value, absentStatus) {
        const time = meta?.capturedAtUtcMs;
        if (!active)
            return;
        if (!Number.isFinite(time) || time <= 0) {
            if (buffers[key]?.length)
                breaks[key] = true;
            return;
        }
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

    onGpuIdentityChanged: captureGpu()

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

}
