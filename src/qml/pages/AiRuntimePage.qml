pragma ComponentBehavior: Bound

import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Flickable {
    id: page
    objectName: "aiRuntimePage"
    required property var theme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0
    property bool active: false
    property var aiRuntimeCenter: null

    property string handoffFeedback: ""
    property bool handoffFeedbackError: false
    property string pendingPackageId: ""
    property string pendingPackageReason: ""

    contentWidth: width
    contentHeight: contentColumn.implicitHeight + Math.round(24 * uiScale)
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
    }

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

    function runtimeStatusColor(status) {
        switch (status) {
        case "verified_ready": return page.theme.success;
        case "available": return page.theme.accentA;
        case "installed":
        case "compatibility_unknown": return page.theme.warning;
        case "dependencies_missing":
        case "permission_required":
        case "hardware_unsupported":
        case "error": return page.theme.danger;
        default: return page.theme.cardStrong;
        }
    }

    function runtimeStatusTextColor(status) {
        if (status === "not_detected" || !status)
            return page.theme.textMuted;
        return page.theme.onAccent;
    }

    function sentinelCompatLabel(compat) {
        switch (compat) {
        case "indirect_via_engine": return qsTr("Sentinel: via local engine");
        case "supported_fallback": return qsTr("Sentinel: CPU fallback");
        case "unsupported_by_sentinel": return qsTr("Not integrated in Sentinel");
        default: return qsTr("Sentinel: Unknown");
        }
    }

    function formatMiB(mib) {
        if (!mib || mib <= 0)
            return qsTr("Unknown");
        if (mib >= 1024)
            return (mib / 1024.0).toFixed(1) + " GiB";
        return mib + " MiB";
    }

    ColumnLayout {
        id: contentColumn
        width: page.width - Math.round(16 * page.uiScale)
        x: Math.round(8 * page.uiScale)
        y: Math.round(8 * page.uiScale)
        spacing: Math.round(Style.RoTokens.spaceLg * page.uiScale)

        // Header & Actions
        RowLayout {
            Layout.fillWidth: true
            spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Label {
                    text: qsTr("Local AI Hardware & Runtimes")
                    font.pixelSize: Math.round(20 * page.uiScale)
                    font.weight: Font.DemiBold
                    color: page.theme.text
                }

                Label {
                    text: (page.aiRuntimeCenter && page.aiRuntimeCenter.overallSummary)
                          ? page.aiRuntimeCenter.overallSummary
                          : qsTr("Read-only local AI hardware capability and runtime assessment.")
                    color: page.theme.textSoft
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }

            InfoBadge {
                theme: page.theme
                text: (page.aiRuntimeCenter && page.aiRuntimeCenter.lastVerifiedDisplay)
                      ? qsTr("Checked: %1").arg(page.aiRuntimeCenter.lastVerifiedDisplay)
                      : qsTr("Not checked")
                backgroundColor: page.theme.cardStrong
                foregroundColor: page.theme.textSoft
            }

            ActionButton {
                theme: page.theme
                text: (page.aiRuntimeCenter && page.aiRuntimeCenter.busy)
                      ? qsTr("Scanning...") : qsTr("Refresh")
                enabled: page.aiRuntimeCenter !== null && !page.aiRuntimeCenter.busy
                onClicked: if (page.aiRuntimeCenter) page.aiRuntimeCenter.refreshAsync(true, false)
            }

            ActionButton {
                theme: page.theme
                text: qsTr("Deep Probe")
                enabled: page.aiRuntimeCenter !== null && !page.aiRuntimeCenter.busy
                onClicked: if (page.aiRuntimeCenter) page.aiRuntimeCenter.refreshAsync(true, true)
            }
        }

        // Hardware Capabilities Panel (CPU, RAM, Per-GPU)
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("AI Hardware Capabilities")
            subtitle: qsTr("CPU instruction sets, system memory, and per-GPU memory (dedicated VRAM is never pooled across GPUs or conflated with shared system RAM).")

            GridLayout {
                Layout.fillWidth: true
                columns: page.width > 900 ? 2 : 1
                columnSpacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                rowSpacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                DetailRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("CPU Architecture & Cores")
                    value: {
                        if (!page.aiRuntimeCenter || !page.aiRuntimeCenter.cpuCapability)
                            return qsTr("Unknown");
                        const c = page.aiRuntimeCenter.cpuCapability;
                        return (c.architecture || "unknown") + " • " + (c.physicalCores || 0) + "C / " + (c.logicalThreads || 0) + "T";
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
                               ? page.formatMiB(m.totalRamMiB) + " / " + page.formatMiB(m.availableRamMiB)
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
                                text: (gpuCard.modelData.vendor || "") + " " + (gpuCard.modelData.model || gpuCard.modelData.hardwareId || qsTr("GPU"))
                                font.weight: Font.DemiBold
                                color: page.theme.text
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                            }
                            InfoBadge {
                                theme: page.theme
                                text: gpuCard.modelData.gpuClass || "unknown"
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
                                       ? qsTr("Dedicated VRAM: %1 total / %2 available").arg(page.formatMiB(g.dedicatedVramTotalMiB)).arg(page.formatMiB(g.dedicatedVramAvailableMiB))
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
            subtitle: qsTr("Installation, hardware eligibility, user permissions, runtime verification, and Sentinel compatibility are tracked independently.")

            Repeater {
                model: page.aiRuntimeCenter ? page.aiRuntimeCenter.runtimes : []

                delegate: Rectangle {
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
                                text: rtCard.modelData.name || rtCard.modelData.id
                                font.pixelSize: Math.round(14 * page.uiScale)
                                font.weight: Font.DemiBold
                                color: page.theme.text
                                Layout.fillWidth: true
                            }

                            InfoBadge {
                                theme: page.theme
                                text: page.sentinelCompatLabel(rtCard.modelData.sentinelCompatibility)
                                backgroundColor: rtCard.modelData.sentinelCompatibility === "unsupported_by_sentinel"
                                                 ? page.theme.cardStrong : page.theme.card
                                foregroundColor: page.theme.textSoft
                            }

                            InfoBadge {
                                theme: page.theme
                                text: page.runtimeStatusLabel(rtCard.modelData.status)
                                backgroundColor: page.runtimeStatusColor(rtCard.modelData.status)
                                foregroundColor: page.runtimeStatusTextColor(rtCard.modelData.status)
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
                                    .arg(r.installationState || "unknown")
                                    .arg(r.hardwareEligibility || "unknown")
                                    .arg(r.userAccessState || "unknown")
                                    .arg(r.runtimeAvailability || "unknown");
                                if (r.id === "cuda") {
                                    const api = r.driverApiVersion ? r.driverApiVersion : qsTr("none");
                                    const tk = r.toolkitInstalled ? (r.toolkitVersion || qsTr("installed")) : qsTr("not installed");
                                    line += " • " + qsTr("Driver API: %1 • Toolkit: %2").arg(api).arg(tk);
                                }
                                return line;
                            }
                        }

                        Label {
                            visible: (rtCard.modelData.reasons || []).length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.text
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: (rtCard.modelData.reasons || []).join(" ")
                        }

                        Label {
                            visible: (rtCard.modelData.missingComponents || []).length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: page.theme.danger
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: qsTr("Missing: %1").arg((rtCard.modelData.missingComponents || []).join(", "))
                        }

                        Label {
                            visible: page.showAdvancedInfo && (rtCard.modelData.uncertainties || []).length > 0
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

        // Sentinel Integration Readiness Panel
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("Sentinel Local AI Readiness (ROC-AI-002 Boundary)")
            subtitle: qsTr("Read-only local Sentinel detection and versioned capability contract boundary. Model management and inference remain in Sentinel.")

            DetailRow {
                Layout.fillWidth: true
                theme: page.theme
                label: qsTr("Sentinel Status")
                value: {
                    if (!page.aiRuntimeCenter || !page.aiRuntimeCenter.sentinel)
                        return qsTr("Unknown");
                    const s = page.aiRuntimeCenter.sentinel;
                    if (!s.installed)
                        return qsTr("Not installed");
                    return (s.daemonRunning || s.ipcSocketPresent)
                           ? qsTr("Installed & Socket/Daemon Detected (v%1)").arg(s.version || "unknown")
                           : qsTr("Installed (daemon inactive, v%1)").arg(s.version || "unknown");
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
                    return engines.length > 0 ? engines.join(", ") : qsTr("None detected locally (Sentinel supports Ollama, llama-server, LM Studio)");
                }
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: page.theme.textSoft
                font.pixelSize: Math.round(12 * page.uiScale)
                text: (page.aiRuntimeCenter && page.aiRuntimeCenter.sentinel && page.aiRuntimeCenter.sentinel.notes)
                      ? page.aiRuntimeCenter.sentinel.notes
                      : ""
            }
        }

        // Package Recommendations & Ro-Store Handoff Panel
        SectionPanel {
            Layout.fillWidth: true
            theme: page.theme
            title: qsTr("AI Runtime Package Recommendations")
            subtitle: qsTr("Verified distribution package suggestions only. Automatic installation is disabled; Ro-Store handoff requires explicit user confirmation.")
            visible: page.aiRuntimeCenter !== null && (page.aiRuntimeCenter.recommendations || []).length > 0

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
                                text: (recCard.modelData.packageId || "") + " (" + (recCard.modelData.packageSource || "unknown") + ")"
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
                            enabled: recCard.modelData.verificationStatus === "verified"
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
    }

    Dialog {
        id: confirmHandoffDialog
        modal: true
        title: qsTr("Confirm Ro-Store Handoff")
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
            const res = page.aiRuntimeCenter.requestPackageHandoff(page.pendingPackageId, true);
            page.handoffFeedback = res.message || "";
            page.handoffFeedbackError = !res.success;
        }
    }
}
