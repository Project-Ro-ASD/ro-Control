import QtQuick
import "../style" as Style
import "../style/StatusText.js" as Status
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page

    required property var nvidiaDetector
    required property var nvidiaInstaller
    required property var nvidiaUpdater
    property var driverCenter: null
    property var ecosystemCenter: null
    property var systemInfo: null

    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }
    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0

    // ─── What is in the machine ─────────────────────────────────────────────
    readonly property var gpus: page.driverCenter && page.driverCenter.gpus ? Array.from(page.driverCenter.gpus) : []
    readonly property bool nvidiaHardwareAvailable: page.nvidiaDetector.gpuFound
    // The driver center reads its first inventory in the background; until then
    // the NVIDIA card is shown from the detector alone.
    readonly property var gpuCards: page.gpus.length > 0 ? page.gpus
        : page.nvidiaHardwareAvailable ? [{ vendor: "NVIDIA", model: page.nvidiaDetector.gpuName }] : []
    readonly property int firstNvidiaIndex: page.gpuCards.findIndex(gpu => gpu.vendor === "NVIDIA")

    // ─── NVIDIA driver ──────────────────────────────────────────────────────
    readonly property string installedVersionLabel: page.nvidiaDetector.driverVersion.length > 0
        ? page.nvidiaDetector.driverVersion : page.nvidiaUpdater.currentVersion
    readonly property bool driverInstalledLocally: page.installedVersionLabel.length > 0
        || page.nvidiaDetector.driverPackageInstalled || page.pendingDriverStateText.length > 0
    readonly property string requiredBranch: page.nvidiaDetector.requiredBranch || "current"
    readonly property string installedBranch: page.nvidiaDetector.installedBranch || ""
    // Changing the driver under an X11 session is not supported.
    readonly property bool waylandDriverFlowSupported: page.nvidiaDetector.sessionType.toLowerCase() !== "x11"
    readonly property bool canRunDriverMutation: page.nvidiaHardwareAvailable && page.waylandDriverFlowSupported
    readonly property var nvidiaState: page.describeNvidiaState()

    // ─── Running operation ──────────────────────────────────────────────────
    readonly property var driverTransaction: page.nvidiaInstaller && page.nvidiaInstaller.transaction
        ? page.nvidiaInstaller.transaction : null
    readonly property bool transactionVisible: !!(driverTransaction && driverTransaction.hasVisibleStatus)
    readonly property bool transactionRebootRequired: !!(driverTransaction && driverTransaction.rebootRequired)
    // The operation card offers these; the cards below do not repeat them.
    readonly property var offeredActions: {
        const actions = { restart: "restart", rebuild_kernel_modules: "rebuild", approve_key: "mok", deep_clean: "remove" };
        return page.transactionVisible && !page.driverTransaction.active
            ? Array.from(page.driverTransaction.recoveryOptions || []).map(option => actions[option.id]) : [];
    }
    readonly property bool backendBusy: page.nvidiaInstaller.busy || page.nvidiaUpdater.busy
        || !!(driverTransaction && (driverTransaction.active || driverTransaction.reconciliationPending))
    readonly property bool operationRunning: page.operationActive || page.backendBusy
    property bool operationActive: false
    property string operationText: ""
    property string resultText: ""
    property string resultTone: "info"
    property string requestedDriverAction: ""
    property string pendingDriverStateText: ""
    property bool initialized: false

    // ─── Ro-Store ───────────────────────────────────────────────────────────
    readonly property var roStoreBoundary: page.driverCenter && page.driverCenter.roStoreBoundary
        ? page.driverCenter.roStoreBoundary : ({})
    // Packages the cards above do not already take care of.
    readonly property var missingPackages: {
        const all = page.driverCenter && page.driverCenter.roStoreRecommendations
            ? Array.from(page.driverCenter.roStoreRecommendations) : [];
        return all.filter((rec, index) => !rec.installedVersion
            && !/nvidia|^kernel-devel$|^mesa-va-drivers-freeworld$|^intel-media-driver$/.test(rec.packageId)
            && all.findIndex(other => other.packageId === rec.packageId) === index);
    }
    property bool roStoreHandoffPending: false
    property string roStoreActionMessage: ""

    function packageSourceLabel(source) {
        if (!source)
            return qsTr("Unknown source");
        return source === "fedora" ? qsTr("System repository") : source;
    }

    function openInRoStore(packageId) {
        const result = page.driverCenter.requestRoStorePackageHandoff(packageId, true, true);
        page.roStoreHandoffPending = result.status === "pending";
        page.roStoreActionMessage = page.roStoreHandoffPending
            ? qsTranslate("DriverPage", "Opening Ro-Store…") : (result.message || "");
    }

    function driverMutationBlockedReason() {
        if (!page.nvidiaHardwareAvailable)
            return qsTr("This computer has no NVIDIA graphics card.");
        if (!page.waylandDriverFlowSupported)
            return qsTr("You are in an X11 session. Sign out, choose a Wayland session on the login screen, then try again.");
        return "";
    }

    // The one sentence that matters about the NVIDIA driver, and the one thing
    // to do about it. Checks run from "cannot work at all" to "works".
    function describeNvidiaState() {
        const detector = page.nvidiaDetector;
        const installed = page.driverInstalledLocally;
        const latest = page.nvidiaUpdater.latestVersion;
        const legacy580 = page.requiredBranch === "580xx";
        const seriesNote = legacy580
            ? qsTr("This card is older than the GTX 16 and RTX 20 series. NVIDIA's open source kernel module and its newest drivers do not support it, so ro-Control uses the 580 series, which still gets security fixes.")
            : "";

        // The driver runs, but no package owns it.
        const unpackaged = !detector.driverPackageInstalled && detector.driverLoaded;

        if (unpackaged && page.transactionRebootRequired
                && ["remove_driver", "deep_clean"].includes(page.driverTransaction.operation))
            return { key: "removed", tone: "warning",
                     headline: qsTr("Restart to finish removing the driver"),
                     explanation: qsTr("The packages are gone. After the restart the card uses nouveau, the open source driver."),
                     action: "restart", actionText: qsTr("Restart now") };
        if (["470xx", "390xx", "unsupported"].includes(page.requiredBranch)) {
            if (unpackaged)
                return { key: "too_old_manual", tone: "warning",
                         headline: qsTr("NVIDIA no longer supports this card"),
                         explanation: qsTr("Version %1 of the driver was installed without the system's packages and will not be updated. To go back to nouveau, the open source driver that comes with the system, run this command in a terminal: %2").arg(page.installedVersionLabel).arg("sudo nvidia-uninstall") };
            return installed
                ? { key: "too_old_installed", tone: "warning",
                    headline: qsTr("The installed NVIDIA driver does not work with this card"),
                    explanation: qsTr("NVIDIA no longer makes a driver for this card that works with the Wayland desktop. Remove the installed one to go back to nouveau, the open source driver that comes with the system."),
                    action: "remove", actionText: qsTr("Remove NVIDIA driver") }
                : { key: "too_old", tone: "info",
                    headline: qsTr("This card uses the open source nouveau driver"),
                    explanation: qsTr("NVIDIA no longer makes a driver for this card that works with the Wayland desktop. The desktop and video work with nouveau, which comes with the system. Demanding games will be slow.") };
        }
        if (page.requiredBranch === "unknown" && !installed)
            return { key: "unidentified", tone: "warning",
                     headline: qsTr("This card could not be identified"),
                     explanation: qsTr("ro-Control will not install a driver without knowing which one the card needs. Update the system, then check again.") };
        if (page.installedBranch === "mixed")
            return { key: "mixed", tone: "error",
                     headline: qsTr("Packages from different NVIDIA drivers are mixed"),
                     explanation: qsTr("The driver cannot work reliably like this. Repairing removes them all and installs the one this card needs."),
                     note: seriesNote, action: "install", actionText: qsTr("Repair driver") };
        if (page.installedBranch.length > 0 && page.requiredBranch !== "unknown" && page.installedBranch !== page.requiredBranch)
            return { key: "wrong_branch", tone: "error",
                     headline: qsTr("The installed driver does not support this card"),
                     explanation: qsTr("Another driver series is needed. ro-Control removes the current one and installs the right one."),
                     note: seriesNote, action: "install", actionText: qsTr("Install the right driver") };
        if (unpackaged)
            return { key: "manual", tone: "info",
                     headline: qsTr("The driver was not installed from the system's packages"),
                     explanation: qsTr("Version %1 is working, but it is not updated with the system and can stop working after a kernel update. ro-Control can replace it with the packaged driver.").arg(page.installedVersionLabel),
                     note: seriesNote, action: "install", actionText: qsTr("Use the packaged driver") };
        if (!installed)
            return { key: "not_installed", tone: "warning",
                     headline: qsTr("The NVIDIA driver is not installed"),
                     explanation: qsTr("The card runs on nouveau, the basic open source driver. Games, video encoding and AI tools need NVIDIA's own driver."),
                     note: seriesNote, action: "install",
                     actionText: latest.length > 0 ? qsTr("Install driver %1").arg(latest) : qsTr("Install driver") };
        if (detector.kernelModuleBuilding)
            return { key: "building", tone: "info",
                     headline: qsTr("The driver is being prepared for kernel %1").arg(detector.bootKernel),
                     explanation: qsTr("The system does this by itself after an update. It takes a few minutes. Do not restart until it is done.") };
        if (detector.kernelModuleBuilt === false)
            return { key: "not_built", tone: "error",
                     headline: qsTr("The driver is not ready for kernel %1").arg(detector.bootKernel),
                     explanation: detector.driverLoaded
                         ? qsTr("The card works now, but it may not after a restart. Rebuild the driver first.")
                         : qsTr("The packages are installed, but the driver was not built for this kernel. This can happen after a system update."),
                     action: "rebuild", actionText: qsTr("Rebuild driver") };
        if (detector.secureBootKeyState === "not_enrolled" && !detector.driverLoaded)
            return { key: "secure_boot", tone: "warning",
                     headline: qsTr("Secure Boot is blocking the driver"),
                     explanation: qsTr("The driver is installed, but this computer does not trust its signing key yet. You approve the key once, during a restart."),
                     action: "mok", actionText: qsTr("Show how to approve") };
        if (detector.secureBootKeyState === "pending_restart" && !detector.driverLoaded)
            return { key: "secure_boot_pending", tone: "warning",
                     headline: qsTr("Restart to approve the driver key"),
                     explanation: qsTr("A blue screen opens while the computer starts. Choose Enroll MOK there and type the password you set."),
                     action: "restart", actionText: qsTr("Restart now"),
                     secondary: "mok", secondaryText: qsTr("Show the steps") };
        if (detector.driverStartFailed && !page.transactionRebootRequired)
            return { key: "not_started", tone: "error",
                     headline: qsTr("The driver did not start"),
                     explanation: qsTr("It is installed and was ready when the computer started, but the card is not using it. Rebuild the driver. If that does not help, remove it."),
                     action: "rebuild", actionText: qsTr("Rebuild driver") };
        // An update replaces the packages; the old version runs until a restart.
        if (page.transactionRebootRequired || page.pendingDriverStateText.length > 0 || !detector.driverLoaded
                || (detector.installedPackageVersion && detector.installedPackageVersion !== detector.driverVersion))
            return { key: "restart", tone: "warning",
                     headline: qsTr("Restart to use the new driver"),
                     explanation: page.pendingDriverStateText.length > 0 ? page.pendingDriverStateText
                         : qsTr("The driver is ready and starts working after a restart."),
                     action: "restart", actionText: qsTr("Restart now") };
        if (page.nvidiaUpdater.updateAvailable)
            return { key: "update", tone: "info",
                     headline: qsTr("A new driver version is available: %1").arg(latest),
                     explanation: qsTr("Version %1 is installed and working.").arg(page.installedVersionLabel),
                     note: seriesNote, action: "update", actionText: qsTr("Update driver") };
        return { key: "ok", tone: "success",
                 headline: qsTr("The driver is working"),
                 explanation: latest.length > 0
                     ? qsTr("Version %1 is installed, the newest one for this card.").arg(page.installedVersionLabel)
                     : qsTr("Version %1 is installed.").arg(page.installedVersionLabel),
                 note: seriesNote };
    }

    function component(gpu, id) {
        return Array.from(gpu.components || []).find(item => item.id === id);
    }

    // AMD, Intel and other cards: their drivers are part of the system.
    function describeSystemDriver(gpu) {
        const vendor = gpu.vendor === "AMD" ? "amd" : gpu.vendor === "Intel" ? "intel" : "";
        if (vendor.length === 0)
            return { key: "other", tone: gpu.kernelDriver ? "success" : "info",
                     headline: gpu.kernelDriver ? qsTr("The system driver is in use") : qsTr("No driver is in use"),
                     explanation: gpu.gpuClass === "virtual"
                         ? qsTr("This is a virtual machine's display. Its driver comes with the system.")
                         : qsTr("ro-Control does not manage drivers for this device.") };
        if (!gpu.kernelDriver)
            return { key: "no_driver", tone: "error",
                     headline: qsTr("No driver is running this card"),
                     explanation: qsTr("The driver comes with the system but did not start. Install all system updates and restart. If that does not help, the card may be newer than this kernel.") };

        const missing = ["mesa_dri", "mesa_vulkan"].map(name => page.component(gpu, vendor + "." + name))
            .filter(item => item && item.status !== "unverified" && !item.installed).map(item => item.packageName);
        if (missing.length > 0)
            return { key: "missing", tone: "warning",
                     headline: qsTr("Graphics packages are missing"),
                     explanation: qsTr("Games and the desktop need these packages to use the card: %1").arg(missing.join(", ")) };

        const codec = page.component(gpu, vendor === "amd" ? "amd.mesa_va" : "intel.media_driver");
        const codecMissing = !!codec && codec.status !== "unverified" && !codec.installed;
        const updates = gpu.updateStatus === "update_available";
        return { key: "ok", tone: "success",
                 headline: qsTr("The driver is working"),
                 explanation: updates
                     ? qsTr("The driver comes with the system. A newer version is waiting in Ro-Store's system updates.")
                     : qsTr("The driver comes with the system and is updated with it. There is nothing to install."),
                 note: codecMissing
                     ? qsTr("Optional: add %1 so H.264 and H.265 videos play on the graphics card instead of the processor.").arg(codec.packageName) : "",
                 secondary: codecMissing ? "codecs-" + vendor : "",
                 secondaryText: codecMissing ? qsTr("Add video decoding") : "" };
    }

    function gpuClassLabel(code) {
        switch (code) {
        case "integrated": return qsTr("Integrated");
        case "discrete": return qsTr("Dedicated");
        case "virtual": return qsTr("Virtual");
        default: return "";
        }
    }

    function secureBootText() {
        const detector = page.nvidiaDetector;
        if (!detector.secureBootKnown)
            return qsTr("Unknown");
        if (!detector.secureBootEnabled)
            return qsTr("Off");
        switch (detector.secureBootKeyState) {
        case "enrolled": return qsTr("On, driver key approved");
        case "pending_restart": return qsTr("On, driver key waiting for a restart");
        case "not_enrolled": return qsTr("On, driver key not approved");
        default: return qsTr("On");
        }
    }

    function gpuDetails(gpu, isNvidia) {
        const rows = [];
        const add = (label, value) => {
            if (value)
                rows.push({ label: label, value: String(value) });
        };
        add(qsTr("Driver in use"), gpu.kernelDriver);
        if (isNvidia) {
            const detector = page.nvidiaDetector;
            add(qsTr("Driver version"), detector.driverVersion);
            add(qsTr("Installed package"), detector.installedPackageVersion);
            add(qsTr("Newest in repositories"), page.nvidiaUpdater.latestVersion);
            if (page.driverInstalledLocally)
                add(qsTr("Kernel module"), detector.installedDriverSource === "open-source" ? qsTr("Open source")
                    : detector.installedDriverSource === "closed-source" ? qsTr("Closed source") : "");
            add(qsTr("Secure Boot"), page.secureBootText());
        } else {
            for (const item of Array.from(gpu.components || []))
                add(item.packageName, item.installed ? item.installedVersion
                    : item.status === "unverified" ? "" : qsTr("Not installed"));
        }
        const kernel = page.systemInfo ? page.systemInfo.kernelVersion : "";
        add(qsTr("Kernel"), kernel);
        if (isNvidia && kernel && page.nvidiaDetector.bootKernel !== kernel)
            add(qsTr("Kernel after the restart"), page.nvidiaDetector.bootKernel);
        add(qsTr("Hardware address"), gpu.hardwareId);
        return rows;
    }

    // ─── Actions ────────────────────────────────────────────────────────────
    function triggerAction(action) {
        if (action === "restart")
            restartPopup.open();
        else if (action === "mok")
            mokGuidePopup.open();
        else if (action.startsWith("codecs-"))
            page.executeDriverAction(action);
        else
            driverActionModalPopup.show(action);
    }

    function executeDriverAction(action) {
        page.markDriverActionStarted(action);
        const source = action === "update" ? qsTr("Update") : qsTr("Driver");
        page.setOperationState(source, qsTr("Waiting for administrator permission…"), "info", true);
        switch (action) {
        case "install": page.nvidiaInstaller.install(true); break;
        case "update": page.nvidiaUpdater.applyUpdate(); break;
        case "remove": page.nvidiaInstaller.remove(); break;
        case "clean": page.nvidiaInstaller.deepClean(); break;
        case "rebuild": page.nvidiaInstaller.rebuildKernelModules(); break;
        case "codecs-amd":
        case "codecs-intel": page.nvidiaInstaller.installVideoCodecs(action.slice("codecs-".length)); break;
        }
    }

    function triggerRecoveryOption(optionId) {
        const retries = { install_driver: "install", update_driver: "update", switch_version: "update",
                          deep_clean: "clean", remove_driver: "remove", rebuild_kernel_modules: "rebuild" };
        if (optionId === "restart")
            restartPopup.open();
        else if (optionId === "approve_key")
            mokGuidePopup.open();
        else if (optionId === "rebuild_kernel_modules")
            driverActionModalPopup.show("rebuild");
        else if (optionId === "deep_clean")
            driverActionModalPopup.show("clean");
        else if (optionId === "retry" && page.driverTransaction)
            driverActionModalPopup.show(page.driverTransaction.partialState ? "rebuild"
                : (retries[page.driverTransaction.operation] || "rebuild"));
    }

    function setOperationState(source, message, tone, running) {
        page.operationText = message || "";
        page.operationActive = !!running;
        if (!running) {
            page.resultText = message || "";
            page.resultTone = tone || "info";
        }
    }

    function finishOperation(source, success, message) {
        page.setOperationState(source, message, success ? "success" : "error", false);
    }

    function markDriverActionStarted(action) {
        page.requestedDriverAction = action || "";
        page.pendingDriverStateText = "";
        page.resultText = "";
    }

    function markDriverActionFinished(success) {
        if (success && (page.requestedDriverAction === "install" || page.requestedDriverAction === "update")) {
            const version = page.nvidiaUpdater.latestVersion || page.installedVersionLabel;
            page.pendingDriverStateText = version.length > 0
                ? qsTr("Version %1 is ready and starts working after a restart.").arg(version)
                : qsTr("The driver is ready and starts working after a restart.");
        }
        page.requestedDriverAction = "";
    }

    function completeDriverAction(source, success, message) {
        const gpuDriverAction = !page.requestedDriverAction.startsWith("codecs-");
        page.finishOperation(source, success, message);
        // The transaction card already tells how a driver operation ended.
        if (gpuDriverAction && page.transactionVisible)
            page.resultText = "";
        page.markDriverActionFinished(success);
        page.appendLog(source, message);
        page.refreshDriverState();
    }

    function cancelDriverOperation() {
        if (page.nvidiaInstaller.busy)
            page.nvidiaInstaller.cancelOperation();
        if (page.nvidiaUpdater.busy)
            page.nvidiaUpdater.cancelOperation();
        page.operationText = qsTr("Canceling. The current step has to stop safely first…");
        page.appendLog(qsTr("Driver"), page.operationText);
    }

    function refreshDriverState() {
        page.nvidiaDetector.refresh();
        if (page.driverTransaction && page.driverTransaction.reconcileWithSystemAsync)
            page.driverTransaction.reconcileWithSystemAsync();
        if (page.nvidiaHardwareAvailable)
            page.nvidiaUpdater.checkForUpdate();
        if (page.driverCenter)
            page.driverCenter.refreshInventory(true);
    }

    function checkForUpdates() {
        page.resultText = "";
        page.nvidiaDetector.refresh();
        if (page.nvidiaHardwareAvailable)
            page.nvidiaUpdater.checkForUpdate();
        if (page.driverCenter)
            page.driverCenter.checkForUpdates(true);
    }

    function requestSystemRestart() {
        if (!page.systemInfo || !page.systemInfo.requestRestart())
            page.setOperationState(qsTr("System"), qsTr("The computer could not be restarted. Restart it from the system menu."), "error", false);
    }

    function appendLog(source, message) {
        if (!message)
            return;
        const line = "[" + Qt.formatTime(new Date(), "HH:mm:ss") + "] " + source + ": " + message;
        activityLog.text = activityLog.text.length > 0 ? activityLog.text + "\n" + line : line;
        if (activityLog.selectedText.length === 0)
            activityLog.cursorPosition = activityLog.length;
    }

    function checkInitialDriverUpdates() {
        if (page.initialized && page.nvidiaHardwareAvailable && page.nvidiaUpdater.latestVersion.length === 0)
            page.nvidiaUpdater.checkForUpdate();
    }

    onNvidiaHardwareAvailableChanged: page.checkInitialDriverUpdates()

    // The background build ends without telling anyone.
    Timer {
        interval: 10000
        repeat: true
        running: page.visible && page.nvidiaState.key === "building"
        onTriggered: page.nvidiaDetector.refresh()
    }

    Component.onCompleted: {
        page.initialized = true;
        page.nvidiaInstaller.refreshProprietaryAgreement();
        if (page.driverTransaction && page.driverTransaction.reconcileWithSystemAsync)
            page.driverTransaction.reconcileWithSystemAsync();
        page.checkInitialDriverUpdates();
    }

    Connections {
        target: page.driverCenter
        ignoreUnknownSignals: true

        function onRoStoreHandoffFinished(result) {
            page.roStoreHandoffPending = false;
            page.roStoreActionMessage = result.message || "";
        }
    }

    Connections {
        target: page.nvidiaInstaller

        function onProgressMessage(message) {
            page.setOperationState(qsTr("Driver"), message, "info", true);
            page.appendLog(qsTr("Driver"), message);
        }

        function onInstallFinished(success, message) {
            page.completeDriverAction(qsTr("Driver"), success, message);
        }

        function onRemoveFinished(success, message) {
            page.completeDriverAction(qsTr("Driver"), success, message);
        }
    }

    Connections {
        target: page.nvidiaUpdater

        function onProgressMessage(message) {
            // Update checks run on their own; only an update is an operation.
            if (page.requestedDriverAction === "update")
                page.setOperationState(qsTr("Update"), message, "info", true);
            page.appendLog(qsTr("Update"), message);
        }

        function onCheckFinished(success, message) {
            if (!success)
                page.finishOperation(qsTr("Update"), false, message);
            page.appendLog(qsTr("Update"), message);
        }

        function onUpdateFinished(success, message) {
            page.requestedDriverAction = "update";
            page.completeDriverAction(qsTr("Update"), success, message);
        }
    }

    // ─── Shared pieces ──────────────────────────────────────────────────────
    component BodyLabel: Label {
        Layout.fillWidth: true
        color: page.theme.text
        font.pixelSize: Math.round(page.theme.metrics.body * page.uiScale)
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    component MutedLabel: BodyLabel {
        color: page.theme.textMuted
    }

    component SmallButton: Components.ActionButton {
        theme: page.theme
        uiScale: page.uiScale
        compact: true
    }

    component PageDialog: Components.ThemedDialog {
        id: dialog
        property string heading
        default property alias body: dialogBody.data
        property alias buttons: dialogButtons.data

        theme: page.theme
        uiScale: page.uiScale
        anchors.centerIn: parent
        modal: true
        header: null
        footer: null
        width: Math.min(Math.max(0, page.width - 40), Math.round(560 * page.uiScale))
        height: Math.min(Math.max(0, page.height - 40), dialogColumn.implicitHeight + topPadding + bottomPadding)
        padding: Math.round(Style.RoTokens.spaceXl * page.uiScale)
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        contentItem: ScrollView {
            id: dialogScroll
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                id: dialogColumn
                width: dialogScroll.availableWidth
                spacing: Math.round(Style.RoTokens.spaceLg * page.uiScale)

                Label {
                    Layout.fillWidth: true
                    text: dialog.heading
                    color: page.theme.text
                    font.pixelSize: Math.round(page.theme.metrics.sectionTitle * page.uiScale)
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.Heading
                }

                ColumnLayout {
                    id: dialogBody
                    Layout.fillWidth: true
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                }

                RowLayout {
                    id: dialogButtons
                    Layout.fillWidth: true
                    layoutDirection: Qt.RightToLeft
                    spacing: Style.RoTokens.spaceSm
                }
            }
        }
    }

    component NumberedStep: RowLayout {
        id: step
        required property int number
        required property string text
        Layout.fillWidth: true
        spacing: Style.RoTokens.spaceMd

        Label {
            Layout.alignment: Qt.AlignTop
            text: qsTr("%1.").arg(step.number)
            color: page.theme.accentA
            font.pixelSize: Math.round(page.theme.metrics.body * page.uiScale)
            font.weight: Font.DemiBold
        }

        BodyLabel { text: step.text }
    }

    // ─── Page ───────────────────────────────────────────────────────────────
    ScrollView {
        id: pageScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: pageScroll.availableWidth
            spacing: Style.RoTokens.spaceLg

            RowLayout {
                Layout.fillWidth: true
                spacing: Style.RoTokens.spaceMd

                Components.PageHeader {
                    Layout.fillWidth: true
                    theme: page.theme
                    uiScale: page.uiScale
                    title: qsTr("Drivers")
                    subtitle: page.driverCenter && page.driverCenter.lastUpdateCheckDisplay
                        ? qsTr("Last checked for updates: %1").arg(page.driverCenter.lastUpdateCheckDisplay) : ""
                }

                SmallButton {
                    readonly property bool checking: page.nvidiaUpdater.busy || !!(page.driverCenter && page.driverCenter.busy)
                    objectName: "checkUpdatesButton"
                    Layout.alignment: Qt.AlignTop
                    text: checking ? qsTr("Checking…") : qsTr("Check for updates")
                    enabled: !checking && !page.operationRunning
                    onClicked: page.checkForUpdates()
                }
            }

            Components.StatusBanner {
                objectName: "operationResultBanner"
                Layout.fillWidth: true
                theme: page.theme
                tone: page.resultTone
                text: page.resultText
            }

            Components.StatusBanner {
                Layout.fillWidth: true
                theme: page.theme
                tone: "warning"
                text: page.driverCenter && page.driverCenter.updateCheckError
                    ? qsTr("Could not check for updates. Check the internet connection and try again.") : ""
            }

            // A restart the NVIDIA card below does not already ask for.
            Components.StatusBanner {
                Layout.fillWidth: true
                theme: page.theme
                tone: "warning"
                text: !!(page.driverCenter && page.driverCenter.anyRebootRequired)
                      && !["restart", "removed", "secure_boot", "secure_boot_pending", "building", "not_built"].includes(page.nvidiaState.key)
                    ? qsTr("Restart the computer to finish the last system update.") : ""
            }

            // Operation in progress, and how the last one ended.
            Components.SurfaceCard {
                id: driverTransactionCard
                objectName: "driverTransactionCard"
                readonly property var transaction: page.transactionVisible ? page.driverTransaction : null
                readonly property bool running: transaction ? transaction.active : page.operationActive

                Layout.fillWidth: true
                visible: page.transactionVisible || page.operationActive
                theme: page.theme
                uiScale: page.uiScale
                title: transaction ? transaction.operationLabel
                    : page.requestedDriverAction.startsWith("codecs-") ? qsTr("Adding video decoding") : qsTr("Driver")

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Style.RoTokens.spaceSm

                    BusyIndicator {
                        visible: driverTransactionCard.running
                        running: visible
                        Layout.preferredWidth: Math.round(24 * page.uiScale)
                        Layout.preferredHeight: Layout.preferredWidth
                    }

                    BodyLabel {
                        text: driverTransactionCard.transaction ? driverTransactionCard.transaction.stageLabel : page.operationText
                        font.weight: Font.DemiBold
                        color: !driverTransactionCard.transaction ? page.theme.text
                            : driverTransactionCard.transaction.statusTone === "error" ? page.theme.danger
                            : driverTransactionCard.transaction.statusTone === "warning" ? page.theme.warning
                            : driverTransactionCard.transaction.statusTone === "success" ? page.theme.success : page.theme.text
                    }

                    Label {
                        visible: !!driverTransactionCard.transaction && driverTransactionCard.running
                        text: visible ? Status.percent(driverTransactionCard.transaction.progressPercent, 0) : ""
                        color: page.theme.textMuted
                    }
                }

                Components.ThemedProgressBar {
                    Layout.fillWidth: true
                    visible: !!driverTransactionCard.transaction && driverTransactionCard.running
                    theme: page.theme
                    Accessible.name: qsTr("Driver transaction progress")
                    value: driverTransactionCard.transaction ? driverTransactionCard.transaction.progressPercent : 0
                }

                MutedLabel {
                    visible: driverTransactionCard.running
                    text: page.requestedDriverAction === "install" || page.requestedDriverAction === "update" || page.requestedDriverAction === "rebuild"
                        ? qsTr("Building the driver can take several minutes. Do not turn the computer off.")
                        : qsTr("Do not turn the computer off.")
                }

                BodyLabel {
                    visible: text.length > 0
                    text: driverTransactionCard.transaction ? (driverTransactionCard.transaction.errorMessage || "") : ""
                }

                MutedLabel {
                    visible: text.length > 0 && !driverTransactionCard.running
                    text: driverTransactionCard.transaction ? (driverTransactionCard.transaction.rollbackNotice || "") : ""
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: Style.RoTokens.spaceSm

                    SmallButton {
                        visible: driverTransactionCard.running
                        text: qsTr("Cancel")
                        onClicked: page.cancelDriverOperation()
                    }

                    Repeater {
                        model: driverTransactionCard.transaction && !driverTransactionCard.running
                            ? driverTransactionCard.transaction.recoveryOptions : []
                        delegate: SmallButton {
                            required property var modelData
                            text: modelData.label || ""
                            tone: modelData.recommended ? "primary" : "neutral"
                            enabled: !page.operationRunning
                            onClicked: page.triggerRecoveryOption(modelData.id)
                        }
                    }

                    SmallButton {
                        visible: activityLog.length > 0 && !activityButton.checked
                        text: qsTr("Show log")
                        onClicked: activityButton.checked = true
                    }

                    SmallButton {
                        visible: !!driverTransactionCard.transaction && !driverTransactionCard.running
                                 && !driverTransactionCard.transaction.partialState
                        text: qsTr("Dismiss")
                        onClicked: page.driverTransaction.dismissStatus()
                    }
                }
            }

            // One card per graphics card.
            ColumnLayout {
                objectName: "graphicsCards"
                Layout.fillWidth: true
                visible: page.gpuCards.length > 0
                spacing: Style.RoTokens.spaceMd

                Repeater {
                    model: page.gpuCards
                    delegate: Components.GpuDriverCard {
                        id: gpuCard
                        required property var modelData
                        required property int index
                        readonly property bool isNvidia: modelData.vendor === "NVIDIA"
                        readonly property var driverState: isNvidia ? page.nvidiaState : page.describeSystemDriver(modelData)
                        // One driver serves every NVIDIA card, so it is managed once.
                        readonly property bool managesDriver: !isNvidia || index === page.firstNvidiaIndex
                        readonly property bool needsWayland: ["install", "update", "rebuild"].includes(driverState.action)

                        objectName: "gpuDriverCard"
                        Layout.fillWidth: true
                        theme: page.theme
                        uiScale: page.uiScale
                        gpuName: isNvidia && page.gpuCards.filter(gpu => gpu.vendor === "NVIDIA").length === 1 && page.nvidiaDetector.gpuName
                            ? page.nvidiaDetector.gpuName : (modelData.model || modelData.vendor || qsTr("Graphics card"))
                        kind: page.gpuClassLabel(modelData.gpuClass)
                        tone: driverState.tone
                        headline: driverState.headline
                        explanation: driverState.explanation || ""
                        note: isNvidia && needsWayland && page.driverMutationBlockedReason().length > 0
                            ? page.driverMutationBlockedReason() : (driverState.note || "")
                        actionText: managesDriver && !page.offeredActions.includes(driverState.action)
                            ? (driverState.actionText || "") : ""
                        actionEnabled: !page.operationRunning && !(isNvidia && needsWayland && !page.canRunDriverMutation)
                        secondaryText: managesDriver ? (driverState.secondaryText || "") : ""
                        details: page.gpuDetails(modelData, isNvidia)
                        onActionTriggered: page.triggerAction(driverState.action)
                        onSecondaryTriggered: page.triggerAction(driverState.secondary)
                    }
                }
            }

            Components.SurfaceCard {
                objectName: "noGraphicsCard"
                Layout.fillWidth: true
                visible: page.gpuCards.length === 0
                theme: page.theme
                uiScale: page.uiScale
                title: page.driverCenter && page.driverCenter.busy ? qsTr("Looking for graphics cards…") : qsTr("No graphics card was found")

                MutedLabel {
                    visible: !(page.driverCenter && page.driverCenter.busy)
                    text: page.systemInfo && page.systemInfo.virtualMachine
                        ? qsTr("This is a virtual machine, which has no graphics card of its own. No driver is needed.")
                        : qsTr("If this computer has one, update the system, restart, then check again.")
                }
            }

            Components.SurfaceCard {
                objectName: "leftoverNvidiaCard"
                Layout.fillWidth: true
                visible: page.nvidiaDetector.driverPackageInstalled && !page.nvidiaHardwareAvailable && page.gpuCards.length > 0
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("The NVIDIA driver is installed, but there is no NVIDIA card")

                MutedLabel {
                    text: qsTr("If you removed the card, you can remove its driver too. If the card should be there, restart the computer and check that it is seated properly.")
                }
                SmallButton {
                    text: qsTr("Remove NVIDIA driver")
                    enabled: !page.operationRunning
                    onClicked: driverActionModalPopup.show("remove")
                }
            }

            Components.SurfaceCard {
                objectName: "missingPackagesCard"
                Layout.fillWidth: true
                visible: page.missingPackages.length > 0
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Missing graphics packages")

                Repeater {
                    model: page.missingPackages
                    delegate: RowLayout {
                        id: packageRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceMd

                        BodyLabel {
                            text: packageRow.modelData.packageSource
                                ? qsTr("%1 (%2)").arg(packageRow.modelData.packageId)
                                    .arg(page.packageSourceLabel(packageRow.modelData.packageSource))
                                : packageRow.modelData.packageId
                        }
                        SmallButton {
                            visible: page.roStoreBoundary.available === true
                            enabled: !page.roStoreHandoffPending
                            text: qsTr("Open in Ro-Store")
                            Accessible.name: text + " — " + packageRow.modelData.packageId
                            onClicked: page.openInRoStore(packageRow.modelData.packageId)
                        }
                    }
                }

                MutedLabel {
                    visible: text.length > 0
                    text: page.roStoreActionMessage
                }
            }

            Components.SurfaceCard {
                objectName: "driverMaintenanceCard"
                Layout.fillWidth: true
                // Packages of a series this card cannot use are repaired above.
                visible: page.nvidiaDetector.driverPackageInstalled && page.nvidiaHardwareAvailable
                         && !["too_old_installed", "building"].includes(page.nvidiaState.key)
                         && !page.offeredActions.includes("remove")
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("If the NVIDIA driver has problems")

                MutedLabel {
                    text: qsTr("Rebuild the driver if the screen or games stopped working after a system update. Remove it to go back to the open source driver.")
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: Style.RoTokens.spaceSm

                    SmallButton {
                        visible: !["mixed", "wrong_branch"].includes(page.nvidiaState.key)
                                 && page.nvidiaState.action !== "rebuild"
                        text: qsTr("Rebuild driver")
                        enabled: !page.operationRunning && page.canRunDriverMutation
                        onClicked: driverActionModalPopup.show("rebuild")
                    }
                    SmallButton {
                        text: qsTr("Remove driver")
                        enabled: !page.operationRunning
                        onClicked: driverActionModalPopup.show("remove")
                    }
                }
            }

            Components.SurfaceCard {
                id: firmwareCard
                objectName: "driverFirmwareCard"
                Layout.fillWidth: true
                visible: !!page.driverCenter
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Device firmware")
                readonly property var snapshot: page.driverCenter?.firmware ?? ({})
                readonly property var devices: Array.from(snapshot.devices ?? [])

                MutedLabel {
                    text: !firmwareCard.snapshot.capturedAtUtcMs
                        ? qsTr("Firmware is the software inside devices such as the mainboard, SSD and dock. Check whether newer versions exist.")
                        : firmwareCard.snapshot.providerStatus !== "ready" ? Status.firmwareProvider(firmwareCard.snapshot.providerStatus)
                        : firmwareCard.snapshot.updatesAvailableCount > 0
                          ? qsTr("Firmware updates are available for %1 of %2 devices. Install them on the system updates page of Ro-Store.")
                              .arg(firmwareCard.snapshot.updatesAvailableCount).arg(firmwareCard.devices.length)
                          : qsTr("No firmware update was found for the %1 devices checked.").arg(firmwareCard.devices.length)
                }
                BodyLabel {
                    visible: !!firmwareCard.snapshot.anyRebootRequired
                    text: qsTr("A firmware update finishes after a restart.")
                }
                SmallButton {
                    objectName: "refreshDriverFirmware"
                    text: page.driverCenter?.firmwareBusy ? qsTr("Checking…") : qsTr("Check firmware")
                    enabled: !!page.driverCenter && !page.driverCenter.firmwareBusy
                    onClicked: page.driverCenter.refreshFirmware(true)
                }
                Components.DisclosureButton {
                    id: firmwareDetails
                    visible: firmwareCard.devices.length > 0
                    Layout.leftMargin: -leftPadding
                    theme: page.theme
                    uiScale: page.uiScale
                    caption: qsTr("Devices")
                }
                Repeater {
                    model: firmwareDetails.checked ? firmwareCard.devices : []
                    delegate: ColumnLayout {
                        id: firmwareRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 0

                        BodyLabel { text: firmwareRow.modelData.name || firmwareRow.modelData.deviceId }
                        MutedLabel {
                            text: (firmwareRow.modelData.availableVersion
                                    ? qsTr("Version %1, newer version %2").arg(firmwareRow.modelData.currentVersion || "—").arg(firmwareRow.modelData.availableVersion)
                                    : qsTr("Version %1").arg(firmwareRow.modelData.currentVersion || "—"))
                                + (firmwareRow.modelData.availableVersion
                                    ? "\n" + Status.firmwareEligibility(firmwareRow.modelData.updateEligibility) : "")
                        }
                    }
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                visible: page.showAdvancedInfo || activityLog.length > 0
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Technical information")

                Components.DisclosureButton {
                    id: activityButton
                    Layout.leftMargin: -leftPadding
                    theme: page.theme
                    uiScale: page.uiScale
                    caption: qsTr("Operation log")
                }
                MutedLabel {
                    visible: activityButton.checked && activityLog.length === 0
                    text: qsTr("Nothing has been done since ro-Control was opened.")
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(Math.round(240 * page.uiScale), activityLog.implicitHeight)
                    visible: activityButton.checked && activityLog.length > 0
                    clip: true

                    TextArea {
                        id: activityLog
                        readOnly: true
                        selectByMouse: true
                        wrapMode: Text.Wrap
                        textFormat: TextEdit.PlainText
                        color: page.theme.text
                        selectionColor: page.theme.accentA
                        selectedTextColor: page.theme.onAccent
                        font.family: "monospace"
                        font.pixelSize: Math.round(page.theme.metrics.caption * page.uiScale)
                        Accessible.name: qsTr("Operation log")
                        background: Rectangle {
                            radius: Style.RoTokens.radiusSm
                            color: page.theme.cardStrong
                        }
                    }
                }
                SmallButton {
                    visible: activityButton.checked && activityLog.length > 0
                    text: qsTr("Copy")
                    onClicked: {
                        activityLog.selectAll();
                        activityLog.copy();
                        activityLog.deselect();
                    }
                }

                Components.DisclosureButton {
                    id: devicesButton
                    visible: page.showAdvancedInfo && (page.driverCenter?.deviceInventoryCount ?? 0) > 0
                    Layout.leftMargin: -leftPadding
                    theme: page.theme
                    uiScale: page.uiScale
                    caption: qsTr("Drivers of other devices (%1)").arg(page.driverCenter?.deviceInventoryCount ?? 0)
                }
                Repeater {
                    model: devicesButton.visible && devicesButton.checked ? (page.driverCenter?.deviceInventory ?? []) : []
                    delegate: Components.InfoRow {
                        required property var modelData
                        Layout.fillWidth: true
                        theme: page.theme
                        label: modelData.activeDriver || modelData.kernelModule || qsTr("No driver")
                        value: modelData.model || modelData.hardwareId || ""
                    }
                }
            }
        }
    }

    // ─── Dialogs ────────────────────────────────────────────────────────────
    PageDialog {
        id: restartPopup
        objectName: "restartPopup"
        heading: qsTr("Restart the computer?")

        BodyLabel { text: qsTr("Save your work first. Open applications will be closed.") }
        BodyLabel {
            visible: page.nvidiaDetector.secureBootKeyState === "pending_restart"
            text: qsTr("A blue screen opens while the computer starts. Choose Enroll MOK there and type the password you set.")
        }

        buttons: [
            Components.ActionButton {
                theme: page.theme
                uiScale: page.uiScale
                tone: "primary"
                text: qsTr("Restart now")
                onClicked: {
                    restartPopup.close();
                    page.requestSystemRestart();
                }
            },
            Components.ActionButton {
                theme: page.theme
                uiScale: page.uiScale
                text: qsTr("Later")
                onClicked: restartPopup.close()
            },
            Item { Layout.fillWidth: true }
        ]
    }

    PageDialog {
        id: driverActionModalPopup
        objectName: "driverActionModalPopup"
        property string actionKey: ""
        property bool licenseAccepted: false
        readonly property bool licenseRequired: actionKey === "install" && page.nvidiaInstaller.proprietaryAgreementRequired
        readonly property bool removes: actionKey === "remove" || actionKey === "clean"
        readonly property var plan: {
            const version = page.nvidiaUpdater.latestVersion;
            const secureBoot = page.nvidiaDetector.secureBootEnabled && page.nvidiaDetector.secureBootKeyState !== "enrolled"
                ? [qsTr("Secure Boot is on. After this finishes, ro-Control shows how to approve the driver's key.")] : [];
            switch (actionKey) {
            case "install":
                return { title: version ? qsTr("Install NVIDIA driver %1").arg(version) : qsTr("Install NVIDIA driver"),
                         confirm: qsTr("Install"),
                         steps: [qsTr("The driver is downloaded from the RPM Fusion repository."),
                                 qsTr("It is built for this computer's kernel. This can take several minutes."),
                                 qsTr("The new driver starts working after a restart.")].concat(secureBoot) };
            case "update":
                return { title: qsTr("Update NVIDIA driver to %1").arg(version), confirm: qsTr("Update"),
                         steps: [qsTr("The new version is downloaded and built for this computer's kernel. This can take several minutes."),
                                 qsTr("The current driver keeps working until you restart.")].concat(secureBoot) };
            case "rebuild":
                return { title: qsTr("Rebuild the NVIDIA driver"), confirm: qsTr("Rebuild"),
                         steps: [qsTr("The installed driver is built again for this computer's kernel. This can take several minutes."),
                                 qsTr("The rebuilt driver starts working after a restart.")].concat(secureBoot) };
            case "clean":
                return { title: qsTr("Remove the NVIDIA driver and clear downloads"), confirm: qsTr("Remove"),
                         steps: [qsTr("All NVIDIA driver packages and downloaded package files are removed, so you can install again from scratch."),
                                 qsTr("After a restart the card uses nouveau, the open source driver.")] };
            default:
                return { title: qsTr("Remove the NVIDIA driver"), confirm: qsTr("Remove"),
                         steps: [qsTr("All NVIDIA driver packages are removed. Your files and settings are kept."),
                                 page.nvidiaHardwareAvailable
                                     ? qsTr("After a restart the card uses nouveau, the open source driver. Games will be slower.")
                                     : qsTr("Your other graphics card is not affected.")] };
            }
        }

        function show(action) {
            actionKey = action;
            licenseAccepted = false;
            open();
        }

        heading: plan.title

        Repeater {
            model: driverActionModalPopup.plan.steps
            delegate: NumberedStep {
                required property int index
                required property string modelData
                number: index + 1
                text: modelData
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: driverActionModalPopup.licenseRequired
            spacing: Style.RoTokens.spaceSm

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: licenseText.implicitHeight + 2 * Style.RoTokens.spaceMd
                radius: Style.RoTokens.radiusSm
                color: page.theme.cardStrong

                Label {
                    id: licenseText
                    anchors.fill: parent
                    anchors.margins: Style.RoTokens.spaceMd
                    text: page.nvidiaInstaller.proprietaryAgreementText || ""
                    textFormat: Text.PlainText
                    color: page.theme.textMuted
                    font.pixelSize: Math.round(page.theme.metrics.caption * page.uiScale)
                    wrapMode: Text.Wrap
                }
            }

            Components.ThemedCheckBox {
                objectName: "licenseCheckBox"
                Layout.fillWidth: true
                theme: page.theme
                text: qsTr("I accept NVIDIA's license terms")
                checked: driverActionModalPopup.licenseAccepted
                onToggled: driverActionModalPopup.licenseAccepted = checked
            }
        }

        buttons: [
            Components.ActionButton {
                objectName: "confirmDriverAction"
                theme: page.theme
                uiScale: page.uiScale
                tone: driverActionModalPopup.removes ? "danger" : "primary"
                text: driverActionModalPopup.plan.confirm
                enabled: !driverActionModalPopup.licenseRequired || driverActionModalPopup.licenseAccepted
                onClicked: {
                    driverActionModalPopup.close();
                    page.executeDriverAction(driverActionModalPopup.actionKey);
                }
            },
            Components.ActionButton {
                theme: page.theme
                uiScale: page.uiScale
                text: qsTr("Cancel")
                onClicked: driverActionModalPopup.close()
            },
            Item { Layout.fillWidth: true }
        ]
    }

    PageDialog {
        id: mokGuidePopup
        objectName: "mokGuidePopup"
        readonly property string command: page.nvidiaInstaller.secureBootEnrollCommand
            ? page.nvidiaInstaller.secureBootEnrollCommand() : ""
        property bool copied: false

        heading: qsTr("Approve the driver key for Secure Boot")
        onOpened: copied = false
        // The key may have been registered while the guide was open.
        onClosed: page.nvidiaDetector.refresh()

        MutedLabel {
            text: qsTr("Secure Boot only runs drivers signed with a key this computer trusts. You do this once; later driver updates use the same key.")
        }

        NumberedStep {
            number: 1
            text: qsTr("Run this command in a terminal. It asks for your own password, then for a new one-time password. Use only digits: the blue screen in the next step has an English keyboard.")
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: commandText.implicitHeight + 2 * Style.RoTokens.spaceMd
            radius: Style.RoTokens.radiusSm
            color: page.theme.cardStrong

            TextEdit {
                id: commandText
                anchors.fill: parent
                anchors.margins: Style.RoTokens.spaceMd
                readOnly: true
                selectByMouse: true
                text: mokGuidePopup.command
                textFormat: TextEdit.PlainText
                color: page.theme.text
                selectionColor: page.theme.accentA
                selectedTextColor: page.theme.onAccent
                font.family: "monospace"
                font.pixelSize: Math.round(page.theme.metrics.body * page.uiScale)
                wrapMode: TextEdit.WrapAnywhere
                Accessible.name: qsTr("Command")
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: Style.RoTokens.spaceSm

            SmallButton {
                text: qsTr("Open in terminal")
                tone: "primary"
                onClicked: {
                    if (!page.nvidiaInstaller.openSecureBootEnrollTerminal())
                        terminalError.visible = true;
                }
            }
            SmallButton {
                text: mokGuidePopup.copied ? qsTr("Copied") : qsTr("Copy command")
                onClicked: {
                    commandText.selectAll();
                    commandText.copy();
                    commandText.deselect();
                    mokGuidePopup.copied = true;
                }
            }
        }

        BodyLabel {
            id: terminalError
            visible: false
            color: page.theme.warning
            text: qsTr("The terminal could not be opened. Copy the command and run it yourself.")
        }

        NumberedStep {
            number: 2
            text: qsTr("Restart the computer. On the blue screen, press any key within 10 seconds.")
        }
        NumberedStep {
            number: 3
            text: qsTr("Choose Enroll MOK, Continue, then Yes. Type the one-time password and choose Reboot.")
        }

        buttons: [
            Components.ActionButton {
                theme: page.theme
                uiScale: page.uiScale
                text: qsTr("Close")
                onClicked: mokGuidePopup.close()
            },
            Item { Layout.fillWidth: true }
        ]
    }
}
