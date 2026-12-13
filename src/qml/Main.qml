pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import "style" as Style
import "style/StatusText.js" as Status
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "pages" as Pages
import "components" as Components

ApplicationWindow {
    id: root
    required property var nvidiaDetector
    required property var nvidiaInstaller
    required property var nvidiaUpdater
    property var driverCenter: null
    property var oemCenter: null
    property var ecosystemCenter: null
    property var aiRuntimeCenter: null
    required property var cpuMonitor
    required property var gpuMonitor
    required property var ramMonitor
    required property var processMonitor
    required property var diskMonitor
    property var deviceManagement: null
    required property var networkMonitor
    required property var serviceManager
    required property var logManager
    required property var fanController
    required property var powerController
    required property var healthGuard
    required property var systemInfo
    property var gameModeStatus: null
    property var processGameModeStatus: null
    property var applicationProfileManager: null
    required property var languageManager
    required property var uiPreferences
    property var controlClient: null
    property var diagnostics: null
    readonly property string controlConnection: controlClient?.connectionState ?? "unknown"
    readonly property bool controlConnecting: ["connecting", "reconnecting"].includes(controlConnection)
    visible: true
    width: 1280
    height: 800
    minimumWidth: 960
    minimumHeight: 600
    title: qsTr("ro-Control")
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    readonly property bool hasUiPreferences: root.uiPreferences !== null
    readonly property bool hasVendorPage: root.oemCenter?.showVendorTab === true
    readonly property string themeMode: root.uiPreferences?.themeMode ?? "light"
    readonly property bool darkMode: themeMode === "dark"
    readonly property bool showAdvancedInfo: root.uiPreferences?.showAdvancedInfo ?? true
    readonly property real uiScale: Math.max(1.0, Qt.application.font.pixelSize / 13)
    property bool localCompactSidebar: false
    readonly property bool narrowShell: width < Style.ControlMetrics.sidebarBreakpoint * uiScale
    readonly property bool compactSidebar: narrowShell || (uiPreferences?.sidebarCompact ?? localCompactSidebar)

    // Route IDs are the UI and sampling contract. Stack positions remain private to QML.
    property string requestedPageId: "overview"
    readonly property string activePageId: isPageAvailable(requestedPageId) ? requestedPageId : "overview"
    property string systemSection: "hardware"
    onActivePageIdChanged: {
        if (["hardware", "power", "ecosystem"].includes(activePageId))
            systemSection = activePageId;
    }
    readonly property string visiblePageId: visible && visibility !== Window.Minimized ? activePageId : ""
    readonly property string monitorView: resourcesPage.item?.currentView ?? "processes"
    readonly property string telemetryView: liveMonitor.item?.currentView ?? "cpu"
    readonly property string verifiedPowerProfile: {
        const snapshot = deviceManagement?.power;
        const profile = snapshot?.activeProfile;
        if (profile)
            return profile;
        return powerController?.serviceAvailable !== false && powerController?.systemPowerProfileSupported
            ? powerController.systemPowerProfile : "";
    }
    readonly property var navigationGroups: [
        {id: "general", title: qsTr("General"), pages: [
            {id: "overview", title: qsTr("Overview"), icon: "view-dashboard"},
            {id: "diagnostics", title: qsTr("System Health"), icon: "utilities-system-monitor"},
            {id: "hardware", title: qsTr("Hardware"), icon: "computer"},
            {id: "monitor", title: qsTr("System Monitor"), icon: "view-processes"},
            {id: "telemetry", title: qsTr("Live Telemetry"), icon: "office-chart-line"}
        ]},
        {id: "devices", title: qsTr("Device Management"), pages: [
            {id: "drivers", title: qsTr("Drivers"), icon: "system-software-update"},
            {id: "cooling", title: qsTr("Cooling"), icon: "weather-windy"},
            {id: "power", title: qsTr("Power"), icon: "system-shutdown"},
            {id: "oem", title: qsTr("Device Center"), icon: "preferences-system"}
        ]},
        {id: "intelligence", title: qsTr("Intelligence"), pages: [
            {id: "local-ai", title: qsTr("Local AI"), icon: "applications-science"}
        ]},
        {id: "system", title: qsTr("System"), pages: [
            {id: "services", title: qsTr("Services"), icon: "system-run"},
            {id: "logs", title: qsTr("Logs"), icon: "text-x-log"},
            {id: "ecosystem", title: qsTr("RO-ASD Ecosystem"), icon: "package-x-generic"},
            {id: "settings", title: qsTr("Settings"), icon: "configure"}
        ]}
    ]

    function isPageAvailable(pageId) {
        return (pageId !== "oem" || hasVendorPage)
            && navigationGroups.some(group => group.pages.some(page => page.id === pageId));
    }

    function navigate(pageId) {
        requestedPageId = isPageAvailable(pageId) ? pageId : "overview";
    }

    onHasVendorPageChanged: {
        if (!hasVendorPage && requestedPageId === "oem") {
            navigate("overview");
            Qt.callLater(sidebar.focusCurrent);
        }
    }

    function refreshAfterResume() {
        if (root.cpuMonitor)
            root.cpuMonitor.start();
        if (root.gpuMonitor)
            root.gpuMonitor.start();
        if (root.fanController)
            root.fanController.start();
    }

    onActiveChanged: {
        if (active)
            resumeRefreshTimer.restart();
    }

    Timer {
        id: resumeRefreshTimer
        interval: 350
        repeat: false
        onTriggered: root.refreshAfterResume()
    }

    Connections {
        target: root.systemInfo
        function onInfoChanged() {
            if (root.systemInfo && root.fanController) {
                root.fanController.syncPowerSource(root.systemInfo.onBattery);
            }
        }
    }

    Style.Theme {
        id: colors
        darkMode: root.darkMode
        followSystem: root.hasUiPreferences && root.uiPreferences.selectedThemeMode === "system"
    }

    palette.window: colors.window
    palette.base: colors.card
    palette.alternateBase: colors.cardStrong
    palette.button: colors.cardStrong
    palette.windowText: colors.text
    palette.text: colors.text
    palette.placeholderText: colors.textMuted
    palette.buttonText: colors.text
    palette.highlight: colors.accentA
    palette.highlightedText: colors.onAccent
    Binding {
        target: Style.Motion
        property: "factor"
        value: root.uiPreferences?.reducedMotion ? 0 : root.hasUiPreferences && root.uiPreferences.animationDurationFactor !== undefined
               ? root.uiPreferences.animationDurationFactor : 1
    }
    color: colors.window
    font.pixelSize: Math.round(13 * uiScale)
    Material.theme: darkMode ? Material.Dark : Material.Light
    Material.accent: colors.accentA
    Material.primary: colors.accentB
    Material.background: colors.window
    Material.foreground: colors.text

    header: Pane {
        padding: colors.tokens.spaceSm
        background: Rectangle {
            color: colors.sidebar
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: colors.tokens.borderWidth
                color: colors.border
            }
        }
        contentItem: RowLayout {
            spacing: colors.tokens.spaceSm
            Item { Layout.fillWidth: true }
            RowLayout {
                Layout.minimumWidth: 0
                spacing: colors.tokens.spaceSm
                Components.StatusIndicator {
                    Layout.minimumWidth: 0
                    Layout.maximumWidth: 340 * root.uiScale
                    theme: colors
                    tone: root.controlConnection === "connected" ? "success"
                        : root.controlConnecting || root.controlConnection === "unknown" ? "neutral" : "warning"
                    text: qsTr("Control service · %1").arg(Status.label(root.controlConnection))
                }
                Components.ActionButton {
                    objectName: "controlServiceRetry"
                    visible: !!root.controlClient && root.controlConnection !== "connected"
                    enabled: !root.controlConnecting
                    compact: true
                    theme: colors
                    uiScale: root.uiScale
                    text: qsTr("Retry")
                    onClicked: root.controlClient.probeConnection()
                }
                Components.ActionButton {
                    objectName: "controlServiceDiagnostics"
                    visible: root.controlConnection !== "connected" && root.activePageId !== "diagnostics"
                    compact: true
                    tone: "tertiary"
                    theme: colors
                    uiScale: root.uiScale
                    text: qsTr("System Health")
                    onClicked: root.navigate("diagnostics")
                }
            }
        }
    }

    Components.TelemetryBuffer {
        id: sharedHistory
        objectName: "sharedTelemetryHistory"
        active: ["overview", "telemetry", "cooling"].includes(root.visiblePageId)
        cpuMonitor: root.cpuMonitor
        gpuMonitor: root.gpuMonitor
        // The lightweight overview uses the core sample. The monitoring page
        // can read any inventoried GPU without changing the control target.
        gpuIdentity: root.visiblePageId === "telemetry" && root.telemetryView === "gpu"
            ? liveMonitor.item?.effectiveGpuId ?? "" : ""
        ramMonitor: root.ramMonitor
        diskMonitor: root.diskMonitor
        networkMonitor: root.networkMonitor
    }

    RowLayout {
        objectName: "applicationSurface"
        anchors.fill: parent
        spacing: 0

        Components.SidebarMenu {
            id: sidebar
            objectName: "navigationSidebar"
            Layout.fillHeight: true
            Layout.minimumWidth: implicitWidth
            Layout.preferredWidth: implicitWidth
            Layout.maximumWidth: implicitWidth
            theme: colors
            uiScale: root.uiScale
            compact: root.compactSidebar
            canToggle: !root.narrowShell
            groups: root.navigationGroups
            hasVendorPage: root.hasVendorPage
            vendorTitle: root.oemCenter?.vendorTabTitle ?? ""
            currentPageId: root.activePageId
            onPageRequested: pageId => root.navigate(pageId)
            onToggled: {
                if (root.uiPreferences)
                    root.uiPreferences.sidebarCompact = !root.uiPreferences.sidebarCompact;
                else
                    root.localCompactSidebar = !root.localCompactSidebar;
            }
        }

        component RetainedPage: Loader {
            required property string pageKey
            property bool visited: false
            readonly property bool current: pageStack.pageKey === pageKey
            active: current || visited
            onLoaded: visited = true
        }

        StackLayout {
            id: pageStack
            objectName: "applicationPages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.maximumWidth: Math.round(colors.metrics.workspaceContentMax * root.uiScale)
            Layout.alignment: Qt.AlignHCenter
            Layout.margins: Math.round(Style.RoTokens.spaceXl * root.uiScale)
            readonly property string pageKey: ["hardware", "power", "ecosystem"].includes(root.activePageId)
                ? "system" : root.activePageId
            currentIndex: Math.max(0, children.findIndex(page => page.pageKey === pageKey))
            Connections {
                target: root
                function onActivePageIdChanged() {
                    pageArrival.stop();
                    pageStack.opacity = 1;
                    if (Style.Motion.standardMs > 0 && !["overview", "cooling", "diagnostics"].includes(root.activePageId))
                        pageArrival.restart();
                }
            }
            Connections {
                target: Style.Motion
                function onFactorChanged() {
                    pageArrival.stop();
                    pageStack.opacity = 1;
                }
            }
            NumberAnimation {
                id: pageArrival
                target: pageStack
                property: "opacity"
                from: 0.88
                to: 1
                duration: Style.Motion.standardMs
                easing.type: Style.Motion.exitEasing
            }

            Pages.OverviewPage {
                property string pageKey: "overview"
                history: sharedHistory
                windowVisible: root.visiblePageId === "overview"
                preferences: root.uiPreferences
                diagnostics: root.diagnostics
                onOpenDiagnosticsRequested: root.navigate("diagnostics")
                aiRuntimeCenter: root.aiRuntimeCenter
                powerController: root.powerController
                onOpenPowerRequested: root.navigate("power")
                onOpenEcosystemRequested: root.navigate("ecosystem")
                theme: colors
                darkMode: root.darkMode
                showAdvancedInfo: root.showAdvancedInfo
                uiScale: root.uiScale
                cpuMonitor: root.cpuMonitor
                gpuMonitor: root.gpuMonitor
                ramMonitor: root.ramMonitor
                diskMonitor: root.diskMonitor
                networkMonitor: root.networkMonitor
                processMonitor: root.processMonitor
                healthGuard: root.healthGuard
                fanController: root.fanController
                serviceManager: root.serviceManager
                systemInfo: root.systemInfo
                ecosystemCenter: root.ecosystemCenter
                verifiedPowerProfile: root.verifiedPowerProfile
                onOpenMonitorRequested: view => {
                    root.navigate("telemetry");
                    if (liveMonitor.item)
                        liveMonitor.item.currentView = view || "cpu";
                }
                onOpenResourcesRequested: view => {
                    root.navigate("monitor");
                    if (resourcesPage.item)
                        resourcesPage.item.currentView = view || "processes";
                }
                onOpenServicesRequested: (statusFilter) => {
                    if (root.serviceManager)
                        root.serviceManager.openWithFilter("", statusFilter);
                    root.navigate("services");
                }
                onOpenLogsRequested: root.navigate("logs")
                onOpenSystemRequested: root.navigate("hardware")
                driverUpdatesAvailable: !!(root.driverCenter && root.driverCenter.anyUpdateAvailable)
                onOpenDriversRequested: root.navigate("drivers")
            }

            RetainedPage {
                pageKey: "diagnostics"
                sourceComponent: Pages.DiagnosticsPage {
                    theme: colors
                    uiScale: root.uiScale
                    diagnostics: root.diagnostics
                    windowVisible: root.visiblePageId === "diagnostics"
                    onOpenRelated: (route, rule, subject) => {
                        if (route === "services" && ["service.unit", "service.restart"].includes(rule) && subject)
                            root.serviceManager?.openService(subject);
                        if (route === "services" && rule === "service.inventory" && subject)
                            root.serviceManager?.openWithFilter(subject, "failed");
                        root.navigate(route);
                        if (route === "monitor" && resourcesPage.item)
                            resourcesPage.item.currentView = rule.startsWith("storage.") ? "storage" : "network";
                        if (route === "telemetry" && liveMonitor.item) {
                            liveMonitor.item.currentView = rule.startsWith("cpu.") ? "cpu"
                                : rule.startsWith("memory.") ? "memory" : "gpu";
                            if (rule === "gpu.telemetry" && subject)
                                liveMonitor.item.monitoredGpuId = subject;
                        }
                    }
                }
            }

            RetainedPage {
                pageKey: "drivers"
                sourceComponent: Pages.DriverPage {
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    nvidiaDetector: root.nvidiaDetector
                    nvidiaInstaller: root.nvidiaInstaller
                    nvidiaUpdater: root.nvidiaUpdater
                    driverCenter: root.driverCenter
                    ecosystemCenter: root.ecosystemCenter
                    systemInfo: root.systemInfo
                }
            }

            RetainedPage {
                id: liveMonitor
                pageKey: "telemetry"
                sourceComponent: Pages.MonitorPage {
                    sharedHistory: sharedHistory
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    systemInfo: root.systemInfo
                    cpuMonitor: root.cpuMonitor
                    gpuMonitor: root.gpuMonitor
                    ramMonitor: root.ramMonitor
                    fanController: root.fanController
                    powerController: root.powerController
                    healthGuard: root.healthGuard
                    uiPreferences: root.uiPreferences
                    windowVisible: root.visible && root.visibility !== Window.Minimized
                    diskMonitor: root.diskMonitor
                    networkMonitor: root.networkMonitor
                    nvidiaDetector: root.nvidiaDetector
                }
            }

            RetainedPage {
                pageKey: "cooling"
                sourceComponent: Pages.FanPage {
                    history: sharedHistory
                    controlConnection: root.controlConnection
                    windowVisible: root.visiblePageId === "cooling"
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    systemInfo: root.systemInfo
                    cpuMonitor: root.cpuMonitor
                    gpuMonitor: root.gpuMonitor
                    fanController: root.fanController
                }
            }

            RetainedPage {
                pageKey: "system"
                sourceComponent: Pages.SystemPage {
                    section: root.systemSection
                    gameModeStatus: root.gameModeStatus
                    applicationProfileManager: root.applicationProfileManager
                    gameModeVisible: root.visiblePageId === "power"
                    verifiedPowerProfile: root.verifiedPowerProfile
                    controlClient: root.controlClient
                    serviceManager: root.serviceManager
                    aiRuntimeCenter: root.aiRuntimeCenter
                    oemCenter: root.oemCenter
                    onOpenAiRequested: root.navigate("local-ai")
                    onOpenOemRequested: root.navigate("oem")
                    windowVisible: root.visiblePageId === "power"
                    onOpenPowerRequested: root.navigate("power")
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    deviceManagement: root.deviceManagement
                    driverCenter: root.driverCenter
                    ecosystemCenter: root.ecosystemCenter
                    systemInfo: root.systemInfo
                    cpuMonitor: root.cpuMonitor
                    gpuMonitor: root.gpuMonitor
                    ramMonitor: root.ramMonitor
                    nvidiaDetector: root.nvidiaDetector
                    powerController: root.powerController
                }
            }

            RetainedPage {
                id: resourcesPage
                pageKey: "monitor"
                sourceComponent: Pages.SystemMonitorPage {
                    gameModeStatus: root.processGameModeStatus
                    applicationProfileManager: root.applicationProfileManager
                    gameModeVisible: root.visiblePageId === "monitor"
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    processMonitor: root.processMonitor
                    windowVisible: root.visiblePageId === "monitor"
                    onOpenLogsRequested: serviceId => {
                        root.logManager?.openForService(serviceId);
                        root.navigate("logs");
                    }
                    diskMonitor: root.diskMonitor
                    deviceManagement: root.deviceManagement
                    networkMonitor: root.networkMonitor
                    uiPreferences: root.uiPreferences
                    onOpenServiceRequested: (serviceId) => {
                        if (root.serviceManager)
                            root.serviceManager.openService(serviceId);
                        root.navigate("services");
                    }
                }
            }

            RetainedPage {
                pageKey: "services"
                sourceComponent: Pages.ServicesPage {
                    objectName: "servicesPage"
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    serviceManager: root.serviceManager
                    onOpenLogsRequested: (serviceId) => {
                        if (root.logManager)
                            root.logManager.openForService(serviceId);
                        root.navigate("logs");
                    }
                }
            }

            RetainedPage {
                pageKey: "logs"
                sourceComponent: Pages.LogsPage {
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    logManager: root.logManager
                    serviceManager: root.serviceManager
                    systemInfo: root.systemInfo
                    onBackToServicesRequested: root.navigate("services")
                }
            }

            RetainedPage {
                pageKey: "local-ai"
                sourceComponent: Pages.AiRuntimePage {
                    objectName: "aiRuntimePage"
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    active: root.visiblePageId === "local-ai"
                    aiRuntimeCenter: root.aiRuntimeCenter
                    diagnostics: root.diagnostics
                }
            }

            RetainedPage {
                pageKey: "oem"
                sourceComponent: Pages.VendorDevicePage {
                    objectName: "vendorDevicePage"
                    theme: colors
                    darkMode: root.darkMode
                    showAdvancedInfo: root.showAdvancedInfo
                    uiScale: root.uiScale
                    active: root.visiblePageId === "oem"
                    oemCenter: root.oemCenter
                    deviceManagement: root.deviceManagement
                    systemInfo: root.systemInfo
                }
            }

            Pages.SettingsPage {
                property string pageKey: "settings"
                theme: colors
                uiScale: root.uiScale
                preferences: root.uiPreferences
                languageManager: root.languageManager
            }
        }
    }
}
