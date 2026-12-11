import QtQuick
import "../style" as Style
import "../style/StatusText.js" as Status
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

Item {
    id: page
    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }
    required property var nvidiaDetector
    required property var nvidiaInstaller
    required property var nvidiaUpdater
    property var driverCenter: null
    property var ecosystemCenter: null
    property var systemInfo: null

    readonly property var universalGpus: page.driverCenter && page.driverCenter.gpus ? Array.from(page.driverCenter.gpus) : []
    readonly property var driverNotifications: page.driverCenter && page.driverCenter.notifications ? Array.from(page.driverCenter.notifications) : []
    readonly property var roStoreRecommendations: page.driverCenter && page.driverCenter.roStoreRecommendations ? Array.from(page.driverCenter.roStoreRecommendations) : []
    property string roStoreActionMessage: ""
    readonly property var roStoreBoundary: page.driverCenter && page.driverCenter.roStoreBoundary ? page.driverCenter.roStoreBoundary : ({})
    readonly property bool universalRebootRequired: !!(page.driverCenter && page.driverCenter.anyRebootRequired)

    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0

    property string bannerText: qsTr("Ready")
    property string bannerTone: "info"
    property string operationSource: ""
    property string operationPhase: ""
    property string operationDetail: ""
    property bool operationActive: false
    property bool showNvidiaDetails: nvidiaHardwareAvailable || driverInstalledLocally
    property bool suppressPassiveStatus: true
    property bool activityFollowTail: true
    property bool activityExpanded: false
    property string lastOperationText: ""
    property string lastOperationTone: "info"
    property string requestedDriverAction: ""
    property string pendingDriverStateText: ""
    property string pendingDriverStateTone: "info"
    property bool postOperationRefreshPending: false
    readonly property var driverTransaction: page.nvidiaInstaller && page.nvidiaInstaller.transaction ? page.nvidiaInstaller.transaction : null
    readonly property bool transactionVisible: !!(driverTransaction && driverTransaction.hasVisibleStatus)
    readonly property bool transactionRebootRequired: !!(driverTransaction && driverTransaction.rebootRequired)
    readonly property bool backendBusy: page.nvidiaInstaller.busy || page.nvidiaUpdater.busy || !!(driverTransaction && driverTransaction.active)
    readonly property bool operationRunning: page.operationActive || page.backendBusy
    readonly property bool remoteDriverCatalogAvailable: page.nvidiaUpdater.latestVersion.length > 0 || page.nvidiaUpdater.availableVersions.length > 0
    readonly property bool canInstallLatestRemoteDriver: page.nvidiaDetector.gpuFound && remoteDriverCatalogAvailable
    readonly property bool confirmedDriverInstalledLocally: page.nvidiaDetector.driverVersion.length > 0 || page.nvidiaDetector.driverPackageInstalled || page.nvidiaUpdater.currentVersion.length > 0
    readonly property string installedDriverSource: page.nvidiaDetector.installedDriverSource || "none"
    readonly property bool driverInstalledLocally: page.confirmedDriverInstalledLocally || page.pendingDriverStateText.length > 0 || page.installedDriverSource !== "none"
    readonly property bool virtualMachine: page.systemInfo && page.systemInfo.virtualMachine
    readonly property string virtualizationType: page.virtualMachine ? page.systemInfo.virtualizationType : ""
    readonly property bool canManageDriverStack: page.nvidiaDetector.gpuFound || page.driverInstalledLocally
    // Driver installation and module operations only make sense when the
    // physical NVIDIA device (or a passthrough device) is present.
    readonly property bool nvidiaHardwareAvailable: page.nvidiaDetector.gpuFound
    readonly property bool waylandDriverFlowSupported: page.nvidiaDetector.sessionType.toLowerCase() === "wayland"
    readonly property bool canRunDriverMutation: page.nvidiaHardwareAvailable && page.waylandDriverFlowSupported
    readonly property bool closedSourceDriverDetected: page.installedDriverSource === "closed-source" || page.installedDriverSource === "mixed"
    readonly property bool openSourceDriverDetected: page.installedDriverSource === "open-source" || page.installedDriverSource === "mixed"
    readonly property string installedVersionLabel: page.nvidiaDetector.driverVersion.length > 0 ? page.nvidiaDetector.driverVersion : page.nvidiaUpdater.currentVersion
    readonly property bool catalogAvailable: page.nvidiaUpdater.latestVersion.length > 0 || page.nvidiaUpdater.availableVersions.length > 0
    readonly property color driverVersionStatusColor: page.pendingDriverStateText.length > 0
                                                      ? (page.pendingDriverStateTone === "warning"
                                                         ? (theme && theme.warning ? theme.warning : page.softTextColor)
                                                         : (theme && theme.success ? theme.success : page.softTextColor))
                                                      : page.nvidiaUpdater.updateAvailable
                                                      ? (theme && theme.warning ? theme.warning : page.softTextColor)
                                                      : page.softTextColor
    readonly property color bgColor: theme.card
    readonly property color cardColor: theme.cardStrong
    readonly property color borderColor: theme && theme.border ? theme.border : (page.darkMode ? theme.border : theme.textMuted)
    readonly property color textColor: theme.text
    readonly property color softTextColor: theme && theme.textSoft ? theme.textSoft : (theme.textMuted)
    readonly property color infoBg: theme.infoBg
    readonly property color successBg: theme.successBg
    readonly property color warningBg: theme.warningBg
    readonly property color dangerBg: theme.dangerBg
    readonly property color dangerColor: theme.danger
    readonly property color accentColor: theme.accentA

    onOperationRunningChanged: {
        if (operationRunning)
            activityExpanded = true;
    }

    component DriverActionTile: AbstractButton {
        id: tile
        property string title: ""
        property string subtitle: ""
        property color accentColor: theme.success
        property bool activeBadge: false
        property string badgeText: ""
        property string tooltipText: ""
        property string disabledReason: ""
        property bool busy: false

        Layout.fillWidth: true
        implicitHeight: Math.round(60 * page.uiScale)
        hoverEnabled: true

        scale: !enabled ? 1.0 : (down ? 0.98 : (hovered ? 1.012 : 1.0))
        opacity: enabled ? 1.0 : 0.45

        Behavior on scale {
            NumberAnimation { duration: Style.Motion.fastMs; easing.type: Easing.OutQuad }
        }
        Behavior on opacity {
            NumberAnimation { duration: Style.Motion.fastMs }
        }

        ToolTip {
            id: tileTip
            visible: tile.tooltipText.length > 0 && tile.hovered
            text: tile.tooltipText
            delay: 300
            timeout: 6000
            topPadding: Math.round(Style.RoTokens.spaceSm * page.uiScale)
            bottomPadding: Math.round(Style.RoTokens.spaceSm * page.uiScale)
            leftPadding: Math.round(Style.RoTokens.spaceMd * page.uiScale)
            rightPadding: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            contentItem: Label {
                text: tileTip.text
                color: page.textColor
                font.pixelSize: Math.round(11 * page.uiScale)
                font.weight: Font.Medium
                wrapMode: Text.Wrap
            }

            background: Rectangle {
                radius: Style.RoTokens.radiusSm
                color: theme.card
                border.width: 1
                border.color: page.darkMode ? theme.border : theme.textMuted

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.margins: 3
                    width: 3
                    radius: Math.min(width, height) / 2
                    color: tile.accentColor
                }
            }
        }

        background: Rectangle {
            radius: Style.RoTokens.radiusSm
            color: !tile.enabled ? page.cardColor
                   : tile.down ? Qt.darker(page.bgColor, 1.05)
                   : tile.hovered ? (page.darkMode ? Qt.tint(page.bgColor, Qt.rgba(tile.accentColor.r, tile.accentColor.g, tile.accentColor.b, 0.14))
                                                   : Qt.tint(page.bgColor, Qt.rgba(tile.accentColor.r, tile.accentColor.g, tile.accentColor.b, 0.08)))
                   : page.bgColor
            border.width: tile.hovered && tile.enabled ? 1.5 : 1
            border.color: tile.hovered && tile.enabled ? tile.accentColor : page.borderColor

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.margins: Style.RoTokens.spaceSm
                width: 4
                radius: Math.min(width, height) / 2
                color: tile.accentColor
                visible: tile.enabled
                opacity: tile.hovered ? 1.0 : 0.7
            }
        }

        contentItem: ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: Style.RoTokens.spaceLg
            anchors.rightMargin: Style.RoTokens.spaceMd
            anchors.topMargin: Style.RoTokens.spaceSm
            anchors.bottomMargin: Style.RoTokens.spaceSm
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: Style.RoTokens.spaceSm

                Label {
                    Layout.fillWidth: true
                    text: tile.title
                    color: page.textColor
                    font.pixelSize: Math.round(13 * page.uiScale)
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                BusyIndicator {
                    visible: tile.busy
                    running: tile.busy
                    Layout.preferredWidth: Math.round(18 * page.uiScale)
                    Layout.preferredHeight: Math.round(18 * page.uiScale)
                }

                Rectangle {
                    visible: tile.activeBadge && !tile.busy
                    Layout.preferredHeight: Math.round(18 * page.uiScale)
                    Layout.preferredWidth: badgeLabel.implicitWidth + 10
                    radius: Style.RoTokens.radiusXs
                    color: theme.successBg
                    border.width: 1
                    border.color: theme.success

                    Label {
                        id: badgeLabel
                        anchors.centerIn: parent
                        text: tile.badgeText.length > 0 ? tile.badgeText : qsTr("ACTIVE")
                        color: theme.success
                        font.pixelSize: Math.round(11 * page.uiScale)
                        font.weight: Font.Bold
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: !tile.enabled && tile.disabledReason.length > 0
                      ? tile.disabledReason : tile.subtitle
                color: page.softTextColor
                font.pixelSize: Math.round(11 * page.uiScale)
                elide: Text.ElideRight
            }
        }
    }

    component ModernMiniButton: Button {
        id: miniBtn
        property string tone: "neutral"
        property real uiScale: page.uiScale

        implicitHeight: Math.round(32 * uiScale)
        leftPadding: Math.round(Style.RoTokens.spaceMd * uiScale)
        rightPadding: Math.round(Style.RoTokens.spaceMd * uiScale)

        scale: !enabled ? 1.0 : (down ? 0.96 : (hovered ? 1.02 : 1.0))
        Behavior on scale { NumberAnimation { duration: Style.Motion.fastMs } }

        contentItem: Label {
            text: miniBtn.text
            font.pixelSize: Math.round(11 * miniBtn.uiScale)
            font.weight: Font.DemiBold
            color: !miniBtn.enabled ? page.softTextColor
                   : tone === "danger" ? theme.danger
                   : tone === "primary" ? theme.onAccent
                   : tone === "success" ? theme.success
                   : page.textColor
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        background: Rectangle {
            radius: Style.RoTokens.radiusSm
            color: !miniBtn.enabled ? Qt.rgba(0,0,0,0)
                   : tone === "primary" ? (miniBtn.down ? Qt.darker(page.accentColor, 1.1) : (miniBtn.hovered ? Qt.lighter(page.accentColor, 1.1) : page.accentColor))
                   : tone === "danger" ? theme.dangerBg
                   : tone === "success" ? theme.successBg
                   : (miniBtn.down ? Qt.darker(page.bgColor, 1.1) : (miniBtn.hovered ? page.cardColor : page.bgColor))
            border.width: 1
            border.color: !miniBtn.enabled ? page.borderColor
                         : tone === "danger" ? theme.danger
                         : tone === "primary" ? page.accentColor
                         : tone === "success" ? theme.success
                         : page.borderColor
            opacity: miniBtn.enabled ? 1.0 : 0.5
        }
    }

    component ModernDialogButton: Button {
        id: dlgBtn
        property string tone: "neutral"
        property real uiScale: page.uiScale

        Layout.fillWidth: true
        implicitHeight: Math.round(38 * uiScale)

        scale: !enabled ? 1.0 : (down ? 0.97 : (hovered ? 1.015 : 1.0))
        Behavior on scale { NumberAnimation { duration: Style.Motion.fastMs } }

        contentItem: Label {
            text: dlgBtn.text
            font.pixelSize: Math.round(13 * dlgBtn.uiScale)
            font.weight: Font.DemiBold
            color: !dlgBtn.enabled ? page.softTextColor
                   : tone === "primary" ? theme.onAccent
                   : tone === "danger" || tone === "success" ? theme.window
                   : page.textColor
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        background: Rectangle {
            radius: Style.RoTokens.radiusSm
            color: !dlgBtn.enabled ? page.cardColor
                   : tone === "primary" ? (dlgBtn.down ? Qt.darker(page.accentColor, 1.1) : (dlgBtn.hovered ? Qt.lighter(page.accentColor, 1.08) : page.accentColor))
                   : tone === "danger" ? (dlgBtn.down ? theme.danger : (dlgBtn.hovered ? theme.danger : theme.danger))
                   : tone === "success" ? (dlgBtn.down ? theme.success : (dlgBtn.hovered ? theme.success : theme.success))
                   : (dlgBtn.down ? Qt.darker(page.bgColor, 1.08) : (dlgBtn.hovered ? page.cardColor : page.bgColor))
            border.width: 1
            border.color: !dlgBtn.enabled ? page.borderColor
                         : tone === "primary" ? Qt.tint(page.accentColor, Qt.rgba(theme.text.r, theme.text.g, theme.text.b, 0.2000))
                         : tone === "danger" ? Qt.tint(theme.danger, Qt.rgba(theme.text.r, theme.text.g, theme.text.b, 0.2000))
                         : tone === "success" ? Qt.tint(theme.success, Qt.rgba(theme.text.r, theme.text.g, theme.text.b, 0.2000))
                         : page.borderColor
        }
    }

    function classifyOperationPhase(message) {
        const lowered = (message || "").toLowerCase();
        if (lowered.indexOf("update") >= 0 || lowered.indexOf("version") >= 0)
            return qsTr("Update");
        if (lowered.indexOf("install") >= 0 || lowered.indexOf("remove") >= 0)
            return qsTr("Package");
        if (lowered.indexOf("kernel") >= 0 || lowered.indexOf("akmods") >= 0)
            return qsTr("Kernel");
        return qsTr("General");
    }

    function setOperationState(source, message, tone, running) {
        operationSource = source || "";
        operationDetail = message || "";
        operationPhase = classifyOperationPhase(operationDetail);
        bannerText = operationDetail.length > 0 ? operationDetail : qsTr("Ready");
        bannerTone = tone || "info";
        operationActive = !!running;
    }

    function finishOperation(source, success, message) {
        setOperationState(source, message, success ? "success" : "error", false);
    }

    function recordOperationResult(source, success, message) {
        lastOperationTone = success ? "success" : "error";
        lastOperationText = success
                            ? qsTr("%1 completed: %2").arg(source).arg(message)
                            : qsTr("%1 failed: %2").arg(source).arg(message);
    }

    function requestCancelDriverOperation() {
        if (page.nvidiaInstaller.busy)
            page.nvidiaInstaller.cancelOperation();
        if (page.nvidiaUpdater.busy)
            page.nvidiaUpdater.cancelOperation();
        page.setOperationState(qsTr("System"), qsTr("Cancel requested. Waiting for the active command to stop safely..."), "warning", true);
        page.appendLog(qsTr("System"), qsTr("Cancel requested. Waiting for the active command to stop safely..."));
    }

    function requestSystemRestart() {
        if (!page.systemInfo || !page.systemInfo.requestRestart()) {
            page.appendLog(qsTr("System"), qsTr("Restart request failed. Please restart the computer manually."));
            page.setOperationState(qsTr("System"), qsTr("Restart request failed. Please restart the computer manually."), "error", false);
            return;
        }

        page.appendLog(qsTr("System"), qsTr("Restart requested."));
        page.setOperationState(qsTr("System"), qsTr("Restart requested."), "success", false);
    }

    function markDriverActionStarted(action) {
        requestedDriverAction = action || "";
        pendingDriverStateText = "";
        pendingDriverStateTone = "info";
        postOperationRefreshPending = false;
    }

    function markDriverActionFinished(success) {
        if (!success)
            return;

        if (requestedDriverAction === "closed-install" || requestedDriverAction === "closed-update") {
            const version = page.nvidiaUpdater.latestVersion.length > 0 ? page.nvidiaUpdater.latestVersion : page.installedVersionLabel;
            pendingDriverStateText = version.length > 0
                                     ? qsTr("NVIDIA proprietary kernel module prepared: %1. Restart required.").arg(version)
                                     : qsTr("NVIDIA proprietary kernel module prepared. Restart required.");
            pendingDriverStateTone = "success";
        } else if (requestedDriverAction === "open-install") {
            pendingDriverStateText = qsTr("NVIDIA Open Kernel Modules prepared. Restart required.");
            pendingDriverStateTone = "success";
        } else if (requestedDriverAction === "deep-clean") {
            pendingDriverStateText = qsTr("NVIDIA driver cleanup completed. Restart recommended.");
            pendingDriverStateTone = "warning";
        }
    }

    function refreshAfterDriverAction() {
        postOperationRefreshPending = true;
        page.appendLog(qsTr("System"), qsTr("Refreshing driver status shown on this page..."));
        page.nvidiaDetector.refresh();
        if (page.driverTransaction && page.driverTransaction.reconcileWithSystem)
            page.driverTransaction.reconcileWithSystem();
        page.suppressPassiveStatus = true;
        page.nvidiaUpdater.checkForUpdate();
        page.nvidiaInstaller.refreshProprietaryAgreement();
    }

    function triggerRecoveryOption(optionId) {
        if (optionId === "restart") {
            restartPopup.open();
            return;
        }
        if (optionId === "rebuild_kernel_modules") {
            page.openDriverActionInfo("rebuild");
            return;
        }
        if (optionId === "deep_clean") {
            page.openDriverActionInfo("clean");
            return;
        }
        if (optionId === "retry" && page.driverTransaction) {
            const op = page.driverTransaction.operation || "";
            if (page.driverTransaction.partialState) {
                page.openDriverActionInfo("rebuild");
                return;
            }
            if (op === "install_proprietary") {
                page.continueClosedSourceInstall();
            } else if (op === "install_open_source") {
                page.openDriverActionInfo("open");
            } else if (op === "update_driver" || op === "switch_version") {
                page.openDriverActionInfo("update");
            } else if (op === "deep_clean" || op === "remove_driver") {
                page.openDriverActionInfo("clean");
            } else if (op === "rebuild_kernel_modules") {
                page.openDriverActionInfo("rebuild");
            }
        }
    }

    function closedSourceDriverAlreadyCurrent() {
        return page.driverInstalledLocally && page.catalogAvailable && !page.nvidiaUpdater.updateAvailable;
    }

    function openDriverActionInfo(action) {
        if (action === "update") {
            driverActionModalPopup.actionKey = "update";
            driverActionModalPopup.actionTitle = qsTr("Update NVIDIA Driver");
            driverActionModalPopup.actionSubtitle = qsTr("Apply the latest version from configured repositories");
            driverActionModalPopup.actionAccentColor = theme.accentA;
            driverActionModalPopup.actionDescription = qsTr("Updates the installed NVIDIA driver package set, rebuilds its kernel module, and regenerates initramfs.");
            driverActionModalPopup.actionPoints = [
                qsTr("Applies the latest compatible driver package version."),
                qsTr("Rebuilds the active NVIDIA kernel module with akmods."),
                qsTr("A restart is required before the updated kernel module is active.")
            ];
            driverActionModalPopup.actionWarning = page.nvidiaDetector.secureBootEnabled
                    ? qsTr("Secure Boot is enabled. Confirm that a MOK key is enrolled before restarting, or the NVIDIA module may not load.")
                    : qsTr("The display session must be Wayland for this managed update flow.");
            driverActionModalPopup.actionConfirmText = qsTr("Update Driver");
            driverActionModalPopup.actionConfirmTone = "primary";
            driverActionModalPopup.open();
            return;
        }
        if (action === "closed") {
            if (page.openSourceDriverDetected) {
                sourceSwitchBlockedPopup.requestedTarget = "closed";
                sourceSwitchBlockedPopup.open();
                return;
            }
            if (page.closedSourceDriverAlreadyCurrent()) {
                currentDriverPopup.open();
                return;
            }
            driverActionModalPopup.actionKey = "closed";
            driverActionModalPopup.actionTitle = qsTr("NVIDIA Proprietary Kernel Module (akmod-nvidia)");
            driverActionModalPopup.actionSubtitle = qsTr("Official Package • akmod-nvidia & CUDA libraries");
            driverActionModalPopup.actionAccentColor = theme.success;
            driverActionModalPopup.actionDescription = qsTr("Installs NVIDIA's official proprietary binary driver stack. This stack delivers full hardware feature support including DLSS, CUDA acceleration, NVENC hardware encoding, OptiX, and Ray Tracing.");
            driverActionModalPopup.actionPoints = [
                qsTr("Downloads and installs akmod-nvidia, xorg-x11-drv-nvidia, and core libraries."),
                qsTr("Compiles the proprietary kernel module against your active Linux kernel (%1).").arg(page.systemInfo ? page.systemInfo.kernelVersion : "active"),
                qsTr("Configures kernel parameters (nvidia-drm.modeset=1) and updates initramfs.")
            ];
            driverActionModalPopup.actionWarning = page.nvidiaDetector.secureBootEnabled
                    ? qsTr("Secure Boot is enabled. Enroll the akmods MOK key before restarting, or the NVIDIA module may not load.")
                    : qsTr("A system reboot is required after installation to activate the kernel driver.");
            driverActionModalPopup.actionConfirmText = qsTr("Install Proprietary Module");
            driverActionModalPopup.actionConfirmTone = "primary";
            driverActionModalPopup.open();
        } else if (action === "open") {
            if (page.closedSourceDriverDetected) {
                sourceSwitchBlockedPopup.requestedTarget = "open";
                sourceSwitchBlockedPopup.open();
                return;
            }
            driverActionModalPopup.actionKey = "open";
            driverActionModalPopup.actionTitle = qsTr("NVIDIA Open Kernel Modules (akmod-nvidia-open)");
            driverActionModalPopup.actionSubtitle = qsTr("NVIDIA driver with open kernel modules");
            driverActionModalPopup.actionAccentColor = theme.accentA;
            driverActionModalPopup.actionDescription = qsTr("Installs NVIDIA Open Kernel Modules. This is not a full community graphics stack: NVIDIA userspace components remain part of the installation.");
            driverActionModalPopup.actionPoints = [
                qsTr("Hardware Requirement: Turing (RTX 2000 / GTX 1600) or newer GPU architecture."),
                qsTr("Compiles akmod-nvidia-open module directly with standard Linux kernel interfaces."),
                qsTr("Updates bootloader image (dracut initramfs) with NVIDIA Open Kernel Modules.")
            ];
            driverActionModalPopup.actionWarning = page.nvidiaDetector.secureBootEnabled
                    ? qsTr("Secure Boot is enabled. Enroll the akmods MOK key before restarting, or the NVIDIA module may not load.")
                    : qsTr("Older architectures (Pascal/Maxwell/GTX 1000 and earlier) are not supported by the open kernel module.");
            driverActionModalPopup.actionConfirmText = qsTr("Install Open Kernel Modules");
            driverActionModalPopup.actionConfirmTone = "primary";
            driverActionModalPopup.open();
        } else if (action === "clean") {
            driverActionModalPopup.actionKey = "clean";
            driverActionModalPopup.actionTitle = qsTr("Deep Clean & Module Purge");
            driverActionModalPopup.actionSubtitle = qsTr("Remove NVIDIA packages and clear cached metadata");
            driverActionModalPopup.actionAccentColor = theme.warning;
            driverActionModalPopup.actionDescription = qsTr("Removes installed NVIDIA driver packages and clears DNF's cached metadata so a later installation starts from a clean package state.");
            driverActionModalPopup.actionPoints = [
                qsTr("Removes akmod-nvidia, akmod-nvidia-open, NVIDIA Xorg packages, and nvidia-settings."),
                qsTr("Runs 'dnf clean all' to remove cached repository metadata."),
                qsTr("Prepares system for a clean, conflict-free driver installation or stack switch.")
            ];
            driverActionModalPopup.actionWarning = qsTr("Does not delete personal files or desktop settings. Restart is recommended after cleanup.");
            driverActionModalPopup.actionConfirmText = qsTr("Run Deep Clean");
            driverActionModalPopup.actionConfirmTone = "warning";
            driverActionModalPopup.open();
        } else if (action === "rebuild") {
            driverActionModalPopup.actionKey = "rebuild";
            driverActionModalPopup.actionTitle = qsTr("Rebuild Kernel Modules & Initramfs");
            driverActionModalPopup.actionSubtitle = qsTr("Akmods Force Recompilation & Dracut Image Regeneration");
            driverActionModalPopup.actionAccentColor = theme.accentA;
            driverActionModalPopup.actionDescription = qsTr("Forces a complete recompilation of NVIDIA kernel modules against the currently running Linux kernel and updates the early boot ramdisk (initramfs).");
            driverActionModalPopup.actionPoints = [
                qsTr("Executes 'akmods --force' to recompile the driver for kernel: %1.").arg(page.systemInfo ? page.systemInfo.kernelVersion : "Linux"),
                qsTr("Executes 'dracut -f' to package the compiled modules into the bootloader image."),
                qsTr("Repairs NVIDIA module build failures that can follow Linux kernel updates.")
            ];
            driverActionModalPopup.actionWarning = qsTr("This operation may take 30 to 90 seconds depending on system CPU speed.");
            driverActionModalPopup.actionConfirmText = qsTr("Rebuild Modules");
            driverActionModalPopup.actionConfirmTone = "primary";
            driverActionModalPopup.open();
        }
    }

    function executeDriverAction(action) {
        if (action === "closed") {
            page.continueClosedSourceInstall();
        } else if (action === "open") {
            page.markDriverActionStarted("open-install");
            page.setOperationState(qsTr("Installer"), qsTr("Installing NVIDIA Open Kernel Modules..."), "info", true);
            page.nvidiaInstaller.installOpenSource();
        } else if (action === "clean") {
            page.markDriverActionStarted("deep-clean");
            page.setOperationState(qsTr("Installer"), qsTr("Cleaning NVIDIA artifacts..."), "info", true);
            page.nvidiaInstaller.deepClean();
        } else if (action === "rebuild") {
            page.markDriverActionStarted("rebuild-modules");
            page.setOperationState(qsTr("Installer"), qsTr("Rebuilding kernel modules & initramfs..."), "info", true);
            page.nvidiaInstaller.rebuildKernelModules();
        } else if (action === "update") {
            page.markDriverActionStarted("closed-update");
            page.setOperationState(qsTr("Updater"), qsTr("Updating NVIDIA driver..."), "info", true);
            page.nvidiaUpdater.applyUpdate();
        }
    }

    function beginClosedSourceInstall() {
        page.openDriverActionInfo("closed");
    }

    function beginOpenSourceInstall() {
        page.openDriverActionInfo("open");
    }

    function continueClosedSourceInstall() {
        if (page.nvidiaInstaller.proprietaryAgreementRequired) {
            licensePopup.open();
        } else {
            page.markDriverActionStarted("closed-install");
            page.setOperationState(qsTr("Installer"), qsTr("Installing closed-source NVIDIA driver..."), "info", true);
            page.nvidiaInstaller.installProprietary(false);
        }
    }

    function deviceClassLabel(code) {
        switch (code) {
        case "integrated": return qsTr("Integrated");
        case "discrete": return qsTr("Discrete");
        case "virtual": return qsTr("Virtual");
        default: return qsTr("Unknown");
        }
    }

    function driverVersionMainLabel() {
        if (page.pendingDriverStateText.length > 0)
            return page.pendingDriverStateText;
        if (page.installedVersionLabel.length > 0)
            return page.installedVersionLabel;
        if (page.nvidiaUpdater.latestVersion.length > 0)
            return qsTr("Latest available: %1").arg(page.nvidiaUpdater.latestVersion);
        if (page.catalogAvailable)
            return qsTr("Driver catalog loaded");
        return qsTr("Driver scan pending");
    }

    function gpuMainLabel() {
        if (page.nvidiaDetector.gpuFound)
            return page.nvidiaDetector.gpuName;
        if (page.nvidiaDetector.displayAdapterName.length > 0)
            return page.nvidiaDetector.displayAdapterName;
        return qsTr("No NVIDIA GPU");
    }

    function driverVersionStatusLabel() {
        if (!page.canManageDriverStack && page.virtualMachine)
            return qsTr("VM detected. NVIDIA passthrough required.");
        if (!page.canManageDriverStack)
            return qsTr("No NVIDIA GPU or driver.");
        if (page.postOperationRefreshPending)
            return qsTr("Refreshing status...");
        if (page.pendingDriverStateText.length > 0)
            return qsTr("Restart may be required.");
        if (page.installedVersionLabel.length > 0 && page.nvidiaUpdater.latestVersion.length > 0) {
            if (page.nvidiaUpdater.updateAvailable)
                return qsTr("New version available: %1").arg(page.nvidiaUpdater.latestVersion);
            return qsTr("Up to date.");
        }
        if (page.installedVersionLabel.length > 0)
            return qsTr("Installed.");
        if (page.nvidiaUpdater.latestVersion.length > 0)
            return qsTr("Latest: %1").arg(page.nvidiaUpdater.latestVersion);
        if (page.catalogAvailable)
            return qsTr("Catalog loaded.");
        return qsTr("Checking updates...");
    }

    function closedLicenseText() {
        const agreement = page.nvidiaInstaller.proprietaryAgreementText || "";
        if (agreement.length > 0)
            return agreement;
        return qsTr("Closed-source NVIDIA driver installation requires reviewing and accepting the NVIDIA license terms before ro-Control can start the closed-source install workflow.");
    }

    function appendLog(source, message) {
        const prefix = source && source.length > 0 ? source : qsTr("System");
        const nextLine = "[" + Qt.formatTime(new Date(), "HH:mm:ss") + "] " + prefix + ": " + message;
        const shouldFollow = page.activityFollowTail && activityLog.selectedText.length === 0;
        activityLog.text = activityLog.text.length > 0 ? activityLog.text + "\n" + nextLine : nextLine;
        if (shouldFollow)
            activityLog.cursorPosition = activityLog.length;
    }

    function resumeActivityFollow() {
        activityFollowTail = true;
        activityLog.deselect();
        activityLog.cursorPosition = activityLog.length;
        activityLog.forceActiveFocus();
    }

    function refreshDriverState(showProgress) {
        if (showProgress !== false)
            page.setOperationState(qsTr("Updater"), qsTr("Checking official NVIDIA driver sources..."), "info", true);
        page.nvidiaDetector.refresh();
        page.nvidiaInstaller.refreshProprietaryAgreement();
        page.suppressPassiveStatus = true;
        page.nvidiaUpdater.checkForUpdate();
    }

    function driverSourceLabel() {
        if (page.installedDriverSource === "closed-source")
            return qsTr("NVIDIA Proprietary Kernel Module");
        if (page.installedDriverSource === "open-source")
            return qsTr("NVIDIA Open Kernel Modules");
        if (page.installedDriverSource === "mixed")
            return qsTr("Mixed driver state");
        return qsTr("Not detected");
    }

    function secureBootStatusDetail() {
        if (!page.nvidiaDetector.secureBootKnown)
            return qsTr("State unreadable.");
        return page.nvidiaDetector.secureBootEnabled
               ? qsTr("Signing may be required.")
               : qsTr("No signing required.");
    }

    function driverMutationBlockedReason() {
        if (!page.nvidiaHardwareAvailable)
            return qsTr("An NVIDIA GPU or NVIDIA passthrough device is required.");
        if (!page.waylandDriverFlowSupported)
            return qsTr("Managed NVIDIA installation and updates require a Wayland session.");
        return "";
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
                title: qsTr("Drivers")
            }

            Rectangle {
                visible: (page.nvidiaDetector && page.nvidiaDetector.activeDriver.indexOf("Restart Required") !== -1) || page.transactionRebootRequired || page.universalRebootRequired
                Layout.fillWidth: true
                implicitHeight: 44
                radius: Style.RoTokens.radiusSm
                color: page.warningBg
                border.width: 1
                border.color: page.theme.warning

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Style.RoTokens.spaceMd
                    anchors.rightMargin: Style.RoTokens.spaceSm
                    spacing: Style.RoTokens.spaceSm

                    Label {
                        Layout.fillWidth: true
                        text: page.universalRebootRequired && page.driverCenter && page.driverCenter.rebootReason
                              ? qsTr("Restart required — %1").arg(page.driverCenter.rebootReason)
                              : qsTr("Restart required — the prepared NVIDIA driver will be active after reboot.")
                        color: page.textColor
                        verticalAlignment: Text.AlignVCenter
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    ModernMiniButton {
                        text: qsTr("Restart Now")
                        tone: "primary"
                        onClicked: restartPopup.open()
                    }
                }
            }

            // Universal Multi-Vendor GPU Driver Inventory (NVIDIA, AMD, Intel)
            Rectangle {
                id: universalDriverCenterCard
                objectName: "universalDriverCenterCard"
                visible: page.universalGpus.length > 0
                Layout.fillWidth: true
                implicitHeight: universalCol.implicitHeight + Math.round(28 * page.uiScale)
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor

                ColumnLayout {
                    id: universalCol
                    anchors.fill: parent
                    anchors.margins: Math.round(14 * page.uiScale)
                    spacing: Math.round(10 * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Universal Driver Center (%1 GPU)").arg(page.universalGpus.length)
                            color: page.textColor
                            font.pixelSize: Math.round(15 * page.uiScale)
                            font.weight: Font.Bold
                        }

                        ModernMiniButton {
                            objectName: "universalRefreshButton"
                            text: qsTr("Refresh")
                            enabled: !!(page.driverCenter && !page.driverCenter.busy)
                            onClicked: if (page.driverCenter) page.driverCenter.refreshInventory(true)
                        }

                        ModernMiniButton {
                            objectName: "universalCheckUpdatesButton"
                            text: page.driverCenter && page.driverCenter.busy ? qsTr("Checking...") : qsTr("Check Updates")
                            tone: "primary"
                            enabled: !!(page.driverCenter && !page.driverCenter.busy)
                            onClicked: if (page.driverCenter) page.driverCenter.checkForUpdates(false)
                        }
                    }

                    Repeater {
                        model: page.universalGpus
                        delegate: Rectangle {
                            required property var modelData
                            objectName: "universalGpuCard"
                            Layout.fillWidth: true
                            implicitHeight: gpuCardCol.implicitHeight + Math.round(20 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: page.bgColor
                            border.width: 1
                            border.color: page.borderColor

                            ColumnLayout {
                                id: gpuCardCol
                                anchors.fill: parent
                                anchors.margins: Math.round(10 * page.uiScale)
                                spacing: Math.round(6 * page.uiScale)

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Style.RoTokens.spaceSm

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("%1 • %2 (%3)")
                                            .arg(modelData.vendor || qsTr("Unknown"))
                                            .arg(modelData.model || qsTr("GPU"))
                                            .arg(page.deviceClassLabel(modelData.gpuClass))
                                        color: page.textColor
                                        font.pixelSize: Math.round(13 * page.uiScale)
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.WordWrap
                                    }

                                    Label {
                                        text: modelData.providerStatus === "ready" ? qsTr("Provider available")
                                            : Status.integration(modelData.providerStatus)
                                        color: modelData.providerStatus === "ready" ? theme.success
                                             : modelData.providerStatus === "degraded" ? theme.warning
                                             : page.softTextColor
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.Bold
                                    }
                                }

                                Components.InfoRow {
                                    Layout.fillWidth: true
                                    theme: page.theme
                                    label: qsTr("Current driver version")
                                    value: modelData.driverVersionVerified && modelData.driverVersion
                                        ? modelData.driverVersion : qsTr("Unverified")
                                }

                                Components.InfoRow {
                                    Layout.fillWidth: true
                                    theme: page.theme
                                    label: qsTr("Updates")
                                    value: modelData.updateStatus === "update_available" ? qsTr("Package update available")
                                        : modelData.updateStatus === "up_to_date" ? qsTr("Up to date") : qsTr("Unverified")
                                }

                                Components.InfoRow {
                                    Layout.fillWidth: true
                                    theme: page.theme
                                    label: qsTr("Compatibility")
                                    value: qsTr("Kernel: %1 · Distribution: %2")
                                        .arg(Status.integration(modelData.kernelCompatibility))
                                        .arg(Status.integration(modelData.distroCompatibility))
                                }

                                Components.DisclosureButton {
                                    id: driverEvidence
                                    theme: page.theme
                                    caption: qsTr("Technical evidence")
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    visible: driverEvidence.checked
                                    text: qsTr("Hardware ID: %1  •  Kernel driver: %2 (%3)  •  Driver: %4  •  Stack: %5")
                                        .arg(modelData.hardwareId || qsTr("Unavailable"))
                                        .arg(modelData.kernelDriver || qsTr("None"))
                                        .arg(modelData.kernelModuleLoaded ? qsTr("loaded") : qsTr("not loaded"))
                                        .arg(modelData.driverVersion || qsTr("Unverified"))
                                        .arg(modelData.graphicsStackVersion || qsTr("Unverified"))
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    visible: driverEvidence.checked
                                    text: qsTr("Firmware: %1%2  •  Compatibility: kernel %3 / distro %4  •  Updates: %5")
                                        .arg(modelData.firmwareStatus || qsTr("unknown"))
                                        .arg(modelData.firmwareDetails ? (" (" + modelData.firmwareDetails + ")") : "")
                                        .arg(modelData.kernelCompatibility || qsTr("unknown"))
                                        .arg(modelData.distroCompatibility || qsTr("unknown"))
                                        .arg(modelData.updateStatus === "update_available" ? qsTr("Package update available")
                                            : modelData.updateStatus === "up_to_date" ? qsTr("Up to date")
                                            : qsTr("Unverified"))
                                }

                                Label {
                                    visible: driverEvidence.checked
                                    Layout.fillWidth: true
                                    color: page.softTextColor
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                    text: qsTr("Module signature: %1 · Next kernel preflight: %2 · Physical verification: %3")
                                        .arg(modelData.runningModuleEvidence?.signatureState || qsTr("Unverified"))
                                        .arg(modelData.pendingKernelPreflight || qsTr("Unverified"))
                                        .arg(modelData.stateAssessment?.physicalVerificationState || qsTr("Unverified"))
                                }

                                Label {
                                    visible: Array.from(modelData.missingComponents || []).length > 0
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: theme.warning
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    font.weight: Font.Medium
                                    text: qsTr("Missing components: %1")
                                        .arg(Array.from(modelData.missingComponents || []).join(", "))
                                }

                                Label {
                                    visible: driverEvidence.checked && Array.from(modelData.compatibilityReasons || []).length > 0
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    text: qsTr("Compatibility notes: %1")
                                        .arg(Array.from(modelData.compatibilityReasons || []).join(" "))
                                }

                                Label {
                                    visible: driverEvidence.checked && Array.from(modelData.notes || []).length > 0
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    text: Array.from(modelData.notes || []).join(" ")
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: Style.RoTokens.spaceXs

                                    Repeater {
                                        model: Array.from(modelData.supportedActions || [])
                                        delegate: Rectangle {
                                            required property var modelData
                                            implicitHeight: actionRow.implicitHeight + 8
                                            implicitWidth: Math.min(gpuCardCol.width, actionRow.implicitWidth + 14)
                                            radius: Style.RoTokens.radiusXs
                                            color: modelData.supported ? page.infoBg : page.cardColor
                                            border.width: 1
                                            border.color: modelData.supported ? page.accentColor : page.borderColor
                                            opacity: modelData.supported ? 1.0 : 0.72

                                            RowLayout {
                                                id: actionRow
                                                anchors.centerIn: parent
                                                spacing: 4

                                                Label {
                                                    readonly property string actionName: modelData.id === "drivers.check_updates"
                                                        ? qsTr("Check package updates") : modelData.label
                                                    text: modelData.supported
                                                          ? actionName
                                                          : qsTr("%1 (Unsupported: %2)")
                                                                .arg(actionName)
                                                                .arg(modelData.unsupportedReason || qsTr("Not available"))
                                                    color: modelData.supported ? page.textColor : page.softTextColor
                                                    font.pixelSize: Math.round(10 * page.uiScale)
                                                    font.weight: modelData.supported ? Font.DemiBold : Font.Normal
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

            // Driver Updates & RO Store Readiness Card
            Rectangle {
                id: driverUpdatesAndRoStoreCard
                objectName: "driverUpdatesAndRoStoreCard"
                visible: !!page.driverCenter && (page.driverNotifications.length > 0 || page.roStoreRecommendations.length > 0 || !!page.roStoreBoundary.reason || (page.driverCenter.updateCheckState && page.driverCenter.updateCheckState !== "idle"))
                Layout.fillWidth: true
                implicitHeight: updatesCol.implicitHeight + Math.round(24 * page.uiScale)
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor

                ColumnLayout {
                    id: updatesCol
                    anchors.fill: parent
                    anchors.margins: Math.round(14 * page.uiScale)
                    spacing: Math.round(8 * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Driver Updates & Package Guidance")
                            color: page.textColor
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.Bold
                        }
                        Label {
                            visible: !!(page.driverCenter && page.driverCenter.lastUpdateCheckDisplay)
                            text: qsTr("Checked: %1 (%2)")
                                .arg(page.driverCenter ? page.driverCenter.lastUpdateCheckDisplay : "")
                                .arg(page.driverCenter ? page.driverCenter.updateCheckSource : "")
                            color: page.softTextColor
                            font.pixelSize: Math.round(11 * page.uiScale)
                        }
                    }

                    Label {
                        visible: !!(page.driverCenter && page.driverCenter.updateCheckError)
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: theme.warning
                        font.pixelSize: Math.round(11 * page.uiScale)
                        text: page.driverCenter ? page.driverCenter.updateCheckError : ""
                    }

                    Repeater {
                        model: page.driverNotifications
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: modelData.status === "missing_package" ? theme.warning : page.textColor
                            font.pixelSize: Math.round(12 * page.uiScale)
                            text: qsTr("• %1 — %2").arg(modelData.summary || "").arg(modelData.guidance || "")
                        }
                    }

                    Repeater {
                        model: page.roStoreRecommendations.filter(rec => {
                            return page.roStoreRecommendations.findIndex(item => item.packageId === rec.packageId)
                                === page.roStoreRecommendations.indexOf(rec);
                        })
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: page.textColor
                                textFormat: Text.PlainText
                                text: qsTr("%1 · %2 · %3")
                                    .arg(modelData.packageId || qsTr("Unknown package"))
                                    .arg(modelData.packageSource || qsTr("Unknown source"))
                                    .arg(modelData.canOpenPackage ? qsTr("Repository match") : qsTr("Package availability unverified"))
                            }

                            Components.ActionButton {
                                theme: page.theme
                                uiScale: page.uiScale
                                compact: true
                                Layout.maximumWidth: parent.width * 0.48
                                visible: !!(page.driverCenter && page.driverCenter.requestRoStorePackageHandoff)
                                enabled: page.roStoreBoundary.available === true
                                text: page.roStoreBoundary.contractVerified && modelData.canOpenPackage
                                      && page.roStoreBoundary.status === "package_handoff_supported"
                                      ? qsTr("View in Ro-Store") : qsTr("Open Ro-Store")
                                Accessible.name: text + " — " + modelData.packageId
                                onClicked: {
                                    const result = page.driverCenter.requestRoStorePackageHandoff(modelData.packageId, true);
                                    page.roStoreActionMessage = result.message || "";
                                }
                            }
                        }
                    }

                    Label {
                        visible: page.roStoreActionMessage.length > 0
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.textColor
                        textFormat: Text.PlainText
                        text: page.roStoreActionMessage
                    }

                    Components.DisclosureButton {
                        id: platformDetails
                        theme: page.theme
                        caption: qsTr("Kernel and repository details")
                    }

                    Label {
                        objectName: "driverKernelCompatibilitySummary"
                        visible: platformDetails.checked && !!page.ecosystemCenter && !!(page.ecosystemCenter.kernelInfo && page.ecosystemCenter.kernelInfo.runningKernel)
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.ecosystemCenter && page.ecosystemCenter.rebootRequired ? (theme && theme.warning ? theme.warning : page.softTextColor) : page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                        text: {
                            const ki = (page.ecosystemCenter && page.ecosystemCenter.kernelInfo) || {};
                            const develText = ki.kernelDevelVerified
                                              ? (ki.kernelDevelPresent ? qsTr("Present") : qsTr("Missing"))
                                              : qsTr("Unverified");
                            const rebootNote = (page.ecosystemCenter && page.ecosystemCenter.rebootRequired)
                                               ? (" • " + qsTr("Reboot required for pending kernel %1").arg(ki.latestInstalledKernel || ""))
                                               : "";
                            return qsTr("Kernel: %1 (%2) • RO-Kernel: %3 • kernel-devel: %4 • Secure Boot: %5%6")
                                .arg(ki.runningKernel || qsTr("unknown"))
                                .arg(ki.kernelProvider || qsTr("unknown"))
                                .arg(ki.roKernelStatus || qsTr("unknown"))
                                .arg(develText)
                                .arg(Status.secureBoot(ki.secureBootState))
                                .arg(rebootNote);
                        }
                    }

                    Label {
                        visible: !!(page.roStoreBoundary && page.roStoreBoundary.reason)
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                        text: qsTr("RO Store handoff (%1): %2")
                            .arg(Status.integration(page.roStoreBoundary.status ?? "unknown"))
                            .arg(page.roStoreBoundary.reason || "")
                    }
                    Repeater {
                        model: platformDetails.checked ? (page.driverCenter?.repositories ?? []) : []
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: page.softTextColor
                            text: qsTr("%1 · local configuration: %2, %3 · package GPG: %4 · metadata GPG: %5 · freshness: %6")
                                .arg(modelData.id).arg(modelData.configurationStatus).arg(modelData.enabled)
                                .arg(modelData.packageGpgCheck).arg(modelData.repositoryGpgCheck)
                                .arg(modelData.metadataFreshness)
                        }
                    }
                }
            }

            Rectangle {
                id: driverTransactionCard
                objectName: "driverTransactionCard"
                visible: page.transactionVisible
                Layout.fillWidth: true
                implicitHeight: txCol.implicitHeight + Math.round(24 * page.uiScale)
                radius: Style.RoTokens.radiusMd
                color: page.cardColor
                border.width: 1
                border.color: !page.driverTransaction ? page.borderColor
                              : page.driverTransaction.statusTone === "error" ? theme.danger
                              : page.driverTransaction.statusTone === "warning" ? theme.warning
                              : page.driverTransaction.statusTone === "success" ? theme.success
                              : page.accentColor

                ColumnLayout {
                    id: txCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            Layout.fillWidth: true
                            text: page.driverTransaction ? page.driverTransaction.operationLabel : ""
                            color: page.textColor
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }

                        Rectangle {
                            implicitHeight: Math.round(22 * page.uiScale)
                            implicitWidth: txStageLabel.implicitWidth + Math.round(14 * page.uiScale)
                            radius: Style.RoTokens.radiusXs
                            color: !page.driverTransaction ? page.infoBg
                                   : page.driverTransaction.statusTone === "error" ? page.dangerBg
                                   : page.driverTransaction.statusTone === "warning" ? page.warningBg
                                   : page.driverTransaction.statusTone === "success" ? page.successBg
                                   : page.infoBg
                            border.width: 1
                            border.color: driverTransactionCard.border.color

                            Label {
                                id: txStageLabel
                                anchors.centerIn: parent
                                text: page.driverTransaction ? page.driverTransaction.stageLabel : ""
                                color: page.textColor
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.Bold
                            }
                        }

                        Label {
                            visible: !!(page.driverTransaction && page.driverTransaction.active)
                            text: page.driverTransaction ? Status.percent(page.driverTransaction.progressPercent, 0) : ""
                            color: page.softTextColor
                            font.pixelSize: Math.round(11 * page.uiScale)
                            font.weight: Font.DemiBold
                        }
                    }

                    Components.ThemedProgressBar {
                        Layout.fillWidth: true
                        theme: page.theme
                        Accessible.name: qsTr("Driver transaction progress")
                        from: 0
                        to: 100
                        value: page.driverTransaction ? page.driverTransaction.progressPercent : 0
                        visible: !!(page.driverTransaction && (page.driverTransaction.active || page.driverTransaction.progressPercent > 0))
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !!(page.driverTransaction && page.driverTransaction.completedStages && page.driverTransaction.completedStages.length > 0)
                        text: page.driverTransaction ? qsTr("Completed stages: %1").arg(page.driverTransaction.completedStages.join(" → ")) : ""
                        color: page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !!(page.driverTransaction && page.driverTransaction.failedStageLabel && page.driverTransaction.failedStageLabel.length > 0)
                        text: page.driverTransaction ? qsTr("Failed stage: %1").arg(page.driverTransaction.failedStageLabel) : ""
                        color: theme.danger
                        font.pixelSize: Math.round(12 * page.uiScale)
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !!(page.driverTransaction && page.driverTransaction.errorMessage && page.driverTransaction.errorMessage.length > 0)
                        text: page.driverTransaction ? page.driverTransaction.errorMessage : ""
                        color: page.textColor
                        font.pixelSize: Math.round(12 * page.uiScale)
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !!(page.driverTransaction && page.driverTransaction.systemStateSummary && page.driverTransaction.systemStateSummary.length > 0)
                        text: page.driverTransaction ? qsTr("System state: %1").arg(page.driverTransaction.systemStateSummary) : ""
                        color: page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !!(page.driverTransaction && page.driverTransaction.rollbackNotice && page.driverTransaction.rollbackNotice.length > 0)
                        text: page.driverTransaction ? page.driverTransaction.rollbackNotice : ""
                        color: theme.warning
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.Wrap
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!(page.driverTransaction && !page.driverTransaction.active && ((page.driverTransaction.recoveryOptions && page.driverTransaction.recoveryOptions.length > 0) || page.driverTransaction.hasVisibleStatus))
                        spacing: Style.RoTokens.spaceSm

                        Repeater {
                            model: page.driverTransaction && page.driverTransaction.recoveryOptions ? page.driverTransaction.recoveryOptions : []
                            delegate: ModernMiniButton {
                                required property var modelData
                                text: modelData.label || ""
                                tone: modelData.recommended ? "primary" : (modelData.id === "deep_clean" ? "danger" : "neutral")
                                enabled: !page.operationRunning
                                onClicked: page.triggerRecoveryOption(modelData.id)
                            }
                        }

                        Item { Layout.fillWidth: true }

                        ModernMiniButton {
                            text: qsTr("Dismiss")
                            tone: "neutral"
                            visible: !!(page.driverTransaction && !page.driverTransaction.active && !page.driverTransaction.partialState)
                            onClicked: {
                                if (page.driverTransaction && page.driverTransaction.dismissStatus)
                                    page.driverTransaction.dismissStatus();
                            }
                        }
                    }
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                visible: !!page.driverCenter
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Driver evidence")
                Components.DisclosureButton {
                    id: driverEvidence
                    Layout.fillWidth: true
                    theme: page.theme
                    caption: qsTr("Linux device inventory (%1)").arg(page.driverCenter?.deviceInventoryCount ?? 0)
                }
                Repeater {
                    model: driverEvidence.checked ? (page.driverCenter?.deviceInventory ?? []) : []
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true
                        color: page.softTextColor
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: qsTr("%1 (%2) · Driver: %3 · Module: %4 · Version: %5")
                            .arg(modelData.model || modelData.hardwareId)
                            .arg(modelData.hardwareClass)
                            .arg(modelData.activeDriver || qsTr("Unverified"))
                            .arg(modelData.kernelModule || qsTr("Unverified"))
                            .arg(modelData.driverVersion || qsTr("Unverified"))
                    }
                }
                Components.DisclosureButton {
                    id: driverPlans
                    Layout.fillWidth: true
                    theme: page.theme
                    caption: qsTr("Package plans and history")
                }
                Repeater {
                    model: driverPlans.checked ? (page.driverCenter?.actionPlans ?? []) : []
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true
                        color: page.softTextColor
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: qsTr("%1 · Target: %2 · Source: %3 · Preflight: %4")
                            .arg(modelData.targetPackage)
                            .arg(modelData.targetVersion || qsTr("Unverified"))
                            .arg(modelData.repositoryId || qsTr("Unverified"))
                            .arg(modelData.preflightStatus)
                            + [modelData.kernelRequirement, modelData.secureBootRequirement,
                               ...Array.from(modelData.preflightNotes || []),
                               ...Array.from(modelData.postVerificationRequirements || []),
                               modelData.rollbackLimitations].filter(Boolean)
                               .map(note => "\n" + note).join("")
                    }
                }
                Repeater {
                    model: driverPlans.checked ? (page.driverCenter?.transactionHistory ?? []) : []
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true
                        color: page.softTextColor
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: qsTr("%1 · %2 · %3").arg(modelData.target).arg(modelData.status).arg(modelData.summary)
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
                Label {
                    Layout.fillWidth: true
                    color: page.softTextColor
                    wrapMode: Text.Wrap
                    text: !firmwareCard.snapshot.capturedAtUtcMs ? qsTr("Firmware inventory has not been checked.")
                        : firmwareCard.snapshot.providerStatus === "ready"
                          ? qsTr("fwupd: %1 · Devices: %2 · Update candidates: %3")
                              .arg(qsTr("Available"))
                              .arg(firmwareCard.snapshot.devices.length)
                              .arg(firmwareCard.snapshot.updatesAvailableCount)
                          : qsTr("fwupd: %1").arg(Status.integration(
                                firmwareCard.snapshot.providerStatus === "bus_unavailable"
                                ? "unavailable" : firmwareCard.snapshot.providerStatus))
                }
                Components.ActionButton {
                    objectName: "refreshDriverFirmware"
                    theme: page.theme
                    compact: true
                    text: page.driverCenter?.firmwareBusy ? qsTr("Checking...") : qsTr("Check firmware")
                    enabled: !!page.driverCenter && !page.driverCenter.firmwareBusy
                    onClicked: page.driverCenter.refreshFirmware(true)
                }
                Label {
                    Layout.fillWidth: true
                    visible: firmwareDetails.checked && text.length > 0
                    color: page.softTextColor
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    text: firmwareCard.snapshot.errorMessage ?? ""
                }
                Label {
                    Layout.fillWidth: true
                    visible: !!firmwareCard.snapshot.anyRebootRequired
                    color: page.softTextColor
                    wrapMode: Text.Wrap
                    text: qsTr("A staged firmware update requires a restart.")
                }
                Components.DisclosureButton {
                    id: firmwareDetails
                    Layout.fillWidth: true
                    visible: (firmwareCard.snapshot.devices?.length ?? 0) > 0 || !!firmwareCard.snapshot.errorMessage
                    theme: page.theme
                    caption: qsTr("Firmware details")
                }
                Repeater {
                    model: firmwareDetails.checked ? (firmwareCard.snapshot.devices ?? []) : []
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true
                        color: page.softTextColor
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: qsTr("%1 · Current: %2 · Candidate: %3 · Source: %4")
                            .arg(modelData.name || modelData.deviceId)
                            .arg(modelData.currentVersion || qsTr("Unverified"))
                            .arg(modelData.availableVersion || qsTr("Unverified"))
                            .arg(modelData.updateSource || qsTr("Unverified"))
                            + "\n" + qsTr("Eligibility: %1 · AC power: %2 · Battery: %3 · Restart: %4")
                                .arg(modelData.updateEligibility)
                                .arg(modelData.acPowerState)
                                .arg(modelData.batteryRequirementState)
                                .arg(modelData.shutdownRequired ? qsTr("Shutdown required")
                                    : modelData.rebootRequired ? qsTr("Restart required") : qsTr("Unverified"))
                    }
                }
            }

            Components.SurfaceCard {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                visible: !page.nvidiaHardwareAvailable && page.universalGpus.length === 0
                title: qsTr("Graphics devices")
                Components.EmptyState {
                    Layout.fillWidth: true
                    theme: page.theme
                    text: page.driverCenter?.busy ? qsTr("Detecting graphics devices…")
                        : qsTr("No graphics driver provider has reported a device.")
                }
                Components.ActionButton {
                    theme: page.theme
                    compact: true
                    text: qsTr("Refresh")
                    enabled: !!page.driverCenter && !page.driverCenter.busy
                    onClicked: page.driverCenter.refreshInventory(true)
                }
            }

            Components.DisclosureButton {
                id: nvidiaDetails
                Layout.fillWidth: true
                theme: page.theme
                caption: qsTr("NVIDIA driver diagnostics")
                visible: !page.nvidiaHardwareAvailable && !page.driverInstalledLocally
            }

            GridLayout {
                Layout.fillWidth: true
                visible: page.showNvidiaDetails || nvidiaDetails.checked
                columns: width > 900 ? (page.nvidiaDetector.gpuFound ? 3 : 2) : 1
                columnSpacing: 10
                rowSpacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Math.max(Math.round(132 * page.uiScale), gpuInfoColumn.implicitHeight + Math.round(28 * page.uiScale))
                    radius: Style.RoTokens.radiusMd
                    color: page.cardColor
                    border.width: 1
                    border.color: page.borderColor

                    Column {
                        id: gpuInfoColumn
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label { text: qsTr("GPU"); color: page.softTextColor; font.weight: Font.DemiBold; font.pixelSize: Math.round(13 * page.uiScale) }
                        Label {
                            width: parent.width
                            text: page.gpuMainLabel()
                            color: page.textColor
                            font.pixelSize: Math.round(20 * page.uiScale)
                            font.weight: Font.Bold
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Label {
                            width: parent.width
                            visible: !page.nvidiaDetector.gpuFound
                            text: page.virtualMachine ? qsTr("VM display. Use NVIDIA passthrough.")
                                                      : qsTr("NVIDIA hardware required.")
                            color: page.softTextColor
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                        }
                    }
                }

                Rectangle {
                    visible: page.nvidiaDetector.gpuFound
                    Layout.fillWidth: true
                    implicitHeight: Math.round(132 * page.uiScale)
                    radius: Style.RoTokens.radiusMd
                    color: page.cardColor
                    border.width: 1
                    border.color: page.borderColor

                    Column {
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        RowLayout {
                            width: parent.width
                            spacing: Style.RoTokens.spaceSm

                            Label {
                                text: qsTr("Driver")
                                color: page.softTextColor
                                font.weight: Font.DemiBold
                                font.pixelSize: Math.round(13 * page.uiScale)
                            }

                            Item { Layout.fillWidth: true }

                            Rectangle {
                                visible: page.nvidiaUpdater.updateAvailable
                                implicitHeight: Math.round(22 * page.uiScale)
                                implicitWidth: updateBadgeText.implicitWidth + Math.round(14 * page.uiScale)
                                radius: Style.RoTokens.radiusXs
                                color: theme.warningBg
                                border.width: 1
                                border.color: theme.warning

                                Label {
                                    id: updateBadgeText
                                    anchors.centerIn: parent
                                    text: qsTr("UPDATE AVAILABLE")
                                    color: theme.warning
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        Label {
                            text: page.driverVersionMainLabel()
                            color: page.textColor
                            font.pixelSize: Math.round(20 * page.uiScale)
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                            width: parent.width
                        }
                        Label {
                            width: parent.width
                            text: page.driverVersionStatusLabel()
                            color: page.driverVersionStatusColor
                            font.pixelSize: Math.round(12 * page.uiScale)
                            font.weight: Font.Medium
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Math.max(Math.round(132 * page.uiScale), secureBootCol.implicitHeight + Math.round(28 * page.uiScale))
                    radius: Style.RoTokens.radiusMd
                    color: page.cardColor
                    border.width: 1
                    border.color: page.borderColor

                    Column {
                        id: secureBootCol
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        RowLayout {
                            width: parent.width
                            spacing: Style.RoTokens.spaceSm

                            Label {
                                text: qsTr("Secure Boot")
                                color: page.softTextColor
                                font.weight: Font.DemiBold
                                font.pixelSize: Math.round(13 * page.uiScale)
                            }

                            Item { Layout.fillWidth: true }

                            Rectangle {
                                visible: page.nvidiaDetector.secureBootEnabled
                                implicitHeight: Math.round(22 * page.uiScale)
                                implicitWidth: mokBadgeLayout.implicitWidth + Math.round(14 * page.uiScale)
                                radius: Style.RoTokens.radiusXs
                                color: mokBadgeMouse.hovered
                                       ? (theme.accentC)
                                       : (theme.accentC)
                                border.width: 1
                                border.color: mokBadgeMouse.hovered
                                              ? (theme.accentA)
                                              : (theme.accentA)

                                MouseArea {
                                    id: mokBadgeMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: mokGuidePopup.open()
                                }

                                RowLayout {
                                    id: mokBadgeLayout
                                    anchors.centerIn: parent
                                    spacing: Style.RoTokens.spaceXs

                                    Label {
                                        id: mokBadgeText
                                        text: qsTr("MOK GUIDE ↗")
                                        color: theme.accentA
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.Bold
                                    }
                                }
                            }
                        }

                        Label {
                            text: page.nvidiaDetector.secureBootKnown
                                  ? (page.nvidiaDetector.secureBootEnabled ? qsTr("Enabled")
                                                                           : qsTr("Disabled"))
                                  : qsTr("Unknown")
                            color: page.textColor
                            font.weight: Font.Bold
                            font.pixelSize: Math.round(20 * page.uiScale)
                        }

                        Label {
                            width: parent.width
                            text: page.nvidiaDetector.secureBootEnabled
                                  ? qsTr("UEFI Secure Boot is active.\nThird-party akmod modules require MOK signing.")
                                  : page.secureBootStatusDetail()
                            color: page.softTextColor
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignLeft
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
                visible: page.showNvidiaDetails || nvidiaDetails.checked
                implicitHeight: actionLayout.implicitHeight + 24

                ColumnLayout {
                    id: actionLayout
                    anchors.fill: parent
                    anchors.margins: Style.RoTokens.spaceMd
                    spacing: Style.RoTokens.spaceMd

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Driver Stack")
                            color: page.textColor
                            font.pixelSize: Math.round(18 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Components.RefreshToolButton {
                            id: refreshButton
                            enabled: page.canManageDriverStack && !page.nvidiaUpdater.busy && !page.nvidiaInstaller.busy
                            busy: page.nvidiaUpdater.busy
                            theme: page.theme
                            darkMode: page.darkMode
                            uiScale: page.uiScale
                            tooltip: qsTr("Rescan and check updates")
                            onClicked: page.refreshDriverState(true)
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: page.nvidiaHardwareAvailable
                              ? qsTr("Manage proprietary NVIDIA modules and NVIDIA Open Kernel Modules. Switching modules requires Deep Clean first.")
                              : qsTr("NVIDIA driver controls are disabled because no NVIDIA GPU is detected. CPU, memory, and non-NVIDIA hardware monitoring remain available.")
                        color: page.softTextColor
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        visible: page.nvidiaHardwareAvailable && !page.waylandDriverFlowSupported
                        Layout.fillWidth: true
                        radius: Style.RoTokens.radiusSm
                        color: page.warningBg
                        border.width: 1
                        border.color: page.theme && page.theme.warning ? page.theme.warning : page.borderColor
                        implicitHeight: sessionWarning.implicitHeight + Math.round(16 * page.uiScale)

                        Label {
                            id: sessionWarning
                            anchors.fill: parent
                            anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                            text: qsTr("Managed installation and updates are available only in a Wayland session. Switch sessions, then refresh this page.")
                            color: page.textColor
                            wrapMode: Text.Wrap
                            font.pixelSize: Math.round(11 * page.uiScale)
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: width > 920 ? (page.pendingDriverStateText.length > 0 ? 5 : 4) : (width > 560 ? 2 : 1)
                        columnSpacing: 10
                        rowSpacing: 10

                        DriverActionTile {
                            title: qsTr("NVIDIA Proprietary Module")
                            subtitle: qsTr("NVIDIA Official Release • Proprietary")
                            accentColor: theme.success
                            activeBadge: page.closedSourceDriverDetected
                            badgeText: qsTr("INSTALLED")
                            busy: page.requestedDriverAction === "closed-install" && page.operationRunning
                            enabled: page.canRunDriverMutation && !page.openSourceDriverDetected && !page.nvidiaInstaller.busy && !page.operationRunning
                            disabledReason: page.driverMutationBlockedReason()
                            tooltipText: page.driverMutationBlockedReason().length > 0 ? page.driverMutationBlockedReason() : (page.openSourceDriverDetected ? qsTr("Deep Clean is required before switching from NVIDIA Open Kernel Modules to the proprietary module.") : qsTr("Install the proprietary NVIDIA kernel module (akmod-nvidia)."))
                            onClicked: page.beginClosedSourceInstall()
                        }

                        DriverActionTile {
                            title: qsTr("NVIDIA Open Kernel Modules")
                            subtitle: qsTr("akmod-nvidia-open")
                            accentColor: theme.accentA
                            activeBadge: page.openSourceDriverDetected
                            badgeText: qsTr("INSTALLED")
                            busy: page.requestedDriverAction === "open-install" && page.operationRunning
                            enabled: page.canRunDriverMutation && !page.closedSourceDriverDetected && !page.nvidiaInstaller.busy && !page.operationRunning
                            disabledReason: page.driverMutationBlockedReason()
                            tooltipText: page.driverMutationBlockedReason().length > 0 ? page.driverMutationBlockedReason() : (page.closedSourceDriverDetected ? qsTr("Deep Clean is required before switching from the proprietary module to NVIDIA Open Kernel Modules.") : qsTr("Install NVIDIA Open Kernel Modules (akmod-nvidia-open)."))
                            onClicked: page.beginOpenSourceInstall()
                        }

                        DriverActionTile {
                            title: qsTr("Deep Clean")
                            subtitle: qsTr("Remove NVIDIA packages and clear DNF cache")
                            accentColor: theme.warning
                            busy: page.requestedDriverAction === "deep-clean" && page.operationRunning
                            enabled: page.driverInstalledLocally && !page.nvidiaInstaller.busy && !page.operationRunning
                            disabledReason: !page.driverInstalledLocally ? qsTr("An installed NVIDIA driver is required for cleanup.") : ""
                            tooltipText: qsTr("Remove NVIDIA packages and clear cached repository metadata.")
                            onClicked: page.openDriverActionInfo("clean")
                        }

                        DriverActionTile {
                            title: qsTr("Rebuild Modules")
                            subtitle: qsTr("Akmods & initramfs regeneration")
                            accentColor: theme.accentA
                            busy: page.requestedDriverAction === "rebuild-modules" && page.operationRunning
                            enabled: page.driverInstalledLocally && page.waylandDriverFlowSupported && !page.nvidiaInstaller.busy && !page.operationRunning
                            disabledReason: !page.driverInstalledLocally ? qsTr("An installed NVIDIA driver is required to rebuild modules.") : (!page.waylandDriverFlowSupported ? qsTr("Managed NVIDIA maintenance requires a Wayland session.") : "")
                            tooltipText: qsTr("Force-rebuilds akmod kernel modules and regenerates initramfs after kernel updates.")
                            onClicked: page.openDriverActionInfo("rebuild")
                        }

                        DriverActionTile {
                            visible: page.nvidiaUpdater.updateAvailable
                            title: qsTr("Update NVIDIA Driver")
                            subtitle: qsTr("Apply the latest compatible package version")
                            accentColor: theme.accentA
                            busy: page.requestedDriverAction === "closed-update" && page.operationRunning
                            enabled: visible && page.canRunDriverMutation && !page.nvidiaUpdater.busy && !page.operationRunning
                            disabledReason: page.driverMutationBlockedReason()
                            tooltipText: page.driverMutationBlockedReason().length > 0 ? page.driverMutationBlockedReason() : qsTr("Install the available NVIDIA driver update.")
                            onClicked: page.openDriverActionInfo("update")
                        }

                        DriverActionTile {
                            visible: page.pendingDriverStateText.length > 0
                            title: qsTr("Restart System")
                            subtitle: qsTr("Reboot to activate new driver")
                            accentColor: theme.danger
                            enabled: visible && !page.operationRunning
                            tooltipText: qsTr("System restart required to load newly installed kernel driver.")
                            onClicked: restartPopup.open()
                        }

                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusSm
                color: page.cardColor
                border.width: 1
                border.color: page.borderColor
                implicitHeight: Math.round((page.activityExpanded ? 320 : 78) * page.uiScale)
                Layout.preferredHeight: implicitHeight
                Layout.maximumHeight: Math.round(340 * page.uiScale)

                ColumnLayout {
                    id: activityLayout
                    anchors.fill: parent
                    anchors.margins: Style.RoTokens.spaceMd
                    spacing: 7

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceMd

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Activity")
                            color: page.textColor
                            font.pixelSize: Math.round(16 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Rectangle {
                            Layout.preferredWidth: liveStatusRow.implicitWidth + Math.round(18 * page.uiScale)
                            Layout.preferredHeight: Math.round(26 * page.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: page.activityFollowTail ? page.successBg : page.bgColor
                            border.width: 1
                            border.color: page.activityFollowTail ? (page.theme && page.theme.success ? page.theme.success : page.borderColor)
                                                                  : page.borderColor

                            RowLayout {
                                id: liveStatusRow
                                anchors.centerIn: parent
                                spacing: Style.RoTokens.spaceSm

                                Rectangle {
                                    implicitWidth: Math.round(7 * page.uiScale)
                                    implicitHeight: Math.round(7 * page.uiScale)
                                    radius: width / 2
                                    color: page.activityFollowTail ? (page.theme && page.theme.success ? page.theme.success : theme.success)
                                                                   : (page.theme && page.theme.warning ? page.theme.warning : theme.warning)

                                    SequentialAnimation on opacity {
                                        running: page.activityFollowTail && page.operationRunning && Style.Motion.factor > 0
                                        loops: Animation.Infinite
                                        NumberAnimation { from: 1.0; to: 0.25; duration: 550 * Style.Motion.factor; easing.type: Easing.InOutQuad }
                                        NumberAnimation { from: 0.25; to: 1.0; duration: 550 * Style.Motion.factor; easing.type: Easing.InOutQuad }
                                    }
                                }

                                Label {
                                    text: page.activityFollowTail ? qsTr("Live") : qsTr("Reading")
                                    color: page.activityFollowTail ? (page.theme && page.theme.success ? page.theme.success : page.textColor)
                                                                   : page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }
                            }
                        }

                        ModernMiniButton {
                            text: page.activityExpanded ? qsTr("Collapse") : qsTr("View log")
                            tone: "neutral"
                            onClicked: page.activityExpanded = !page.activityExpanded
                        }
                    }

                    Label {
                        visible: !page.activityExpanded
                        Layout.fillWidth: true
                        text: page.operationRunning
                              ? qsTr("Operation is running. Open the log to follow progress.")
                              : (activityLog.text.length > 0
                                 ? qsTr("Latest activity is available. Open the log to review it.")
                                 : qsTr("No active driver operation."))
                        color: page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                        elide: Text.ElideRight
                    }

                    Components.StatusBanner {
                        visible: page.activityExpanded && page.lastOperationText.length > 0
                        Layout.fillWidth: true
                        theme: page.theme
                        tone: page.lastOperationTone
                        text: page.lastOperationText
                    }

                    ScrollView {
                        visible: page.activityExpanded
                        id: activityScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        ScrollBar.vertical.policy: ScrollBar.AlwaysOn
                        ScrollBar.horizontal.policy: ScrollBar.AsNeeded
                        background: Rectangle {
                            radius: Style.RoTokens.radiusSm
                            color: page.darkMode ? theme.card : theme.text
                            border.width: 1
                            border.color: page.borderColor
                        }

                        Label {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                            visible: activityLog.text.length === 0
                            text: qsTr("> Ready. Awaiting driver tasks, updates, or kernel operations...")
                            color: page.softTextColor
                            opacity: 0.65
                            font.family: (Qt.platform.os === "osx") ? "Menlo" : (Qt.platform.os === "windows" ? "Consolas" : "Monospace")
                            font.pixelSize: Math.round(11 * page.uiScale)
                        }

                        TextArea {
                            id: activityLog
                            width: activityScroll.availableWidth
                            readOnly: true
                            selectByMouse: true
                            persistentSelection: true
                            wrapMode: Text.Wrap
                            textFormat: TextEdit.PlainText
                            color: page.textColor
                            selectedTextColor: page.bgColor
                            selectionColor: page.theme && page.theme.accentA ? page.theme.accentA : theme.accentA
                            font.family: (Qt.platform.os === "osx") ? "Menlo" : (Qt.platform.os === "windows" ? "Consolas" : "Monospace")
                            font.pixelSize: Math.round(12 * page.uiScale)
                            padding: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                            background: null

                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_PageUp || event.key === Qt.Key_Up || event.key === Qt.Key_Home)
                                    page.activityFollowTail = false;
                            }

                            TapHandler {
                                onTapped: page.activityFollowTail = false
                            }

                            WheelHandler {
                                onWheel: page.activityFollowTail = false
                            }
                        }
                    }

                    RowLayout {
                        visible: page.activityExpanded
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            Layout.fillWidth: true
                            text: page.operationRunning
                                  ? qsTr("Command output is being captured.")
                                  : (page.activityFollowTail ? qsTr("Following output") : qsTr("Paused for reading"))
                            color: page.softTextColor
                            font.pixelSize: Math.round(11 * page.uiScale)
                        }

                        ModernMiniButton {
                            id: copyBtn
                            text: copiedTimer.running ? qsTr("Copied ✓") : qsTr("Copy")
                            tone: copiedTimer.running ? "success" : "neutral"
                            enabled: activityLog.text.length > 0
                            onClicked: {
                                activityLog.selectAll();
                                activityLog.copy();
                                activityLog.deselect();
                                copiedTimer.restart();
                            }

                            Timer {
                                id: copiedTimer
                                interval: 1500
                                repeat: false
                            }
                        }

                        ModernMiniButton {
                            text: qsTr("Follow")
                            enabled: !page.activityFollowTail
                            tone: "neutral"
                            onClicked: page.resumeActivityFollow()
                        }

                        ModernMiniButton {
                            text: qsTr("Cancel")
                            enabled: page.operationRunning
                            tone: "danger"
                            onClicked: page.requestCancelDriverOperation()
                        }

                        ModernMiniButton {
                            text: qsTr("Clear")
                            tone: "neutral"
                            onClicked: {
                                activityLog.text = "";
                                page.activityFollowTail = true;
                            }
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: page.nvidiaInstaller

        function onProgressMessage(message) {
            page.setOperationState(qsTr("Installer"), message, "info", true);
            page.appendLog(qsTr("Installer"), message);
        }

        function onInstallFinished(success, message) {
            page.finishOperation(qsTr("Installer"), success, message);
            page.recordOperationResult(qsTr("Installer"), success, message);
            page.markDriverActionFinished(success);
            page.appendLog(qsTr("Installer"), message);
            page.refreshAfterDriverAction();
        }

        function onRemoveFinished(success, message) {
            page.finishOperation(qsTr("Installer"), success, message);
            page.recordOperationResult(qsTr("Installer"), success, message);
            page.markDriverActionFinished(success);
            page.appendLog(qsTr("Installer"), message);
            page.refreshAfterDriverAction();
        }
    }

    Connections {
        target: page.nvidiaUpdater

        function onProgressMessage(message) {
            page.setOperationState(qsTr("Updater"), message, "info", true);
            page.appendLog(qsTr("Updater"), message);
        }

        function onCheckFinished(success, message) {
            if (success && page.suppressPassiveStatus && !page.nvidiaUpdater.updateAvailable)
                page.setOperationState(qsTr("Updater"), qsTr("Ready"), "info", false);
            else
                page.finishOperation(qsTr("Updater"), success, message);
            page.appendLog(qsTr("Updater"), message);
            if (success && !page.nvidiaUpdater.updateAvailable && page.installedVersionLabel.length > 0)
                page.appendLog(qsTr("Updater"), qsTr("Driver is already up to date."));
            if (page.postOperationRefreshPending) {
                page.postOperationRefreshPending = false;
                page.appendLog(qsTr("System"), success ? qsTr("Driver page status refreshed.") : qsTr("Driver page status refresh failed."));
            }
            page.suppressPassiveStatus = false;
        }

        function onUpdateFinished(success, message) {
            page.finishOperation(qsTr("Updater"), success, message);
            page.recordOperationResult(qsTr("Updater"), success, message);
            if (page.requestedDriverAction.length === 0)
                page.requestedDriverAction = "closed-update";
            page.markDriverActionFinished(success);
            page.appendLog(qsTr("Updater"), message);
            page.refreshAfterDriverAction();
        }
    }

    Component.onCompleted: {
        page.nvidiaDetector.refresh();
        page.nvidiaInstaller.refreshProprietaryAgreement();
        if (page.driverTransaction && page.driverTransaction.reconcileWithSystem) {
            page.driverTransaction.reconcileWithSystem();
        }
        if (!page.catalogAvailable && page.nvidiaDetector.gpuFound) {
            page.nvidiaUpdater.checkForUpdate();
        }
    }

    Popup {
        id: restartPopup
        modal: true
        focus: true
        width: Math.min(page.width - 40, Math.round(520 * page.uiScale))
        height: Math.min(page.height - 40, restartContent.implicitHeight + topPadding + bottomPadding)
        x: Math.round((page.width - width) / 2)
        y: Math.round((page.height - height) / 2)
        padding: Style.RoTokens.spaceMd
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: Style.RoTokens.radiusMd
            color: page.bgColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ScrollView {
            id: restartScroll
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                id: restartContent
                width: restartScroll.availableWidth
                spacing: Style.RoTokens.spaceMd

            Label {
                Layout.fillWidth: true
                text: qsTr("Restart Computer")
                color: page.textColor
                font.pixelSize: Math.round(18 * page.uiScale)
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("A driver operation has completed and the computer must restart before the new graphics stack is active.")
                color: page.softTextColor
                wrapMode: Text.Wrap
            }

            Rectangle {
                visible: page.nvidiaDetector.secureBootEnabled
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusSm
                color: theme.accentC
                border.width: 1
                border.color: theme.accentA
                implicitHeight: mokNoticeCol.implicitHeight + Math.round(14 * page.uiScale)

                RowLayout {
                    id: mokNoticeCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    Label {
                        text: "🔐"
                        font.pixelSize: Math.round(14 * page.uiScale)
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Secure Boot active: If prompted on restart, complete the one-time MOK enrollment to authenticate the driver.")
                        color: theme.accentC
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.Wrap
                    }

                    ModernMiniButton {
                        text: qsTr("MOK Guide")
                        tone: "neutral"
                        onClicked: {
                            restartPopup.close();
                            mokGuidePopup.open();
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Style.RoTokens.spaceSm

                ModernDialogButton {
                    text: qsTr("Cancel")
                    tone: "neutral"
                    onClicked: restartPopup.close()
                }

                ModernDialogButton {
                    text: qsTr("Restart Now")
                    tone: "danger"
                    onClicked: {
                        restartPopup.close();
                        page.requestSystemRestart();
                    }
                }
            }
            }
        }
    }

    Popup {
        id: currentDriverPopup
        modal: true
        focus: true
        width: Math.min(page.width - 40, Math.round(520 * page.uiScale))
        height: Math.min(page.height - 40, currentDriverContent.implicitHeight + topPadding + bottomPadding)
        x: Math.round((page.width - width) / 2)
        y: Math.round((page.height - height) / 2)
        padding: Style.RoTokens.spaceMd
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: Style.RoTokens.radiusMd
            color: page.bgColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ScrollView {
            id: currentDriverScroll
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                id: currentDriverContent
                width: currentDriverScroll.availableWidth
                spacing: Style.RoTokens.spaceMd

            Label {
                Layout.fillWidth: true
                text: qsTr("Driver Is Already Current")
                color: page.textColor
                font.pixelSize: Math.round(18 * page.uiScale)
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("The installed NVIDIA driver already matches the latest version available from the configured driver sources. Reinstall only if you want to rebuild the driver packages and kernel module.")
                color: page.softTextColor
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Style.RoTokens.spaceSm

                ModernDialogButton {
                    text: qsTr("Cancel")
                    tone: "neutral"
                    onClicked: currentDriverPopup.close()
                }

                ModernDialogButton {
                    text: qsTr("Reinstall Anyway")
                    tone: "primary"
                    onClicked: {
                        currentDriverPopup.close();
                        page.continueClosedSourceInstall();
                    }
                }
            }
            }
        }
    }

    Popup {
        id: sourceSwitchBlockedPopup
        property string requestedTarget: "closed"
        modal: true
        focus: true
        width: Math.min(page.width - 40, Math.round(540 * page.uiScale))
        height: Math.min(page.height - 40, sourceSwitchContent.implicitHeight + topPadding + bottomPadding)
        x: Math.round((page.width - width) / 2)
        y: Math.round((page.height - height) / 2)
        padding: Style.RoTokens.spaceMd
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: Style.RoTokens.radiusMd
            color: page.bgColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ScrollView {
            id: sourceSwitchScroll
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                id: sourceSwitchContent
                width: sourceSwitchScroll.availableWidth
                spacing: Style.RoTokens.spaceMd

            Label {
                Layout.fillWidth: true
                text: qsTr("Deep Clean Required")
                color: page.textColor
                font.pixelSize: Math.round(18 * page.uiScale)
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                text: sourceSwitchBlockedPopup.requestedTarget === "closed"
                      ? qsTr("NVIDIA Open Kernel Modules are currently detected. Run Deep Clean before installing the proprietary NVIDIA module.")
                      : qsTr("The proprietary NVIDIA module is currently detected. Run Deep Clean before installing NVIDIA Open Kernel Modules.")
                color: page.softTextColor
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Style.RoTokens.spaceSm

                ModernDialogButton {
                    text: qsTr("Cancel")
                    tone: "neutral"
                    onClicked: sourceSwitchBlockedPopup.close()
                }

                ModernDialogButton {
                    text: qsTr("Deep Clean")
                    tone: "primary"
                    enabled: page.canManageDriverStack && page.driverInstalledLocally && !page.operationRunning
                    onClicked: {
                        sourceSwitchBlockedPopup.close();
                        page.markDriverActionStarted("deep-clean");
                        page.setOperationState(qsTr("Installer"), qsTr("Cleaning NVIDIA artifacts..."), "info", true);
                        page.nvidiaInstaller.deepClean();
                    }
                }
            }
            }
        }
    }

    Popup {
        id: licensePopup
        modal: true
        focus: true
        width: Math.min(page.width - 40, Math.round(640 * page.uiScale))
        height: Math.min(page.height - 80, Math.round(500 * page.uiScale))
        x: Math.round((page.width - width) / 2)
        y: Math.round((page.height - height) / 2)
        padding: Style.RoTokens.spaceMd
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: Style.RoTokens.radiusMd
            color: page.bgColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ColumnLayout {
            spacing: Style.RoTokens.spaceMd

            RowLayout {
                Layout.fillWidth: true
                spacing: Style.RoTokens.spaceSm

                Label {
                    Layout.fillWidth: true
                    text: qsTr("NVIDIA License Review")
                    color: page.textColor
                    font.pixelSize: Math.round(18 * page.uiScale)
                    font.weight: Font.DemiBold
                }

                ToolButton {
                    id: closeLicenseButton
                    implicitWidth: Math.round(34 * page.uiScale)
                    implicitHeight: Math.round(34 * page.uiScale)
                    icon.name: "window-close"
                    icon.width: Math.round(16 * page.uiScale)
                    icon.height: Math.round(16 * page.uiScale)
                    icon.color: page.textColor
                    display: AbstractButton.IconOnly
                    ToolTip {
                        id: closeTip
                        visible: closeLicenseButton.hovered
                        text: qsTr("Close")
                        delay: 300
                        timeout: 5000
                        topPadding: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                        bottomPadding: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                        leftPadding: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        rightPadding: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                        contentItem: Label {
                            text: closeTip.text
                            color: page.textColor
                            font.pixelSize: Math.round(11 * page.uiScale)
                            font.weight: Font.Medium
                        }

                        background: Rectangle {
                            radius: Style.RoTokens.radiusSm
                            color: theme.card
                            border.width: 1
                            border.color: page.darkMode ? theme.border : theme.textMuted

                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.margins: 3
                                width: 3
                                radius: Math.min(width, height) / 2
                                color: page.dangerColor
                            }
                        }
                    }
                    onClicked: licensePopup.close()

                    background: Rectangle {
                        radius: width / 2
                        color: closeLicenseButton.down ? page.infoBg : page.bgColor
                        border.width: 1
                        border.color: page.borderColor
                    }
                }
            }

            TextArea {
                Layout.fillWidth: true
                Layout.fillHeight: true
                readOnly: true
                wrapMode: Text.Wrap
                text: page.closedLicenseText()
                color: page.textColor
                background: Rectangle {
                    radius: Style.RoTokens.radiusSm
                    color: page.cardColor
                    border.width: 1
                    border.color: page.borderColor
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Style.RoTokens.spaceSm

                ModernDialogButton {
                    text: qsTr("Reject")
                    tone: "neutral"
                    onClicked: {
                        licensePopup.close();
                    }
                }

                ModernDialogButton {
                    text: qsTr("Accept")
                    tone: "success"
                    onClicked: {
                        licensePopup.close();
                        page.markDriverActionStarted("closed-install");
                        page.setOperationState(qsTr("Installer"), qsTr("Installing closed-source NVIDIA driver..."), "info", true);
                        page.nvidiaInstaller.installProprietary(true);
                    }
                }
            }
        }
    }

    Popup {
        id: driverActionModalPopup
        property string actionKey: ""
        property string actionTitle: ""
        property string actionSubtitle: ""
        property color actionAccentColor: theme.success
        property string actionDescription: ""
        property var actionPoints: []
        property string actionWarning: ""
        property string actionConfirmText: qsTr("Proceed")
        property string actionConfirmTone: "primary"
        property bool secureBootAcknowledged: false
        readonly property bool secureBootAcknowledgementRequired: page.nvidiaDetector.secureBootEnabled
                                                            && (actionKey === "closed" || actionKey === "open" || actionKey === "update")

        modal: true
        focus: true
        width: Math.min(page.width - 40, Math.round(580 * page.uiScale))
        height: Math.min(page.height - 40, driverActionContent.implicitHeight + topPadding + bottomPadding)
        x: Math.round((page.width - width) / 2)
        y: Math.round((page.height - height) / 2)
        padding: Math.round(Style.RoTokens.spaceLg * page.uiScale)
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        onOpened: secureBootAcknowledged = false

        background: Rectangle {
            radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
            color: page.bgColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ScrollView {
            id: driverActionScroll
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                id: driverActionContent
                width: driverActionScroll.availableWidth
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                Rectangle {
                    width: Math.round(4 * page.uiScale)
                    height: Math.round(28 * page.uiScale)
                    radius: Math.min(width, height) / 2
                    color: driverActionModalPopup.actionAccentColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        text: driverActionModalPopup.actionTitle
                        color: page.textColor
                        font.pixelSize: Math.round(17 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Label {
                        Layout.fillWidth: true
                        text: driverActionModalPopup.actionSubtitle
                        color: page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: page.borderColor
            }

            Components.ThemedCheckBox {
                theme: page.theme
                visible: driverActionModalPopup.secureBootAcknowledgementRequired
                Layout.fillWidth: true
                text: qsTr("I have completed the required akmods MOK key enrollment and understand that the NVIDIA module will not load without it.")
                checked: driverActionModalPopup.secureBootAcknowledged
                onToggled: driverActionModalPopup.secureBootAcknowledged = checked
            }

            Label {
                Layout.fillWidth: true
                text: driverActionModalPopup.actionDescription
                color: page.textColor
                font.pixelSize: Math.round(13 * page.uiScale)
                wrapMode: Text.Wrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                Repeater {
                    model: driverActionModalPopup.actionPoints

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            text: "•"
                            color: driverActionModalPopup.actionAccentColor
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.Bold
                            Layout.alignment: Qt.AlignTop
                        }

                        Label {
                            Layout.fillWidth: true
                            text: modelData
                            color: page.softTextColor
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            Rectangle {
                visible: driverActionModalPopup.actionWarning.length > 0
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusSm
                color: page.warningBg
                border.width: 1
                border.color: page.theme && page.theme.warning ? page.theme.warning : page.borderColor
                implicitHeight: warningCol.implicitHeight + Math.round(20 * page.uiScale)

                RowLayout {
                    id: warningCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                    Label {
                        text: "⚠️"
                        font.pixelSize: Math.round(16 * page.uiScale)
                        Layout.alignment: Qt.AlignTop
                    }

                    Label {
                        Layout.fillWidth: true
                        text: driverActionModalPopup.actionWarning
                        color: page.theme && page.theme.warning ? page.theme.warning : page.textColor
                        font.pixelSize: Math.round(12 * page.uiScale)
                        font.weight: Font.Medium
                        wrapMode: Text.Wrap
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                ModernDialogButton {
                    Layout.preferredWidth: 0
                    text: qsTr("Cancel")
                    tone: "neutral"
                    onClicked: driverActionModalPopup.close()
                }

                ModernDialogButton {
                    Layout.preferredWidth: 0
                    text: driverActionModalPopup.actionConfirmText
                    tone: driverActionModalPopup.actionConfirmTone
                    enabled: !driverActionModalPopup.secureBootAcknowledgementRequired || driverActionModalPopup.secureBootAcknowledged
                    onClicked: {
                        driverActionModalPopup.close();
                        page.executeDriverAction(driverActionModalPopup.actionKey);
                    }
                }
            }
            }
        }
    }

    Popup {
        id: mokGuidePopup
        modal: true
        focus: true
        width: Math.min(page.width - 40, Math.round(560 * page.uiScale))
        height: Math.min(page.height - 40, mokGuideContent.implicitHeight + topPadding + bottomPadding)
        x: Math.round((page.width - width) / 2)
        y: Math.round((page.height - height) / 2)
        padding: Math.round(Style.RoTokens.spaceXl * page.uiScale)
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Style.Motion.fastMs; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: Style.Motion.fastMs; easing.type: Easing.OutCubic }
            }
        }
        exit: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Style.Motion.fastMs; easing.type: Easing.InCubic }
                NumberAnimation { property: "scale"; from: 1.0; to: 0.96; duration: Style.Motion.fastMs }
            }
        }

        background: Rectangle {
            radius: Math.round(Style.RoTokens.radiusLg * page.uiScale)
            color: page.bgColor
            border.width: 1
            border.color: page.borderColor
        }

        contentItem: ScrollView {
            id: mokGuideScroll
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                id: mokGuideContent
                width: mokGuideScroll.availableWidth
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            // Header
            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                Rectangle {
                    implicitWidth: Math.round(38 * page.uiScale)
                    implicitHeight: Math.round(38 * page.uiScale)
                    radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                    color: theme.accentC
                    border.width: 1
                    border.color: theme.accentA

                    Text {
                        anchors.fill: parent
                        text: "🔐"
                        font.pixelSize: Math.round(18 * page.uiScale)
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Secure Boot MOK Enrollment")
                        color: page.textColor
                        font.pixelSize: Math.round(16 * page.uiScale)
                        font.weight: Font.Bold
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Required before restarting after an NVIDIA driver installation")
                        color: page.softTextColor
                        font.pixelSize: Math.round(11 * page.uiScale)
                    }
                }

                Button {
                    id: closeMokBtn
                    Accessible.name: qsTr("Close")
                    ToolTip.visible: hovered
                    ToolTip.text: Accessible.name
                    implicitWidth: Math.round(30 * page.uiScale)
                    implicitHeight: Math.round(30 * page.uiScale)
                    background: Rectangle {
                        radius: Style.RoTokens.radiusMd
                        color: closeMokBtn.hovered ? (page.darkMode ? theme.hover : theme.cardStrong) : "transparent"
                    }
                    contentItem: Text {
                        text: "✕"
                        color: page.softTextColor
                        font.pixelSize: Math.round(13 * page.uiScale)
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: mokGuidePopup.close()
                }
            }

            // 3-Step Clean Action Flow
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                Repeater {
                    model: [
                        {
                            step: "1",
                            title: qsTr("Reboot & Intercept"),
                            desc: qsTr("Before installation, generate and import the akmods key using your Fedora Secure Boot procedure. Then restart and enter Shim UEFI Key Management when prompted.")
                        },
                        {
                            step: "2",
                            title: qsTr("Select 'Enroll MOK'"),
                            desc: qsTr("Choose 'Enroll MOK' from the menu, select 'Continue', and confirm with 'Yes'.")
                        },
                        {
                            step: "3",
                            title: qsTr("Confirm & Reboot"),
                            desc: qsTr("Enter your enrollment password if prompted, then select 'Reboot'. Your modules are now permanently trusted.")
                        }
                    ]

                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        radius: Style.RoTokens.radiusSm
                        color: page.cardColor
                        border.width: 1
                        border.color: page.borderColor
                        implicitHeight: stepRow.implicitHeight + Math.round(18 * page.uiScale)

                        RowLayout {
                            id: stepRow
                            anchors.fill: parent
                            anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                            spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                            Rectangle {
                                width: Math.round(24 * page.uiScale)
                                height: Math.round(24 * page.uiScale)
                                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                                color: theme.accentC
                                border.width: 1
                                border.color: theme.accentA
                                Layout.alignment: Qt.AlignVCenter

                                Label {
                                    anchors.centerIn: parent
                                    text: modelData.step
                                    color: theme.accentA
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    font.weight: Font.Bold
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: modelData.title
                                    color: page.textColor
                                    font.pixelSize: Math.round(12 * page.uiScale)
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.desc
                                    color: page.softTextColor
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }
                }
            }

            // Footer
            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                Item { Layout.fillWidth: true }

                ModernDialogButton {
                    Layout.preferredWidth: Math.round(120 * page.uiScale)
                    text: qsTr("Got It")
                    tone: "primary"
                    onClicked: mokGuidePopup.close()
                }
            }
            }
        }
    }
}
