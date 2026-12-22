pragma ComponentBehavior: Bound

import QtQuick
import "../style" as Style
import "../style/StatusText.js" as Status
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Flickable {
    id: page

    property bool roStoreHandoffPending: false

    Connections {
        target: page.aiRuntimeCenter
        ignoreUnknownSignals: true

        function onRoStoreHandoffFinished(result) {
            page.roStoreHandoffPending = false;
            page.handoffFeedback = result.message || "";
            page.handoffFeedbackError = !result.success;
        }
    }

    objectName: "aiRuntimePage"
    required property var theme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0
    property bool active: false
    readonly property var runtimeRows: currentView === "runtimes" ? Array.from(aiRuntimeCenter?.runtimes ?? []) : []
    readonly property var nonmatchingRuntimes: runtimeRows.filter(row => row.hardwareEligibility === "no_matching_hardware")
    readonly property var applicableRuntimes: runtimeRows.filter(row => row.hardwareEligibility !== "no_matching_hardware")
        .sort((a, b) => runtimePriority(a) - runtimePriority(b))

    // Package sources are repository ids; "fedora" is shown as the system repository.
    function packageSourceLabel(source) {
        if (!source)
            return qsTr("Unknown source")
        if (source === "fedora")
            return qsTr("System repository")
        return source
    }

    function runtimePriority(runtime) {
        if (runtime.status === "verified_ready" || runtime.status === "available")
            return 0;
        if (runtime.installationState === "installed")
            return 1;
        if (runtime.hardwareEligibility === "supported")
            return 2;
        return 3;
    }
    property string currentView: "overview"
    property var aiRuntimeCenter: null
    property var diagnostics: null

    property string handoffFeedback: ""
    property bool handoffFeedbackError: false
    property string pendingPackageId: ""
    property string pendingPackageReason: ""
    property string sentinelFeedback: ""
    property bool sentinelFeedbackError: false
    property string pendingSentinelAction: ""
    property string pendingSentinelProviderId: ""
    property string pendingSentinelModelId: ""

    contentWidth: width
    contentHeight: contentColumn.implicitHeight + Math.round(24 * uiScale)
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    ScrollBar.vertical: ThemedScrollBar { theme: page.theme }

    onActiveChanged: {
        if (active && aiRuntimeCenter && !aiRuntimeCenter.busy) {
            aiRuntimeCenter.refreshAsync(false, false);
        }
    }

    function runtimeStatusLabel(status) {
        switch (status) {
        case "verified_ready": return qsTr("Verified Ready");
        case "available": return qsTr("Available (Unverified)");
        case "installed": return qsTr("Installed Only");
        case "dependencies_missing": return qsTr("Dependencies Missing");
        case "permission_required": return qsTr("Permission Required");
        case "hardware_unsupported": return qsTr("Hardware Unsupported");
        case "compatibility_unknown": return qsTr("Compatibility Unknown");
        case "error": return qsTr("Probe Error");
        case "not_detected":
        default:
            return qsTr("Not Detected");
        }
    }

    function runtimeName(runtime) {
        return runtime.id === "cpu_fallback" ? qsTr("CPU fallback") : runtime.name || runtime.id;
    }

    function runtimeSummary() {
        const runtimes = Array.from(aiRuntimeCenter?.runtimes ?? []);
        if (!runtimes.length)
            return "";
        const ready = runtimes.filter(runtime => runtime.status === "verified_ready").map(runtimeName);
        if (ready.length)
            return qsTr("Verified ready: %1").arg(ready.join(", "));
        const available = runtimes.filter(runtime => runtime.status === "available").map(runtimeName);
        if (available.length)
            return qsTr("Available (unverified): %1").arg(available.join(", "));
        return qsTr("No verified AI compute runtimes detected.");
    }

    function sentinelCompatLabel(compat) {
        switch (compat) {
        case "indirect_via_engine": return qsTr("Sentinel: via local engine");
        case "supported_fallback": return qsTr("Sentinel: CPU fallback");
        case "unsupported_by_sentinel": return qsTr("Not integrated in Sentinel");
        default: return qsTr("Sentinel: Unknown");
        }
    }

    function formatMiB(mib, allowZero) {
        if (mib === 0 && allowZero)
            return qsTr("0 MiB");
        if (!Number.isFinite(mib) || mib <= 0)
            return qsTr("Unknown");
        if (mib >= 1024)
            return Status.measurement(mib / 1024, qsTr("GiB"), 1);
        return Status.measurement(mib, qsTr("MiB"), 0);
    }

    function sentinelStateLabel(state) {
        switch (state) {
        case "capabilities_available": return qsTr("Connected (Capabilities Verified)");
        case "reachable": return qsTr("Local Service Reachable");
        case "installed_not_running": return qsTr("Installed (Daemon Not Running)");
        case "protocol_incompatible": return qsTr("Protocol Incompatible");
        case "temporarily_unavailable": return qsTr("Temporarily Unavailable");
        case "upstream_required": return qsTr("Upstream Support Required");
        case "error": return qsTr("Connection Error");
        case "not_installed":
        default:
            return qsTr("Not Installed");
        }
    }

    function modelCompatLabel(tier) {
        switch (tier) {
        case "likely_fits_gpu": return qsTr("Likely Fits Single GPU (Unverified)");
        case "tight_gpu_or_partial_offload": return qsTr("Tight GPU / Partial Offload");
        case "cpu_fallback_only": return qsTr("CPU Fallback Only");
        case "insufficient_memory": return qsTr("Estimated Memory Shortfall");
        default: return qsTr("Unknown");
        }
    }

    ColumnLayout {
        id: contentColumn
        width: page.width - Math.round(16 * page.uiScale)
        x: Math.round(8 * page.uiScale)
        y: Math.round(8 * page.uiScale)
        spacing: Math.round(Style.RoTokens.spaceLg * page.uiScale)

        PageHeader {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Local AI")
            subtitle: page.runtimeSummary()
        }

        ViewSelector {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            currentView: page.currentView
            views: [
                {id: "overview", label: qsTr("Overview")},
                {id: "runtimes", label: qsTr("Compute Runtimes")},
                {id: "models", label: qsTr("Local Models")},
                {id: "permissions", label: qsTr("Permissions and Diagnostics")}
            ]
            onActivated: id => {
                page.currentView = id;
                page.contentY = 0;
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: page.theme.tokens.spaceSm

            ActionButton {
                theme: page.theme
                compact: true
                uiScale: page.uiScale
                text: (page.aiRuntimeCenter && page.aiRuntimeCenter.busy)
                      ? qsTr("Scanning...") : qsTr("Refresh")
                enabled: page.aiRuntimeCenter !== null && !page.aiRuntimeCenter.busy
                onClicked: if (page.aiRuntimeCenter) page.aiRuntimeCenter.refreshAsync(true, false)
            }

            ActionButton {
                theme: page.theme
                compact: true
                uiScale: page.uiScale
                text: qsTr("Deep Probe")
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Run additional hardware and runtime queries.")
                Accessible.description: ToolTip.text
                enabled: page.aiRuntimeCenter !== null && !page.aiRuntimeCenter.busy
                onClicked: if (page.aiRuntimeCenter) page.aiRuntimeCenter.refreshAsync(true, true)
            }
        }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: (page.aiRuntimeCenter && page.aiRuntimeCenter.lastVerifiedDisplay)
                  ? qsTr("Checked: %1").arg(page.aiRuntimeCenter.lastVerifiedDisplay)
                  : qsTr("Not checked")
            color: page.theme.textMuted
        }

        // Hardware Capabilities Panel (CPU, RAM, Per-GPU)
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("AI Hardware Capabilities")
            visible: page.currentView === "overview"
            subtitle: qsTr("CPU instruction sets, system memory, and per-GPU memory (dedicated VRAM is never pooled across GPUs or conflated with shared system RAM).")

            GridLayout {
                Layout.fillWidth: true
                columns: page.width > 900 ? 2 : 1
                columnSpacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                rowSpacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                DetailRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("CPU Architecture")
                    value: {
                        const entry = page.aiRuntimeCenter?.cpuCapability?.architecture;
                        return entry && entry !== "unknown" ? entry : qsTr("Unknown");
                    }
                }

                DetailRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("Physical Cores")
                    value: {
                        const entry = page.aiRuntimeCenter?.cpuCapability?.physicalCores;
                        return entry > 0 ? Number(entry).toLocaleString(Qt.locale(), "f", 0) : qsTr("Unknown");
                    }
                }

                DetailRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("Logical Processors")
                    value: {
                        const entry = page.aiRuntimeCenter?.cpuCapability?.logicalThreads;
                        return entry > 0 ? Number(entry).toLocaleString(Qt.locale(), "f", 0) : qsTr("Unknown");
                    }
                }

                DetailRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("Verified CPU Vector ISA")
                    value: {
                        if (!page.aiRuntimeCenter || !page.aiRuntimeCenter.cpuCapability)
                            return qsTr("Unverified");
                        const isas = page.aiRuntimeCenter.cpuCapability.instructionSets || [];
                        return isas.length > 0 ? isas.join(", ") : qsTr("None verified");
                    }
                }

                DetailRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("System RAM (Total / Available)")
                    value: {
                        if (!page.aiRuntimeCenter || !page.aiRuntimeCenter.memoryCapability)
                            return qsTr("Unknown");
                        const m = page.aiRuntimeCenter.memoryCapability;
                        return m.valid
                               ? page.formatMiB(m.totalRamMiB) + " / " + page.formatMiB(m.availableRamMiB, true)
                               : qsTr("Unavailable");
                    }
                }

                DetailRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("GPU Topology")
                    value: {
                        if (!page.aiRuntimeCenter)
                            return qsTr("Unknown");
                        const count = (page.aiRuntimeCenter.gpus || []).length;
                        if (count === 0)
                            return qsTr("No GPU detected");
                        if (page.aiRuntimeCenter.hybridGraphics)
                            return qsTr("%1 GPUs (Hybrid Graphics)").arg(count);
                        if (page.aiRuntimeCenter.multiGpu)
                            return qsTr("%1 GPUs (Multi-GPU, unpooled VRAM)").arg(count);
                        return qsTr("1 GPU");
                    }
                }
            }

            Repeater {
                model: page.aiRuntimeCenter ? page.aiRuntimeCenter.gpus : []

                delegate: Rectangle {
                    id: gpuCard
                    required property var modelData
                    Layout.fillWidth: true
                    radius: Style.RoTokens.radiusSm
                    color: page.theme.shellAlt
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: gpuCardCol.implicitHeight + 24

                    ColumnLayout {
                        id: gpuCardCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: {
                                    const vendor = gpuCard.modelData.vendor || "";
                                    const model = gpuCard.modelData.model || gpuCard.modelData.hardwareId || qsTr("GPU");
                                    return model.startsWith(vendor) ? model : vendor + " " + model;
                                }
                                font.weight: Font.DemiBold
                                color: page.theme.text
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                            }
                            InfoBadge {
                                theme: page.theme
                                text: Status.gpuClass(gpuCard.modelData.gpuClass)
                                visible: text.length > 0
                                backgroundColor: page.theme.cardStrong
                                foregroundColor: page.theme.textSoft
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: {
                                const g = gpuCard.modelData;
                                const memDesc = g.memoryKind === "dedicated"
                                    ? (g.dedicatedVramKnown
                                       ? qsTr("Dedicated VRAM: %1 total / %2 available").arg(page.formatMiB(g.dedicatedVramTotalMiB)).arg((g.dedicatedVramAvailableKnown ? page.formatMiB(g.dedicatedVramAvailableMiB, true) : qsTr("Unknown")))
                                       : qsTr("Dedicated VRAM: unverified"))
                                    : (g.memoryKind === "shared"
                                       ? qsTr("Shared System Memory (not dedicated VRAM)")
                                       : qsTr("Memory kind: unknown"));
                                const archDesc = g.architectureVerified ? g.architecture : qsTr("unverified arch");
                                return qsTr("ID: %1 • Driver: %2 • Arch: %3 • %4 • Power: %5")
                                    .arg(g.hardwareId || "-")
                                    .arg(g.driver || g.kernelModule || "-")
                                    .arg(archDesc)
                                    .arg(memDesc)
                                    .arg(g.runtimePowerStatus || "unknown");
                            }
                        }
                    }
                }
            }
        }

        // AI Runtimes Panel (CUDA, ROCm, Intel, Vulkan, CPU)
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("AI Compute Runtimes")
            visible: page.currentView === "runtimes"
            subtitle: qsTr("Installation, hardware eligibility, user permissions, runtime verification, and Sentinel compatibility are tracked independently.")

            Repeater {
                model: page.applicableRuntimes
                delegate: runtimeCard
            }

            DisclosureButton {
                id: otherRuntimes
                theme: page.theme
                caption: qsTr("Runtimes without matching hardware")
                visible: page.nonmatchingRuntimes.length > 0
            }

            Repeater {
                model: otherRuntimes.checked ? page.nonmatchingRuntimes : []
                delegate: runtimeCard
            }

            Component {
                id: runtimeCard
                Rectangle {
                    id: rtCard
                    required property var modelData
                    Layout.fillWidth: true
                    radius: Style.RoTokens.radiusSm
                    color: page.theme.shellAlt
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: rtCol.implicitHeight + 24

                    ColumnLayout {
                        id: rtCol
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                text: page.runtimeName(rtCard.modelData)
                                font.pixelSize: Math.round(14 * page.uiScale)
                                font.weight: Font.DemiBold
                                color: page.theme.text
                                Layout.fillWidth: true
                            }

                            StatusIndicator {
                                theme: page.theme
                                Layout.maximumWidth: rtCard.width * 0.48
                                text: rtCard.modelData.hardwareEligibility === "no_matching_hardware"
                                    ? qsTr("No matching hardware") : page.runtimeStatusLabel(rtCard.modelData.status)
                                tone: rtCard.modelData.hardwareEligibility === "no_matching_hardware" ? "neutral"
                                    : rtCard.modelData.status === "verified_ready" ? "success"
                                    : rtCard.modelData.status === "error" ? "error" : "neutral"
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: {
                                const r = rtCard.modelData;
                                let line = qsTr("Install: %1 • Hardware: %2 • Access: %3 • Runtime: %4")
                                    .arg(Status.integration(r.installationState))
                                    .arg(Status.integration(r.hardwareEligibility))
                                    .arg(Status.integration(r.userAccessState))
                                    .arg(Status.integration(r.runtimeAvailability));
                                if (r.id === "cuda") {
                                    const api = r.driverApiVersion ? r.driverApiVersion : qsTr("none");
                                    const tk = r.toolkitInstalled ? (r.toolkitVersion || qsTr("installed")) : qsTr("not installed");
                                    line += " • " + qsTr("Driver API: %1 • Toolkit: %2").arg(api).arg(tk);
                                }
                                return line + " · " + page.sentinelCompatLabel(r.sentinelCompatibility);
                            }
                        }

                        DisclosureButton {
                            id: runtimeDetails
                            theme: page.theme
                            caption: qsTr("Technical diagnostics")
                            visible: (rtCard.modelData.reasons || []).length > 0 ||
                                (rtCard.modelData.missingComponents || []).length > 0 ||
                                (rtCard.modelData.uncertainties || []).length > 0
                        }

                        Label {
                            visible: runtimeDetails.checked && (rtCard.modelData.reasons || []).length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.text
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: (rtCard.modelData.reasons || []).join(" ")
                        }

                        Label {
                            visible: runtimeDetails.checked && (rtCard.modelData.missingComponents || []).length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.danger
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: qsTr("Missing: %1").arg((rtCard.modelData.missingComponents || []).join(", "))
                        }

                        Label {
                            visible: runtimeDetails.checked && (rtCard.modelData.uncertainties || []).length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(11 * page.uiScale)
                            text: qsTr("Note: %1").arg((rtCard.modelData.uncertainties || []).join(" "))
                        }
                    }
                }
            }
        }

        // 3. Sentinel Connection
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("Sentinel Connection")
            visible: page.currentView === "overview" || page.currentView === "permissions"
            subtitle: qsTr("Local Unix socket IPC status (protocol v1.1). Sentinel is never started automatically without your consent.")

            Label {
                visible: page.sentinelFeedback.length > 0
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: page.sentinelFeedbackError ? page.theme.danger : page.theme.accentA
                text: page.sentinelFeedback
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Connection State")
                value: {
                    const sc = page.aiRuntimeCenter ? page.aiRuntimeCenter.sentinelConnection : null;
                    return sc ? page.sentinelStateLabel(sc.connectionState) : qsTr("Unknown");
                }
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Protocol & Daemon Version")
                value: {
                    const sc = page.aiRuntimeCenter ? page.aiRuntimeCenter.sentinelConnection : null;
                    if (!sc || !sc.reachable)
                        return qsTr("Not connected");
                    return qsTr("IPC v%1 • Daemon %2").arg(sc.protocolVersion || "unknown").arg(sc.daemonVersion || "unknown");
                }
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Verified Capabilities")
                value: {
                    const sc = page.aiRuntimeCenter ? page.aiRuntimeCenter.sentinelConnection : null;
                    const caps = (sc && sc.negotiatedCapabilities) ? sc.negotiatedCapabilities : [];
                    return caps.length > 0 ? caps.join(", ") : qsTr("None negotiated");
                }
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Detected Local Inference Engines")
                value: {
                    if (!page.aiRuntimeCenter || !page.aiRuntimeCenter.sentinel)
                        return qsTr("None");
                    const engines = page.aiRuntimeCenter.sentinel.detectedLocalEngines || [];
                    return engines.length > 0 ? engines.join(", ") : qsTr("None detected locally");
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ActionButton {
                    theme: page.theme
                    text: qsTr("Open Sentinel")
                    enabled: page.aiRuntimeCenter !== null
                             && page.aiRuntimeCenter.sentinelConnection
                             && page.aiRuntimeCenter.sentinelConnection.desktopAppInstalled === true
                    onClicked: {
                        page.pendingSentinelAction = "launch_app";
                        page.pendingSentinelProviderId = "";
                        page.pendingSentinelModelId = "";
                        confirmSentinelDialog.open();
                    }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: page.theme.textMuted
                    font.pixelSize: Math.round(11 * page.uiScale)
                    text: {
                        const sc = page.aiRuntimeCenter ? page.aiRuntimeCenter.sentinelConnection : null;
                        if (sc?.errorCode)
                            return sc.errorCode;
                        return qsTr("Model downloads, inference, and permission changes are owned by Sentinel.");
                    }
                }
            }
        }

        // 4. Local Models
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("Local Models")
            visible: page.currentView === "models"
            subtitle: qsTr("Models reported by Sentinel over verified local IPC. Model lifecycle and inference remain in Sentinel.")

            Label {
                visible: !page.aiRuntimeCenter || (page.aiRuntimeCenter.localModels || []).length === 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: page.theme.textMuted
                text: {
                    const sc = page.aiRuntimeCenter ? page.aiRuntimeCenter.sentinelConnection : null;
                    if (!sc || !sc.reachable)
                        return qsTr("Connect the Sentinel daemon to view local models.");
                    if (!sc.protocolCompatible)
                        return qsTr("Local models require a compatible Sentinel connection.");
                    if (sc.inventoryState === "invalid")
                        return qsTr("Sentinel returned an invalid model inventory.");
                    if (sc.inventoryState !== "empty")
                        return qsTr("Sentinel model inventory is unavailable.");
                    return qsTr("No models reported by Sentinel yet. Manage downloads directly in Sentinel.");
                }
            }

            Repeater {
                model: page.aiRuntimeCenter ? page.aiRuntimeCenter.localModels : []

                delegate: Rectangle {
                    id: modelCard
                    required property var modelData
                    Layout.fillWidth: true
                    radius: Style.RoTokens.radiusSm
                    color: page.theme.shellAlt
                    border.width: 1
                    border.color: modelCard.modelData.active ? page.theme.accentA : page.theme.border
                    implicitHeight: modelRow.implicitHeight + 20

                    RowLayout {
                        id: modelRow
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WrapAnywhere
                                textFormat: Text.PlainText
                                text: (modelCard.modelData.displayName || modelCard.modelData.modelId || "")
                                      + (modelCard.modelData.active ? qsTr(" (Active)") : "")
                                font.weight: Font.DemiBold
                                color: page.theme.text
                            }

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WrapAnywhere
                                textFormat: Text.PlainText
                                color: page.theme.textMuted
                                visible: modelCard.modelData.displayName !== modelCard.modelData.modelId
                                text: modelCard.modelData.modelId
                            }

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: page.theme.textSoft
                                font.pixelSize: Math.round(12 * page.uiScale)
                                textFormat: Text.PlainText
                                text: qsTr("Provider: %1 • State: %2 • Health: %3%4")
                                      .arg(modelCard.modelData.providerId || "unknown")
                                      .arg(modelCard.modelData.installed ? qsTr("Installed")
                                           : modelCard.modelData.downloadable ? qsTr("Downloadable")
                                           : qsTr("Installation Unknown"))
                                      .arg(modelCard.modelData.health || "unknown")
                                      .arg(modelCard.modelData.quantization ? (" • " + modelCard.modelData.quantization) : "")
                            }
                        }

                        ActionButton {
                            theme: page.theme
                            visible: page.aiRuntimeCenter?.sentinelBoundary?.supportsModelSelect === true
                            text: modelCard.modelData.active ? qsTr("Selected") : qsTr("Select Model")
                            enabled: !modelCard.modelData.active
                                     && modelCard.modelData.selectable === true
                                     && page.aiRuntimeCenter !== null
                                     && !page.aiRuntimeCenter.busy
                                     && !page.aiRuntimeCenter.sentinelSelectionBusy
                                     && page.aiRuntimeCenter.sentinelBoundary
                                     && page.aiRuntimeCenter.sentinelBoundary.supportsModelSelect === true
                            onClicked: {
                                page.pendingSentinelAction = "select_model";
                                page.pendingSentinelProviderId = modelCard.modelData.providerId || "";
                                page.pendingSentinelModelId = modelCard.modelData.modelId || "";
                                confirmSentinelDialog.open();
                            }
                        }
                    }
                }
            }
        }

        // 5. Model Compatibility
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("Model Compatibility")
            subtitle: qsTr("Conservative memory fit estimates against single-GPU VRAM and available RAM. File size does not equal total working memory; VRAM is never pooled across GPUs.")
            visible: (page.currentView === "models") && page.aiRuntimeCenter !== null && (page.aiRuntimeCenter.modelCompatibilities || []).length > 0

            Repeater {
                model: page.aiRuntimeCenter ? page.aiRuntimeCenter.modelCompatibilities : []

                delegate: Rectangle {
                    id: compatCard
                    required property var modelData
                    Layout.fillWidth: true
                    radius: Style.RoTokens.radiusSm
                    color: page.theme.shellAlt
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: compatCol.implicitHeight + 20

                    ColumnLayout {
                        id: compatCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 4

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WrapAnywhere
                            textFormat: Text.PlainText
                            text: (compatCard.modelData.displayName || compatCard.modelData.modelId || "")
                                  + " — " + page.modelCompatLabel(compatCard.modelData.compatibilityTier)
                            font.weight: Font.DemiBold
                            color: page.theme.text
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: qsTr("File: %1 • Est. Working Memory: %2 • Single-GPU VRAM: %3 • Avail. RAM: %4")
                                  .arg(compatCard.modelData.modelFileSizeMiB > 0 ? page.formatMiB(compatCard.modelData.modelFileSizeMiB) : qsTr("Unknown"))
                                  .arg(compatCard.modelData.estimatedWorkingMemoryMiB > 0 ? page.formatMiB(compatCard.modelData.estimatedWorkingMemoryMiB) : qsTr("Unknown"))
                                  .arg(compatCard.modelData.singleGpuVramKnown ? page.formatMiB(compatCard.modelData.largestSingleGpuVramMiB) : qsTr("Unknown"))
                                  .arg(compatCard.modelData.availableRamKnown ? page.formatMiB(compatCard.modelData.availableRamMiB) : qsTr("Unknown"))
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(11 * page.uiScale)
                            textFormat: Text.PlainText
                            text: (compatCard.modelData.reasons || []).join(" ")
                        }
                    }
                }
            }
        }

        // 6. Active Runtime Status
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("Active Runtime Status")
            visible: page.currentView === "models"
            subtitle: qsTr("Live Sentinel daemon runtime activity and active model download progress.")

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Active Compute Backend")
                value: qsTr("Unavailable in Sentinel IPC 1.1")
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Active Model")
                value: {
                    const ar = page.aiRuntimeCenter ? page.aiRuntimeCenter.activeRuntimeStatus : null;
                    if (!ar?.selectionKnown)
                        return qsTr("Selection unavailable");
                    if (!ar.activeModelId)
                        return qsTr("None selected");
                    return (ar.activeProviderId ? (ar.activeProviderId + " / ") : "") + ar.activeModelId;
                }
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Daemon Activity")
                value: {
                    const ar = page.aiRuntimeCenter ? page.aiRuntimeCenter.activeRuntimeStatus : null;
                    if (!ar || !ar.reachable)
                        return qsTr("Daemon inactive or unreachable");
                    if (!ar.statusKnown)
                        return qsTr("Daemon activity unavailable");
                    return qsTr("Active runs: %1 • Sessions: %2").arg(ar.activeRuns || 0).arg(ar.sessions || 0);
                }
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Model Download Status")
                value: {
                    const ar = page.aiRuntimeCenter ? page.aiRuntimeCenter.activeRuntimeStatus : null;
                    const op = ar ? ar.operationStatus : null;
                    if (!op?.component)
                        return qsTr("Download status unavailable");
                    if (!op.pulling)
                        return op.errorText ? qsTr("Error: %1").arg(op.errorText) : qsTr("Idle");
                    return qsTr("Pulling %1 (%2%) %3")
                           .arg(op.activeModel || "")
                           .arg(op.progress || 0)
                           .arg(op.statusText || "");
                }
            }
        }

        // 7. Permissions and Approvals
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("Permissions and Approvals")
            visible: page.currentView === "permissions"
            subtitle: qsTr("Security boundaries enforced between ro-Control and Sentinel. Polkit remains authoritative for all privileged actions.")

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Sentinel Policy Status")
                value: {
                    const p = page.aiRuntimeCenter ? page.aiRuntimeCenter.sentinelPermissions : null;
                    if (!p || !p.verified)
                        return qsTr("Unverified (mutating permission controls disabled)");
                    return qsTr("Policy: %1 • Network: %2").arg(p.policyState || "unverified").arg(p.networkMode || "unverified");
                }
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Security Enforcement")
                value: qsTr("Read-only telemetry • Explicit user consent for model ops • Polkit authoritative")
            }

            ActionButton {
                theme: page.theme
                objectName: "aiDiagnosticPreviewButton"
                text: qsTr("Preview Diagnostic Data")
                enabled: page.diagnostics !== null
                onClicked: {
                    analysisText.text = page.diagnostics.aiAnalysisPreview();
                    analysisPreview.open();
                }
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: page.theme.textMuted
                text: qsTr("The preview stays in ro-Control. Diagnostic sharing and AI analysis are unavailable.")
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: page.theme.textSoft
                font.pixelSize: Math.round(12 * page.uiScale)
                text: (page.aiRuntimeCenter && page.aiRuntimeCenter.sentinelPermissions && page.aiRuntimeCenter.sentinelPermissions.summary)
                      ? page.aiRuntimeCenter.sentinelPermissions.summary
                      : qsTr("Sentinel permissions are managed in Sentinel. AI agents cannot modify fan, power, driver, or hardware settings.")
            }
        }

        ThemedDialog {
            theme: page.theme
            uiScale: page.uiScale
            id: analysisPreview
            objectName: "aiDiagnosticPreviewDialog"
            title: qsTr("Diagnostic Data Preview")
            modal: true
            anchors.centerIn: Overlay.overlay
            width: Math.min(page.width - 24, 680)
            height: Math.min(page.height - 24, 500)
            footer: RowLayout {
                Item { Layout.fillWidth: true }
                ActionButton {
                    theme: page.theme
                    text: qsTr("Close")
                    onClicked: analysisPreview.close()
                }
            }
            onClosed: analysisText.text = ""
            contentItem: ScrollView {
                TextArea {
                    id: analysisText
                    readOnly: true
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.WrapAnywhere
                    Accessible.name: analysisPreview.title
                }
            }
        }

        // 8. Required Packages (Ro-Store Handoff)
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("Required Packages")
            subtitle: qsTr("Verified distribution package suggestions only. Automatic installation is disabled; Ro-Store handoff requires explicit user confirmation.")
            visible: (page.currentView === "runtimes") && page.aiRuntimeCenter !== null && (page.aiRuntimeCenter.recommendations || []).length > 0

            Label {
                visible: page.handoffFeedback.length > 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: page.handoffFeedbackError ? page.theme.danger : page.theme.accentA
                text: page.handoffFeedback
            }

            Repeater {
                model: page.aiRuntimeCenter ? page.aiRuntimeCenter.recommendations : []

                delegate: Rectangle {
                    id: recCard
                    required property var modelData
                    Layout.fillWidth: true
                    radius: Style.RoTokens.radiusSm
                    color: page.theme.shellAlt
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: recRow.implicitHeight + 20

                    RowLayout {
                        id: recRow
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Label {
                                text: (recCard.modelData.packageId || "") + " (" + page.packageSourceLabel(recCard.modelData.packageSource) + ")"
                                font.weight: Font.DemiBold
                                color: page.theme.text
                            }

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: page.theme.textSoft
                                font.pixelSize: Math.round(12 * page.uiScale)
                                text: (recCard.modelData.reason || "") + " • "
                                      + qsTr("Arch: %1 • Verification: %2")
                                        .arg(recCard.modelData.architectureCompatibility || "unknown")
                                        .arg(recCard.modelData.verificationStatus || "unverified")
                            }
                        }

                        ActionButton {
                            theme: page.theme
                            text: qsTr("Open in Ro-Store")
                            enabled: !page.roStoreHandoffPending && recCard.modelData.verificationStatus === "verified"
                                     && recCard.modelData.architectureCompatibility !== "unsupported"
                                     && recCard.modelData.availabilityStatus === "missing"
                            onClicked: {
                                page.pendingPackageId = recCard.modelData.packageId;
                                page.pendingPackageReason = recCard.modelData.reason || "";
                                confirmHandoffDialog.open();
                            }
                        }
                    }
                }
            }
        }

        // 9. Ecosystem Integration
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("Ecosystem Integration")
            visible: page.currentView === "permissions"
            subtitle: qsTr("Versioned read-only hardware contract and upstream coordination status across Sentinel, Ro-Store, and Ro-Infrastructure.")

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Hardware Capability Contract")
                value: qsTr("ro-control.ai-capabilities.v1 (v1.0, read-only, vramPooled=false)")
            }

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Ro-Store Handoff Mode")
                value: Status.integration(page.aiRuntimeCenter?.roStoreBoundary?.status ?? "unknown")
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: page.theme.textMuted
                font.pixelSize: Math.round(11 * page.uiScale)
                text: {
                    const b = page.aiRuntimeCenter ? page.aiRuntimeCenter.sentinelBoundary : null;
                    const pending = (b && b.upstreamRequiredFeatures) ? b.upstreamRequiredFeatures : [];
                    return pending.length > 0
                           ? qsTr("Pending upstream support: %1").arg(pending.join(" | "))
                           : qsTr("All verified ecosystem boundaries active.");
                }
            }
        }
    }

    Connections {
        target: page.aiRuntimeCenter

        function onSentinelSelectionFinished(result) {
            page.sentinelFeedback = result.message || "";
            page.sentinelFeedbackError = !result.ok;
        }
    }

    ThemedDialog {
        theme: page.theme
        uiScale: page.uiScale
        id: confirmSentinelDialog
        modal: true
        title: qsTr("Confirm Sentinel Action")
        width: Math.min(480 * page.uiScale, page.width - 24)
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: Overlay.overlay

        contentItem: Label {
            text: page.pendingSentinelAction === "select_model"
                  ? qsTr("Ask Sentinel to select model '%1' on provider '%2'?")
                    .arg(page.pendingSentinelModelId)
                    .arg(page.pendingSentinelProviderId)
                  : qsTr("Launch Sentinel desktop application?")
            wrapMode: Text.Wrap
            color: page.theme.text
        }

        onAccepted: {
            if (!page.aiRuntimeCenter)
                return;
            if (page.pendingSentinelAction === "select_model") {
                if (page.aiRuntimeCenter.busy || page.aiRuntimeCenter.sentinelSelectionBusy)
                    return;
                page.sentinelFeedback = qsTr("Waiting for Sentinel…");
                page.sentinelFeedbackError = false;
                page.aiRuntimeCenter.selectSentinelModelAsync(
                    page.pendingSentinelProviderId,
                    page.pendingSentinelModelId,
                    true);
            } else if (page.pendingSentinelAction === "launch_app") {
                const result = page.aiRuntimeCenter.launchSentinelApp(true);
                page.sentinelFeedback = result.message || "";
                page.sentinelFeedbackError = !result.ok;
            }
        }
    }

    ThemedDialog {
        theme: page.theme
        uiScale: page.uiScale
        id: confirmHandoffDialog
        modal: true
        title: qsTr("Confirm Ro-Store Handoff")
        width: Math.min(480 * page.uiScale, page.width - 24)
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: Overlay.overlay

        contentItem: Label {
            text: qsTr("Open Ro-Store for package '%1'?\n%2\n\nNo packages will be installed automatically.")
                  .arg(page.pendingPackageId)
                  .arg(page.pendingPackageReason)
            wrapMode: Text.Wrap
            color: page.theme.text
        }

        onAccepted: {
            if (!page.aiRuntimeCenter)
                return;
            const res = page.aiRuntimeCenter.requestPackageHandoff(page.pendingPackageId, true, true);
            page.roStoreHandoffPending = res.status === "pending";
            page.handoffFeedback = page.roStoreHandoffPending
                ? qsTranslate("DriverPage", "Opening Ro-Store…") : (res.message || "");
            page.handoffFeedbackError = res.status !== "pending" && !res.success;
        }
    }
}
