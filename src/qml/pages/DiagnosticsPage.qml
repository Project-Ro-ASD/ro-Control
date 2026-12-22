pragma ComponentBehavior: Bound

import QtQuick
import "../style/StatusText.js" as Status
import QtQuick.Controls
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import "../components" as Components

// Is anything wrong with this computer, and what can be done about it?
Item {
    id: page
    property var controlClient: null
    objectName: "diagnosticsPage"
    required property var diagnostics
    required property var theme
    property real uiScale: 1
    property bool showAdvancedInfo: true
    property bool windowVisible: visible
    signal openRelated(string route, string rule, string subject)

    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    // "summary", "events" or, for those who want every number, "checks"
    property string view: "summary"
    property string severityFilter: "all"
    property bool showHidden: false
    property string expandedId: ""
    readonly property var levels: ["normal", "informational", "warning", "critical", "unknown"]
    // Stand in for an entry that has just disappeared from its list.
    readonly property var noRow: ({rule: "", severity: "", subject: "", route: ""})
    readonly property var noArea: ({key: "", route: "", rule: "", subjectId: "", subject: "", reading: "", sentence: "", tone: "neutral"})
    readonly property var counts: diagnostics?.counts ?? ({})
    readonly property var allChecks: windowVisible ? Array.from(diagnostics?.checks ?? []) : []
    readonly property var rows: {
        if (!windowVisible)
            return [];
        const source = page.view === "events" ? Array.from(diagnostics?.events ?? []) : page.allChecks;
        const order = ["critical", "warning", "unknown", "normal", "informational"];
        const matching = source.filter(row =>
            (severityFilter === "all" || row.severity === severityFilter) &&
            (page.view !== "events" || showHidden || !row.hidden));
        // Events stay in the order in which they happened.
        return page.view === "events" ? matching : matching.sort((a, b) => order.indexOf(a.severity) - order.indexOf(b.severity));
    }
    readonly property var concerns: page.concernList(page.allChecks)
    readonly property var areas: page.areaList(page.allChecks, page.concerns)
    readonly property real checkedAt: page.allChecks.reduce((latest, row) => Math.max(latest, row.capturedAtUtcMs || 0), 0)
    // A missing control service follows the connection and not the checks: its
    // card has to stay in place while another attempt is under way.
    readonly property string controlState: controlClient?.connectionState ?? "unknown"
    readonly property bool controlTrying: page.isTrying(controlState)
    property bool controlMissing: false
    readonly property int attentionCount: concerns.length + (controlMissing ? 1 : 0)

    onControlStateChanged: followControl()
    onWindowVisibleChanged: if (windowVisible) diagnostics?.refresh()
    onShowAdvancedInfoChanged: if (!showAdvancedInfo && view === "checks") view = "summary"
    Component.onCompleted: {
        followControl();
        if (windowVisible)
            diagnostics?.refresh();
    }

    function isTrying(state) {
        return ["unknown", "connecting", "reconnecting"].includes(state);
    }

    function followControl() {
        if (!page.isTrying(controlState))
            controlMissing = controlState !== "connected";
    }

    // ─── What needs attention ───────────────────────────────────────────────

    // Which part of the computer a check belongs to.
    function areaOf(row) {
        const rule = row.rule;
        if (rule === "gpu.safety")
            return "cooling";
        if (rule.startsWith("gpu.") && row.subject)
            return "gpu:" + row.subject;
        if (rule.startsWith("driver.") || rule === "kernel.compatibility" || rule === "firmware.provider")
            return "drivers";
        if (rule.startsWith("control."))
            return "control";
        return rule.split(".")[0];
    }

    function concernList(checks) {
        const order = {critical: 0, warning: 1};
        const failedUnits = checks.filter(row => row.rule === "service.unit" && row.severity in order);
        const seen = [];
        return checks.filter(row => row.severity in order && row.rule !== "control.connection")
            // The list of services repeats what its services say, unless there are many.
            .filter(row => row.rule === "service.inventory" ? failedUnits.length === 0 || failedUnits.length > 3
                         : row.rule === "service.unit" ? failedUnits.length <= 3 : true)
            .sort((a, b) => order[a.severity] - order[b.severity])
            .filter(row => {
                const key = row.rule === "service.unit" || row.rule.startsWith("storage.") ? row.id : page.areaOf(row);
                return seen.includes(key) ? false : seen.push(key) > 0;
            });
    }

    function temperatureLimit(m) {
        return Number.isFinite(m.configuredWarningC) ? qsTr("The warning limit is %1.").arg(Status.measurement(m.configuredWarningC, "°C", 0)) : "";
    }

    // One warning in plain words: what it is, what it means, what to do.
    function concern(row) {
        const m = row.measurements ?? {};
        const critical = row.severity === "critical";
        const degrees = value => Status.measurement(value, "°C", 0);
        switch (row.rule) {
        case "cpu.temperature":
            return {subject: qsTr("Processor"), reading: degrees(m.temperatureC),
                headline: critical ? qsTr("Far too hot") : qsTr("Running hot"),
                explanation: [page.temperatureLimit(m), qsTr("Heavy work can cause this. If it stays like this, keep the air vents clear and check the fans.")].filter(Boolean).join(" "),
                action: qsTr("Open cooling"), route: "cooling"};
        case "gpu.telemetry":
        case "gpu.policy":
            return {subject: page.gpuName(row.subject), reading: degrees(m.temperatureC),
                headline: critical ? qsTr("Far too hot") : qsTr("Running hot"),
                explanation: [page.temperatureLimit(m), qsTr("Close games and other heavy programs, keep the air vents clear and check the fans.")].filter(Boolean).join(" "),
                action: qsTr("Open cooling"), route: "cooling"};
        case "gpu.safety":
            return {subject: qsTr("Cooling"), reading: "",
                headline: qsTr("Emergency cooling is on"),
                explanation: qsTr("The graphics card became too hot, so the fans run at full speed until it has cooled down."),
                action: qsTr("Open cooling"), route: "cooling"};
        case "memory.pressure":
            return {subject: qsTr("Memory"), reading: "",
                headline: qsTr("There is too little free memory"),
                explanation: qsTr("Programs are waiting for memory, which slows the computer down. Close what you do not need."),
                action: qsTr("Show programs"), route: "monitor"};
        case "storage.filesystem":
            return {subject: page.mountName(row.subject), reading: Number.isFinite(m.usagePercent) ? qsTr("%1 full").arg(Status.percent(m.usagePercent, 0)) : "",
                headline: m.becameReadOnly ? qsTr("The disk can no longer be written to") : qsTr("The disk is almost full"),
                explanation: m.becameReadOnly ? qsTr("The system stopped writing to it, which often means a disk fault. Back up your files.")
                    : qsTr("%1 is left. Delete or move large files.").arg(page.size(m.availableBytes)),
                action: qsTr("Open disks"), route: "monitor"};
        case "storage.smart":
            return {subject: qsTr("Disk health"), reading: "",
                headline: critical ? qsTr("The disk reports that it is failing") : qsTr("The disk reports a problem"),
                explanation: critical ? qsTr("Back up your files now, the disk can stop working at any time.") : qsTr("Back up your files and keep an eye on the disk."),
                action: qsTr("Open disks"), route: "monitor"};
        case "service.unit":
            return {subject: page.unitName(row.subject), reading: "",
                headline: qsTr("This service stopped with an error"),
                explanation: qsTr("What it does for the system is missing until it runs again."),
                action: qsTr("Show the service"), route: "services"};
        case "service.inventory":
            return {subject: qsTr("Services"), reading: "",
                headline: qsTr("%n service(s) stopped with an error", "", m.failedUnits ?? 0),
                explanation: qsTr("What they do for the system is missing until they run again."),
                action: qsTr("Show the services"), route: "services"};
        case "kernel.journal":
            return {subject: qsTr("System log"), reading: "",
                headline: qsTr("A program was closed because the memory ran out"),
                explanation: qsTr("If this happens often, keep fewer programs open at the same time."),
                action: qsTr("Open the log"), route: "logs"};
        case "control.connection":
            return {subject: qsTr("Control service"), reading: "",
                headline: qsTr("The connection was lost"),
                explanation: qsTr("Fan and power settings cannot be changed without it. Measurements go on."),
                action: "", route: ""};
        case "power.profile":
            return {subject: qsTr("Power mode"), reading: "",
                headline: qsTr("The mode was not confirmed"),
                explanation: qsTr("The system did not report the mode you chose."),
                action: qsTr("Open power"), route: "power"};
        default:
            return {subject: page.title(row.rule), reading: "", headline: page.level(row.severity),
                explanation: page.explanation(row), action: row.route ? qsTr("Open") : "", route: row.route};
        }
    }

    // ─── Everything else at a glance ────────────────────────────────────────

    function areaList(checks, concerns) {
        const find = (rule, subject) => checks.find(row => row.rule === rule && (subject === undefined || row.subject === subject));
        const taken = concerns.map(row => page.areaOf(row));
        const valid = row => row?.validity === "valid";
        const list = [];
        const add = (key, row, tile) => {
            if (row && !taken.includes(key))
                list.push(Object.assign({key, route: row.route, rule: row.rule, subjectId: row.subject, tone: valid(row) ? "success" : "neutral"}, tile));
        };
        const unread = qsTr("It cannot be read at the moment.");

        // Only a measured temperature can be called fine.
        const heat = find("cpu.temperature"), load = find("cpu.usage");
        const busy = valid(load) ? Status.percent(load.measurements.usagePercent, 0) : "";
        add("cpu", valid(heat) ? heat : load, {subject: qsTr("Processor"),
            reading: valid(heat) ? Status.measurement(heat.measurements.temperatureC, "°C", 0) : "",
            sentence: busy ? (valid(heat) ? qsTr("Load %1, the temperature is fine.") : qsTr("Load %1, the temperature is not reported.")).arg(busy)
                : valid(heat) ? qsTr("The temperature is fine.") : unread});

        for (const gpu of checks.filter(row => row.rule === "gpu.telemetry")) {
            const m = gpu.measurements;
            const asleep = gpu.validity === "suspended";
            const measured = Number.isFinite(m.temperatureC);
            const used = Number.isFinite(m.memoryUsagePercent) ? Status.percent(m.memoryUsagePercent, 0) : "";
            add("gpu:" + gpu.subject, gpu, {subject: page.gpuName(gpu.subject),
                tone: valid(gpu) || asleep ? "success" : "neutral",
                reading: asleep ? qsTr("Asleep") : valid(gpu) && measured ? Status.measurement(m.temperatureC, "°C", 0) : "",
                sentence: asleep ? qsTr("Not in use, so it saves power.")
                    : !valid(gpu) ? unread
                    : used ? (measured ? qsTr("%1 of its memory is in use, the temperature is fine.")
                                       : qsTr("%1 of its memory is in use, the temperature is not reported.")).arg(used)
                    : measured ? qsTr("The temperature is fine.") : qsTr("The temperature is not reported.")});
        }

        const memory = find("memory.usage");
        add("memory", memory, {subject: qsTr("Memory"),
            reading: valid(memory) ? qsTr("%1 full").arg(Status.percent(memory.measurements.usagePercent, 0)) : "",
            sentence: valid(memory) ? qsTr("%1 free of %2.").arg(page.size(memory.measurements.availableBytes)).arg(page.size(memory.measurements.totalBytes)) : unread});

        const disks = checks.filter(row => row.rule === "storage.filesystem" && valid(row) && Number.isFinite(row.measurements.usagePercent));
        const disk = disks.find(row => row.subject.endsWith(" @ /")) ?? disks[0];
        add("storage", disk, {subject: disk ? page.mountName(disk.subject) : "",
            reading: disk ? qsTr("%1 full").arg(Status.percent(disk.measurements.usagePercent, 0)) : "",
            sentence: disk ? qsTr("%1 is free.").arg(page.size(disk.measurements.availableBytes)) : ""});

        const battery = find("battery.capacity");
        const health = battery?.measurements?.healthPercent;
        add("battery", battery, {subject: qsTr("Battery"),
            reading: Number.isFinite(health) ? Status.percent(health, 0) : "",
            sentence: Number.isFinite(health) ? qsTr("This is how much of its original charge it still holds. It drops with age.")
                                              : qsTr("It does not report how much it has aged.")});

        const safety = find("gpu.safety");
        add("cooling", valid(safety) ? safety : undefined, {subject: qsTr("Cooling"),
            reading: qsTr("Normal"), sentence: qsTr("Emergency cooling was not needed.")});

        const services = find("service.inventory", "system");
        add("service", services, {subject: qsTr("Services"),
            reading: valid(services) ? qsTr("No errors") : "",
            sentence: valid(services) ? qsTr("Everything that works in the background runs as it should.") : unread});

        const drivers = find("driver.inventory");
        const unbound = drivers?.measurements?.unboundDevices ?? 0;
        add("drivers", valid(drivers) ? drivers : undefined, {subject: qsTr("Drivers"),
            tone: unbound > 0 ? "info" : "success",
            reading: unbound > 0 ? qsTr("%n missing", "", unbound) : qsTr("Complete"),
            sentence: unbound > 0 ? qsTr("Some devices work without a driver of their own.") : qsTr("Every device that was found has its driver.")});

        const links = checks.filter(row => row.rule === "network.link" && !row.subject.startsWith("lo/") && row.measurements?.linkState === "up");
        const network = links[0] ?? find("network.inventory");
        add("network", network, {subject: qsTr("Network"),
            tone: links.length > 0 ? "success" : "neutral",
            reading: links.length > 0 ? qsTr("Connected") : qsTr("Not connected"),
            sentence: links.length > 0 ? links.map(row => page.linkName(row.subject.split("/")[0])).join(", ") : qsTr("No cable or wireless network is in use.")});

        const journal = find("kernel.journal");
        const errors = journal?.measurements?.kernelErrorsInSample ?? 0;
        add("kernel", journal, {subject: qsTr("System log"),
            reading: !valid(journal) ? "" : errors > 0 ? qsTr("%n message(s)", "", errors) : qsTr("Clean"),
            sentence: !valid(journal) ? unread
                : errors > 0 ? qsTr("Errors the kernel noted since the start. If the computer works well, there is nothing to do.")
                             : qsTr("The kernel noted no errors since the start.")});

        const control = find("control.connection");
        add("control", control?.measurements?.connected ? control : undefined, {subject: qsTr("Control service"),
            reading: qsTr("Running"), sentence: qsTr("It applies the fan and power settings.")});
        return list;
    }

    function size(bytes) {
        return bytes >= 1024 * 1024 * 1024 ? Status.measurement(bytes / (1024 * 1024 * 1024), "GiB", bytes >= 100 * 1024 * 1024 * 1024 ? 0 : 1) : Status.bytes(bytes);
    }

    function gpuName(subject) {
        const row = page.allChecks.find(row => row.rule === "gpu.telemetry" && row.subject === subject);
        return row?.localDetails?.model || qsTr("Graphics card");
    }

    function mountName(subject) {
        const mount = String(subject).split(" @ ")[1] ?? "";
        return mount === "/" ? qsTr("System disk") : mount ? qsTr("Disk · %1").arg(mount) : qsTr("Disk");
    }

    // The first letters say what kind of connection it is.
    function linkName(device) {
        const kind = device.startsWith("wl") ? qsTr("Wireless network") : device.startsWith("en") || device.startsWith("eth") ? qsTr("Network cable")
                   : device.startsWith("ww") ? qsTr("Mobile network") : "";
        return kind ? qsTr("%1 (%2)").arg(kind).arg(device) : device;
    }

    function unitName(subject) {
        return String(subject).replace(/^(system|user):/, "").replace(/\.service$/, "");
    }

    // ─── Words for the single checks ────────────────────────────────────────

    function level(code) {
        switch (code) {
        case "normal": return qsTr("Normal");
        case "informational": return qsTr("Information");
        case "warning": return qsTr("Warning");
        case "critical": return qsTr("Critical");
        default: return qsTr("Unknown");
        }
    }

    function validity(code) {
        switch (code) {
        case "valid": return qsTr("Measured");
        case "stale": return qsTr("Old measurement");
        case "invalid": return qsTr("Implausible measurement");
        case "unsupported": return qsTr("This device does not offer it");
        case "suspended": return qsTr("Device asleep");
        case "disconnected": return qsTr("Connection lost");
        case "access_denied": return qsTr("No permission");
        case "error": return qsTr("Could not be read");
        case "unavailable": return qsTr("Not available");
        default: return qsTr("Not measured yet");
        }
    }

    function eventStatus(row) {
        switch (row.state) {
        case "active": return qsTr("Still going on");
        case "resolved": return qsTr("Over");
        case "subject_removed": return qsTr("The device or service is gone");
        default: return qsTr("Unknown whether it still goes on");
        }
    }

    function title(rule) {
        switch (rule) {
        case "cpu.temperature": return qsTr("Processor temperature");
        case "cpu.usage": return qsTr("Processor load");
        case "cpu.topology": return qsTr("Processor speed and cores");
        case "cpu.pressure": return qsTr("Waiting for the processor");
        case "cpu.throttle": return qsTr("Slowed down by heat");
        case "memory.usage": return qsTr("Memory and swap");
        case "memory.pressure": return qsTr("Waiting for memory");
        case "battery.inventory": return qsTr("Batteries and mains");
        case "battery.capacity": return qsTr("Battery charge and age");
        case "gpu.inventory": return qsTr("Graphics cards found");
        case "gpu.telemetry": return qsTr("Graphics card measurements");
        case "gpu.policy": return qsTr("Graphics card temperature limit");
        case "gpu.safety": return qsTr("Emergency cooling");
        case "power.profile": return qsTr("Power mode");
        case "power.application_profiles": return qsTr("Power mode per application");
        case "power.gamemode": return qsTr("Game mode");
        case "storage.inventory": return qsTr("Disks found");
        case "storage.filesystem": return qsTr("Disk space");
        case "storage.smart": return qsTr("Disk health (SMART)");
        case "network.inventory": return qsTr("Network adapters found");
        case "network.link": return qsTr("Network connection");
        case "service.inventory": return qsTr("Services");
        case "service.unit": return qsTr("State of a service");
        case "service.restart": return qsTr("Last service restart");
        case "system.environment": return qsTr("Kind of computer");
        case "kernel.compatibility": return qsTr("Kernel and Secure Boot");
        case "firmware.provider": return qsTr("Firmware");
        case "driver.inventory": return qsTr("Drivers");
        case "driver.module": return qsTr("Graphics driver module");
        case "kernel.journal": return qsTr("System log");
        case "control.connection": return qsTr("Control service connection");
        case "control.sampling": return qsTr("Timing of the measurements");
        case "control.results": return qsTr("Results of your changes");
        case "control.audit": return qsTr("Record of changes");
        case "ecosystem.sentinel": return "Sentinel";
        case "ecosystem.ro-store": return "RO Store";
        case "ecosystem.ro-kernel": return "RO-Kernel";
        case "ecosystem.ro-repo": return "RO-Repo";
        case "ecosystem.oem": return qsTr("Support for the maker of this computer");
        default: return rule;
        }
    }

    function explanation(row) {
        const m = row.measurements ?? {};
        switch (row.rule) {
        case "cpu.temperature":
        case "gpu.policy": return qsTr("Compared with the warning limits in the settings.");
        case "cpu.usage":
        case "memory.usage": return m.sustainedHighUsage ? qsTr("It has been almost fully used for more than 30 seconds.") : "";
        case "memory.pressure": return qsTr("How long programs had to wait because memory was short.");
        case "cpu.pressure": return qsTr("How long programs had to wait for the processor.");
        case "cpu.throttle": return m.counterIncreased ? qsTr("The processor just slowed itself down because of heat.") : qsTr("The processor did not slow down because of heat.");
        case "gpu.telemetry":
            return m.channelsAboveCritical || m.channelsAboveMax ? qsTr("A sensor reached a limit that the card itself reports.") : (row.localDetails?.model ?? "");
        case "gpu.safety": return m.safetyOverrideActive ? qsTr("The fans run at full speed because the card is too hot.") : qsTr("It was not needed.");
        case "battery.capacity": return qsTr("The health value is what the battery holds today compared with when it was new.");
        case "storage.filesystem":
            return m.becameReadOnly ? qsTr("It became read-only while the application was running.")
                 : m.highUsage ? qsTr("It is almost full.") : row.subject;
        case "storage.smart": return qsTr("From the last time you had the disk checked.");
        case "service.inventory": return m.userScope ? qsTr("Services of your own session.") : qsTr("Services of the whole system.");
        case "network.link": return String(row.subject).split("/")[0];
        case "kernel.journal": return qsTr("Only the number of messages since the start is kept.");
        case "kernel.compatibility": return row.localDetails?.runningKernel ?? "";
        case "ecosystem.ro-repo": return qsTr("Whether the package source is set up on this computer.");
        case "control.connection": return qsTr("Connection: %1. Fan and power settings need it.").arg(Status.label(m.connectionState ?? "unknown"));
        case "control.sampling": return m.daemon ? qsTr("Measured by the control service.") : qsTr("Measured by this window.");
        case "power.application_profiles":
            return m.thermalSafetyOverride ? qsTr("The computer was too hot for the requested mode.")
                 : m.readbackMismatch ? qsTr("The active mode differs from the requested one.")
                 : m.unexpectedRelease ? qsTr("The connection was lost while a mode was requested.")
                 : m.conflictActive ? qsTr("Several programs ask for different modes.") : "";
        case "power.gamemode": return m.accessIssue ? qsTr("GameMode did not answer as expected.") : "";
        default: return "";
        }
    }

    // The one measured value that says the most about a check.
    function measured(row) {
        const m = row.measurements ?? {};
        const percent = value => Number.isFinite(value) ? Status.percent(value, 0) : "";
        switch (row.rule) {
        case "cpu.temperature":
        case "gpu.policy":
        case "gpu.telemetry": return Number.isFinite(m.temperatureC) ? Status.measurement(m.temperatureC, "°C", 0) : "";
        case "cpu.usage": return percent(m.usagePercent);
        case "cpu.topology": return m.coreCount > 0 ? qsTr("%n core(s)", "", m.coreCount) : "";
        case "cpu.pressure":
        case "memory.pressure": return percent(m.avg10Percent);
        case "memory.usage":
        case "storage.filesystem": return Number.isFinite(m.usagePercent) ? qsTr("%1 full").arg(percent(m.usagePercent)) : "";
        case "battery.inventory": return m.acOnline === undefined ? "" : m.acOnline ? qsTr("Plugged in") : qsTr("On battery");
        case "battery.capacity": return percent(m.chargePercent);
        case "gpu.inventory": return String(m.gpuCount ?? "");
        case "storage.inventory": return String(m.blockDeviceCount ?? "");
        case "network.inventory": return String(m.interfaceCount ?? "");
        case "network.link": return m.linkState === "up" ? qsTr("Connected") : m.linkState ? qsTr("Not connected") : "";
        case "service.inventory": return m.failedUnits === 0 ? qsTr("No errors") : "";
        case "driver.inventory": return m.unboundDevices > 0 ? qsTr("%n missing", "", m.unboundDevices) : qsTr("Complete");
        case "kernel.journal": return m.kernelErrorsInSample > 0 ? qsTr("%n message(s)", "", m.kernelErrorsInSample) : qsTr("Clean");
        default: return "";
        }
    }

    function timeLabel(epoch) {
        return epoch > 0 ? new Date(epoch).toLocaleString(Qt.locale(), Locale.ShortFormat)
                         : qsTr("Unknown");
    }

    function fieldValue(key, value) {
        if (key.endsWith("UtcMs"))
            return timeLabel(value);
        if (typeof value === "boolean")
            return value ? qsTr("Yes") : qsTr("No");
        if (typeof value !== "number")
            return typeof value === "object" ? JSON.stringify(value) : String(value);
        const n = value.toLocaleString(Qt.locale(), "f", Number.isInteger(value) ? 0 : 2);
        if (key.endsWith("Percent")) return qsTr("%1 %").arg(n);
        if (key.endsWith("C")) return qsTr("%1 °C").arg(n);
        if (key.endsWith("Ms")) return qsTr("%1 ms").arg(n);
        if (key.endsWith("MiB")) return qsTr("%1 MiB").arg(n);
        if (key.endsWith("MHz")) return qsTr("%1 MHz").arg(n);
        if (key.endsWith("Wh")) return qsTr("%1 Wh").arg(n);
        if (key.endsWith("BytesPerSec")) return qsTr("%1 B/s").arg(n);
        if (key.endsWith("Bytes")) return qsTr("%1 B").arg(n);
        if (key.endsWith("Rpm")) return qsTr("%1 RPM").arg(n);
        if (key.endsWith("W")) return qsTr("%1 W").arg(n);
        return n;
    }

    function tone(code) {
        return code === "critical" ? "error" : code === "warning" ? "warning"
            : code === "normal" ? "success" : "neutral";
    }

    function openReport() {
        report.preview = page.diagnostics.reportPreview();
        report.status = "";
        report.open();
    }

    component DiagnosticButton: Components.ActionButton {
        theme: page.theme
        uiScale: page.uiScale
        compact: true
        tone: "secondary"
    }

    component GroupTitle: Label {
        Layout.fillWidth: true
        Layout.topMargin: page.theme.tokens.spaceXs
        color: page.theme.text
        font.pixelSize: Math.round(page.theme.metrics.sectionTitle * page.uiScale)
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
        Accessible.role: Accessible.Heading
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: page.theme.tokens.spaceMd

        RowLayout {
            Layout.fillWidth: true
            spacing: page.theme.tokens.spaceMd

            Components.PageHeader {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("System Health")
            }

            DiagnosticButton {
                objectName: "diagnosticsRefreshButton"
                Layout.alignment: Qt.AlignVCenter
                text: qsTr("Check again")
                onClicked: page.diagnostics?.refresh()
            }
        }

        Components.ViewSelector {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            currentView: page.view
            views: [{id: "summary", label: qsTr("Summary")},
                    {id: "events", label: qsTr("Event history")}]
                .concat(page.showAdvancedInfo ? [{id: "checks", label: qsTr("All checks")}] : [])
            onActivated: id => { page.view = id; results.positionViewAtBeginning(); }
        }

        // ─── Summary ────────────────────────────────────────────────────────
        ScrollView {
            id: summaryScroll
            objectName: "diagnosticsSummary"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: page.view === "summary"
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: summaryScroll.availableWidth
                spacing: page.theme.tokens.spaceMd

                Components.StatusCard {
                    objectName: "diagnosticsVerdict"
                    readonly property bool critical: page.concerns.some(row => row.severity === "critical")
                    Layout.fillWidth: true
                    theme: page.theme
                    uiScale: page.uiScale
                    subject: qsTr("Overall")
                    tone: page.allChecks.length === 0 ? "neutral" : critical ? "error" : page.attentionCount > 0 ? "warning" : "success"
                    headline: page.allChecks.length === 0 ? qsTr("Checking the computer…")
                            : page.attentionCount > 0 ? qsTr("%n thing(s) need your attention", "", page.attentionCount)
                            : qsTr("Everything is fine")
                    explanation: page.checkedAt > 0 ? qsTr("Last checked at %1.")
                        .arg(new Date(page.checkedAt).toLocaleTimeString(Qt.locale(), Locale.ShortFormat)) : ""
                }

                // Both lists are counted: measurements arrive every second, and
                // a card that is replaced under the pointer loses the click.
                Repeater {
                    model: page.concerns.length

                    Components.StatusCard {
                        required property int index
                        readonly property var row: page.concerns[index] ?? page.noRow
                        readonly property var advice: page.concern(row)
                        objectName: "diagnosticsConcern"
                        Layout.fillWidth: true
                        theme: page.theme
                        uiScale: page.uiScale
                        subject: advice.subject
                        reading: advice.reading
                        tone: page.tone(row.severity)
                        headline: advice.headline
                        explanation: advice.explanation
                        actionText: advice.action
                        onActionTriggered: page.openRelated(advice.route, row.rule, row.subject)
                    }
                }

                Components.StatusCard {
                    objectName: "diagnosticsControlCard"
                    Layout.fillWidth: true
                    visible: page.controlMissing
                    theme: page.theme
                    uiScale: page.uiScale
                    subject: qsTr("Control service")
                    tone: page.controlTrying ? "neutral" : "warning"
                    headline: Status.label(page.controlState)
                    explanation: qsTr("Fan and power settings cannot be changed without it. Measurements go on.")

                    DiagnosticButton {
                        objectName: "controlServiceRetry"
                        enabled: !page.controlTrying
                        text: qsTr("Try again")
                        onClicked: page.controlClient.probeConnection()
                    }
                }

                GroupTitle {
                    visible: page.areas.length > 0
                    text: page.attentionCount > 0 ? qsTr("Everything else") : qsTr("What was checked")
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: width >= 1300 * page.uiScale ? 3 : width >= 620 * page.uiScale ? 2 : 1
                    columnSpacing: page.theme.tokens.spaceMd
                    rowSpacing: page.theme.tokens.spaceMd
                    uniformCellWidths: true

                    Repeater {
                        model: page.areas.length

                        Components.StatusTile {
                            required property int index
                            readonly property var area: page.areas[index] ?? page.noArea
                            objectName: "diagnosticsArea-" + area.key
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            theme: page.theme
                            uiScale: page.uiScale
                            subject: area.subject
                            reading: area.reading
                            sentence: area.sentence
                            tone: area.tone
                            onClicked: page.openRelated(area.route, area.rule, area.subjectId)
                        }
                    }
                }

                Components.StatusCard {
                    Layout.fillWidth: true
                    visible: page.allChecks.length > 0
                    theme: page.theme
                    uiScale: page.uiScale
                    subject: qsTr("Asking someone for help?")
                    tone: "info"
                    headline: qsTr("Prepare a report about this computer")
                    explanation: qsTr("It holds the results of all checks, but no names, addresses or serial numbers. You see it before you save it.")

                    DiagnosticButton {
                        objectName: "diagnosticsReportButton"
                        text: qsTr("Prepare the report")
                        onClicked: page.openReport()
                    }
                }
            }
        }

        // ─── Event history and all checks ───────────────────────────────────
        Flow {
            Layout.fillWidth: true
            visible: page.view === "checks"
            spacing: page.theme.tokens.spaceXs
            Repeater {
                model: page.levels
                Components.StatusIndicator {
                    required property string modelData
                    readonly property string severity: modelData
                    theme: page.theme
                    tone: page.tone(severity)
                    text: qsTr("%1 %2").arg(page.counts[severity]?.toLocaleString(Qt.locale(), "f", 0) ?? "0")
                        .arg(page.level(severity))
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: page.view !== "summary"
            spacing: page.theme.tokens.spaceSm

            Components.ThemedComboBox {
                id: filter
                objectName: "diagnosticsSeverityFilter"
                width: Math.min(page.width, Math.max(implicitWidth, Math.round(200 * page.uiScale)))
                theme: page.theme
                Accessible.name: qsTr("Filter by severity")
                model: [qsTr("All severities")].concat(page.levels.map(code => page.level(code)))
                onActivated: index => page.severityFilter = index === 0 ? "all" : page.levels[index - 1]
            }

            Components.ThemedCheckBox {
                theme: page.theme
                text: qsTr("Show hidden events")
                visible: page.view === "events"
                checked: page.showHidden
                onToggled: page.showHidden = checked
            }
        }

        Components.EmptyState {
            Layout.fillWidth: true
            Layout.fillHeight: true
            verticalAlignment: Text.AlignTop
            visible: page.view !== "summary" && page.rows.length === 0
            theme: page.theme
            text: page.severityFilter !== "all" ? qsTr("Nothing matches this filter.")
                : page.view === "events" ? qsTr("Nothing has happened since the application was started.") : qsTr("Nothing has been checked yet.")
        }

        ListView {
            id: results
            objectName: "diagnosticsResults"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: page.view !== "summary" && page.rows.length > 0
            clip: true
            spacing: page.theme.tokens.spaceSm
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            model: page.rows.length
            delegate: Components.SurfaceCard {
                id: result
                required property int index
                readonly property var row: page.rows[index] ?? ({})
                readonly property bool isEvent: !!row.eventId
                readonly property string identity: isEvent ? "event:" + row.eventId : row.id ?? ""
                readonly property var advice: isEvent ? page.concern(row) : ({})
                width: Math.max(0, results.width - page.theme.tokens.spaceMd)
                theme: page.theme
                uiScale: page.uiScale
                title: isEvent ? [advice.subject, advice.headline].filter(Boolean).join(" · ") : page.title(row.rule ?? "")
                padding: Math.round(page.theme.tokens.spaceMd * page.uiScale)
                headingSpacing: page.theme.tokens.spaceSm

                Components.StatusIndicator {
                    Layout.fillWidth: true
                    theme: page.theme
                    tone: result.isEvent && result.row.state !== "active" ? "neutral" : page.tone(result.row.severity)
                    text: result.isEvent
                        ? [page.eventStatus(result.row),
                           result.row.endedAtUtcMs > 0 ? qsTr("from %1 to %2").arg(page.timeLabel(result.row.firstSeenUtcMs)).arg(page.timeLabel(result.row.endedAtUtcMs))
                                                       : qsTr("since %1").arg(page.timeLabel(result.row.firstSeenUtcMs))].join(" · ")
                        : [page.level(result.row.severity), result.row.validity === "valid" ? page.measured(result.row) : page.validity(result.row.validity)].filter(Boolean).join(" · ")
                }

                Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: result.isEvent ? result.advice.explanation ?? "" : result.row.validity === "valid" ? page.explanation(result.row) : ""
                    textFormat: Text.PlainText
                    color: page.theme.textMuted
                    wrapMode: Text.Wrap
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: page.theme.tokens.spaceXs

                    DiagnosticButton {
                        text: qsTr("Open")
                        visible: !!result.row.route
                        onClicked: page.openRelated(result.advice.route || result.row.route, result.row.rule, result.row.subject)
                    }
                    DiagnosticButton {
                        text: qsTr("Read the record of changes")
                        visible: result.row.rule === "control.connection" && !!result.row.measurements?.connected
                        onClicked: page.diagnostics.requestAudit()
                    }
                    DiagnosticButton {
                        text: qsTr("I have seen it")
                        visible: result.isEvent && !result.row.seen
                        onClicked: page.diagnostics.markSeen(result.row.eventId)
                    }
                    DiagnosticButton {
                        text: result.row.hidden ? qsTr("Show event") : qsTr("Hide event")
                        visible: result.isEvent
                        onClicked: page.diagnostics.setHidden(result.row.eventId, !result.row.hidden)
                    }
                    Components.DisclosureButton {
                        visible: page.showAdvancedInfo
                        theme: page.theme
                        uiScale: page.uiScale
                        caption: qsTr("Technical details")
                        checked: page.expandedId === result.identity
                        onToggled: page.expandedId = checked ? result.identity : ""
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: page.showAdvancedInfo && page.expandedId === result.identity
                    color: page.theme.text
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    text: {
                        if (!visible)
                            return "";
                        const row = result.row;
                        const output = [
                            qsTr("Rule %1 · Source %2").arg(row.rule).arg(row.source),
                            qsTr("Verification %1 · Access %2").arg(row.verification).arg(row.control),
                            qsTr("First seen %1").arg(page.timeLabel(row.firstSeenUtcMs)),
                            qsTr("Last seen %1").arg(page.timeLabel(row.lastSeenUtcMs)),
                            qsTr("Measured %1 · Reading no. %2").arg(page.timeLabel(row.capturedAtUtcMs))
                                .arg((row.generation ?? 0).toLocaleString(Qt.locale(), "f", 0))
                        ];
                        if (row.subject)
                            output.push(qsTr("Concerns %1").arg(row.subject));
                        for (const [key, value] of Object.entries(row.measurements ?? {}))
                            output.push(key + "  " + page.fieldValue(key, value));
                        for (const [key, value] of Object.entries(row.localDetails ?? {}))
                            if (value !== "" && value !== undefined)
                                output.push(key + "  " + page.fieldValue(key, value));
                        return output.join("\n");
                    }
                }
            }
        }
    }

    Components.ThemedDialog {
        theme: page.theme
        uiScale: page.uiScale
        id: report
        objectName: "diagnosticsReportDialog"
        title: qsTr("Report about this computer")
        anchors.centerIn: parent
        width: Math.min(page.width, 730 * page.uiScale)
        height: Math.min(page.height, 570 * page.uiScale)
        modal: true
        standardButtons: Dialog.Close
        property string preview: ""
        property string status: ""

        ColumnLayout {
            anchors.fill: parent
            Label {
                Layout.fillWidth: true
                text: qsTr("This is all the report contains. Names, addresses and serial numbers are left out. Save it and send the file to the person helping you.")
                wrapMode: Text.Wrap
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    text: report.preview
                    readOnly: true
                    wrapMode: TextEdit.Wrap
                    textFormat: TextEdit.PlainText
                    Accessible.name: qsTr("Contents of the report")
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: page.theme.tokens.spaceSm
                DiagnosticButton {
                    text: qsTr("Save as data (JSON)")
                    onClicked: { saveFile.format = "json"; saveFile.open(); }
                }
                DiagnosticButton {
                    text: qsTr("Save as text")
                    onClicked: { saveFile.format = "markdown"; saveFile.open(); }
                }
            }
            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: report.status
                wrapMode: Text.Wrap
            }
        }

        Dialogs.FileDialog {
            id: saveFile
            property string format: "json"
            title: qsTr("Save diagnostic report")
            fileMode: Dialogs.FileDialog.SaveFile
            defaultSuffix: format === "json" ? "json" : "md"
            nameFilters: [qsTr("JSON files (*.json)"), qsTr("Markdown files (*.md)")]
            selectedNameFilter.index: format === "json" ? 0 : 1
            onAccepted: report.status = page.diagnostics.saveReport(selectedFile, format)
                ? qsTr("Report saved.") : qsTr("Could not save the report.")
        }
    }
}
