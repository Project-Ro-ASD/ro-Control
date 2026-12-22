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
    property var currentSamples: ({})
    property int revision: 0
    property bool dirty: false

    function append(key, meta, value, absentStatus, maxAge) {
        if (!active)
            return;
        const time = meta?.capturedAtUtcMs ?? 0;
        const status = !meta?.valid ? (meta?.status ?? "missing")
                     : Number.isFinite(value) ? "ready" : (absentStatus ?? "unsupported");
        maxAge = Number.isFinite(maxAge) ? maxAge : 0;
        const current = currentSamples[key];
        if (!current || current.time !== time || current.status !== status || current.maxAge !== maxAge) {
            currentSamples[key] = {time, status, maxAge};
            dirty = true;
        }
        if (!Number.isFinite(time) || time <= 0) {
            if (buffers[key]?.length)
                breaks[key] = true;
            return;
        }
        const rows = buffers[key] ?? (buffers[key] = []);
        const previous = rows[rows.length - 1];
        if (previous && time === previous.time) {
            if (previous.status === "ready" && status !== "ready")
                breaks[key] = true;
            return;
        }
        if (previous && time < previous.time)
            rows.length = 0;
        const staleGap = previous?.status === "ready" && current?.maxAge > 0
            && time - previous.time >= current.maxAge;
        rows.push({time: time, value: status === "ready" ? value : null,
                   status: status, gap: !!breaks[key] || staleGap});
        delete breaks[key];
        while (rows.length > maxSamples || rows[0].time < time - retentionMs)
            rows.shift();
        dirty = true;
    }

    function currentStatus(key, end, version) {
        const sample = currentSamples[key];
        if (!sample)
            return "missing";
        if (sample.status === "ready" && sample.maxAge > 0 && end - sample.time >= sample.maxAge)
            return "stale";
        return sample.status;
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
        append("cpu", cpu.meta, cpu.usagePercent, "missing", cpuMonitor.updateInterval * 3);
        const temperatureMeta = cpu.temperatureMeta;
        append("cpuTemp", temperatureMeta?.valid ? temperatureMeta
            : {capturedAtUtcMs: cpu.meta?.capturedAtUtcMs, valid: false,
               status: temperatureMeta?.status}, cpu.temperatureC, undefined, 15000);
        append("cpuPower", cpu.hardware?.meta, sum(domains, "powerW"), undefined, 15000);
        append("batteryPower", battery?.meta, sum(battery?.batteries, "powerW"), undefined, 15000);
    }

    function captureGpu() {
        if (!active || !gpuMonitor)
            return;
        const gpu = gpuIdentity.length ? gpuMonitor.monitoringMetrics(gpuIdentity) : gpuMonitor.metrics;
        const device = gpu.hardwareId || "";
        if (gpuIdentity && device !== gpuIdentity) {
            if (sampledGpu !== gpuIdentity) {
                sampledGpu = gpuIdentity;
                resetGpuHistory();
            }
            append("gpu", null, undefined);
            append("gpuTemp", null, undefined);
            append("gpuPower", null, undefined);
            return;
        }
        // A sample without an identity is a missing sample, not another GPU.
        if (device && sampledGpu !== device) {
            sampledGpu = device;
            resetGpuHistory();
        }
        const meta = device && device !== "N/A" ? gpu.meta : null;
        const maxAge = gpuMonitor.updateInterval * 1.5;
        append("gpu", meta, gpu.utilizationPercent, undefined, maxAge);
        append("gpuTemp", meta, gpu.temperatureC, undefined, maxAge);
        append("gpuPower", meta, gpu.powerDrawW, undefined, maxAge);
    }

    function captureRam() {
        if (active && ramMonitor) {
            const ram = ramMonitor.metrics;
            append("ram", ram.meta, ram.usagePercent, "missing", ramMonitor.updateInterval * 3);
        }
    }

    function diskIdentity(row) {
        return row?.generation && row.deviceNumber ? row.deviceNumber + ":" + row.generation : "";
    }

    function interfaceIdentity(row) {
        return row?.ifIndex > 0 && row.name ? row.ifIndex + ":" + row.name : "";
    }

    function captureDisk() {
        if (!active || !diskMonitor)
            return;
        const disk = diskMonitor.metrics;
        const physical = Array.from(disk.blockDevices ?? []).filter(device => device.kind === "physical");
        const rates = physical.map(device => device.io?.ioBusyPercent);
        const temperatures = physical.map(device => device.temperatureC).filter(Number.isFinite);
        const maxAge = diskMonitor.updateInterval * 3;
        append("diskTemp", disk.meta, temperatures.length ? Math.max(...temperatures) : undefined, undefined, maxAge);
        append("disk", disk.meta, rates.length && rates.every(Number.isFinite)
                                  ? Math.max(...rates) : undefined, physical.length ? "loading" : "unsupported", maxAge);
        const deviceKeys = new Set(physical.map(device => "disk:" + diskIdentity(device)));
        for (const key of Object.keys(currentSamples)) {
            if (key.startsWith("disk:") && !deviceKeys.has(key)) {
                delete buffers[key];
                delete breaks[key];
                delete currentSamples[key];
                dirty = true;
            }
        }
        for (const device of physical) {
            const id = diskIdentity(device);
            if (id)
                append("disk:" + id, disk.meta, device.io?.ioBusyPercent,
                    device.io?.rateValid === false ? "loading" : "missing", maxAge);
        }
    }

    function captureNetwork() {
        if (!active || !networkMonitor)
            return;
        const interfaces = Array.from(networkMonitor.interfaces ?? []).filter(row => row.kind !== "loopback");
        const present = interfaces.filter(row => !["down", "no_carrier", "lowerlayerdown", "dormant"].includes(row.linkState));
        const valid = present.length && present.every(row => row.rateValid);
        const meta = networkMonitor.metrics.meta;
        const rx = valid ? sum(present, "rxBytesPerSec") / 1048576 : undefined;
        const tx = valid ? sum(present, "txBytesPerSec") / 1048576 : undefined;
        const absent = present.length ? "loading" : interfaces.length ? "disconnected" : "unsupported";
        const maxAge = networkMonitor.updateInterval * 3;
        append("network", meta, rx + tx, absent, maxAge);
        append("networkRx", meta, rx, absent, maxAge);
        append("networkTx", meta, tx, absent, maxAge);
        const activeIds = new Set(present.map(interfaceIdentity));
        const knownIds = new Set(interfaces.map(interfaceIdentity));
        for (const key of Object.keys(currentSamples)) {
            if ((key.startsWith("rx:") || key.startsWith("tx:")) && !knownIds.has(key.slice(3))) {
                delete buffers[key];
                delete breaks[key];
                delete currentSamples[key];
                dirty = true;
            }
        }
        for (const row of interfaces) {
            const id = interfaceIdentity(row);
            if (!id)
                continue;
            const connected = activeIds.has(id);
            const status = connected ? "loading" : "disconnected";
            append("rx:" + id, meta, connected && row.rateValid ? row.rxBytesPerSec / 1048576 : undefined, status, maxAge);
            append("tx:" + id, meta, connected && row.rateValid ? row.txBytesPerSec / 1048576 : undefined, status, maxAge);
        }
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
            for (const key of Object.keys(currentSamples)) {
                if (key.startsWith("rx:") || key.startsWith("tx:")) {
                    delete buffers[key];
                    delete breaks[key];
                    delete currentSamples[key];
                    dirty = true;
                } else if (buffers[key]?.length) {
                    breaks[key] = true;
                }
            }
        }
    }

    onGpuIdentityChanged: captureGpu()

    Component.onCompleted: capture()

    property string sampledGpu: ""
    function resetGpuHistory() {
        delete buffers.gpu;
        delete buffers.gpuTemp;
        delete buffers.gpuPower;
        delete breaks.gpu;
        delete breaks.gpuTemp;
        delete breaks.gpuPower;
        delete currentSamples.gpu;
        delete currentSamples.gpuTemp;
        delete currentSamples.gpuPower;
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
            const nextNow = Date.now();
            for (const key of Object.keys(history.buffers)) {
                const rows = history.buffers[key];
                while (rows.length && rows[0].time < nextNow - history.retentionMs)
                    rows.shift();
                if (!rows.length) {
                    delete history.buffers[key];
                    delete history.breaks[key];
                    history.dirty = true;
                }
            }
            const wasDirty = history.dirty;
            history.dirty = false;
            if (nextNow !== history.now) {
                history.now = nextNow;
            } else if (wasDirty) {
                ++history.revision;
            }
        }
    }

}
