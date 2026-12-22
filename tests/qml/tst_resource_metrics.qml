import QtQuick
import QtTest
import "../../src/qml/pages" as Pages

TestCase {
    id: testCase
    name: "ResourceMetrics"
    when: windowShown
    width: 800
    height: 600

    QtObject {
        id: cpuFixture
        property bool available: true
        property real usagePercent: 0
        property int temperatureC: 42
        property var metrics: ({meta: {valid: false, status: "missing"}})
        property var batteryMetrics: ({})
    }

    QtObject {
        id: network
        property bool available: true
        property int interfaceCount: 1
        property int totalRxBytesPerSec: 0
        property int totalTxBytesPerSec: 0
        property var interfaces: []
        property var metrics: ({meta: {valid: true}})
    }

    Component {
        id: overview
        Pages.OverviewPage {
            anchors.fill: parent
            cpuMonitor: cpuFixture
            networkMonitor: network
        }
    }

    QtObject {
        id: powerFixture
        property var desktop: ({})
        property var power: ({
            batteries: [
                {model: "Test pack", name: "BAT0", percent: 0, status: "Discharging", cycles: 0, microwatts: 0},
                {model: "Test pack", name: "BAT1", status: "Full", energyFullWh: 42}
            ]
        })
        property var requestedProfiles: []
        function refreshPower() {}
        function setPowerProfile(profile) {
            requestedProfiles = requestedProfiles.concat([profile]);
            power = Object.assign({}, power, {busy: true});
        }
    }

    QtObject {
        id: gpuFixture
        property var metrics: ({})
    }

    QtObject {
        id: ecosystemFixture
        property var repositories: [
            {id: "enabled", configurationStatus: "configured", enabled: "enabled"},
            {id: "disabled", configurationStatus: "configured", enabled: "disabled"},
            {id: "ambiguous", configurationStatus: "ambiguous", enabled: "enabled"},
            {id: "missing", configurationStatus: "missing"}
        ]
        property var components: []
        function refreshAsync(force) {}
    }

    Component {
        id: system
        Pages.SystemPage {
            anchors.fill: parent
            systemInfo: null
            deviceManagement: powerFixture
            ecosystemCenter: ecosystemFixture
        }
    }

    QtObject {
        id: reportFixture
        property string diagnosticReportFormat: "markdown"
        property string diagnosticReportDestination: "preview"
        property var updates: ({})
        property var upgradePreview: ({})
        function refresh() {}
        signal hardwareRescanFinished()
        property int reportScans: 0
        property bool completeReportOnNextTurn: true
        function requestHardwareRescan() {
            reportScans++;
            if (completeReportOnNextTurn)
                Qt.callLater(hardwareRescanFinished);
        }
        function setDiagnosticReportFormat(format) { diagnosticReportFormat = format; }
        function setDiagnosticReportDestination(destination) { diagnosticReportDestination = destination; }
        function generateSystemReport(gpu, driver, vram, ram, pci, security, format) {
            return "fixture:" + format;
        }
    }

    function test_overviewCardsFitTheirText() {
        const page = createTemporaryObject(overview, testCase.parent, {diskMonitor: {metrics: {}, diskStats: [
            {capacityAvailable: true, totalBytes: 2, usedBytes: 1, mountPoint: "/" + "long name ".repeat(30)}
        ]}});
        const card = findChild(page, "overviewStorageCard");
        compare(findChild(page, "overviewMetricGrid").columns, 2);
        tryVerify(() => card.height >= card.implicitHeight);
    }

    // Issue #109: "supported" is about GPU fan control, not about the fans.
    function test_overviewCountsDetectedFans() {
        const page = createTemporaryObject(overview, testCase.parent);
        page.fanController = {supported: false, systemFanCount: 3, fanCount: 1, safetyOverrideActive: false};
        verify(page.fanLabel().includes("3"));
        page.fanController = {supported: false, systemFanCount: 0, fanCount: 1, safetyOverrideActive: false};
        compare(page.fanLabel(), "Fan telemetry unavailable");
        page.fanController = {supported: true, systemFanCount: 0, fanCount: 2, safetyOverrideActive: false};
        verify(page.fanLabel().includes("2"));
    }

    function test_diagnosticReportExportKeyboardSelection() {
        reportFixture.diagnosticReportFormat = "markdown";
        reportFixture.diagnosticReportDestination = "preview";
        const page = createTemporaryObject(system, testCase.parent, {
            section: "hardware", systemInfo: reportFixture
        });
        verify(page);
        const scans = reportFixture.reportScans;
        page.openDiagnosticReport();
        compare(page.generatedReport, "");
        tryCompare(page, "generatedReport", "fixture:markdown");
        const dialog = findChild(page, "diagnosticReportDialog");
        tryCompare(dialog, "opened", true);
        const views = findChild(dialog.contentItem, "diagnosticReportViews");
        verify(views);
        const exportTab = Array.from(views.children).find(item => item.objectName === "view-export");
        verify(exportTab);
        exportTab.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        compare(page.reportViewMode, 1);
        const format = findChild(dialog.contentItem, "diagnosticReportFormat");
        const destination = findChild(dialog.contentItem, "diagnosticReportDestination");
        compare(format.currentValue, "markdown");
        format.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Down);
        compare(reportFixture.diagnosticReportFormat, "plain");
        compare(page.generatedReport, "fixture:plain");
        compare(reportFixture.reportScans, scans + 1);
        destination.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Down);
        compare(reportFixture.diagnosticReportDestination, "clipboard");
        keyClick(Qt.Key_Escape);
        tryCompare(dialog, "visible", false);
    }

    function test_diagnosticReportCloseDiscardsPendingSnapshot() {
        reportFixture.diagnosticReportDestination = "preview";
        const page = createTemporaryObject(system, testCase.parent, {
            section: "hardware", systemInfo: reportFixture
        });
        verify(page);
        reportFixture.completeReportOnNextTurn = false;
        page.openDiagnosticReport();
        reportFixture.completeReportOnNextTurn = true;
        const dialog = findChild(page, "diagnosticReportDialog");
        verify(dialog.visible);
        dialog.close();
        reportFixture.hardwareRescanFinished();
        compare(page.reportCollectionStage, 0);
        compare(page.generatedReport, "");
        tryCompare(dialog, "visible", false);
    }

    function batteryCards(page) {
        return Array.from(findChild(page, "powerView").children).filter(item => item.objectName === "batteryMonitoring");
    }

    function test_powerKeepsBatteryValiditySeparate() {
        const page = createTemporaryObject(system, testCase.parent, {section: "power"});
        const cards = batteryCards(page);
        compare(cards.length, 2);
        compare(cards[0].headline, "Running on battery");
        compare(cards[0].reading, "0%");
        compare(cards[0].tone, "warning");
        // A battery without a charge reading is not an empty one.
        compare(cards[1].headline, "Full");
        compare(cards[1].reading, "");
        compare(cards[1].tone, "success");
        verify(cards[1].details.find(row => row.label === "Holds when full").value.includes("42"));
        verify(!cards[0].details.some(row => row.label === "Holds when full"));
    }

    function test_openedBatteryDetailsSurviveNewValues() {
        const original = powerFixture.power;
        try {
            const page = createTemporaryObject(system, testCase.parent, {section: "power"});
            const card = batteryCards(page)[0];
            const details = findChild(card, "statusCardDetails");
            details.toggle();
            verify(details.checked);
            powerFixture.power = {batteries: [
                {model: "Test pack", name: "BAT0", percent: 7, status: "Charging", remainingSeconds: 5400}, original.batteries[1]
            ]};
            compare(card.reading, "7%");
            compare(card.headline, "Charging, full in about 1 h 30 min");
            verify(details.checked);
            compare(batteryCards(page)[0], card);
        } finally {
            powerFixture.power = original;
        }
    }

    function test_profileControlsUseObservedState() {
        const original = powerFixture.power;
        try {
            powerFixture.power = {
                sampledAtUtcMs: 1,
                activeProfile: "balanced",
                profiles: ["balanced", "power-saver"],
                operation: {requestedProfile: "power-saver", result: "unconfirmed", rollback: "unverified"}
            };
            const page = createTemporaryObject(system, testCase.parent, {section: "power"});
            const saver = findChild(page, "profileOption-power-saver");
            const balanced = findChild(page, "profileOption-balanced");
            verify(saver && balanced);
            compare(page.verifiedPowerProfile, "balanced");
            compare(saver.Accessible.name, "Power saver");
            verify(saver.activeFocusOnTab);
            verify(saver.enabled);
            verify(balanced.selected && !saver.selected);
            verify(!findChild(page, "profileOption-performance"));
            verify(findChild(page, "profileRollbackStatus").visible);
        } finally {
            powerFixture.power = original;
        }
    }

    function test_choiceWaitsForValuesThatAreBeingRead() {
        const original = powerFixture.power;
        const state = more => Object.assign({sampledAtUtcMs: 1, activeProfile: "balanced", profiles: ["balanced", "power-saver"]}, more);
        try {
            powerFixture.requestedProfiles = [];
            powerFixture.power = state({busy: true});
            const page = createTemporaryObject(system, testCase.parent, {section: "power"});
            const saver = findChild(page, "profileOption-power-saver");
            const balanced = findChild(page, "profileOption-balanced");
            // The regular refresh does not get in the way.
            verify(saver.enabled);
            saver.clicked();
            verify(!saver.enabled && !balanced.enabled);
            compare(powerFixture.requestedProfiles, []);
            powerFixture.power = state();
            tryCompare(powerFixture, "requestedProfiles", ["power-saver"]);
            verify(!saver.enabled);
            powerFixture.power = state({activeProfile: "power-saver", operation: {result: "confirmed"}});
            tryVerify(() => saver.enabled && saver.selected);
            compare(powerFixture.requestedProfiles, ["power-saver"]);
            // The active mode is not requested again.
            saver.clicked();
            compare(powerFixture.requestedProfiles, ["power-saver"]);
        } finally {
            powerFixture.power = original;
        }
    }

    function test_missingModeServiceIsExplained() {
        const original = powerFixture.power;
        try {
            powerFixture.power = {sampledAtUtcMs: 1, profiles: [], batteries: []};
            const page = createTemporaryObject(system, testCase.parent, {section: "power"});
            let opened = 0;
            page.openPowerServiceRequested.connect(() => ++opened);
            const card = Array.from(findChild(page, "powerView").children).find(item => item.subject === "Power mode");
            compare(card.headline, "The mode cannot be changed");
            verify(card.explanation.length > 0);
            findChild(card, "statusCardAction").clicked();
            compare(opened, 1);
        } finally {
            powerFixture.power = original;
        }
    }

    function test_missingReadingIsNotAMissingSensor() {
        const page = createTemporaryObject(system, testCase.parent, {section: "power", gpuMonitor: gpuFixture});
        const card = Array.from(findChild(page, "powerView").children).find(item => item.subject === "Power use right now");
        gpuFixture.metrics = {meta: {valid: true}, powerDrawW: 24};
        compare(card.headline, "The graphics card draws 24.0 W");
        gpuFixture.metrics = {meta: {valid: true}};
        compare(card.headline, "This computer does not report its power use");
        gpuFixture.metrics = {meta: {valid: false, status: "unavailable"}};
        compare(card.headline, "The power use cannot be read at the moment");
    }

    function test_platformRequiresEnvironmentEvidence() {
        const page = createTemporaryObject(system, testCase.parent, {section: "hardware"});
        compare(page.platformSecuritySummary(), "Execution environment unknown");
        page.systemInfo = {updates: {}, upgradePreview: {},
                           executionEnvironment: {kind: "container", containerType: "podman", virtualMachineType: "qemu"}};
        compare(page.platformSecuritySummary(), "Container (podman)");
        page.systemInfo = {updates: {}, upgradePreview: {},
                           executionEnvironment: {kind: "virtual_machine"}, virtualizationType: "QEMU"};
        compare(page.platformSecuritySummary(), "QEMU");
    }

    function test_ecosystemCountsOnlyConfiguredAndEnabledChannels() {
        const page = createTemporaryObject(system, testCase.parent, {section: "ecosystem"});
        const summary = findChild(page, "ecosystemStoreRepoSummary");
        verify(summary);
        compare(summary.value, "2 configured · 1 enabled");
    }

    function test_ecosystemStatusUsesIndependentEvidence() {
        const ai = Qt.createQmlObject('import QtQuick; QtObject { property var sentinelConnection; function refreshAsync(force, active) {} }', testCase);
        ai.sentinelConnection = {reachable: false, connectionState: "disconnected"};
        const page = createTemporaryObject(system, testCase.parent, {section: "ecosystem", aiRuntimeCenter: ai});
        const sentinel = {id: "sentinel", installed: true, running: true};
        compare(page.ecosystemOperation(sentinel), "Running");
        compare(page.ecosystemVerification(sentinel), "Unverified");
        compare(page.ecosystemConnection(sentinel), "Connection lost");
        compare(page.ecosystemCompatibility(sentinel), "Unverified");

        ai.sentinelConnection = {reachable: true, protocolCompatible: false};
        compare(page.ecosystemConnection(sentinel), "Connected");
        compare(page.ecosystemCompatibility(sentinel), "Incompatible protocol");
        compare(page.ecosystemVerification(sentinel), "Unverified");

        ai.sentinelConnection = {reachable: true, protocolCompatible: true};
        compare(page.ecosystemVerification(sentinel), "IPC verified");

        const repo = {id: "ro-repo", installed: true, connectionState: "local_only"};
        compare(page.ecosystemOperation(repo), "Not applicable");
        compare(page.ecosystemConnection(repo), "Local data only");
        compare(page.ecosystemVerification(repo), "Local repository configuration");
        compare(page.ecosystemVerification({id: "ro-repo", installed: false}), "Local repository configuration");
        compare(page.ecosystemConnection({id: "ro-store", installed: false, connectionState: "disconnected"}), "Unavailable");
        compare(page.moduleSigningLabel("unverified"), "Unverified");
        ai.destroy();
    }

    function test_overviewDistinguishesZeroFromMissing() {
        const page = createTemporaryObject(overview, testCase);
        verify(page);
        compare(page.cpuValueText(), "—");
        compare(page.networkValueText(), "—");

        cpuFixture.metrics = {usagePercent: 0, meta: {valid: true},
                       temperatureC: 42, temperatureMeta: {valid: true}};
        cpuFixture.batteryMetrics = {meta: {valid: true}, batteries: [{chargePercent: 72}]};
        network.interfaces = [{rateValid: true, rxBytesPerSec: 0, txBytesPerSec: 0}];
        compare(page.cpuValueText(), qsTr("%1%").arg(Number(0).toLocaleString(Qt.locale(), "f", 1)));
        verify(page.cpuSubtitleText().includes("Battery 72%"));
        compare(page.networkValueText(), "0 B/s");

        cpuFixture.batteryMetrics = {meta: {valid: false}, batteries: [{chargePercent: 72}]};
        verify(page.cpuSubtitleText().includes("42 °C"));

        cpuFixture.metrics = {usagePercent: 0, meta: {valid: false, status: "stale"}};
        const card = findChild(page, "overviewCpuCard");
        compare(card.reading, "—");
        compare(card.stateText, "Data is stale");
        network.interfaces = [{rateValid: false, rxBytesPerSec: 0, txBytesPerSec: 0}];
        compare(page.networkValueText(), "—");
    }

    function test_gameModeSaysWhatItDoes() {
        const status = createTemporaryQmlObject(
            'import QtQuick; QtObject { property string state: "external"; property int refreshes: 0; function refresh() { refreshes++; } }',
            testCase);
        const page = createTemporaryObject(system, testCase.parent, {
            section: "power", gameModeVisible: true, gameModeStatus: status
        });
        verify(page);
        verify(status.refreshes > 0);
        const card = Array.from(findChild(page, "powerView").children).find(item => item.subject === "Game mode");
        verify(card.visible);
        compare(card.headline, "On, a game is using it");
        status.state = "error";
        compare(card.headline, "It does not respond");
        status.state = "not_detected";
        verify(!card.visible);
    }
}
