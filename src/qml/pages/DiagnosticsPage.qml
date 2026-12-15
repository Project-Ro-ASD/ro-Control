pragma ComponentBehavior: Bound

import QtQuick
import "../style/StatusText.js" as Status
import QtQuick.Controls
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    property var controlClient: null
    objectName: "diagnosticsPage"
    required property var diagnostics
    required property var theme
    property real uiScale: 1
    property bool windowVisible: visible
    signal openRelated(string route, string rule, string subject)

    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    property string view: "checks"
    property string severityFilter: "all"
    property bool showHidden: false
    property string expandedId: ""
    readonly property var levels: ["normal", "informational", "warning", "critical", "unknown"]
    readonly property var counts: diagnostics?.counts ?? ({})
    readonly property var rows: {
        if (!windowVisible)
            return [];
        const source = page.view === "events" ? diagnostics?.events : diagnostics?.checks;
        return Array.from(source ?? []).filter(row =>
            (severityFilter === "all" || row.severity === severityFilter) &&
            (page.view !== "events" || showHidden || !row.hidden));
    }
    onWindowVisibleChanged: if (windowVisible) diagnostics?.refresh()
    Component.onCompleted: if (windowVisible) diagnostics?.refresh()

    function level(code) {
        switch (code) {
        case "normal": return qsTr("Normal");
        case "informational": return qsTr("Informational");
        case "warning": return qsTr("Warning");
        case "critical": return qsTr("Critical");
        default: return qsTr("Unknown");
        }
    }

    function validity(code) {
        switch (code) {
        case "valid": return qsTr("Valid evidence");
        case "stale": return qsTr("Stale sample");
        case "invalid": return qsTr("Invalid measurement");
        case "unsupported": return qsTr("Measurement not supported");
        case "suspended": return qsTr("Device suspended");
        case "disconnected": return qsTr("Provider disconnected");
        case "access_denied": return qsTr("Access denied");
        case "error": return qsTr("Provider error");
        case "unavailable": return qsTr("Measurement unavailable");
        default: return qsTr("Awaiting evidence");
        }
    }

    function eventStatus(row) {
        switch (row.state) {
        case "active": return qsTr("Ongoing");
        case "resolved": return qsTr("Resolved");
        case "subject_removed": return qsTr("Subject removed");
        default: return qsTr("Current status unverified");
        }
    }

    function title(rule) {
        switch (rule) {
        case "cpu.temperature": return qsTr("CPU temperature");
        case "cpu.usage": return qsTr("CPU utilization");
        case "cpu.topology": return qsTr("CPU frequency and topology");
        case "cpu.pressure": return qsTr("CPU pressure");
        case "cpu.throttle": return qsTr("CPU thermal throttling counters");
        case "memory.usage": return qsTr("Memory, swap and compression");
        case "memory.pressure": return qsTr("Memory pressure");
        case "battery.inventory": return qsTr("Battery and AC inventory");
        case "battery.capacity": return qsTr("Battery capacity and charge");
        case "gpu.inventory": return qsTr("Graphics inventory");
        case "gpu.telemetry": return qsTr("Graphics telemetry");
        case "gpu.policy": return qsTr("GPU temperature policy");
        case "gpu.safety": return qsTr("Fan safety override");
        case "power.profile": return qsTr("System power profile");
        case "power.application_profiles": return qsTr("Application profile holds");
        case "power.gamemode": return qsTr("GameMode session service");
        case "storage.inventory": return qsTr("Storage inventory");
        case "storage.filesystem": return qsTr("Filesystem capacity and access");
        case "storage.smart": return qsTr("Drive SMART status");
        case "network.inventory": return qsTr("Local network inventory");
        case "network.link": return qsTr("Local link and counters");
        case "service.inventory": return qsTr("Service inventory");
        case "service.unit": return qsTr("Service runtime state");
        case "service.restart": return qsTr("Latest restart result");
        case "system.environment": return qsTr("Resource observation scope");
        case "kernel.compatibility": return qsTr("Kernel and Secure Boot");
        case "firmware.provider": return qsTr("Firmware provider");
        case "driver.inventory": return qsTr("Linux driver inventory");
        case "driver.module": return qsTr("Graphics kernel module");
        case "kernel.journal": return qsTr("Kernel journal and OOM kills");
        case "control.connection": return qsTr("Control service connection");
        case "control.sampling": return qsTr("GPU sampling and timing");
        case "control.results": return qsTr("Control operation results");
        case "control.audit": return qsTr("Authorized audit summary");
        case "ecosystem.sentinel": return "Sentinel";
        case "ecosystem.ro-store": return "RO Store";
        case "ecosystem.ro-kernel": return "RO-Kernel";
        case "ecosystem.ro-repo": return "RO-Repo";
        case "ecosystem.oem": return qsTr("OEM provider");
        default: return rule;
        }
    }

    function explanation(row) {
        const m = row.measurements ?? {};
        switch (row.rule) {
        case "cpu.temperature":
            if (m.deviceCriticalC !== undefined || m.deviceMaximumC !== undefined)
                return qsTr("Temperature is evaluated against the sensor limits and the HealthGuard policy.");
            return qsTr("Temperature is evaluated against the configured HealthGuard policy.");
        case "gpu.policy":
            return qsTr("Temperature is evaluated against the configured HealthGuard policy.");
        case "cpu.usage":
        case "memory.usage":
            return m.sustainedHighUsage ? qsTr("High utilization persisted for at least 30 seconds.")
                                        : qsTr("Observed utilization and capacity.");
        case "memory.pressure":
            return row.severity === "warning" ? qsTr("The kernel reported sustained time stalled on memory.")
                                              : qsTr("Kernel pressure-stall measurements.");
        case "cpu.throttle":
            return m.counterIncreased ? qsTr("A CPU thermal throttle counter increased between samples.")
                                      : qsTr("Counters record thermal events when the CPU exposes them.");
        case "gpu.telemetry":
            return m.channelsAboveCritical || m.channelsAboveMax
                ? qsTr("One or more GPU sensors reached a limit reported by the device.")
                : qsTr("Measurements and provider status for this graphics device.");
        case "gpu.safety":
            return m.safetyOverrideActive ? qsTr("The control service reports an active fan safety override.")
                                          : qsTr("The control service reports cooling status. Physical control needs hardware verification.");
        case "battery.capacity":
            return qsTr("The capacity ratio describes battery aging. It is calculated from comparable full and design values.");
        case "storage.filesystem":
            if (m.becameReadOnly)
                return qsTr("This mount changed to read-only during observation.");
            return m.highUsage ? qsTr("This filesystem is approaching its available capacity.")
                               : qsTr("Capacity and mount permissions observed by the system.");
        case "storage.smart":
            return qsTr("Latest explicit SMART read for this drive.");
        case "service.inventory":
            return m.userScope ? qsTr("Units in the user service manager.") : qsTr("Units in the system service manager.");
        case "kernel.journal":
            return qsTr("Bounded sample from the current boot. Only aggregate counts are retained.");
        case "system.environment":
            return qsTr("Resource measurements reflect the files visible to ro-Control. Container quotas need independent evidence.");
        case "kernel.compatibility":
            return qsTr("Running and next kernel evidence from Driver Center.");
        case "ecosystem.ro-repo":
            return qsTr("Status of configured local RPM channels. Package signatures require separate verification.");
        case "control.connection":
            return qsTr("Control1 connection: %1. Fan and power policy controls depend on this connection.").arg(Status.label(m.connectionState ?? "unknown"));
        case "control.sampling":
            return m.daemon ? qsTr("Timing observed by the control service.") : qsTr("Timing observed by the desktop application.");
        case "power.application_profiles":
            if (m.thermalSafetyOverride)
                return qsTr("Thermal safety protection prevented or released a performance profile hold.");
            if (m.readbackMismatch)
                return qsTr("The active provider profile differs from the requested temporary hold priority.");
            if (m.unexpectedRelease)
                return qsTr("The power profile provider disconnected while a temporary hold was active.");
            if (m.conflictActive)
                return qsTr("Multiple temporary profile holds are active simultaneously.");
            return qsTr("Temporary application profile hold ownership and provider read-back.");
        case "power.gamemode":
            return m.accessIssue
                ? qsTr("GameMode reported an access or interface error on the session bus.")
                : qsTr("Read-only observation of the Feral GameMode user session service.");
        default:
            return "";
        }
    }

    function nextStep(row) {
        if (row.validity !== "valid")
            return qsTr("Open the related view to check data availability.");
        if (row.rule === "storage.smart")
            return qsTr("Check the drive details and confirm that a current backup is available.");
        if (row.rule === "control.connection")
            return qsTr("Check the control service and its journal.");
        if (row.rule.startsWith("service."))
            return qsTr("Inspect the selected service and its journal.");
        if (row.rule === "kernel.journal")
            return qsTr("Review memory pressure and kernel events together.");
        if (row.rule === "storage.filesystem")
            return qsTr("Review the affected filesystem and the available capacity.");
        if (row.rule === "memory.pressure")
            return qsTr("Inspect memory demand and swap activity.");
        return qsTr("Inspect recent measurements and the related device status.");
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

    component DiagnosticButton: Components.ActionButton {
        theme: page.theme
        uiScale: page.uiScale
        compact: true
        tone: "secondary"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: page.theme.tokens.spaceMd

        Components.PageHeader {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("System Health")
            subtitle: qsTr("Hardware, system services and recent diagnostic events")
        }

        Flow {
            Layout.fillWidth: true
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

        Components.ControlServiceStatus {
            Layout.fillWidth: true
            visible: !!page.controlClient
            theme: page.theme
            uiScale: page.uiScale
            client: page.controlClient
        }

        Components.ViewSelector {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            currentView: page.view
            views: [{id: "checks", label: qsTr("Health checks")},
                    {id: "events", label: qsTr("Event history")}]
            onActivated: id => { page.view = id; results.positionViewAtBeginning(); }
        }

        Flow {
            Layout.fillWidth: true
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

            DiagnosticButton {
                text: qsTr("Refresh checks")
                visible: page.view === "checks"
                onClicked: page.diagnostics?.refresh()
            }

            DiagnosticButton {
                text: qsTr("Review diagnostic report")
                objectName: "diagnosticsReportButton"
                visible: page.view === "checks"
                onClicked: {
                    report.preview = page.diagnostics.reportPreview();
                    report.status = "";
                    report.open();
                }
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
            visible: page.rows.length === 0
            theme: page.theme
            text: page.view === "events" ? qsTr("No matching events") : qsTr("No matching checks")
        }

        ListView {
            id: results
            objectName: "diagnosticsResults"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: page.theme.tokens.spaceSm
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            model: page.rows.length
            delegate: Components.SurfaceCard {
                id: result
                required property int index
                readonly property var row: page.rows[index] ?? ({})
                readonly property string identity: row.eventId ? "event:" + row.eventId : row.id ?? ""
                readonly property string description: row.validity === "valid" ? page.explanation(row) : ""
                width: Math.max(0, results.width - page.theme.tokens.spaceMd)
                theme: page.theme
                uiScale: page.uiScale
                title: page.title(row.rule ?? "")
                padding: Math.round(page.theme.tokens.spaceMd * page.uiScale)
                headingSpacing: page.theme.tokens.spaceSm

                Components.StatusIndicator {
                    Layout.fillWidth: true
                    theme: page.theme
                    tone: page.tone(result.row.severity)
                    text: [page.level(result.row.severity), page.validity(result.row.validity),
                           result.row.eventId ? page.eventStatus(result.row) : ""]
                        .filter(value => value.length > 0).join(" · ")
                }

                Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: result.description
                    textFormat: Text.PlainText
                    color: page.theme.text
                    wrapMode: Text.Wrap
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: page.theme.tokens.spaceXs

                    Components.DisclosureButton {
                        theme: page.theme
                        uiScale: page.uiScale
                        caption: qsTr("Technical details")
                        checked: page.expandedId === result.identity
                        onToggled: page.expandedId = checked ? result.identity : ""
                    }

                    DiagnosticButton {
                        tone: "tertiary"
                        text: qsTr("Open related view")
                        visible: !!result.row.route
                        onClicked: page.openRelated(result.row.route, result.row.rule, result.row.subject)
                    }

                    DiagnosticButton {
                        text: qsTr("Read audit summary")
                        visible: result.row.rule === "control.connection" && result.row.measurements?.connected
                        Accessible.description: qsTr("Uses the existing audit authorization policy.")
                        onClicked: page.diagnostics.requestAudit()
                    }
                    DiagnosticButton {
                        text: qsTr("Mark as seen")
                        visible: !!result.row.eventId && !result.row.seen
                        onClicked: page.diagnostics.markSeen(result.row.eventId)
                    }
                    DiagnosticButton {
                        text: result.row.hidden ? qsTr("Show event") : qsTr("Hide event")
                        visible: !!result.row.eventId
                        onClicked: page.diagnostics.setHidden(result.row.eventId, !result.row.hidden)
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: page.expandedId === result.identity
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
                            qsTr("First observed %1").arg(page.timeLabel(row.firstSeenUtcMs)),
                            qsTr("Last observed %1").arg(page.timeLabel(row.lastSeenUtcMs)),
                            qsTr("Sample %1 · Generation %2").arg(page.timeLabel(row.capturedAtUtcMs))
                                .arg((row.generation ?? 0).toLocaleString(Qt.locale(), "f", 0))
                        ];
                        if (row.subject)
                            output.push(qsTr("Subject: %1").arg(row.subject));
                        if (row.endedAtUtcMs > 0)
                            output.push(qsTr("Last transition %1").arg(page.timeLabel(row.endedAtUtcMs)));
                        for (const [key, value] of Object.entries(row.measurements ?? {}))
                            output.push(key + "  " + page.fieldValue(key, value));
                        for (const [key, value] of Object.entries(row.localDetails ?? {}))
                            if (value !== "" && value !== undefined)
                                output.push(key + "  " + page.fieldValue(key, value));
                        if (["critical", "warning", "unknown"].includes(row.severity))
                            output.push(page.nextStep(row));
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
        title: qsTr("Diagnostic report preview")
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
                text: qsTr("Includes version, resource inventory, provider status, health checks and aggregate error counts. Identifiers are replaced with report-local aliases. Raw logs and private network data are excluded.")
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
                    Accessible.name: qsTr("Anonymized report contents")
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: page.theme.tokens.spaceSm
                DiagnosticButton {
                    text: qsTr("Save JSON")
                    onClicked: { saveFile.format = "json"; saveFile.open(); }
                }
                DiagnosticButton {
                    text: qsTr("Save Markdown")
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
