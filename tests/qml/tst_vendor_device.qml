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
        property string vendorId: "asus"
        property bool busy: false
        property int refreshCalls: 0
        property var identity
        property var activeProvider: ({vendorName: "ASUS", activeKernelDriver: "asus_nb_wmi"})
        property var batteryManagement
        property var keyboardBacklight
        property var cooling
        property var graphics
        property var capabilities: [
            {id: "platform_performance_profile", status: "supported", controlMode: "native_control"},
            {id: "rgb_lighting", status: "unsupported", controlMode: "unsupported"}
        ]
        property var tools
        property var packageRecommendations
        property var roStoreBoundary
        property var lastActionResult
        property bool actionBusy
        property var requests: []

        function request(what, confirmed) {
            verify(confirmed);
            requests = requests.concat([what]);
        }
        function refreshAsync(force) { ++refreshCalls; }
        function setBatteryChargeLimitAsync(percent, confirmed) { request("battery " + percent, confirmed); }
        function setKeyboardBacklightLevelAsync(level, confirmed) { request("keyboard " + level, confirmed); }
        function launchVendorTool(toolId, confirmed) { request("open " + toolId, confirmed); }
        function requestRoStorePackageHandoff(packageId, confirmed) { request("store " + packageId, confirmed); }
    }

    QtObject {
        id: mockDeviceManagement
        property var power
        property int refreshes: 0
        property string lastRequestedProfile: ""
        function refreshPower() { ++refreshes; }
        function setPowerProfile(profile) { lastRequestedProfile = profile; }
    }

    // An ASUS laptop on which every setting can be changed.
    function init() {
        mockOemCenter.showVendorTab = true;
        mockOemCenter.vendorId = "asus";
        mockOemCenter.identity = {
            canonicalVendorName: "ASUS", productModel: "ROG Zephyrus G14", boardVendorNormalized: "ASUS",
            boardName: "GA402XV", biosVersion: "316", detectionSource: "dmi_sysfs"
        };
        mockOemCenter.batteryManagement = {batteryPresent: true, chargeEndThreshold: 80, canControlChargeLimit: true, protectionMode: ""};
        mockOemCenter.keyboardBacklight = {currentLevel: 1, maxLevel: 3, canControl: true};
        mockOemCenter.cooling = {currentFanProfile: "Balanced"};
        mockOemCenter.graphics = {muxMode: "Hybrid / Optimus", recommendedToolId: "rog-control-center"};
        mockOemCenter.tools = [
            tool("asusctl", {displayName: "asusctl (asus-linux)", version: "6.0.12"}),
            tool("rog-control-center", {displayName: "ROG Control Center", desktopId: "rog-control-center.desktop", canLaunch: true}),
            tool("mcontrolcenter", {vendorId: "msi", hardwareCompatible: false})
        ];
        mockOemCenter.packageRecommendations = [];
        mockOemCenter.roStoreBoundary = {available: true, status: "launch_app_only"};
        mockOemCenter.lastActionResult = {};
        mockOemCenter.actionBusy = false;
        mockOemCenter.requests = [];
        mockDeviceManagement.power = {sampledAtUtcMs: 1, activeProfile: "balanced", profiles: ["power-saver", "balanced", "performance"]};
        mockDeviceManagement.lastRequestedProfile = "";
    }

    function tool(id, more) {
        return Object.assign({id, displayName: id, vendorId: "asus", hardwareCompatible: true, installStatus: "installed",
                              version: "", canLaunch: false}, more ?? {});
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
        const maker = "ASUS Republic of Gamers – Advanced Device Center";
        mockOemCenter.identity = Object.assign({}, mockOemCenter.identity, {canonicalVendorName: maker});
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
        compare(vendor.title, maker + " settings");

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
        const programs = findChild(vendorPage, "vendorToolsCard");
        const capabilities = findChild(vendorPage, "vendorCapabilitiesCard");
        verify(programs && capabilities);
        vendorPage.currentView = "capabilities";
        tryVerify(() => capabilities.visible && capabilities.y >= programs.y + programs.height
                      && capabilities.y - programs.y - programs.height <= testTheme.tokens.spaceMd);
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
        const diagnostics = createTemporaryQmlObject(
            'import QtQuick; QtObject { property string thermalState: "normal"; property var checks: []; property var events: [];' +
            ' property var counts: ({}); function refresh() {} function reportPreview() { return "{}"; } }', testCase);
        const window = createTemporaryObject(mainWindowComponent, null, {uiPreferences: preferences, diagnostics: diagnostics});
        window.requestActivate();
        tryCompare(window, "active", true);
        tryCompare(Style.Motion, "fastMs", 0);
        window.navigate("diagnostics");
        const page = findChild(window, "diagnosticsPage");
        verify(page);
        const dialog = findChild(page, "diagnosticsReportDialog");
        verify(dialog);

        page.openReport();
        tryVerify(() => dialog.opened && dialog.activeFocus);
        keyClick(Qt.Key_Escape);
        tryVerify(() => !dialog.visible);

        page.openReport();
        tryVerify(() => dialog.opened && dialog.opacity === 1);
        window.navigate("settings");
        tryVerify(() => !dialog.visible);
        window.close();
    }

    function test_pagesOpenTheServiceTheyName() {
        const services = createTemporaryQmlObject(
            'import QtQuick; QtObject { property string providerState: "idle"; property bool loading: false;' +
            ' property var selectedAction: ({}); property var detail: null; property string opened;' +
            ' function refresh() {} function openService(id) { opened = id; } }', testCase);
        const window = createTemporaryObject(mainWindowComponent, null, {serviceManager: services});
        window.navigate("diagnostics");
        findChild(window, "diagnosticsPage").openRelated("services", "control.connection", "");
        compare(services.opened, "system:ro-control.service");
        compare(window.activePageId, "services");
        window.navigate("oem");
        findChild(window, "vendorDevicePage").openPowerServiceRequested();
        compare(services.opened, "system:tuned-ppd.service");
        compare(window.activePageId, "services");
        window.close();
    }

    function test_everySettingIsReadableAtAGlance() {
        const openings = [mockOemCenter.refreshCalls, mockDeviceManagement.refreshes];
        const page = createTemporaryObject(vendorPageComp, testCase.parent);
        verify(page);
        // Keys and other programs change these settings too.
        verify(mockOemCenter.refreshCalls > openings[0] && mockDeviceManagement.refreshes > openings[1]);

        compare(findChild(page, "vendorPageTitle").title, "ASUS ROG Zephyrus G14");
        verify(findChild(page, "profileOption-balanced").selected);
        compare(findChild(page, "vendorBatteryCard").headline, "Charging stops at 80%");
        compare(findChild(page, "vendorBatteryCard").note, "");
        verify(findChild(page, "batteryLimitButton_80").selected);
        compare(findChild(page, "vendorKeyboardCard").reading, "Low");
        verify(findChild(page, "kbdLevelButton_1").selected);
        compare(findChild(page, "vendorCoolingCard").headline, "The fans run balanced");
        compare(findChild(page, "vendorGraphicsCard").headline, "The fast card only works when needed");
        verify(!findChild(page, "vendorActionFeedbackBanner").visible);

        const refreshes = mockOemCenter.refreshCalls;
        findChild(page, "vendorRefreshButton").clicked();
        compare(mockOemCenter.refreshCalls, refreshes + 1);
    }

    function test_oneClickChangesASetting() {
        const page = createTemporaryObject(vendorPageComp, testCase.parent);
        const battery = findChild(page, "batteryLimitButton_60");
        const keyboard = findChild(page, "kbdLevelButton_3");
        verify(battery.enabled && keyboard.enabled);
        battery.clicked();
        keyboard.clicked();
        findChild(findChild(page, "vendorGraphicsCard"), "statusCardAction").clicked();
        findChild(page, "launchToolButton_rog-control-center").clicked();
        compare(mockOemCenter.requests, ["battery 60", "keyboard 3", "open rog-control-center", "open rog-control-center"]);
        findChild(page, "profileOption-performance").clicked();
        compare(mockDeviceManagement.lastRequestedProfile, "performance");

        // What already applies is not requested again.
        mockOemCenter.requests = [];
        findChild(page, "batteryLimitButton_80").clicked();
        findChild(page, "kbdLevelButton_1").clicked();
        compare(mockOemCenter.requests, []);
        // One change at a time.
        mockOemCenter.actionBusy = true;
        verify(!battery.enabled && !keyboard.enabled);
    }

    function test_fansAreReadAgainAfterAModeChange() {
        const page = createTemporaryObject(vendorPageComp, testCase.parent);
        const readings = mockOemCenter.refreshCalls;
        mockDeviceManagement.power = Object.assign({}, mockDeviceManagement.power, {activeProfile: "performance"});
        // They take on the new mode a moment later.
        compare(mockOemCenter.refreshCalls, readings);
        tryCompare(mockOemCenter, "refreshCalls", readings + 1, 3000);
    }

    function test_whatCannotBeChangedSaysWhy() {
        mockOemCenter.batteryManagement = {batteryPresent: true, chargeEndThreshold: 80, canControlChargeLimit: false};
        mockOemCenter.keyboardBacklight = {currentLevel: 0, maxLevel: 3, canControl: false};
        mockDeviceManagement.power = {sampledAtUtcMs: 1, profiles: []};
        const page = createTemporaryObject(vendorPageComp, testCase.parent);
        const battery = findChild(page, "vendorBatteryCard");
        verify(!findChild(page, "batteryLimitButton_60").enabled);
        mockOemCenter.tools = [tool("asusctl", {serviceStatus: "inactive"})];
        verify(battery.note.includes("asusd"));
        // A service that did not answer in time may well be running.
        mockOemCenter.tools = [tool("asusctl", {serviceStatus: "unknown"})];
        compare(battery.note, "It cannot be changed at the moment.");
        // Without it, the desktop's own setting remains.
        mockOemCenter.tools = [tool("asusctl", {serviceStatus: "inactive", installStatus: "not_installed"})];
        verify(battery.note.includes("system settings"));
        const keyboard = findChild(page, "vendorKeyboardCard");
        verify(!findChild(page, "kbdLevelButton_3").enabled);
        compare(keyboard.headline, "The light is off");
        verify(keyboard.note.length > 0);
        verify(!findChild(page, "profileOption-balanced"));

        mockOemCenter.batteryManagement = {batteryPresent: true, chargeEndThreshold: -1};
        compare(battery.headline, "This computer has no charge limit");
        verify(!findChild(page, "batteryLimitButton_60").visible);
        mockOemCenter.batteryManagement = {batteryPresent: false};
        verify(!battery.visible);
        compare(page.statusLabel("read_only"), "Shown only");
        compare(page.statusLabel("unsupported"), "Not on this computer");
        compare(page.statusLabel("unknown"), "Unknown");
    }

    function test_otherMakersUseTheirOwnWords() {
        mockOemCenter.vendorId = "lenovo";
        mockOemCenter.identity = {canonicalVendorName: "Lenovo", productModel: "Lenovo Yoga Slim 7"};
        mockOemCenter.batteryManagement = {batteryPresent: true, chargeEndThreshold: -1, canControlChargeLimit: false,
                                           protectionMode: "Conservation Mode On"};
        mockOemCenter.graphics = {muxMode: "Render offload: supported"};
        const page = createTemporaryObject(vendorPageComp, testCase.parent);
        // The model already carries the maker's name.
        compare(findChild(page, "vendorPageTitle").title, "Lenovo Yoga Slim 7");
        const battery = findChild(page, "vendorBatteryCard");
        compare(battery.headline, "Charging stops early");
        verify(battery.note.length > 0 && !battery.note.includes("asusd"));
        mockOemCenter.batteryManagement = Object.assign({}, mockOemCenter.batteryManagement, {protectionMode: "Conservation Mode Off"});
        compare(battery.headline, "The battery is charged completely");
        // Nothing can be chosen here, so nothing is offered.
        const graphics = findChild(page, "vendorGraphicsCard");
        compare(graphics.note, "");
        compare(graphics.actionText, "");
        mockOemCenter.graphics = {muxMode: "dGPU Disabled (Eco)"};
        compare(graphics.headline, "The fast card is switched off");
        compare(page.fanSentence("silent"), "The fans run quietly");
        compare(page.fanSentence("full-speed"), "The fans cool as much as they can");
        compare(page.fanSentence("3"), "The fans follow a fixed setting");

        mockOemCenter.identity = {canonicalVendorName: "ASUS", productModel: "ROG Zephyrus G14 GA403UV_GA403UV"};
        compare(findChild(page, "vendorPageTitle").title, "ASUS ROG Zephyrus G14 GA403UV");
    }

    function test_missingProgramsAreOfferedInRoStore() {
        mockOemCenter.tools = [tool("asusctl", {installStatus: "not_installed"}), tool("rog-control-center", {installStatus: "not_installed"}),
                               tool("mcontrolcenter", {vendorId: "msi", hardwareCompatible: false})];
        mockOemCenter.packageRecommendations = [
            {toolId: "asusctl", packageId: "asusctl", packageIdValid: true},
            {toolId: "rog-control-center", packageId: "unknown", packageIdValid: false}
        ];
        const page = createTemporaryObject(vendorPageComp, testCase.parent);
        page.currentView = "capabilities";
        const offered = findChild(page, "roStoreHandoffButton_asusctl");
        tryVerify(() => offered.visible && offered.enabled);
        verify(!findChild(page, "launchToolButton_asusctl").visible);
        verify(!findChild(page, "roStoreHandoffButton_rog-control-center").visible);
        // Programs for other makers' computers are of no use here.
        verify(!findChild(page, "roStoreHandoffButton_mcontrolcenter"));
        offered.clicked();
        compare(mockOemCenter.requests, ["store asusctl"]);
        mockOemCenter.roStoreBoundary = {available: false, status: "not_installed"};
        verify(!offered.enabled);
    }

    function test_failedChangeIsReported() {
        const page = createTemporaryObject(vendorPageComp, testCase.parent);
        const banner = findChild(page, "vendorActionFeedbackBanner");
        mockOemCenter.lastActionResult = {actionId: "set_battery_charge_limit", success: false, status: "verification_failed",
                                          message: "Requested 60%, but asusd reported 80%."};
        verify(banner.visible);
        compare(banner.text, "The charge limit could not be changed. Try again.");
        // The next attempt takes the message away.
        mockOemCenter.actionBusy = true;
        verify(!banner.visible);
        mockOemCenter.lastActionResult = {actionId: "set_battery_charge_limit", success: true, status: "applied"};
        mockOemCenter.actionBusy = false;
        verify(!banner.visible);
    }
}
