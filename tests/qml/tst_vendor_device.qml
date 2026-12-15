import QtQuick
import QtTest
import "../../src/qml" as App
import "../../src/qml/pages" as Pages
import "../../src/qml/style" as Style

TestCase {
    id: testCase
    name: "VendorDevicePage"
    when: windowShown
    width: 960
    height: 760

    Style.Theme { id: testTheme }

    QtObject {
        id: mockOemCenter
        property bool showVendorTab: true
        property string vendorTabTitle: "ASUS Device Center"
        property string vendorId: "asus"
        property bool busy: false
        property int refreshCalls: 0
        property var identity: ({
            canonicalVendorId: "asus",
            canonicalVendorName: "ASUS",
            sysVendorNormalized: "ASUS",
            productModel: "ROG Zephyrus G14",
            productFamily: "ROG",
            boardVendorNormalized: "ASUS",
            boardName: "GA402XV",
            biosVendor: "American Megatrends",
            biosVersion: "316",
            deviceClass: "laptop",
            detectionSource: "dmi_sysfs",
            detectionConfidence: "high"
        })
        property var activeProvider: ({
            providerId: "oem.asus",
            vendorId: "asus",
            displayName: "ASUS Device Center",
            status: "ready",
            activeKernelDriver: "asus_nb_wmi",
            statusSummary: "ASUS provider active via asus_nb_wmi.",
            missingDependencies: ["Optional community tool: supergfxctl"]
        })
        property var performanceProfile: ({
            status: "read_only",
            currentProfile: "balanced",
            availableProfiles: ["quiet", "balanced", "performance"],
            canControl: false,
            reason: "Read-only; power-profiles-daemon inactive."
        })
        property var batteryManagement: ({
            batteryPresent: true,
            chargeLimitStatus: "read_only",
            chargeEndThreshold: 80,
            protectionStatus: "unsupported",
            protectionMode: "",
            reason: "Read-only kernel threshold."
        })
        property var capabilities: [
            {
                id: "platform_performance_profile",
                label: "Platform Performance Profile",
                status: "read_only",
                currentValue: "balanced",
                source: "sysfs:/sys/firmware/acpi/platform_profile",
                reason: ""
            },
            {
                id: "rgb_lighting",
                label: "RGB / Aura Lighting",
                status: "unsupported",
                currentValue: "",
                source: "",
                reason: "No RGB sysfs interface detected."
            }
        ]
        property var tools: [
            {
                id: "asusctl",
                displayName: "asusctl (asus-linux)",
                installStatus: "installed",
                version: "6.0.12",
                serviceStatus: "active",
                compatibilityStatus: "compatible",
                compatibilityReason: "Vendor identity and kernel driver match."
            }
        ]
        property var packageRecommendations: []
        property var keyboardBacklight: ({
            status: "read_only",
            deviceId: "asus::kbd_backlight",
            currentLevel: 2,
            maxLevel: 3,
            canControl: false,
            reason: "Read-only LED detection."
        })
        property var cooling: ({
            fanProfileStatus: "read_only",
            currentFanProfile: "Balanced",
            recommendedToolId: "rog-control-center",
            sensorCount: 4,
            sensorSummary: "4 sensor(s)",
            fanControllerBoundaryNote: "Managed separately from FanController."
        })
        property var graphics: ({
            modeStatus: "read_only",
            topology: "hybrid_igpu_dgpu",
            sessionType: "wayland",
            muxStatus: "read_only",
            muxMode: "Hybrid / Optimus",
            recommendedToolId: "rog-control-center",
            controlBoundaryNote: "GPU monitoring selection never changes control target."
        })
        property var lastActionResult: ({})
        property bool actionBusy: false
        property string lastProfileSet: ""
        property int lastBatteryLimitSet: -1
        property int lastKbdLevelSet: -1
        property string lastLaunchedTool: ""
        property string lastRoStorePackage: ""
        property var roStoreBoundary: ({
            available: false,
            status: "not_integrated",
            reason: "RO Store IPC contract is not yet integrated."
        })
        function refreshAsync(force) {
            ++refreshCalls;
        }
        function setPerformanceProfileAsync(profile, confirmed) {
            if (confirmed) lastProfileSet = profile;
        }
        function setBatteryChargeLimitAsync(percent, confirmed) {
            if (confirmed) lastBatteryLimitSet = percent;
        }
        function setKeyboardBacklightLevelAsync(level, confirmed) {
            if (confirmed) lastKbdLevelSet = level;
        }
        function launchVendorTool(toolId, confirmed) {
            if (confirmed) lastLaunchedTool = toolId;
            return ({ success: confirmed, status: confirmed ? "launched" : "rejected" });
        }
        function requestRoStorePackageHandoff(pkgId, confirmed) {
            if (confirmed) lastRoStorePackage = pkgId;
            return ({ success: confirmed, status: confirmed ? "launched" : "rejected" });
        }
    }

    QtObject {
        id: mockDeviceManagement
        property string lastRequestedProfile: ""
        function setPowerProfile(profile) {
            lastRequestedProfile = profile;
        }
    }

    Component {
        id: vendorPageComp
        Pages.VendorDevicePage {
            anchors.fill: parent
            theme: testTheme
            active: true
            oemCenter: mockOemCenter
            deviceManagement: mockDeviceManagement
        }
    }

    QtObject {
        id: emptyNvidia
        property bool gpuFound: false
        property bool updateAvailable: false
        property bool secureBootEnabled: false
        property bool secureBootKnown: false
        property bool busy: false
        property string driverVersion: ""
        property string activeDriver: ""
        property string currentVersion: ""
        property string latestVersion: ""
        property string displayAdapterName: ""
        property var availableVersions: []
        property string sessionType: ""
        property string installedDriverSource: ""
        property string proprietaryAgreementText: ""
        signal progressMessage(string message)
        signal installFinished(bool success, string message)
        signal removeFinished(bool success, string message)
        signal checkFinished(bool success, string message)
        signal updateFinished(bool success, string message)
        function refresh() {}
        function refreshProprietaryAgreement() {}
    }

    QtObject {
        id: emptyLogs
        property int entryCount: 0
        property string state: "idle"
        property string cursorErrorMessage: ""
        property bool hasService: false
        property bool loading: false
        property bool loadingOlder: false
        property bool hasMore: false
        property bool cursorInvalidated: false
        property string lastService: ""
        function openForService(serviceId) { lastService = serviceId; }
    }

    Component {
        id: mainWindowComponent
        App.Main {
            width: 960
            height: 600
            nvidiaDetector: emptyNvidia
            nvidiaInstaller: emptyNvidia
            nvidiaUpdater: emptyNvidia
            oemCenter: mockOemCenter
            cpuMonitor: null
            gpuMonitor: null
            ramMonitor: null
            processMonitor: null
            diskMonitor: null
            networkMonitor: null
            serviceManager: null
            logManager: emptyLogs
            fanController: null
            powerController: null
            healthGuard: null
            systemInfo: null
            languageManager: null
            uiPreferences: null
        }
    }

    Component {
        id: controlClientFixture
        QtObject {
            property string connectionState: "unavailable"
            property int requests: 0
            function probeConnection() {
                ++requests;
                connectionState = "connecting";
            }
        }
    }

    function test_controlStatusRetryAndRapidNavigation() {
        const client = createTemporaryObject(controlClientFixture, testCase);
        const window = createTemporaryObject(mainWindowComponent, null, {controlClient: client});
        verify(window);
        window.requestActivate();
        tryCompare(window, "active", true);
        compare(window.header, null);
        compare(findChild(window, "controlServiceRetry"), null);
        window.navigate("diagnostics");
        const retry = findChild(window, "controlServiceRetry");
        verify(retry.visible && retry.enabled);
        retry.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        compare(client.requests, 1);
        verify(!retry.enabled);
        keyClick(Qt.Key_Space);
        compare(client.requests, 1);
        client.connectionState = "connected";
        verify(!retry.visible);

        const stack = findChild(window, "applicationPages");
        window.navigate("power");
        window.navigate("telemetry");
        window.navigate("services");
        window.navigate("diagnostics");
        compare(window.activePageId, "diagnostics");
        compare(window.systemSection, "power");
        compare(stack.opacity, 1);
        window.navigate("settings");
        tryCompare(stack, "opacity", 1);
        window.close();
    }

    function test_mainNavigationOnNarrowWindowWithDynamicVendor() {
        mockOemCenter.vendorTabTitle = "ASUS Republic of Gamers – Advanced Device Center";
        const window = createTemporaryObject(mainWindowComponent, null);
        verify(window);
        const sidebar = findChild(window, "navigationSidebar");
        const vendor = sidebar?.entryFor("oem");
        verify(!findChild(window, "liveTelemetryPage"));
        verify(!findChild(window, "servicesPage"));
        const overview = findChild(window, "overviewPage");
        const history = findChild(window, "sharedTelemetryHistory");
        verify(sidebar, "sidebar");
        verify(vendor, "OEM entry");
        verify(overview, "Overview");
        verify(history, "shared history");
        compare(vendor.title, mockOemCenter.vendorTabTitle);

        const pages = ["overview", "hardware", "monitor", "telemetry", "drivers",
                       "cooling", "power", "oem", "local-ai", "services", "logs",
                       "ecosystem", "settings"];
        for (const pageId of pages) {
            const entry = sidebar.entryFor(pageId);
            verify(entry && entry.visible && entry.enabled);
            entry.clicked();
            compare(window.activePageId, pageId);
            verify(entry.selected);
            compare(history.active, ["overview", "telemetry", "cooling"].includes(pageId));
        }
        window.navigate("oem");
        const vendorPage = findChild(window, "vendorDevicePage");
        const vendorHeader = findChild(vendorPage, "vendorHeaderCard");
        const capabilities = findChild(vendorPage, "vendorCapabilitiesCard");
        verify(vendorHeader && capabilities);
        vendorPage.currentView = "capabilities";
        tryVerify(() => capabilities.visible && capabilities.y >= vendorHeader.y + vendorHeader.height
                      && capabilities.y - vendorHeader.y - vendorHeader.height <= testTheme.tokens.spaceMd);
        mockOemCenter.showVendorTab = false;
        compare(window.activePageId, "overview");
        tryVerify(() => !vendor.visible);
        window.navigate("oem");
        compare(window.activePageId, "overview");
        mockOemCenter.showVendorTab = true;
        compare(window.activePageId, "overview");
        tryVerify(() => vendor.visible);

        window.navigate("local-ai");
        verify(findChild(window, "aiRuntimePage").active);
        window.navigate("invalid");
        verify(overview.visible);
        findChild(window, "overviewCpuCard").clicked();
        compare(window.activePageId, "telemetry");
        compare(window.telemetryView, "cpu");
        window.navigate("overview");
        findChild(window, "overviewMemoryCard").clicked();
        compare(window.telemetryView, "memory");
        window.navigate("overview");
        findChild(window, "overviewStorageCard").clicked();
        compare(window.activePageId, "monitor");
        compare(window.monitorView, "storage");
        window.navigate("overview");
        findChild(window, "overviewOpenProcessesButton").clicked();
        compare(window.activePageId, "monitor");
        window.navigate("overview");
        findChild(window, "overviewOpenAllServicesButton").clicked();
        compare(window.activePageId, "services");
        findChild(window, "servicesPage").openLogsRequested("fixture.service");
        compare(emptyLogs.lastService, "fixture.service");
        compare(window.activePageId, "logs");

        const toggle = findChild(window, "sidebarToggle");
        window.width = 1440;
        tryCompare(sidebar, "compact", false);
        const wide = sidebar.width;
        window.requestActivate();
        tryCompare(window, "active", true);
        toggle.forceActiveFocus(Qt.TabFocusReason);
        verify(toggle.visualFocus);
        keyClick(Qt.Key_Space);
        tryCompare(sidebar, "compact", true);
        tryVerify(() => sidebar.width < wide);
        keyClick(Qt.Key_Space);
        tryCompare(sidebar, "compact", false);

        window.navigate("overview");
        const grid = findChild(window, "overviewMetricGrid");
        const sections = findChild(window, "overviewSectionGrid");
        tryCompare(grid, "columns", 4);
        tryCompare(sections, "columns", 2);
        window.width = 3840;
        window.height = 2160;
        const cap = 1440 * overview.uiScale;
        const workspace = findChild(window, "applicationPages");
        tryVerify(() => Math.abs(workspace.width - 1920 * overview.uiScale) < 1);
        tryVerify(() => Math.abs(grid.width - cap) < 1);
        tryVerify(() => Math.abs(sections.width - cap) < 1);
        verify(findChild(window, "overviewCpuCard").width < cap / 4);
        window.width = 1024;
        tryCompare(grid, "columns", 2);
        tryCompare(sections, "columns", 1);
        window.hide();
        compare(window.visiblePageId, "");
        verify(!history.active);
        window.close();
    }

    function test_dialogEscapeAndNavigationWithReducedMotion() {
        const preferences = createTemporaryQmlObject(
            'import QtQuick; QtObject { property bool reducedMotion: true; property real animationDurationFactor: 1 }',
            testCase);
        const window = createTemporaryObject(mainWindowComponent, null, {uiPreferences: preferences});
        window.requestActivate();
        tryCompare(window, "active", true);
        tryCompare(Style.Motion, "fastMs", 0);
        window.navigate("oem");
        const page = findChild(window, "vendorDevicePage");
        verify(page);
        const dialog = findChild(page, "vendorActionConfirmDialog");
        verify(dialog);
        mockOemCenter.lastBatteryLimitSet = -1;

        page.requestConfirmation("battery_limit", "Confirmation", "Fixture action", 60);
        tryVerify(() => dialog.opened && dialog.activeFocus);
        keyClick(Qt.Key_Escape);
        tryVerify(() => !dialog.visible);
        compare(mockOemCenter.lastBatteryLimitSet, -1);

        page.requestConfirmation("battery_limit", "Confirmation", "Fixture action", 60);
        tryVerify(() => dialog.opened);
        window.navigate("settings");
        tryVerify(() => !dialog.visible);
        compare(mockOemCenter.lastBatteryLimitSet, -1);

        window.navigate("oem");
        page.requestConfirmation("battery_limit", "Confirmation", "Fixture action", 60);
        tryVerify(() => dialog.opened && dialog.opacity === 1);
        dialog.accept();
        compare(mockOemCenter.lastBatteryLimitSet, 60);
        window.close();
    }

    function init() {
        mockOemCenter.showVendorTab = true;
        mockOemCenter.vendorTabTitle = "ASUS Device Center";
        mockOemCenter.performanceProfile = {
            status: "read_only",
            currentProfile: "balanced",
            availableProfiles: ["quiet", "balanced", "performance"],
            canControl: false,
            reason: "Read-only; power-profiles-daemon inactive."
        };
        mockOemCenter.batteryManagement = {
            batteryPresent: true,
            batteryName: "BAT0",
            chargeLimitStatus: "read_only",
            chargeEndThreshold: 80,
            canControlChargeLimit: false,
            protectionStatus: "unsupported",
            protectionMode: "",
            reason: "Read-only kernel threshold."
        };
        mockOemCenter.roStoreBoundary = {
            available: false,
            status: "not_integrated",
            reason: "RO Store IPC contract is not yet integrated."
        };
        mockOemCenter.packageRecommendations = [];
        mockOemCenter.lastActionResult = ({});
        mockOemCenter.actionBusy = false;
    }

    function test_rendersVendorIdentityAndDisablesReadOnlyProfileControls() {
        const page = createTemporaryObject(vendorPageComp, testCase);
        verify(page);

        const title = findChild(page, "vendorPageTitle");
        verify(title);
        compare(title.text, "ASUS Device Center");

        const profileLabel = findChild(page, "vendorCurrentProfileLabel");
        verify(profileLabel);
        verify(profileLabel.text.includes("balanced"));

        // Performance profile is read_only (canControl === false), so control is disabled.
        verify(!page.canControlPerformanceProfile());

        // Switching to controllable mode enables safe existing control path.
        mockOemCenter.performanceProfile = {
            status: "supported",
            currentProfile: "balanced",
            availableProfiles: ["quiet", "balanced", "performance"],
            canControl: true,
            reason: "Managed via power-profiles-daemon."
        };
        verify(page.canControlPerformanceProfile());

        const batLabel = findChild(page, "vendorBatteryChargeLimitLabel");
        verify(batLabel);
        verify(batLabel.text.includes("80%"));

        const roNote = findChild(page, "vendorRoStoreNote");
        verify(roNote);
        verify(roNote.text.includes("not_integrated"));

        // Verify refresh button triggers async refresh without polling timers.
        waitForRendering(page);
        const refreshBtn = findChild(page, "vendorRefreshButton");
        verify(refreshBtn);
        const before = mockOemCenter.refreshCalls;
        refreshBtn.clicked();
        compare(mockOemCenter.refreshCalls, before + 1);
    }

    function test_unsupportedCapabilitiesAreNeverEnabledButtons() {
        const page = createTemporaryObject(vendorPageComp, testCase);
        verify(page);

        // With canControl === false, status labels reflect read_only / unsupported honestly.
        mockOemCenter.performanceProfile = {
            status: "unsupported",
            currentProfile: "",
            availableProfiles: [],
            canControl: false,
            reason: "Not supported on this platform."
        };
        verify(!page.canControlPerformanceProfile());
        compare(page.statusLabel("unsupported"), "Unsupported");
        compare(page.statusLabel("unavailable"), "Unavailable");
        compare(page.statusLabel("unknown"), "Unknown");
        compare(page.statusLabel("read_only"), "Read-Only");

    }

    function test_controlsToolLaunchAndRoStoreRequireExplicitConfirmation() {
        mockOemCenter.lastProfileSet = "";
        mockOemCenter.lastBatteryLimitSet = -1;
        mockOemCenter.lastKbdLevelSet = -1;
        mockOemCenter.lastLaunchedTool = "";
        mockOemCenter.lastRoStorePackage = "";
        mockOemCenter.batteryManagement = {
            batteryPresent: true,
            batteryName: "BAT0",
            chargeLimitStatus: "supported",
            chargeEndThreshold: 80,
            canControlChargeLimit: true,
            protectionStatus: "unsupported",
            protectionMode: "",
            reason: "Controlled via asusd D-Bus."
        };
        mockOemCenter.keyboardBacklight = {
            status: "supported",
            deviceId: "asus::kbd_backlight",
            currentLevel: 1,
            maxLevel: 3,
            canControl: true,
            reason: "Controlled via UPower KbdBacklight."
        };
        mockOemCenter.tools = [
            {
                id: "rog-control-center",
                displayName: "ROG Control Center",
                installStatus: "installed",
                version: "6.0.12",
                serviceStatus: "active",
                compatibilityStatus: "compatible",
                compatibilityReason: "Compatible",
                canLaunch: true,
                versionMismatch: false,
                sessionAvailabilityReason: "Ready in Wayland session."
            }
        ];
        mockOemCenter.roStoreBoundary = {
            available: true,
            status: "launch_app_only",
            reason: "Ro-Store installed; app launch only."
        };
        mockOemCenter.packageRecommendations = [
            {
                toolId: "asusctl",
                packageId: "asusctl",
                packageIdValid: true,
                distroRepoAvailability: "third_party_copr",
                roRepoRequired: true,
                license: "MPL-2.0",
                handoffReason: "Opens Ro-Store."
            },
            {
                toolId: "fw-ectool",
                packageId: "unknown",
                packageIdValid: false,
                distroRepoAvailability: "upstream_only",
                roRepoRequired: true,
                license: "BSD-3-Clause",
                handoffReason: "Unknown package ID."
            }
        ];

        const page = createTemporaryObject(vendorPageComp, testCase);
        verify(page);
        waitForRendering(page);

        verify(page.canControlBatteryLimit());
        verify(page.canControlKeyboardBacklight());
        verify(page.canLaunchToolId("rog-control-center"));

        // Clicking battery 60% opens confirmation dialog; does NOT apply until accepted
        const batBtn = findChild(page, "batteryLimitButton_60");
        verify(batBtn);
        verify(batBtn.enabled);
        batBtn.clicked();
        compare(mockOemCenter.lastBatteryLimitSet, -1);
        const dialog = findChild(page, "vendorActionConfirmDialog");
        verify(dialog);
        tryVerify(() => dialog.opened);
        dialog.accept();
        compare(mockOemCenter.lastBatteryLimitSet, 60);

        // Clicking keyboard level 3 requires confirmation
        const kbdBtn = findChild(page, "kbdLevelButton_3");
        verify(kbdBtn);
        verify(kbdBtn.enabled);
        kbdBtn.clicked();
        compare(mockOemCenter.lastKbdLevelSet, -1);
        dialog.accept();
        compare(mockOemCenter.lastKbdLevelSet, 3);

        // Launching verified vendor tool requires confirmation
        const launchBtn = findChild(page, "launchToolButton_rog-control-center");
        verify(launchBtn);
        verify(launchBtn.enabled);
        launchBtn.clicked();
        compare(mockOemCenter.lastLaunchedTool, "");
        dialog.accept();
        compare(mockOemCenter.lastLaunchedTool, "rog-control-center");

        // Ro-Store handoff enabled for valid packageId, disabled for unknown packageId
        const validRoBtn = findChild(page, "roStoreHandoffButton_asusctl");
        verify(validRoBtn);
        verify(validRoBtn.enabled);
        validRoBtn.clicked();
        compare(mockOemCenter.lastRoStorePackage, "");
        dialog.accept();
        compare(mockOemCenter.lastRoStorePackage, "asusctl");

        const invalidRoBtn = findChild(page, "roStoreHandoffButton_fw-ectool");
        verify(invalidRoBtn);
        verify(!invalidRoBtn.enabled);
    }

    function test_actionFeedbackBannerShowsVerificationErrors() {
        mockOemCenter.lastActionResult = {
            success: false,
            status: "verification_failed",
            message: "Requested 'performance', but daemon reported 'balanced'.",
            errorDetail: "D-Bus state mismatch"
        };
        const page = createTemporaryObject(vendorPageComp, testCase);
        verify(page);
        waitForRendering(page);

        const banner = findChild(page, "vendorActionFeedbackBanner");
        verify(banner);
        verify(page.hasActionFeedback);
        const label = findChild(page, "vendorActionFeedbackLabel");
        verify(label);
        verify(label.text.includes("balanced"));
        verify(label.text.includes("D-Bus state mismatch"));
    }
}
