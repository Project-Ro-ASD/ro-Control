import QtQuick
import "../style" as Style
import "../style/StatusText.js" as Status
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }
    required property var systemInfo
    property var cpuMonitor: null
    property var gpuMonitor: null
    property var ramMonitor: null
    property var nvidiaDetector: null
    property var powerController: null
    property var deviceManagement: null
    property var driverCenter: null
    property var ecosystemCenter: null
    property var controlClient: null
    property var serviceManager: null
    property var aiRuntimeCenter: null
    property var oemCenter: null
    property string verifiedPowerProfile: deviceManagement?.power?.activeProfile ?? ""
    readonly property var sentinelConnection: aiRuntimeCenter?.sentinelConnection ?? ({})
    signal openAiRequested()
    signal openOemRequested()
    property string scrollSection: "hardware"
    property var sectionScrollOffsets: ({})
    property bool restoringScroll: false

    function restoreSectionScroll() {
        const view = pageScroll.contentItem;
        if (view) {
            const maxOffset = Math.max(0, view.contentHeight - view.height);
            view.contentY = view.originY + Math.min(sectionScrollOffsets[section] || 0, maxOffset);
        }
        restoringScroll = false;
    }

    onSectionChanged: {
        if (section === "ecosystem") {
            ecosystemCenter?.refreshAsync(false);
            aiRuntimeCenter?.refreshAsync(false, false);
        }
        const view = pageScroll.contentItem;
        if (view && !restoringScroll)
            sectionScrollOffsets[scrollSection] = Math.max(0, view.contentY - view.originY);
        scrollSection = section;
        restoringScroll = true;
        Qt.callLater(restoreSectionScroll);
    }
    property string section: "hardware"
    property bool windowVisible: true
    signal openPowerRequested()
    readonly property bool powerActive: visible && windowVisible && section === "power"

    onPowerActiveChanged: {
        if (powerActive && deviceManagement)
            deviceManagement.refreshPower();
    }


    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0
    property bool reportCopied: false
    property string generatedReport: ""
    property int reportViewMode: 0
    property string reportFilterText: ""
    property string lastCopiedKey: ""
    property bool refreshBusy: false
    property string actionFeedback: ""
    property bool actionFailed: false

    Timer {
        id: itemCopiedTimer
        interval: 1500
        repeat: false
        onTriggered: page.lastCopiedKey = ""
    }

    readonly property color bgColor: theme.card
    readonly property color cardColor: theme.cardStrong
    readonly property color borderColor: theme && theme.border ? theme.border : (page.darkMode ? theme.border : theme.textMuted)
    readonly property color textColor: theme.text
    readonly property color softTextColor: theme && theme.textSoft ? theme.textSoft : (theme.textMuted)
    readonly property color accentColor: theme.accentA
    readonly property color infoBg: theme.infoBg
    readonly property color successColor: theme.success
    readonly property color warningColor: theme.warning

    readonly property var gpuInventory: Array.from(page.gpuMonitor?.monitoringDevices ?? [])
    readonly property var hybridGraphics: page.gpuMonitor?.hybridGraphics ?? ({})
    readonly property var hardwareCompatibility: page.gpuMonitor?.hardwareCompatibility ?? ({})
    readonly property var ecosystemKernel: page.ecosystemCenter?.kernelInfo ?? ({})
    readonly property var ecosystemComponents: Array.from(page.ecosystemCenter?.components ?? [])
    readonly property var ecosystemRequirements: Array.from(page.ecosystemCenter?.requirements ?? [])
    readonly property var ecosystemRoStoreBoundary: page.ecosystemCenter?.roStoreBoundary ?? ({})
    readonly property var ecosystemRepositories: Array.from(page.ecosystemCenter?.repositories ?? [])
    readonly property var configuredRepositories: ecosystemRepositories.filter(repo => repo.configurationStatus === "configured")
    readonly property int enabledRepositoryCount: configuredRepositories.filter(repo => repo.enabled === "enabled").length
    property string ecosystemActionFeedback: ""

    function ecosystemConnection(component) {
        if (component.id === "ro-control")
            return Status.label(page.controlClient?.connectionState ?? "unknown");
        if (component.id === "sentinel") {
            if (sentinelConnection.reachable === true)
                return qsTr("Connected");
            return sentinelConnection.connectionState ? Status.label(sentinelConnection.connectionState) : qsTr("Not checked");
        }
        if (component.id === "ro-kernel" && component.connectionState === "connected")
            return qsTr("Local data only");
        switch (component.connectionState) {
        case "connected": return qsTr("Connected");
        case "fallback_only": return qsTr("App launch only");
        case "local_only": return qsTr("Local data only");
        case "disconnected": return Status.label(component.installed ? "disconnected" : "unavailable");
        case "not_applicable": return Status.label(component.connectionState);
        default: return qsTr("Unknown");
        }
    }

    function ecosystemOperation(component) {
        if (component.id === "ro-control")
            return qsTr("GUI running");
        if (component.id === "ro-repo")
            return Status.label("not_applicable");
        if (component.running === true || (component.id === "ro-store" && ecosystemRoStoreBoundary.contractVerified === true)
                || (component.id === "sentinel" && sentinelConnection.reachable === true))
            return qsTr("Running");
        if (component.id === "ro-kernel" || !component.installed)
            return qsTr("Not running");
        return qsTr("Unverified");
    }

    function ecosystemCompatibility(component) {
        if (component.id === "sentinel" && sentinelConnection.reachable === true)
            return sentinelConnection.protocolCompatible === true ? qsTr("Supported") : qsTr("Incompatible protocol");
        if (component.id === "ro-store") {
            if (ecosystemRoStoreBoundary.contractVerified === true)
                return qsTr("Supported");
            if (ecosystemRoStoreBoundary.status === "incompatible_contract")
                return qsTr("Incompatible protocol");
        }
        return qsTr("Unverified");
    }

    function ecosystemVerification(component) {
        switch (component.id) {
        case "ro-repo": return configuredRepositories.length > 0 ? qsTr("Local repository configuration") : qsTr("Unverified");
        case "ro-kernel": return roKernelStatusLabel(ecosystemKernel.roKernelStatus);
        case "ro-store": return ecosystemRoStoreBoundary.contractVerified === true
            ? qsTr("Contract verified") : qsTr("Unverified");
        case "sentinel":
            if (sentinelConnection.reachable !== true)
                return qsTr("Unverified");
            if (sentinelConnection.protocolCompatible === true)
                return qsTr("IPC verified");
            return qsTr("Unverified");
        case "ro-control": return qsTr("GUI running");
        default: return qsTr("Unverified");
        }
    }

    function roKernelStatusLabel(status) {
        if (status === "verified") return qsTr("Verified RO-Kernel");
        if (status === "unverified_hint") return qsTr("Unverified RO-Kernel Hint");
        if (status === "not_detected") return qsTr("Standard Linux Kernel");
        return qsTr("Unknown");
    }

    function compatibilityName(id) {
        switch (id) {
        case "gpu_driver_match": return qsTr("Graphics driver matching");
        case "kernel_modules": return qsTr("Kernel modules");
        case "platform": return qsTr("Platform compatibility");
        case "telemetry_providers": return qsTr("Telemetry support");
        case "control_capabilities": return qsTr("Hardware control support");
        case "hybrid_graphics": return qsTr("Hybrid graphics");
        case "kernel_devel": return qsTr("Kernel development files");
        case "post_kernel_update": return qsTr("Kernel update readiness");
        case "oem_platform_drivers": return qsTr("OEM platform drivers");
        case "out_of_tree_modules": return qsTr("External kernel modules");
        case "secure_boot": return qsTr("Secure Boot");
        case "module_signing": return qsTr("Kernel module signing");
        case "firmware_components": return qsTr("Firmware components");
        default: return qsTr("Hardware check");
        }
    }

    function compatibilityLabel(status) {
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

    function gpuClassText(gpuClass) {
        if (gpuClass === "integrated")
            return qsTr("Integrated");
        if (gpuClass === "discrete")
            return qsTr("Discrete");
        if (gpuClass === "virtual")
            return qsTr("Virtual");
        return qsTr("Unknown");
    }

    function deviceAndPowerSummary() {
        const dev = page.systemInfo && page.systemInfo.deviceType ? page.systemInfo.deviceType : "";
        const pwr = page.systemInfo?.powerSource ? powerSourceLabel(page.systemInfo.powerSource) : "";
        return dev.length > 0 && pwr.length > 0 ? (dev + " • " + pwr) : (dev || pwr);
    }

    function powerSourceLabel(source) {
        switch (source) {
        case "Battery": return qsTr("Battery");
        case "AC Power": return qsTr("AC power");
        case "AC / Desktop": return qsTr("AC / Desktop");
        default: return qsTr("Unknown");
        }
    }

    function moduleSigningLabel(state) {
        switch (state) {
        case "signed": return qsTr("Signed");
        case "unsigned": return qsTr("Unsigned");
        case "mixed": return qsTr("Mixed signatures");
        default: return qsTr("Unverified");
        }
    }

    function nvidiaDriverSummary() {
        const ver = page.nvidiaDetector && page.nvidiaDetector.driverVersion ? page.nvidiaDetector.driverVersion : "";
        if (ver.length === 0)
            return "";
        const src = page.nvidiaDetector ? page.nvidiaDetector.installedDriverSourceLabel : "";
        return (src.length > 0 && src !== "None") ? (ver + " (" + src + ")") : ver;
    }

    function systemHealthSummary() {
        const items = [];
        if (page.nvidiaDetector && page.nvidiaDetector.driverVersion)
            items.push(qsTr("Driver: %1").arg(page.nvidiaDetector.driverVersion));
        if (page.gpuMonitor && page.gpuMonitor.available)
            items.push(qsTr("GPU telemetry: Available"));
        if (page.nvidiaDetector && page.nvidiaDetector.secureBootKnown)
            items.push(page.nvidiaDetector.secureBootEnabled ? qsTr("Secure Boot: On") : qsTr("Secure Boot: Off"));
        return items.length > 0 ? items.join(" • ") : qsTr("Live system information");
    }

    function selinuxLabel() {
        if (page.systemInfo && page.systemInfo.selinuxMode === "enforcing")
            return qsTr("Enforcing");
        if (page.systemInfo && page.systemInfo.selinuxMode === "permissive")
            return qsTr("Permissive");
        return qsTr("Unavailable");
    }

    function platformSecuritySummary() {
        const environment = page.systemInfo?.executionEnvironment;
        const virt = environment?.kind === "container" ? qsTr("Container (%1)").arg(environment.containerType)
                   : environment?.kind === "virtual_machine" ? page.systemInfo.virtualizationType
                   : qsTr("Execution environment unknown");
        const sb = (page.nvidiaDetector && page.nvidiaDetector.secureBootKnown)
                 ? (page.nvidiaDetector.secureBootEnabled ? qsTr("Secure Boot: On") : qsTr("Secure Boot: Off"))
                 : "";
        return sb.length > 0 ? (virt + " • " + sb) : virt;
    }

    function localizeGpuName(name) {
        if (!name || name.toString().trim().length === 0)
            return "";
        return page.systemInfo ? page.systemInfo.localizeGpuName(name) : name;
    }

    function diagnosticGpuName() {
        if (!page.nvidiaDetector)
            return "";
        var name = page.nvidiaDetector.gpuFound ? page.nvidiaDetector.gpuName : page.nvidiaDetector.displayAdapterName;
        return page.localizeGpuName(name);
    }

    function hardwareCards() {
        const cards = [];
        function add(title, value) {
            if (value && value.toString().trim().length > 0)
                cards.push({ title: title, value: value });
        }
        add(qsTr("Graphics Card (GPU)"), page.diagnosticGpuName());
        add(qsTr("Processor (CPU)"), page.systemInfo ? page.systemInfo.cpuModel : "");
        add(qsTr("Motherboard"), page.systemInfo ? page.systemInfo.motherboardModel : "");
        add(qsTr("UEFI / BIOS"), page.systemInfo ? page.systemInfo.biosVersion : "");
        if (page.ramMonitor && page.ramMonitor.totalMiB > 0)
            add(qsTr("System Memory (RAM)"), (page.ramMonitor.totalMiB / 1024.0).toFixed(1) + " GB (" + page.ramMonitor.totalMiB + " MiB)");
        if (page.gpuMonitor && page.gpuMonitor.memoryTotalMiB > 0)
            add(qsTr("Video Memory (VRAM)"), (page.gpuMonitor.memoryTotalMiB / 1024.0).toFixed(1) + " GB (" + page.gpuMonitor.memoryTotalMiB + " MiB)");
        if (page.systemInfo && page.systemInfo.integratedGpuName && page.systemInfo.integratedGpuMemory)
            add(qsTr("Integrated Graphics Memory"), page.localizeGpuName(page.systemInfo.integratedGpuName) + " • " + page.systemInfo.integratedGpuMemory);
        add(qsTr("PCIe Link Interface"), page.gpuMonitor ? page.gpuMonitor.pcieLinkStatus : "");
        add(qsTr("Device & Power"), page.deviceAndPowerSummary());
        return cards;
    }

    function softwareCards() {
        const cards = [];
        function add(title, value) {
            if (value && value.toString().trim().length > 0)
                cards.push({ title: title, value: value });
        }
        add(qsTr("Operating System"), page.systemInfo ? page.systemInfo.osName : "");
        add(qsTr("Desktop Environment"), page.systemInfo ? page.systemInfo.desktopEnvironment : "");
        add(qsTr("Linux Kernel"), page.systemInfo ? page.systemInfo.kernelVersion : "");
        if (page.nvidiaDetector && page.nvidiaDetector.sessionType)
            add(qsTr("Display Server / Session"), page.nvidiaDetector.sessionType.charAt(0).toUpperCase() + page.nvidiaDetector.sessionType.slice(1));
        if (page.nvidiaDetector && page.nvidiaDetector.gpuFound && page.nvidiaDetector.driverVersion)
            add(qsTr("NVIDIA Driver"), page.nvidiaDriverSummary());
        add(qsTr("Graphics & Compute APIs"), page.systemInfo ? page.systemInfo.graphicsApiSummary : "");
        add(qsTr("Platform & Security"), page.platformSecuritySummary());
        return cards;
    }

    function diagnosticReportSections() {
        const query = page.reportFilterText.trim().toLowerCase();
        const rawSections = [
            {
                title: qsTr("Operating System & Platform"),
                icon: "💻",
                items: [
                    { label: qsTr("Operating System"), value: page.systemInfo ? page.systemInfo.osName : "", icon: "🐧" },
                    { label: qsTr("Linux Kernel"), value: page.systemInfo ? page.systemInfo.kernelVersion : "", icon: "⚙️" },
                    { label: qsTr("Desktop Environment"), value: page.systemInfo ? page.systemInfo.desktopEnvironment : "", icon: "🖥️" },
                    { label: qsTr("Display Server / Session"), value: (page.nvidiaDetector && page.nvidiaDetector.sessionType) ? page.nvidiaDetector.sessionType.toUpperCase() : "", icon: "🪟" },
                    { label: qsTr("Platform Security"), value: page.platformSecuritySummary(), icon: "🛡️" },
                    { label: qsTr("SELinux"), value: page.selinuxLabel(), icon: "🛡️" }
                ]
            },
            {
                title: qsTr("Processor & Hardware"),
                icon: "⚡",
                items: [
                    { label: qsTr("Processor (CPU)"), value: page.systemInfo ? page.systemInfo.cpuModel : "", icon: "⚡" },
                    { label: qsTr("Motherboard"), value: page.systemInfo ? page.systemInfo.motherboardModel : "", icon: "🔌" },
                    { label: qsTr("UEFI / BIOS"), value: page.systemInfo ? page.systemInfo.biosVersion : "", icon: "💾" },
                    { label: qsTr("System Memory (RAM)"), value: (page.ramMonitor && page.ramMonitor.totalMiB > 0) ? ((page.ramMonitor.totalMiB / 1024.0).toFixed(1) + " GB (" + page.ramMonitor.totalMiB + " MiB)") : "", icon: "🧠" },
                    { label: qsTr("Device & Power"), value: page.deviceAndPowerSummary(), icon: "🔋" }
                ]
            },
            {
                title: qsTr("Graphics & Accelerators"),
                icon: "🎮",
                items: [
                    { label: qsTr("Dedicated GPU"), value: page.diagnosticGpuName(), icon: "🎮" },
                    { label: qsTr("NVIDIA Driver"), value: page.nvidiaDriverSummary(), icon: "⚙️" },
                    { label: qsTr("Video Memory (VRAM)"), value: (page.gpuMonitor && page.gpuMonitor.memoryTotalMiB > 0) ? ((page.gpuMonitor.memoryTotalMiB / 1024.0).toFixed(1) + " GB (" + page.gpuMonitor.memoryTotalMiB + " MiB)") : "", icon: "📼" },
                    { label: qsTr("PCIe Link Interface"), value: page.gpuMonitor ? page.gpuMonitor.pcieLinkStatus : "", icon: "🔗" },
                    { label: qsTr("Integrated GPU"), value: (page.systemInfo && page.systemInfo.integratedGpuName && page.systemInfo.integratedGpuMemory) ? (page.localizeGpuName(page.systemInfo.integratedGpuName) + " • " + page.systemInfo.integratedGpuMemory) : "", icon: "🎨" },
                    { label: qsTr("Graphics & Compute APIs"), value: page.systemInfo ? page.systemInfo.graphicsApiSummary : "", icon: "🚀" }
                ]
            }
        ];

        const filteredSections = [];
        for (let s = 0; s < rawSections.length; s++) {
            const sec = rawSections[s];
            const validItems = [];
            for (let i = 0; i < sec.items.length; i++) {
                const itm = sec.items[i];
                if (!itm.value || itm.value.toString().trim().length === 0)
                    continue;
                if (query.length === 0 ||
                    itm.label.toLowerCase().indexOf(query) !== -1 ||
                    itm.value.toString().toLowerCase().indexOf(query) !== -1 ||
                    sec.title.toLowerCase().indexOf(query) !== -1) {
                    validItems.push(itm);
                }
            }
            if (validItems.length > 0) {
                filteredSections.push({ title: sec.title, icon: sec.icon, items: validItems });
            }
        }
        return filteredSections;
    }

    function openDiagnosticReport() {
        if (!page.systemInfo)
            return;

        // A diagnostic report is a snapshot, never a cache of the last page
        // visit. Refresh every source before serialising it.
        page.systemInfo.rescanHardware();
        if (page.cpuMonitor) page.cpuMonitor.refresh();
        if (page.gpuMonitor) page.gpuMonitor.refresh();
        if (page.ramMonitor) page.ramMonitor.refresh();

        const gpu = page.diagnosticGpuName();
        const drv = page.nvidiaDriverSummary();
        const vram = (page.gpuMonitor && page.gpuMonitor.memoryTotalMiB > 0)
                   ? ((page.gpuMonitor.memoryTotalMiB / 1024.0).toFixed(1) + " GB (" + page.gpuMonitor.memoryTotalMiB + " MiB)")
                   : "";
        const ram = (page.ramMonitor && page.ramMonitor.totalMiB > 0)
                  ? ((page.ramMonitor.totalMiB / 1024.0).toFixed(1) + " GB (" + page.ramMonitor.totalMiB + " MiB)")
                  : "";
        const pcie = page.gpuMonitor ? page.gpuMonitor.pcieLinkStatus : "";
        const sec = page.platformSecuritySummary();

        page.generatedReport = page.systemInfo.generateSystemReport(gpu, drv, vram, ram, pcie, sec, page.systemInfo.diagnosticReportFormat);
        if (page.systemInfo.diagnosticReportDestination === "clipboard") {
            page.reportCopied = page.systemInfo.copyToClipboard(page.generatedReport);
            if (page.reportCopied) {
                page.actionFailed = false;
                page.actionFeedback = qsTr("Diagnostic report copied to clipboard.");
                copiedFeedbackTimer.restart();
                return;
            }
            page.actionFailed = true;
            page.actionFeedback = qsTr("The report could not be copied. You can copy it manually from this preview.");
        }
        diagnosticReportDialog.open();
    }

    function refreshSystemData() {
        if (page.refreshBusy || !page.systemInfo)
            return;
        page.refreshBusy = true;
        page.systemInfo.rescanHardware();
        if (page.cpuMonitor) page.cpuMonitor.refresh();
        if (page.gpuMonitor) page.gpuMonitor.refresh();
        if (page.ramMonitor) page.ramMonitor.refresh();
        if (page.ecosystemCenter) page.ecosystemCenter.refreshAsync(true);
        page.actionFailed = false;
        page.actionFeedback = qsTr("System information refreshed.");
        refreshFeedbackTimer.restart();
        page.refreshBusy = false;
    }

    Timer {
        id: copiedFeedbackTimer
        interval: 3000
        repeat: false
        onTriggered: page.reportCopied = false
    }

    Timer {
        id: refreshFeedbackTimer
        interval: 3000
        repeat: false
        onTriggered: page.actionFeedback = ""
    }

    Dialog {
        id: desktopDialog
        title: qsTr("Desktop Controls")
        anchors.centerIn: parent
        width: Math.min(page.width, 640)
        height: Math.min(page.height, 530)
        modal: true
        standardButtons: Dialog.Close

        readonly property var snapshot: page.deviceManagement ? page.deviceManagement.desktop : ({})
        readonly property var outputs: snapshot.sinks || []
        readonly property var displays: snapshot.displays || []
        readonly property var defaultOutput: outputs.find(output => output.id === snapshot.defaultSink) || ({})
        onAboutToShow: page.deviceManagement.refreshDesktop()

        ScrollView {
            anchors.fill: parent
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 12

                Label {
                    text: qsTr("Sound")
                    font.weight: Font.DemiBold
                }

                Label {
                    Layout.fillWidth: true
                    visible: !!desktopDialog.snapshot.audioError || (!desktopDialog.snapshot.busy && desktopDialog.outputs.length === 0)
                    text: desktopDialog.snapshot.audioError || qsTr("No audio outputs found.")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }

                Components.ThemedComboBox {
                    theme: page.theme
                    uiScale: page.uiScale
                    id: audioOutputSelector
                    objectName: "desktopAudioOutput"
                    Layout.fillWidth: true
                    visible: desktopDialog.outputs.length > 0
                    enabled: !desktopDialog.snapshot.busy
                    model: desktopDialog.outputs
                    textRole: "label"
                    currentIndex: desktopDialog.outputs.findIndex(output => output.id === desktopDialog.snapshot.defaultSink)
                    onActivated: index => page.deviceManagement.setDesktopAudio(desktopDialog.outputs[index].id, "default", 0)
                    Accessible.name: qsTr("Default audio output")
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !!desktopDialog.defaultOutput.id
                    enabled: !desktopDialog.snapshot.busy

                    Label {
                        text: qsTr("Volume")
                    }
                    Slider {
                        id: desktopVolume
                        objectName: "desktopVolume"
                        Layout.fillWidth: true
                        from: 0
                        to: 100
                        stepSize: 1
                        value: desktopDialog.defaultOutput.volume || 0
                        Accessible.name: qsTr("Output volume")
                        enabled: desktopDialog.defaultOutput.volume !== undefined
                    }
                    Label { text: qsTr("%1%").arg(Math.round(desktopVolume.value)) }
                    Button {
                        text: qsTr("Apply")
                        enabled: desktopVolume.enabled && Math.round(desktopVolume.value) !== desktopDialog.defaultOutput.volume
                        onClicked: page.deviceManagement.setDesktopAudio(desktopDialog.defaultOutput.id, "volume", Math.round(desktopVolume.value))
                    }
                    Button {
                        text: desktopDialog.defaultOutput.muted ? qsTr("Unmute") : qsTr("Mute")
                        onClicked: page.deviceManagement.setDesktopAudio(desktopDialog.defaultOutput.id, "mute",
                                                                          desktopDialog.defaultOutput.muted ? 0 : 1)
                    }
                }

                Label {
                    text: qsTr("Display Brightness")
                    font.weight: Font.DemiBold
                }

                Label {
                    Layout.fillWidth: true
                    visible: !desktopDialog.snapshot.busy && desktopDialog.displays.length === 0
                    text: qsTr("No hardware backlight found.")
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: desktopDialog.displays
                    delegate: RowLayout {
                        id: displayRow
                        required property var modelData
                        Layout.fillWidth: true
                        enabled: !desktopDialog.snapshot.busy
                        Label {
                            text: displayRow.modelData.id
                            textFormat: Text.PlainText
                        }
                        Slider {
                            id: displayBrightness
                            Layout.fillWidth: true
                            from: displayRow.modelData.minimumPercent
                            to: 100
                            stepSize: 1
                            value: displayRow.modelData.percent
                            Accessible.name: qsTr("Brightness for %1").arg(displayRow.modelData.id)
                        }
                        Label { text: qsTr("%1%").arg(Math.round(displayBrightness.value)) }
                        Button {
                            text: qsTr("Apply")
                            enabled: Math.round(displayBrightness.value) !== displayRow.modelData.percent
                            onClicked: page.deviceManagement.setDesktopBrightness(displayRow.modelData.id,
                                                                                  Math.round(displayBrightness.value))
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: desktopDialog.snapshot.error || desktopDialog.snapshot.message || ""
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Button {
                        text: qsTr("Refresh")
                        enabled: !desktopDialog.snapshot.busy
                        onClicked: page.deviceManagement.refreshDesktop()
                    }
                    BusyIndicator {
                        running: !!desktopDialog.snapshot.busy
                        visible: running
                    }
                }
            }
        }
    }

    Dialog {
        id: upgradePreviewDialog
        title: qsTr("Update Transaction Preview")
        anchors.centerIn: parent
        width: Math.min(page.width, 760)
        height: Math.min(page.height, 580)
        standardButtons: Dialog.Close
        modal: true
        readonly property var snapshot: page.systemInfo ? page.systemInfo.upgradePreview : ({})

        ColumnLayout {
            anchors.fill: parent
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: upgradePreviewDialog.snapshot.state === "loading"
                    ? qsTr("Resolving the transaction with DNF5…")
                    : qsTr("The preview declines the DNF5 confirmation. No packages are applied.")
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    textFormat: TextEdit.PlainText
                    text: [upgradePreviewDialog.snapshot.output || "",
                           upgradePreviewDialog.snapshot.error || ""].filter(line => line.length > 0).join("\n\n")
                }
            }
        }
    }

    Dialog {
        id: updatesDialog
        title: qsTr("System Updates")
        anchors.centerIn: parent
        width: Math.min(page.width, 640)
        height: Math.min(page.height, 520)
        standardButtons: Dialog.Close
        modal: true

        readonly property var snapshot: page.systemInfo ? page.systemInfo.updates : ({})
        readonly property var packages: snapshot.packages || []

        ColumnLayout {
            anchors.fill: parent
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: {
                    switch (updatesDialog.snapshot.state) {
                    case "loading": return updatesDialog.snapshot.source === "repository"
                        ? qsTr("Refreshing package repository metadata…") : qsTr("Reading the local DNF5 cache…");
                    case "ready": return updatesDialog.snapshot.source === "repository"
                        ? qsTr("Update candidates from refreshed repositories: %1").arg(updatesDialog.packages.length)
                        : qsTr("Update candidates in the local cache: %1").arg(updatesDialog.packages.length);
                    case "partial": return qsTr("Results may be incomplete (%1 candidates).").arg(updatesDialog.packages.length);
                    case "unsupported": return qsTr("DNF5 is unavailable.");
                    case "invalid_response": return qsTr("The package cache returned an unreadable result.");
                    default: return updatesDialog.snapshot.source === "repository"
                        ? qsTr("Could not refresh package repositories.") : qsTr("The local package cache is unavailable.");
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                visible: !!updatesDialog.snapshot.error
                text: updatesDialog.snapshot.error || ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: updatesDialog.packages
                ScrollBar.vertical: Components.ThemedScrollBar { theme: page.theme }
                delegate: ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    text: "%1.%2  %3".arg(modelData.name).arg(modelData.architecture).arg(modelData.version)
                }
            }
            RowLayout {
                enabled: page.systemInfo !== null && updatesDialog.snapshot.state !== "loading"
                Button {
                    text: qsTr("Read Cache")
                    onClicked: page.systemInfo.checkUpdates(false)
                }
                Button {
                    text: qsTr("Refresh Repositories")
                    onClicked: page.systemInfo.checkUpdates(true)
                }
                Button {
                    text: qsTr("Preview Transaction")
                    enabled: page.systemInfo && page.systemInfo.upgradePreview.state !== "loading"
                    onClicked: {
                        page.systemInfo.previewUpgrade(false);
                        updatesDialog.close();
                        upgradePreviewDialog.open();
                    }
                }
            }
        }
    }

    ScrollView {
        id: pageScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: pageScroll.availableWidth
            spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            Components.PageHeader {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                title: page.section === "power" ? qsTr("Power")
                     : page.section === "ecosystem" ? qsTr("RO-ASD Ecosystem") : qsTr("Hardware")
            }

            Components.SurfaceCard {
                id: powerPanel
                Layout.fillWidth: true
                visible: page.section === "power"
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("System power profile")
                readonly property var snapshot: page.deviceManagement?.power ?? ({})

                Label {
                    Layout.fillWidth: true
                    visible: !page.deviceManagement
                    text: qsTr("Power information is unavailable.")
                    wrapMode: Text.Wrap
                }
                Components.InfoRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("Power source")
                    value: powerPanel.snapshot.externalPowerSources?.some(source => source.online)
                        ? page.powerSourceLabel("AC Power")
                        : page.powerSourceLabel(page.systemInfo?.powerSource)
                }
                Components.InfoRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("Power profile provider")
                    value: powerPanel.snapshot.providerId || qsTr("Unavailable")
                }
                Components.InfoRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("Active profile")
                    value: Status.profile(page.verifiedPowerProfile)
                }
                Components.EmptyState {
                    Layout.fillWidth: true
                    theme: page.theme
                    visible: !powerPanel.snapshot.busy && !powerPanel.snapshot.profiles?.length
                    text: qsTr("The current provider exposes no selectable system profiles.")
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Style.RoTokens.spaceSm
                    Repeater {
                        model: powerPanel.snapshot.profiles || []
                        Components.ActionButton {
                            required property string modelData
                            theme: page.theme
                            compact: true
                            objectName: "profileOption-" + modelData
                            text: Status.profile(modelData)
                            Accessible.name: text
                            readonly property bool applied: modelData === page.verifiedPowerProfile
                            tone: applied ? "primary" : "neutral"
                            enabled: !!page.deviceManagement && !powerPanel.snapshot.busy && !applied
                            Accessible.description: applied ? qsTr("Active profile") : ""
                            // Only a read-back from the provider changes the active indicator.
                            onClicked: page.deviceManagement.setPowerProfile(modelData)
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: powerPanel.snapshot.error || powerPanel.snapshot.message ||
                          (powerPanel.snapshot.degraded
                           ? qsTr("Performance is limited: %1").arg(powerPanel.snapshot.degraded) : "")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
                Label {
                    Layout.fillWidth: true
                    objectName: "profileRollbackStatus"
                    visible: powerPanel.snapshot.operation?.rollback === "unverified"
                    text: qsTr("A return to the previous profile could not be verified.")
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    Components.ActionButton {
                        theme: page.theme
                        compact: true
                        text: qsTr("Refresh")
                        enabled: !!page.deviceManagement && !powerPanel.snapshot.busy
                        onClicked: {
                            page.systemInfo?.refresh();
                            page.deviceManagement.refreshPower();
                        }
                    }
                    BusyIndicator {
                        running: !!powerPanel.snapshot.busy
                        visible: running
                    }
                }
            }

            Components.SurfaceCard {
                id: measuredPower
                Layout.fillWidth: true
                visible: page.section === "power"
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Available power measurements")
                readonly property var cpuHardware: visible ? page.cpuMonitor?.metrics?.hardware : null
                readonly property var gpuSample: visible ? page.gpuMonitor?.metrics : null

                Components.InfoRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("CPU package power")
                    numeric: true
                    value: {
                        const hardware = measuredPower.cpuHardware;
                        const domains = Array.from(hardware?.energyDomains ?? []).filter(row => /^package[-_ ]?\d*$/.test(row.name));
                        return hardware?.meta?.valid && domains.length && domains.every(row => Number.isFinite(row.powerW))
                            ? qsTr("%1 W").arg(Status.number(domains.reduce((total, row) => total + row.powerW, 0), 1))
                            : qsTr("Unavailable");
                    }
                }
                Components.InfoRow {
                    Layout.fillWidth: true
                    theme: page.theme
                    label: qsTr("GPU power draw")
                    numeric: true
                    value: measuredPower.gpuSample?.meta?.valid && Number.isFinite(measuredPower.gpuSample.powerDrawW)
                        ? qsTr("%1 W").arg(Status.number(measuredPower.gpuSample.powerDrawW, 1)) : qsTr("Unavailable")
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                visible: page.section === "power"
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Battery monitoring")
                objectName: "batteryMonitoring"

                Components.EmptyState {
                    Layout.fillWidth: true
                    theme: page.theme
                    visible: !powerPanel.snapshot.batteries?.length
                    text: powerPanel.snapshot.busy ? qsTr("Reading battery information…")
                        : !powerPanel.snapshot.batteryInventoryAvailable ? qsTr("Battery information is unavailable.")
                        : qsTr("No battery detected.")
                }
                Repeater {
                    model: page.section === "power" ? (powerPanel.snapshot.batteries ?? []) : []
                    delegate: Components.SurfaceCard {
                        id: battery
                        required property var modelData
                        Layout.fillWidth: true
                        theme: page.theme
                        uiScale: page.uiScale
                        title: [modelData.model, modelData.name].filter(Boolean).join(" · ") || qsTr("Battery")
                        readonly property string batteryState: {
                            const states = {
                                Charging: qsTr("Charging"), Discharging: qsTr("Discharging"),
                                Full: qsTr("Full"), "Not charging": qsTr("Not charging")
                            };
                            return states[modelData.status] || qsTr("Unknown");
                        }

                        Components.InfoRow {
                            Layout.fillWidth: true
                            theme: page.theme
                            label: battery.batteryState
                            value: Number.isFinite(battery.modelData.percent) ? Status.percent(battery.modelData.percent, 1) : qsTr("Charge unavailable")
                            numeric: true
                        }

                        Components.ThemedProgressBar {
                            Layout.fillWidth: true
                            theme: page.theme
                            tint: page.theme.accentA
                            visible: Number.isFinite(battery.modelData.percent)
                            value: Number.isFinite(battery.modelData.percent) ? battery.modelData.percent : 0
                            Accessible.name: qsTr("Charge")
                        }

                        Repeater {
                            model: {
                                const data = battery.modelData;
                                const unavailable = qsTr("Unavailable");
                                return [
                                    {label: qsTr("Current battery energy"), value: Number.isFinite(data.energyNowWh)
                                        ? Status.measurement(data.energyNowWh, "Wh", 1) : unavailable},
                                    {label: qsTr("Design capacity"), value: Number.isFinite(data.designMicrowattHours)
                                        ? Status.measurement(data.designMicrowattHours / 1000000, "Wh", 1) : unavailable},
                                    {label: qsTr("Full charge capacity"), value: Number.isFinite(data.energyFullWh)
                                        ? Status.measurement(data.energyFullWh, "Wh", 1) : unavailable},
                                    {label: qsTr("Capacity health"), value: Number.isFinite(data.healthPercent)
                                        ? Status.percent(data.healthPercent, 1) : unavailable},
                                    {label: qsTr("Cycles"), value: Number.isFinite(data.cycles)
                                        ? Status.number(data.cycles, 0) : unavailable},
                                    {label: data.status === "Charging" ? qsTr("Charge power")
                                        : data.status === "Discharging" ? qsTr("Discharge power") : qsTr("Battery power"),
                                        value: Number.isFinite(data.microwatts)
                                            ? Status.measurement(data.microwatts / 1000000, "W", 1) : unavailable},
                                    {label: data.status === "Charging" ? qsTr("Estimated time to full") : qsTr("Estimated time remaining"),
                                        value: Number.isFinite(data.remainingSeconds)
                                            ? qsTr("%1 h %2 min").arg(Status.number(Math.floor(data.remainingSeconds / 3600), 0))
                                                                 .arg(Status.number(Math.floor(data.remainingSeconds % 3600 / 60), 0))
                                            : unavailable}
                                ];
                            }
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
                }
                Components.ActionButton {
                    theme: page.theme
                    compact: true
                    visible: !!page.oemCenter?.showVendorTab
                    text: qsTr("Open OEM battery controls")
                    onClicked: page.openOemRequested()
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Hardware temperature sensors")
                    visible: sensorsView.count > 0
                }
                ListView {
                    id: sensorsView
                    Layout.fillWidth: true
                    Layout.preferredHeight: count > 0 ? Math.min(contentHeight, 150) : 0
                    visible: count > 0
                    clip: true
                    model: powerPanel.snapshot.sensors || []
                    ScrollBar.vertical: Components.ThemedScrollBar { theme: page.theme }
                    delegate: Label {
                        required property var modelData
                        width: ListView.view.width
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: "%1  •  %2  •  %3 °C".arg(modelData.chip).arg(modelData.label)
                            .arg(Status.number(Number(modelData.celsius), 1))
                    }
                }

            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                visible: page.section === "hardware"
                theme: page.theme
                uiScale: page.uiScale

                Label {
                    Layout.fillWidth: true
                    text: page.systemHealthSummary()
                    color: page.softTextColor
                    wrapMode: Text.Wrap
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Style.RoTokens.spaceSm
                    Button {
                        visible: page.deviceManagement !== null
                        text: qsTr("Desktop Controls")
                        onClicked: desktopDialog.open()
                    }
                    Button {
                        visible: page.deviceManagement !== null
                        text: qsTr("Hardware and Power")
                        onClicked: page.openPowerRequested()
                    }
                    Button {
                        text: qsTr("Updates")
                        enabled: page.systemInfo !== null
                        onClicked: {
                            page.systemInfo.checkUpdates(false);
                            updatesDialog.open();
                        }
                    }
                    Button {
                        text: page.refreshBusy ? qsTr("Refreshing…") : qsTr("Refresh")
                        enabled: !page.refreshBusy
                        onClicked: page.refreshSystemData()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: page.section === "hardware" && page.actionFeedback.length > 0
                implicitHeight: actionFeedbackLabel.implicitHeight + Math.round(18 * page.uiScale)
                radius: Style.RoTokens.radiusSm
                color: page.actionFailed ? (theme.warningBg) : page.infoBg
                border.width: 1
                border.color: page.actionFailed ? page.warningColor : page.accentColor
                Label {
                    id: actionFeedbackLabel
                    anchors.fill: parent
                    anchors.margins: Math.round(9 * page.uiScale)
                    text: page.actionFeedback
                    color: page.actionFailed ? page.warningColor : page.textColor
                    font.pixelSize: Math.round(12 * page.uiScale)
                    wrapMode: Text.WordWrap
                }
            }

            GridLayout {
                Layout.fillWidth: true
                visible: page.section === "hardware"
                columns: width >= 560 * page.uiScale ? 2 : 1
                uniformCellWidths: true
                columnSpacing: page.theme.tokens.spaceMd
                rowSpacing: page.theme.tokens.spaceMd

                Repeater {
                    model: page.section === "hardware" ? [
                        {title: qsTr("System Information"), rows: [
                            {label: qsTr("Device and power"), value: page.deviceAndPowerSummary()},
                            {label: qsTr("Platform security"), value: page.platformSecuritySummary()}
                        ]},
                        {title: qsTr("CPU"), rows: [{label: qsTr("Processor"), value: page.systemInfo?.cpuModel}]},
                        {title: qsTr("Memory"), rows: [{label: qsTr("Installed RAM"),
                            value: page.ramMonitor?.totalMiB > 0 ? qsTr("%1 GiB").arg((page.ramMonitor.totalMiB / 1024).toFixed(1)) : ""}]},
                        {title: qsTr("Motherboard and Firmware"), rows: [
                            {label: qsTr("Motherboard"), value: page.systemInfo?.motherboardModel},
                            {label: qsTr("UEFI / BIOS"), value: page.systemInfo?.biosVersion},
                            {label: qsTr("Secure Boot"), value: Status.secureBoot(page.hardwareCompatibility.secureBootState)}
                        ]}
                    ] : []
                    Components.SurfaceCard {
                        id: hardwareCard
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumWidth: 0
                        theme: page.theme
                        uiScale: page.uiScale
                        title: modelData.title
                        Repeater {
                            model: hardwareCard.modelData.rows
                            Components.InfoRow {
                                required property var modelData
                                Layout.fillWidth: true
                                theme: page.theme
                                label: modelData.label
                                value: modelData.value || qsTr("Unavailable")
                            }
                        }
                    }
                }
            }

            // Section 1b: Multi-GPU, Hybrid Graphics & Hardware Compatibility
            Rectangle {
                objectName: "multiGpuCompatibilitySection"
                visible: page.section === "hardware" && (page.gpuInventory.length > 0 || !!page.hardwareCompatibility?.overallStatus)
                Layout.fillWidth: true
                implicitHeight: gpuCompatColumn.implicitHeight + Math.round(28 * page.uiScale)
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor

                ColumnLayout {
                    id: gpuCompatColumn
                    anchors.fill: parent
                    anchors.margins: Math.round(14 * page.uiScale)
                    spacing: Math.round(10 * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("GPU Devices and Hardware Compatibility")
                            color: page.textColor
                            font.pixelSize: Math.round(15 * page.uiScale)
                            font.weight: Font.Bold
                            Layout.fillWidth: true
                        }
                        Label {
                            visible: !!(page.hardwareCompatibility && page.hardwareCompatibility.overallStatus)
                            text: page.compatibilityLabel(page.hardwareCompatibility.overallStatus)
                            color: page.hardwareCompatibility.overallStatus === "supported" ? page.successColor
                                 : page.hardwareCompatibility.overallStatus === "limited" ? page.warningColor
                                 : page.softTextColor
                            font.pixelSize: Math.round(12 * page.uiScale)
                            font.weight: Font.DemiBold
                        }
                    }

                    Label {
                        visible: !!(page.hybridGraphics && page.hybridGraphics.topology && page.hybridGraphics.topology !== "none")
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.softTextColor
                        font.pixelSize: Math.round(12 * page.uiScale)
                        text: qsTr("Topology: %1  •  Session: %2  •  Render offload: %3  •  MUX switch: %4")
                            .arg(page.hybridGraphics.isHybrid ? qsTr("Hybrid (iGPU + dGPU)") : (page.hybridGraphics.topology || qsTr("unknown")))
                            .arg(page.hybridGraphics.sessionType || qsTr("unknown"))
                            .arg(page.compatibilityLabel(page.hybridGraphics.renderOffloadStatus))
                            .arg(page.hybridGraphics.muxSwitchState || qsTr("unknown"))
                    }

                    Repeater {
                        model: page.gpuInventory
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: gpuRowCol.implicitHeight + Math.round(14 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: page.bgColor
                            border.width: 1
                            border.color: page.borderColor

                            ColumnLayout {
                                id: gpuRowCol
                                anchors.fill: parent
                                anchors.margins: Math.round(8 * page.uiScale)
                                spacing: Math.round(2 * page.uiScale)

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("%1 [%2]%3")
                                        .arg(modelData.model || modelData.name || qsTr("GPU"))
                                        .arg(page.gpuClassText(modelData.gpuClass))
                                        .arg(modelData.isControlTarget ? qsTr(" • Control Target") : "")
                                    color: page.textColor
                                    font.pixelSize: Math.round(13 * page.uiScale)
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                }

                                Components.InfoRow {
                                    Layout.fillWidth: true
                                    theme: page.theme
                                    label: qsTr("Kernel driver")
                                    value: modelData.driver || qsTr("Unavailable")
                                }

                                Components.DisclosureButton {
                                    id: gpuEvidence
                                    theme: page.theme
                                    caption: qsTr("Technical evidence")
                                }

                                Label {
                                    Layout.fillWidth: true
                                    visible: gpuEvidence.checked
                                    text: qsTr("ID: %1  •  Vendor: %2  •  Driver: %3  •  Provider: %4  •  Power: %5")
                                        .arg(modelData.hardwareId || modelData.uuid || qsTr("Unavailable"))
                                        .arg(modelData.vendor || qsTr("Unknown"))
                                        .arg(modelData.driver || qsTr("None"))
                                        .arg(modelData.providerId || qsTr("Unavailable"))
                                        .arg(modelData.runtimePowerStatus || qsTr("Unknown"))
                                    textFormat: Text.PlainText
                                    color: page.softTextColor
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }

                    Label {
                        visible: !!(page.hardwareCompatibility && page.hardwareCompatibility.rebootRequired)
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.warningColor
                        font.pixelSize: Math.round(12 * page.uiScale)
                        font.weight: Font.DemiBold
                        text: qsTr("Reboot required: %1")
                            .arg(page.hardwareCompatibility.rebootReason || qsTr("Kernel or driver changes require a restart."))
                    }

                    Label {
                        visible: !!(page.hardwareCompatibility && (page.hardwareCompatibility.secureBootState || page.hardwareCompatibility.kernelDevel || page.hardwareCompatibility.firmware))
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                        text: {
                            const kd = page.hardwareCompatibility.kernelDevel || {};
                            const fw = page.hardwareCompatibility.firmware || {};
                            const ms = page.hardwareCompatibility.moduleSigning || {};
                            return qsTr("Secure Boot: %1  •  kernel-devel: %2  •  Firmware dir: %3  •  Module signing: %4 signed / %5 unsigned / %6 unverified")
                                .arg(Status.secureBoot(page.hardwareCompatibility.secureBootState))
                                .arg(kd.verified ? (kd.present ? qsTr("present") : qsTr("missing")) : qsTr("unverified"))
                                .arg(fw.firmwareDirPresent ? qsTr("present") : qsTr("missing"))
                                .arg(ms.signedCount || 0)
                                .arg(ms.unsignedCount || 0)
                                .arg(ms.unverifiedCount || 0);
                        }
                    }

                    Repeater {
                        model: page.section === "hardware" ? Array.from(page.hardwareCompatibility?.checks ?? []) : []
                        delegate: ColumnLayout {
                            id: check
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: page.theme.tokens.spaceXs

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    Layout.fillWidth: true
                                    text: page.compatibilityName(check.modelData.id)
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap
                                    color: page.textColor
                                    font.weight: Font.DemiBold
                                }
                                Components.StatusIndicator {
                                    theme: page.theme
                                    text: page.compatibilityLabel(check.modelData.status)
                                    tone: check.modelData.status === "supported" ? "success"
                                        : check.modelData.status === "unsupported" ? "neutral"
                                        : check.modelData.status === "limited" ? "warning" : "neutral"
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: evidence.checked && text.length > 0
                                text: check.modelData.summary ?? ""
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: page.softTextColor
                            }

                            Components.DisclosureButton {
                                id: evidence
                                theme: page.theme
                                caption: qsTr("Technical evidence")
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: evidence.checked
                                text: [check.modelData.id, check.modelData.status]
                                    .concat(Array.from(check.modelData.evidence ?? []), Array.from(check.modelData.reasons ?? []),
                                            Array.from(check.modelData.uncertainties ?? []))
                                    .filter(Boolean).join("\n")
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: page.softTextColor
                            }
                        }
                    }

                    Label {
                        visible: Array.from(page.hardwareCompatibility?.uncertainties ?? []).length > 0
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                        text: qsTr("Uncertainties: %1")
                            .arg(Array.from(page.hardwareCompatibility?.uncertainties ?? []).join(" "))
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: page.section === "ecosystem" && !page.ecosystemCenter
                text: qsTr("Ecosystem information is unavailable.")
                wrapMode: Text.Wrap
            }

            // Section 1c: RO-ASD Ecosystem & Kernel Compatibility
            Rectangle {
                id: roAsdEcosystemSection
                objectName: "roAsdEcosystemSection"
                Layout.fillWidth: true
                visible: page.section === "ecosystem" && !!page.ecosystemCenter
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: ecosystemSectionLayout.implicitHeight + Math.round(24 * page.uiScale)

                ColumnLayout {
                    id: ecosystemSectionLayout
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("RO-ASD Ecosystem & Kernel Compatibility")
                            color: page.textColor
                            font.pixelSize: Math.round(16 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Label {
                            objectName: "roKernelStatusBadge"
                            text: page.roKernelStatusLabel(page.ecosystemKernel.roKernelStatus || "unknown")
                            color: page.ecosystemKernel.roKernelStatus === "verified" ? page.successColor
                                 : (page.ecosystemKernel.roKernelStatus === "unverified_hint" ? page.warningColor : page.softTextColor)
                            font.pixelSize: Math.round(12 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Button {
                            objectName: "refreshEcosystemButton"
                            text: page.ecosystemCenter && page.ecosystemCenter.busy ? qsTr("Checking...") : qsTr("Refresh")
                            enabled: !!(page.ecosystemCenter && !page.ecosystemCenter.busy)
                            onClicked: if (page.ecosystemCenter) page.ecosystemCenter.refreshAsync(true)
                        }
                    }

                    ColumnLayout {
                        objectName: "ecosystemKernelSummary"
                        Layout.fillWidth: true
                        Components.InfoRow {
                            Layout.fillWidth: true
                            theme: page.theme
                            label: qsTr("Running kernel")
                            value: [page.ecosystemKernel.runningKernel, page.ecosystemKernel.architecture,
                                    page.ecosystemKernel.kernelProvider === "unknown" ? qsTr("Unknown")
                                        : page.ecosystemKernel.kernelProvider].filter(Boolean).join(" · ") || qsTr("Unknown")
                        }
                        Components.InfoRow {
                            Layout.fillWidth: true
                            theme: page.theme
                            label: qsTr("Secure Boot")
                            value: Status.secureBoot(page.ecosystemKernel.secureBootState)
                        }
                        Components.InfoRow {
                            Layout.fillWidth: true
                            theme: page.theme
                            label: qsTr("Kernel module signing")
                            value: page.moduleSigningLabel(page.ecosystemKernel.moduleSigningSummary)
                        }
                        Components.InfoRow {
                            Layout.fillWidth: true
                            theme: page.theme
                            label: "kernel-devel"
                            value: !page.ecosystemKernel.kernelDevelVerified ? qsTr("Unverified")
                                : page.ecosystemKernel.kernelDevelPresent ? qsTr("Present") : qsTr("Missing")
                        }
                    }

                    Label {
                        objectName: "ecosystemRebootBanner"
                        visible: !!(page.ecosystemCenter && page.ecosystemCenter.rebootRequired)
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.warningColor
                        font.pixelSize: Math.round(12 * page.uiScale)
                        font.weight: Font.DemiBold
                        text: qsTr("Reboot Required: %1")
                            .arg((page.ecosystemCenter && page.ecosystemCenter.rebootReason) || qsTr("A newer kernel is installed."))
                    }

                    Components.InfoRow {
                        objectName: "ecosystemStoreRepoSummary"
                        Layout.fillWidth: true
                        theme: page.theme
                        label: qsTr("Package channels")
                        value: qsTr("%1 configured · %2 enabled")
                            .arg(Status.number(page.configuredRepositories.length, 0))
                            .arg(Status.number(page.enabledRepositoryCount, 0))
                    }

                    Label {
                        visible: page.ecosystemComponents.length > 0
                        Layout.fillWidth: true
                        text: qsTr("Ecosystem Components")
                        color: page.textColor
                        font.pixelSize: Math.round(13 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.section === "ecosystem" ? page.ecosystemComponents : []
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            radius: Style.RoTokens.radiusSm
                            color: page.bgColor
                            border.width: 1
                            border.color: page.borderColor
                            implicitHeight: compRow.implicitHeight + Math.round(12 * page.uiScale)

                            ColumnLayout {
                                id: compRow
                                anchors.fill: parent
                                anchors.margins: Math.round(6 * page.uiScale)
                                spacing: 2

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                    text: modelData.name || modelData.id || ""
                                    color: page.textColor
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }

                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: width >= 620 * page.uiScale ? 2 : 1
                                    uniformCellWidths: true
                                    columnSpacing: Style.RoTokens.spaceMd
                                    rowSpacing: 2

                                    Repeater {
                                        model: modelData.id === "ro-repo" ? [
                                            {label: qsTr("Package channels"), value: modelData.availabilityState === "ambiguous"
                                                ? qsTr("Ambiguous configuration") : Status.label(modelData.availabilityState === "missing" ? "not_found" : modelData.availabilityState)},
                                            {label: qsTr("Verification"), value: page.ecosystemVerification(modelData)},
                                            {label: qsTr("Distribution verification"), value: qsTr("Unverified")}
                                        ] : [
                                            {label: modelData.id === "ro-control" ? qsTr("RPM installation") : qsTr("Installation"),
                                                value: modelData.installed ? qsTr("Installed") : qsTr("Not installed")},
                                            {label: modelData.id === "ro-control" ? qsTr("ro-Control system daemon") : qsTr("Connection"),
                                                value: page.ecosystemConnection(modelData)},
                                            {label: qsTr("Operation"), value: page.ecosystemOperation(modelData)},
                                            {label: qsTr("Verification"), value: page.ecosystemVerification(modelData)},
                                            {label: qsTr("Version"), value: modelData.version && modelData.version !== "unknown"
                                                ? modelData.version : qsTr("Unknown")},
                                            {label: qsTr("Compatibility"), value: page.ecosystemCompatibility(modelData)}
                                        ]

                                        Components.InfoRow {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            theme: page.theme
                                            label: modelData.label
                                            value: modelData.value
                                        }
                                    }
                                }
                                Components.DisclosureButton {
                                    id: componentDetails
                                    visible: !!modelData.userSummary || !!modelData.lastVerifiedUtcMs || !!modelData.contractVersion
                                    theme: page.theme
                                    caption: qsTr("Technical details")
                                }
                                Components.InfoRow {
                                    Layout.fillWidth: true
                                    visible: componentDetails.checked && Number.isFinite(modelData.lastVerifiedUtcMs)
                                        && modelData.lastVerifiedUtcMs > 0
                                    theme: page.theme
                                    label: qsTr("Last checked")
                                    value: visible ? new Date(modelData.lastVerifiedUtcMs).toLocaleString(Qt.locale(), Locale.ShortFormat) : ""
                                }
                                Components.InfoRow {
                                    Layout.fillWidth: true
                                    visible: componentDetails.checked && !!modelData.contractVersion && modelData.contractVersion !== "unknown"
                                    theme: page.theme
                                    label: qsTr("Contract version")
                                    value: modelData.contractVersion || ""
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: componentDetails.checked && modelData.id === "ro-store"
                                    wrapMode: Text.Wrap
                                    color: page.softTextColor
                                    textFormat: Text.PlainText
                                    text: qsTr("Capabilities: %1").arg(Array.from(modelData.capabilities ?? []).join(", ") || qsTr("None negotiated"))
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: componentDetails.checked && modelData.id === "sentinel"
                                    wrapMode: Text.Wrap
                                    color: page.softTextColor
                                    textFormat: Text.PlainText
                                    text: page.sentinelConnection.reachable === true && page.sentinelConnection.protocolCompatible === true
                                        ? qsTr("Local IPC v%1 · Capabilities: %2").arg(page.sentinelConnection.protocolVersion || qsTr("Unknown"))
                                            .arg(Array.from(page.sentinelConnection.negotiatedCapabilities ?? []).join(", ") || qsTr("None negotiated"))
                                        : qsTr("Open Local AI to check the Sentinel connection and negotiated capabilities.")
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: componentDetails.checked && text.length > 0
                                    wrapMode: Text.Wrap
                                    color: page.softTextColor
                                    text: modelData.userSummary || ""
                                    textFormat: Text.PlainText
                                }

                                Components.InfoRow {
                                    Layout.fillWidth: true
                                    visible: componentDetails.checked && modelData.id === "ro-control"
                                    theme: page.theme
                                    label: qsTr("systemd service connection")
                                    value: page.serviceManager?.providerState === "ready" || page.serviceManager?.providerState === "empty"
                                        ? qsTr("Connected") : Status.integration(page.serviceManager?.providerState)
                                }

                                Components.ActionButton {
                                    theme: page.theme
                                    compact: true
                                    visible: modelData.id === "sentinel"
                                    text: qsTr("Open Local AI")
                                    onClicked: page.openAiRequested()
                                }
                            }
                        }
                    }

                    Components.DisclosureButton {
                        id: repoDetails
                        theme: page.theme
                        visible: page.ecosystemRepositories.length > 0
                        caption: qsTr("Package channels")
                    }
                    Repeater {
                        model: repoDetails.visible && repoDetails.checked ? page.ecosystemRepositories : []
                        Components.InfoRow {
                            required property var modelData
                            Layout.fillWidth: true
                            theme: page.theme
                            label: modelData.id
                            value: modelData.configurationStatus === "configured"
                                ? Status.integration(modelData.enabled)
                                : Status.integration(modelData.configurationStatus)
                        }
                    }

                    Label {
                        visible: page.ecosystemRequirements.length > 0
                        Layout.fillWidth: true
                        text: qsTr("System Requirements & Guidance")
                        color: page.textColor
                        font.pixelSize: Math.round(13 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.ecosystemRequirements
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: (modelData.severity === "action_required" || modelData.severity === "warning")
                                       ? page.warningColor
                                       : page.softTextColor
                                font.pixelSize: Math.round(11 * page.uiScale)
                                text: {
                                    const g = modelData.guidance ? (" — " + modelData.guidance) : "";
                                    const status = Status.label(modelData.status);
                                    const technical = page.showAdvancedInfo && modelData.status ? " [" + modelData.status + "]" : "";
                                    return status + technical + " · " + (modelData.title || modelData.id) + " · " + (modelData.summary || "") + g;
                                }
                            }

                            Button {
                                visible: !!(modelData.handoffAvailable && modelData.packageId && modelData.packageId.length > 0)
                                text: qsTr("Open in Ro-Store")
                                onClicked: {
                                    if (page.ecosystemCenter) {
                                        const res = page.ecosystemCenter.requestPackageHandoff(modelData.packageId, true);
                                        page.ecosystemActionFeedback = res.message || "";
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        visible: page.ecosystemActionFeedback.length > 0
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.accentColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                        text: page.ecosystemActionFeedback
                    }
                }
            }

            // Section 2: Operating System & Software Stack
            Rectangle {
                Layout.fillWidth: true
                visible: page.section === "hardware"
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: osSectionLayout.implicitHeight + Math.round(24 * page.uiScale)

                ColumnLayout {
                    id: osSectionLayout
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    Label {
                        text: qsTr("Operating System & Software Stack")
                        color: page.textColor
                        font.pixelSize: Math.round(16 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.section === "hardware" ? page.softwareCards() : []
                        Components.InfoRow {
                            required property var modelData
                            Layout.fillWidth: true
                            theme: page.theme
                            label: modelData.title
                            value: modelData.value
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: page.softwareCards().length === 0
                        text: qsTr("Software and platform details are temporarily unavailable.")
                        color: page.softTextColor
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // Section 3: Diagnostic Actions & Firmware Control
            Rectangle {
                Layout.fillWidth: true
                visible: page.section === "hardware"
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: actionsSectionLayout.implicitHeight + Math.round(24 * page.uiScale)

                ColumnLayout {
                    id: actionsSectionLayout
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    Label {
                        text: qsTr("Diagnostics & System Controls")
                        color: page.textColor
                        font.pixelSize: Math.round(16 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Generate a shareable system report or restart directly into firmware setup.")
                        color: page.softTextColor
                        font.pixelSize: Math.round(12 * page.uiScale)
                        wrapMode: Text.WordWrap
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: width > Math.round(680 * page.uiScale) ? 2 : 1
                        columnSpacing: Math.round(10 * page.uiScale)
                        rowSpacing: Math.round(10 * page.uiScale)

                        Button {
                            id: diagnosticActionBtn
                            Layout.fillWidth: true
                            implicitHeight: Math.round(88 * page.uiScale)
                            hoverEnabled: true

                            scale: !enabled ? 1.0 : (down ? 0.985 : (hovered ? 1.01 : 1.0))
                            Behavior on scale { NumberAnimation { duration: Style.Motion.fastMs; easing.type: Easing.OutQuad } }

                            background: Rectangle {
                                radius: Style.RoTokens.radiusSm
                                color: diagnosticActionBtn.hovered
                                       ? (page.darkMode ? Qt.tint(page.bgColor, Qt.rgba(page.accentColor.r, page.accentColor.g, page.accentColor.b, 0.12))
                                                        : Qt.tint(page.bgColor, Qt.rgba(page.accentColor.r, page.accentColor.g, page.accentColor.b, 0.06)))
                                       : page.bgColor
                                border.width: diagnosticActionBtn.hovered ? 1.5 : 1
                                border.color: diagnosticActionBtn.hovered ? page.accentColor : page.borderColor
                            }

                            contentItem: RowLayout {
                                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                                Rectangle {
                                    Layout.preferredWidth: Math.round(38 * page.uiScale)
                                    Layout.preferredHeight: Math.round(38 * page.uiScale)
                                    radius: Style.RoTokens.radiusSm
                                    color: theme.accentC

                                    Label {
                                        anchors.centerIn: parent
                                        text: "▤"
                                        color: page.accentColor
                                        font.pixelSize: Math.round(19 * page.uiScale)
                                        font.weight: Font.Bold
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label {
                                        text: qsTr("Diagnostic Report")
                                        color: page.textColor
                                        font.pixelSize: Math.round(13 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Preview, format, and share live system details")
                                        color: page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        elide: Text.ElideRight
                                    }
                                }

                                Rectangle {
                                    implicitHeight: Math.round(32 * page.uiScale)
                                    implicitWidth: openBtnRow.implicitWidth + Math.round(20 * page.uiScale)
                                    radius: Style.RoTokens.radiusSm
                                    color: diagnosticActionBtn.down
                                           ? Qt.darker(page.accentColor, 1.1)
                                           : (diagnosticActionBtn.hovered ? page.accentColor : (theme.accentC))
                                    border.width: 1
                                    border.color: page.accentColor

                                    RowLayout {
                                        id: openBtnRow
                                        anchors.centerIn: parent
                                        spacing: Math.round(Style.RoTokens.spaceXs * page.uiScale)

                                        Label {
                                            text: qsTr("Open")
                                            color: diagnosticActionBtn.hovered ? theme.card : page.accentColor
                                            font.pixelSize: Math.round(12 * page.uiScale)
                                            font.weight: Font.DemiBold
                                        }

                                        Label {
                                            text: "↗"
                                            color: diagnosticActionBtn.hovered ? theme.card : page.accentColor
                                            font.pixelSize: Math.round(11 * page.uiScale)
                                            font.weight: Font.Bold
                                        }
                                    }
                                }
                            }

                            onClicked: page.openDiagnosticReport()
                        }

                        Button {
                            id: rebootFirmwareBtn
                            Layout.fillWidth: true
                            implicitHeight: Math.round(88 * page.uiScale)
                            hoverEnabled: true

                            scale: !enabled ? 1.0 : (down ? 0.985 : (hovered ? 1.01 : 1.0))
                            Behavior on scale { NumberAnimation { duration: Style.Motion.fastMs; easing.type: Easing.OutQuad } }

                            background: Rectangle {
                                radius: Style.RoTokens.radiusSm
                                color: rebootFirmwareBtn.hovered
                                       ? (page.darkMode ? Qt.tint(page.bgColor, Qt.rgba(page.warningColor.r, page.warningColor.g, page.warningColor.b, 0.12))
                                                        : Qt.tint(page.bgColor, Qt.rgba(page.warningColor.r, page.warningColor.g, page.warningColor.b, 0.06)))
                                       : page.bgColor
                                border.width: rebootFirmwareBtn.hovered ? 1.5 : 1
                                border.color: rebootFirmwareBtn.hovered ? page.warningColor : page.borderColor
                            }

                            contentItem: RowLayout {
                                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                                Rectangle {
                                    Layout.preferredWidth: Math.round(38 * page.uiScale)
                                    Layout.preferredHeight: Math.round(38 * page.uiScale)
                                    radius: Style.RoTokens.radiusSm
                                    color: theme.warningBg
                                    Label {
                                        anchors.centerIn: parent
                                        text: "↻"
                                        color: page.warningColor
                                        font.pixelSize: Math.round(20 * page.uiScale)
                                        font.weight: Font.Bold
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label {
                                        text: qsTr("UEFI / BIOS Firmware")
                                        color: page.textColor
                                        font.pixelSize: Math.round(13 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Restart directly into firmware setup")
                                        color: page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        elide: Text.ElideRight
                                    }
                                }

                                Rectangle {
                                    implicitHeight: Math.round(32 * page.uiScale)
                                    implicitWidth: restartBtnRow.implicitWidth + Math.round(20 * page.uiScale)
                                    radius: Style.RoTokens.radiusSm
                                    color: rebootFirmwareBtn.down
                                           ? Qt.darker(page.warningColor, 1.1)
                                           : (rebootFirmwareBtn.hovered ? page.warningColor : (theme.warningBg))
                                    border.width: 1
                                    border.color: page.warningColor

                                    RowLayout {
                                        id: restartBtnRow
                                        anchors.centerIn: parent
                                        spacing: Math.round(Style.RoTokens.spaceXs * page.uiScale)

                                        Label {
                                            text: qsTr("Restart")
                                            color: rebootFirmwareBtn.hovered ? theme.card : page.warningColor
                                            font.pixelSize: Math.round(12 * page.uiScale)
                                            font.weight: Font.DemiBold
                                        }

                                        Label {
                                            text: "↻"
                                            color: rebootFirmwareBtn.hovered ? theme.card : page.warningColor
                                            font.pixelSize: Math.round(13 * page.uiScale)
                                            font.weight: Font.Bold
                                        }
                                    }
                                }
                            }

                            onClicked: rebootConfirmDialog.open()
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: diagnosticReportDialog
        modal: true
        anchors.centerIn: parent
        width: Math.min(page.width * 0.94, Math.round(880 * page.uiScale))
        height: Math.min(page.height * 0.90, Math.round(700 * page.uiScale))
        padding: 0
        header: null
        footer: null

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Style.Motion.fastMs; easing.type: Easing.OutQuad }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: Style.Motion.fastMs; easing.type: Easing.OutQuad }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Style.Motion.fastMs; easing.type: Easing.InQuad }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.96; duration: Style.Motion.fastMs; easing.type: Easing.InQuad }
        }

        background: Rectangle {
            radius: Style.RoTokens.radiusLg
            color: page.cardColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ColumnLayout {
            spacing: 0

            // Header Bar
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: Math.round(64 * page.uiScale)
                color: theme.hover
                radius: Style.RoTokens.radiusLg

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 16
                    color: parent.color
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: page.borderColor
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Math.round(Style.RoTokens.spaceXl * page.uiScale)
                    anchors.rightMargin: Math.round(Style.RoTokens.spaceLg * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    Rectangle {
                        implicitWidth: Math.round(36 * page.uiScale)
                        implicitHeight: Math.round(36 * page.uiScale)
                        radius: Style.RoTokens.radiusSm
                        color: theme.accentC
                        Label {
                            anchors.centerIn: parent
                            text: "▤"
                            color: page.accentColor
                            font.pixelSize: Math.round(18 * page.uiScale)
                            font.weight: Font.Bold
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: qsTr("System Diagnostic Report")
                            color: page.textColor
                            font.pixelSize: Math.round(16 * page.uiScale)
                            font.weight: Font.DemiBold
                        }
                        Label {
                            text: qsTr("System hardware, kernel, driver and security telemetry snapshot")
                            color: page.softTextColor
                            font.pixelSize: Math.round(11 * page.uiScale)
                        }
                    }

                    ToolButton {
                        id: closeDiagnosticReportButton
                        text: "✕"
                        implicitWidth: Math.round(32 * page.uiScale)
                        implicitHeight: Math.round(32 * page.uiScale)
                        hoverEnabled: true
                        background: Rectangle {
                            radius: Style.RoTokens.radiusSm
                            color: closeDiagnosticReportButton.hovered ? (page.darkMode ? theme.border : theme.cardStrong) : "transparent"
                        }
                        contentItem: Text {
                            text: "✕"
                            color: closeDiagnosticReportButton.hovered ? page.textColor : page.softTextColor
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.Bold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: diagnosticReportDialog.close()
                    }
                }
            }

            // Controls Toolbar (Segmented View Switcher & Context Controls)
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: controlsRow.implicitHeight + Math.round(20 * page.uiScale)
                color: "transparent"

                RowLayout {
                    id: controlsRow
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceLg * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    // View Mode Segmented Switcher
                    Rectangle {
                        implicitHeight: Math.round(34 * page.uiScale)
                        implicitWidth: Math.min(Math.round(260 * page.uiScale), Math.max(Math.round(170 * page.uiScale), controlsRow.width))
                        radius: Style.RoTokens.radiusSm
                        color: theme.cardStrong
                        border.width: 1
                        border.color: page.borderColor

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 2
                            spacing: 2

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: Style.RoTokens.radiusSm
                                color: page.reportViewMode === 0 ? (page.darkMode ? theme.hover : theme.card) : "transparent"
                                border.width: page.reportViewMode === 0 ? 1 : 0
                                border.color: page.reportViewMode === 0 ? (page.darkMode ? theme.border : theme.textMuted) : "transparent"

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    activeFocusOnTab: true
                                    onClicked: page.reportViewMode = 0
                                    Keys.onReturnPressed: page.reportViewMode = 0
                                    Keys.onSpacePressed: page.reportViewMode = 0
                                }
                                Label {
                                    anchors.centerIn: parent
                                    text: qsTr("Overview Cards")
                                    color: page.reportViewMode === 0 ? page.textColor : page.softTextColor
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: page.reportViewMode === 0 ? Font.DemiBold : Font.Normal
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: Style.RoTokens.radiusSm
                                color: page.reportViewMode === 1 ? (page.darkMode ? theme.hover : theme.card) : "transparent"
                                border.width: page.reportViewMode === 1 ? 1 : 0
                                border.color: page.reportViewMode === 1 ? (page.darkMode ? theme.border : theme.textMuted) : "transparent"

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    activeFocusOnTab: true
                                    onClicked: page.reportViewMode = 1
                                    Keys.onReturnPressed: page.reportViewMode = 1
                                    Keys.onSpacePressed: page.reportViewMode = 1
                                }
                                Label {
                                    anchors.centerIn: parent
                                    text: qsTr("Code / Export")
                                    color: page.reportViewMode === 1 ? page.textColor : page.softTextColor
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: page.reportViewMode === 1 ? Font.DemiBold : Font.Normal
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Overview Cards View Toolbar: Live Search Filter
                    Rectangle {
                        visible: page.reportViewMode === 0 && controlsRow.width >= Math.round(430 * page.uiScale)
                        implicitHeight: Math.round(34 * page.uiScale)
                        implicitWidth: Math.min(controlsRow.width * 0.45, Math.round(240 * page.uiScale))
                        radius: Style.RoTokens.radiusSm
                        color: page.bgColor
                        border.width: 1
                        border.color: filterInput.activeFocus ? page.accentColor : page.borderColor

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                            anchors.rightMargin: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            spacing: Style.RoTokens.spaceSm

                            Label {
                                text: "🔍"
                                font.pixelSize: Math.round(12 * page.uiScale)
                                color: page.softTextColor
                            }

                            TextInput {
                                id: filterInput
                                Layout.fillWidth: true
                                text: page.reportFilterText
                                color: page.textColor
                                font.pixelSize: Math.round(12 * page.uiScale)
                                verticalAlignment: TextInput.AlignVCenter
                                onTextChanged: page.reportFilterText = text

                                Text {
                                    text: qsTr("Filter properties...")
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    visible: !filterInput.text && !filterInput.activeFocus
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }

                            ToolButton {
                                visible: page.reportFilterText.length > 0
                                text: "✕"
                                implicitWidth: Math.round(20 * page.uiScale)
                                implicitHeight: Math.round(20 * page.uiScale)
                                background: null
                                contentItem: Text {
                                    text: "✕"
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    page.reportFilterText = "";
                                    filterInput.text = "";
                                }
                            }
                        }
                    }

                    // Code / Export View Toolbar: Format & Action Dropdowns
                    RowLayout {
                        visible: page.reportViewMode === 1
                        Layout.maximumWidth: Math.max(0, controlsRow.width - Math.round(180 * page.uiScale))
                        spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                        // Format Dropdown Selector
                        RowLayout {
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            Label {
                                text: qsTr("Format:")
                                color: page.softTextColor
                                font.pixelSize: Math.round(12 * page.uiScale)
                                font.weight: Font.DemiBold
                            }

                            Rectangle {
                                id: formatSelectorButton
                                implicitHeight: Math.round(32 * page.uiScale)
                                implicitWidth: formatBtnRow.implicitWidth + Math.round(20 * page.uiScale)
                                radius: Style.RoTokens.radiusSm
                                color: formatMouse.containsMouse ? (theme.cardStrong) : page.bgColor
                                border.width: 1
                                border.color: (formatMouse.containsMouse || formatPopup.visible) ? page.accentColor : page.borderColor

                                MouseArea {
                                    id: formatMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    activeFocusOnTab: true
                                    onClicked: formatPopup.open()
                                    Keys.onReturnPressed: formatPopup.open()
                                    Keys.onSpacePressed: formatPopup.open()
                                }

                                RowLayout {
                                    id: formatBtnRow
                                    anchors.centerIn: parent
                                    spacing: Style.RoTokens.spaceSm

                                    Label {
                                        text: {
                                            const fmt = page.systemInfo ? page.systemInfo.diagnosticReportFormat : "markdown";
                                            if (fmt === "json") return "JSON";
                                            if (fmt === "plain") return qsTr("Plain Text");
                                            return "Markdown";
                                        }
                                        color: page.textColor
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }

                                    Label {
                                        text: "▾"
                                        color: page.accentColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.Bold
                                    }
                                }

                                Popup {
                                    id: formatPopup
                                    y: formatSelectorButton.height + 4
                                    width: Math.round(150 * page.uiScale)
                                    padding: Style.RoTokens.spaceXs
                                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                                    background: Rectangle {
                                        radius: Style.RoTokens.radiusSm
                                        color: page.bgColor
                                        border.width: 1
                                        border.color: page.borderColor
                                    }

                                    contentItem: ColumnLayout {
                                        spacing: 2
                                        Repeater {
                                            model: [
                                                { id: "markdown", label: "Markdown" },
                                                { id: "plain", label: qsTr("Plain Text") },
                                                { id: "json", label: "JSON" }
                                            ]

                                            delegate: AbstractButton {
                                                id: fmtItemBtn
                                                required property var modelData
                                                Layout.fillWidth: true
                                                implicitHeight: Math.round(32 * page.uiScale)
                                                hoverEnabled: true
                                                readonly property bool isSelected: page.systemInfo && page.systemInfo.diagnosticReportFormat === fmtItemBtn.modelData.id

                                                background: Rectangle {
                                                    radius: Style.RoTokens.radiusSm
                                                    color: fmtItemBtn.hovered
                                                           ? (page.darkMode ? theme.border : theme.cardStrong)
                                                           : (fmtItemBtn.isSelected ? (theme.cardStrong) : "transparent")
                                                }

                                                contentItem: RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                                    anchors.rightMargin: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                                    spacing: Style.RoTokens.spaceSm

                                                    Label {
                                                        Layout.fillWidth: true
                                                        text: fmtItemBtn.modelData.label
                                                        color: fmtItemBtn.isSelected ? page.accentColor : (fmtItemBtn.hovered ? page.textColor : page.softTextColor)
                                                        font.pixelSize: Math.round(12 * page.uiScale)
                                                        font.weight: fmtItemBtn.isSelected ? Font.Bold : Font.Normal
                                                    }

                                                    Label {
                                                        visible: fmtItemBtn.isSelected
                                                        text: "✓"
                                                        color: page.accentColor
                                                        font.pixelSize: Math.round(12 * page.uiScale)
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                onClicked: {
                                                    if (page.systemInfo) {
                                                        page.systemInfo.setDiagnosticReportFormat(fmtItemBtn.modelData.id);
                                                        page.openDiagnosticReport();
                                                    }
                                                    formatPopup.close();
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Destination / Auto-Action Dropdown Selector
                        RowLayout {
                            spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            Label {
                                text: qsTr("Action:")
                                color: page.softTextColor
                                font.pixelSize: Math.round(12 * page.uiScale)
                                font.weight: Font.DemiBold
                            }

                            Rectangle {
                                id: actionSelectorButton
                                implicitHeight: Math.round(32 * page.uiScale)
                                implicitWidth: actionBtnRow.implicitWidth + Math.round(20 * page.uiScale)
                                radius: Style.RoTokens.radiusSm
                                color: actionMouse.containsMouse ? (theme.cardStrong) : page.bgColor
                                border.width: 1
                                border.color: (actionMouse.containsMouse || actionPopup.visible) ? page.accentColor : page.borderColor

                                MouseArea {
                                    id: actionMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    activeFocusOnTab: true
                                    onClicked: actionPopup.open()
                                    Keys.onReturnPressed: actionPopup.open()
                                    Keys.onSpacePressed: actionPopup.open()
                                }

                                RowLayout {
                                    id: actionBtnRow
                                    anchors.centerIn: parent
                                    spacing: Style.RoTokens.spaceSm

                                    Label {
                                        text: {
                                            const dest = page.systemInfo ? page.systemInfo.diagnosticReportDestination : "preview";
                                            if (dest === "clipboard") return qsTr("Copy on Open");
                                            return qsTr("Preview");
                                        }
                                        color: page.textColor
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }

                                    Label {
                                        text: "▾"
                                        color: page.accentColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.Bold
                                    }
                                }

                                Popup {
                                    id: actionPopup
                                    y: actionSelectorButton.height + 4
                                    width: Math.round(160 * page.uiScale)
                                    padding: Style.RoTokens.spaceXs
                                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                                    background: Rectangle {
                                        radius: Style.RoTokens.radiusSm
                                        color: page.bgColor
                                        border.width: 1
                                        border.color: page.borderColor
                                    }

                                    contentItem: ColumnLayout {
                                        spacing: 2
                                        Repeater {
                                            model: [
                                                { id: "preview", label: qsTr("Preview") },
                                                { id: "clipboard", label: qsTr("Copy on Open") }
                                            ]

                                            delegate: AbstractButton {
                                                id: actItemBtn
                                                required property var modelData
                                                Layout.fillWidth: true
                                                implicitHeight: Math.round(32 * page.uiScale)
                                                hoverEnabled: true
                                                readonly property bool isSelected: page.systemInfo && page.systemInfo.diagnosticReportDestination === actItemBtn.modelData.id

                                                background: Rectangle {
                                                    radius: Style.RoTokens.radiusSm
                                                    color: actItemBtn.hovered
                                                           ? (page.darkMode ? theme.border : theme.cardStrong)
                                                           : (actItemBtn.isSelected ? (theme.cardStrong) : "transparent")
                                                }

                                                contentItem: RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                                    anchors.rightMargin: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                                    spacing: Style.RoTokens.spaceSm

                                                    Label {
                                                        Layout.fillWidth: true
                                                        text: actItemBtn.modelData.label
                                                        color: actItemBtn.isSelected ? page.accentColor : (actItemBtn.hovered ? page.textColor : page.softTextColor)
                                                        font.pixelSize: Math.round(12 * page.uiScale)
                                                        font.weight: actItemBtn.isSelected ? Font.Bold : Font.Normal
                                                    }

                                                    Label {
                                                        visible: actItemBtn.isSelected
                                                        text: "✓"
                                                        color: page.accentColor
                                                        font.pixelSize: Math.round(12 * page.uiScale)
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                onClicked: {
                                                    if (page.systemInfo)
                                                        page.systemInfo.setDiagnosticReportDestination(actItemBtn.modelData.id);
                                                    actionPopup.close();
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

            // Main Content Area
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: Math.round(16 * page.uiScale)
                Layout.rightMargin: Math.round(16 * page.uiScale)

                // View 0: Interactive System Snapshot Cards
                ScrollView {
                    id: cardsScrollView
                    visible: page.reportViewMode === 0
                    anchors.fill: parent
                    clip: true

                    ColumnLayout {
                        width: cardsScrollView.availableWidth
                        spacing: Math.round(Style.RoTokens.spaceLg * page.uiScale)

                        Repeater {
                            model: page.diagnosticReportSections()

                            delegate: Rectangle {
                                id: sectionCard
                                required property var modelData
                                Layout.fillWidth: true
                                radius: Style.RoTokens.radiusMd
                                color: page.bgColor
                                border.width: 1
                                border.color: page.borderColor
                                implicitHeight: secColumn.implicitHeight + Math.round(24 * page.uiScale)

                                ColumnLayout {
                                    id: secColumn
                                    anchors.fill: parent
                                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                                    // Section Header with Category Badge
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                        Label {
                                            text: sectionCard.modelData.icon
                                            font.pixelSize: Math.round(15 * page.uiScale)
                                        }

                                        Label {
                                            text: sectionCard.modelData.title
                                            color: page.textColor
                                            font.pixelSize: Math.round(14 * page.uiScale)
                                            font.weight: Font.DemiBold
                                            Layout.fillWidth: true
                                        }

                                        Rectangle {
                                            implicitHeight: Math.round(20 * page.uiScale)
                                            implicitWidth: secCountLabel.implicitWidth + Math.round(12 * page.uiScale)
                                            radius: Style.RoTokens.radiusSm
                                            color: theme.cardStrong
                                            Label {
                                                id: secCountLabel
                                                anchors.centerIn: parent
                                                text: sectionCard.modelData.items.length + " " + qsTr("items")
                                                color: page.softTextColor
                                                font.pixelSize: Math.round(11 * page.uiScale)
                                                font.weight: Font.DemiBold
                                            }
                                        }
                                    }

                                    // Grid of Parameter Cards
                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: width > 520 ? 2 : 1
                                        columnSpacing: Math.round(8 * page.uiScale)
                                        rowSpacing: Math.round(8 * page.uiScale)

                                        Repeater {
                                            model: sectionCard.modelData.items

                                            delegate: Rectangle {
                                                id: itemTile
                                                required property var modelData
                                                Layout.fillWidth: true
                                                implicitHeight: Math.round(62 * page.uiScale)
                                                radius: Style.RoTokens.radiusSm
                                                color: tileMouse.containsMouse
                                                       ? (page.darkMode ? theme.hover : theme.text)
                                                       : (theme.cardStrong)
                                                border.width: 1
                                                border.color: tileMouse.containsMouse ? page.accentColor : page.borderColor


                                                MouseArea {
                                                    id: tileMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                }

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                                    anchors.rightMargin: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                                                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                                                    Label {
                                                        text: itemTile.modelData.icon || "•"
                                                        font.pixelSize: Math.round(16 * page.uiScale)
                                                    }

                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 2

                                                        Label {
                                                            Layout.fillWidth: true
                                                            text: itemTile.modelData.label
                                                            color: page.softTextColor
                                                            font.pixelSize: Math.round(11 * page.uiScale)
                                                            font.weight: Font.DemiBold
                                                            elide: Text.ElideRight
                                                        }

                                                        Label {
                                                            Layout.fillWidth: true
                                                            text: itemTile.modelData.value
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
                            }
                        }

                        // Empty Filter State
                        Rectangle {
                            visible: page.diagnosticReportSections().length === 0
                            Layout.fillWidth: true
                            implicitHeight: Math.round(160 * page.uiScale)
                            radius: Style.RoTokens.radiusMd
                            color: page.bgColor
                            border.width: 1
                            border.color: page.borderColor

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "🔍"
                                    font.pixelSize: Math.round(24 * page.uiScale)
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("No matching properties found")
                                    color: page.textColor
                                    font.pixelSize: Math.round(14 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("Try a different search term or clear the filter.")
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                }

                                Button {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("Clear Filter")
                                    onClicked: {
                                        page.reportFilterText = "";
                                        filterInput.text = "";
                                    }
                                }
                            }
                        }
                    }
                }

                // View 1: Formatted Code / Export Viewer
                Rectangle {
                    visible: page.reportViewMode === 1
                    anchors.fill: parent
                    radius: Style.RoTokens.radiusSm
                    color: page.bgColor
                    border.width: 1
                    border.color: page.borderColor

                    ScrollView {
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        clip: true

                        TextArea {
                            id: diagnosticReportText
                            text: page.generatedReport
                            readOnly: true
                            selectByMouse: true
                            textFormat: {
                                const fmt = page.systemInfo ? page.systemInfo.diagnosticReportFormat : "markdown";
                                return fmt === "markdown" ? TextEdit.MarkdownText : TextEdit.PlainText;
                            }
                            wrapMode: {
                                const fmt = page.systemInfo ? page.systemInfo.diagnosticReportFormat : "markdown";
                                return fmt === "json" ? TextEdit.NoWrap : TextEdit.Wrap;
                            }
                            color: page.textColor
                            font.family: {
                                const fmt = page.systemInfo ? page.systemInfo.diagnosticReportFormat : "markdown";
                                return fmt === "json" ? "monospace" : ""
                            }
                            font.pixelSize: Math.round(13 * page.uiScale)
                            selectedTextColor: theme.card
                            selectionColor: page.accentColor
                            padding: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            background: null
                        }
                    }
                }
            }

            // Bottom Footer Bar
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: Math.round(64 * page.uiScale)
                color: "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceLg * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    // Copied Feedback Badge
                    Rectangle {
                        visible: page.reportCopied
                        implicitHeight: Math.round(32 * page.uiScale)
                        implicitWidth: copyFeedbackRow.implicitWidth + Math.round(16 * page.uiScale)
                        radius: Style.RoTokens.radiusSm
                        color: theme.successBg
                        border.width: 1
                        border.color: page.successColor

                        RowLayout {
                            id: copyFeedbackRow
                            anchors.centerIn: parent
                            spacing: Style.RoTokens.spaceSm
                            Label {
                                text: "✓"
                                color: page.successColor
                                font.weight: Font.Bold
                                font.pixelSize: Math.round(13 * page.uiScale)
                            }
                            Label {
                                text: qsTr("Copied to clipboard!")
                                color: page.successColor
                                font.pixelSize: Math.round(12 * page.uiScale)
                                font.weight: Font.DemiBold
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Close Button
                    Button {
                        id: closeReportBtn
                        text: qsTr("Close")
                        implicitHeight: Math.round(38 * page.uiScale)
                        implicitWidth: Math.round(90 * page.uiScale)
                        hoverEnabled: true

                        background: Rectangle {
                            radius: Style.RoTokens.radiusSm
                            color: closeReportBtn.hovered
                                   ? (page.darkMode ? theme.hover : theme.cardStrong)
                                   : page.bgColor
                            border.width: 1
                            border.color: closeReportBtn.hovered ? page.accentColor : page.borderColor
                        }

                        contentItem: Label {
                            text: closeReportBtn.text
                            color: closeReportBtn.hovered ? page.textColor : page.softTextColor
                            font.pixelSize: Math.round(13 * page.uiScale)
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        onClicked: diagnosticReportDialog.close()
                    }

                    // Copy to Clipboard Primary Button
                    Button {
                        id: copyReportBtn
                        text: qsTr("Copy Full Report")
                        implicitHeight: Math.round(38 * page.uiScale)
                        implicitWidth: copyLabel.implicitWidth + Math.round(28 * page.uiScale)
                        hoverEnabled: true

                        background: Rectangle {
                            radius: Style.RoTokens.radiusSm
                            color: copyReportBtn.down ? Qt.darker(page.accentColor, 1.15)
                                                      : (copyReportBtn.hovered ? Qt.lighter(page.accentColor, 1.1) : page.accentColor)
                            border.width: 1
                            border.color: page.accentColor
                        }

                        contentItem: Label {
                            id: copyLabel
                            text: copyReportBtn.text
                            color: theme.card
                            font.pixelSize: Math.round(13 * page.uiScale)
                            font.weight: Font.Bold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        onClicked: {
                            page.reportCopied = page.systemInfo && page.systemInfo.copyToClipboard(page.generatedReport);
                            if (page.reportCopied) {
                                page.actionFailed = false;
                                page.actionFeedback = qsTr("Diagnostic report copied to clipboard.");
                                copiedFeedbackTimer.restart();
                            } else {
                                page.actionFailed = true;
                                page.actionFeedback = qsTr("The report could not be copied. Select and copy the text manually.");
                            }
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: rebootConfirmDialog
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.max(0, Math.min(page.width - Math.round(24 * page.uiScale), Math.round(440 * page.uiScale)))
        padding: 0
        header: null
        footer: null

        background: Rectangle {
            radius: Style.RoTokens.radiusLg
            color: page.cardColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ColumnLayout {
            spacing: 0

            // Header
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: Math.round(60 * page.uiScale)
                color: theme.warningBg
                radius: Style.RoTokens.radiusLg
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 16
                    color: parent.color
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: page.darkMode ? theme.warningBg : theme.warning
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceLg * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    Label {
                        text: "⚠️"
                        font.pixelSize: Math.round(18 * page.uiScale)
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Reboot to UEFI / BIOS")
                        color: page.textColor
                        font.pixelSize: Math.round(15 * page.uiScale)
                        font.weight: Font.Bold
                    }
                }
            }

            // Body Content
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: Math.round(18 * page.uiScale)
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Your system will restart immediately and boot directly into the UEFI / BIOS firmware setup utility.")
                    color: page.textColor
                    font.pixelSize: Math.round(13 * page.uiScale)
                    wrapMode: Text.WordWrap
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Make sure any unsaved work in other applications is saved before continuing.")
                    color: page.warningColor
                    font.pixelSize: Math.round(12 * page.uiScale)
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }
            }

            // Footer
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: firmwareButtons.columns === 1
                                ? Math.round(104 * page.uiScale)
                                : Math.round(58 * page.uiScale)
                color: "transparent"

                GridLayout {
                    id: firmwareButtons
                    anchors.fill: parent
                    anchors.leftMargin: Math.round(Style.RoTokens.spaceLg * page.uiScale)
                    anchors.rightMargin: Math.round(Style.RoTokens.spaceLg * page.uiScale)
                    anchors.bottomMargin: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    columnSpacing: Math.round(10 * page.uiScale)
                    rowSpacing: Math.round(8 * page.uiScale)
                    columns: rebootConfirmDialog.width < Math.round(340 * page.uiScale) ? 1 : 3

                    Item {
                        visible: firmwareButtons.columns > 1
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }

                    Button {
                        id: cancelRebootBtn
                        text: qsTr("Cancel")
                        implicitHeight: Math.round(36 * page.uiScale)
                        implicitWidth: cancelRebootLabel.implicitWidth + Math.round(32 * page.uiScale)
                        Layout.fillWidth: firmwareButtons.columns === 1
                        hoverEnabled: true

                        background: Rectangle {
                            radius: Style.RoTokens.radiusSm
                            color: cancelRebootBtn.down
                                   ? (theme.hoverMuted)
                                   : (cancelRebootBtn.hovered ? (page.darkMode ? theme.hover : theme.cardStrong) : page.bgColor)
                            border.width: 1
                            border.color: cancelRebootBtn.hovered ? page.accentColor : page.borderColor
                        }

                        contentItem: Label {
                            id: cancelRebootLabel
                            text: cancelRebootBtn.text
                            color: cancelRebootBtn.hovered ? page.textColor : page.softTextColor
                            font.pixelSize: Math.round(13 * page.uiScale)
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        onClicked: rebootConfirmDialog.close()
                    }

                    Button {
                        id: confirmRebootBtn
                        text: qsTr("Restart Now ↻")
                        implicitHeight: Math.round(36 * page.uiScale)
                        implicitWidth: confirmRebootLabel.implicitWidth + Math.round(32 * page.uiScale)
                        Layout.fillWidth: firmwareButtons.columns === 1
                        hoverEnabled: true

                        background: Rectangle {
                            radius: Style.RoTokens.radiusSm
                            color: confirmRebootBtn.down
                                   ? Qt.darker(page.warningColor, 1.15)
                                   : (confirmRebootBtn.hovered ? Qt.lighter(page.warningColor, 1.1) : page.warningColor)
                        }

                        contentItem: Label {
                            id: confirmRebootLabel
                            text: confirmRebootBtn.text
                            color: theme.card
                            font.pixelSize: Math.round(13 * page.uiScale)
                            font.weight: Font.Bold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        onClicked: {
                            rebootConfirmDialog.close();
                            if (page.systemInfo) {
                                const started = page.systemInfo.requestRebootToFirmware();
                                if (!started) {
                                    page.actionFailed = true;
                                    page.actionFeedback = qsTr("Could not start a firmware reboot. Your system may not support this action or authorization was denied.");
                                    refreshFeedbackTimer.restart();
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        if (page.systemInfo)
            page.systemInfo.refresh();
        if (section === "ecosystem") {
            ecosystemCenter?.refreshAsync(false);
            aiRuntimeCenter?.refreshAsync(false, false);
        }
    }
}
