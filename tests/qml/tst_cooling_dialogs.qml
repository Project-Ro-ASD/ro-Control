import QtQuick
import QtTest
import "../../src/qml/components" as Components
import "../../src/qml/pages" as Pages
import "../../src/qml/style" as Style
import "../../src/qml/style/StatusText.js" as Status

TestCase {
    name: "CoolingDialogs"
    id: testCase
    visible: true
    when: windowShown
    width: 420
    height: 380

    Style.Theme { id: testTheme }
    QtObject {
        id: fixture
        property bool serviceAvailable: true
        property bool sampleAvailable: true
        property bool safetyOverrideActive: false
        property bool controlSupported: true
        property bool requestInFlight: false
        property int currentRpm: 1200
        property int currentFanSpeedPercent: 40
        property int scans: 0
        property var writes: []
        property string failing: ""
        property string lastOperationCode: ""
        property string statusMessage: ""
        property string capability: controlSupported ? "controllable" : "telemetry_only"
        property string fanMode: "auto"
        property string appliedMode: fanMode
        property int manualFanSpeedPercent: 50
        property int minFanSpeedPercent: 0
        property int gpuTemperatureC: 60
        property int thermalThresholdC: 80
        property bool smoothingEnabled: true
        property int hysteresisTempC: 2
        property bool batteryProfileSyncEnabled: false
        property var customCurvePoints: [{temp: 40, speed: 30}, {temp: 85, speed: 100}]
        readonly property var availableModes: ["auto", "silent", "balanced", "performance", "manual", "custom"]
        property var systemFans: []
        readonly property int systemFanCount: systemFans.length
        function runHardwareSetup() {
            ++scans;
            return { completed: serviceAvailable, channelCount: systemFanCount,
                     statusMessage: serviceAvailable ? "" : "Control1 unavailable" };
        }
        function write(what) {
            writes = writes.concat(what);
            const refused = failing.length > 0 && what.startsWith(failing);
            lastOperationCode = refused ? "unauthorized" : "ok";
            return !refused;
        }
        function start() {}
        function refresh() {}
        function setFanMode(mode) { return write("mode " + mode); }
        function setFanModeForFan(id, mode) { return write("mode " + mode); }
        function setManualSpeedForFan(id, speed) { return write("speed " + speed); }
        function setThermalThresholdForFan(id, limit) { return write("limit " + limit); }
        function setCustomCurveForFan(id, points) {
            return write("curve " + points.map(point => point.temp + ":" + point.speed).join(" "));
        }
        function resetFanToAuto() { return write("auto"); }
        function testFanSpeedForFan(id, speed) { return write("test " + speed); }
        function restoreFanControlForFan() { return write("restore"); }
    }
    Components.FanRescanPopup {
        id: wizard
        fanController: fixture
        theme: testTheme
        darkMode: testTheme.darkMode
        uiScale: studio.uiScale
        LayoutMirroring.enabled: studio.LayoutMirroring.enabled
    }
    Components.FanSettingsPopup {
        id: studio
        fanController: fixture
        theme: testTheme
        darkMode: testTheme.darkMode
        LayoutMirroring.childrenInherit: true
    }

    function init() {
        fixture.serviceAvailable = true;
        fixture.sampleAvailable = true;
        fixture.safetyOverrideActive = false;
        fixture.controlSupported = true;
        fixture.failing = "";
        fixture.lastOperationCode = "";
        fixture.statusMessage = "";
        fixture.fanMode = "auto";
        fixture.minFanSpeedPercent = 0;
        fixture.scans = 0;
        fixture.writes = [];
        fixture.systemFans = [{id: "cpu_fan_0", name: "Fixture fan channel", channel: "PWM",
                               controllable: true, mode: "custom", speedPercent: 0, rpm: 1200,
                               temperatureC: 46, thermalThresholdC: 80,
                               customCurvePoints: [{temp: 40, speed: 0}, {temp: 55, speed: 50},
                                                   {temp: 70, speed: 70}, {temp: 85, speed: 100}]}];
    }

    function cleanup() {
        wizard.close();
        studio.close();
        tryCompare(wizard, "visible", false);
        tryCompare(studio, "visible", false);
        Style.Motion.factor = 1;
    }

    function test_wizard_data() {
        return [{tag: "dark_reduced_unreachable", dark: true, factor: 0, available: false, count: 1},
                {tag: "light_empty", dark: false, factor: 1, available: true, count: 0},
                {tag: "light_telemetry_only", dark: false, factor: 0, available: true, count: 1}];
    }

    function test_wizard(data) {
        testTheme.darkMode = data.dark;
        Style.Motion.factor = data.factor;
        studio.uiScale = 1.5;
        wizard.openWizard();
        tryCompare(wizard, "opened", true);
        const cancel = findChild(wizard.contentItem, "fanWizardCancel");
        tryCompare(cancel, "activeFocus", true);
        keyClick(Qt.Key_Escape);
        tryCompare(wizard, "visible", false);
        compare(fixture.scans, 0);

        fixture.serviceAvailable = data.available;
        fixture.systemFans = data.count ? [Object.assign({}, fixture.systemFans[0], {controllable: false})] : [];
        wizard.openWizard();
        tryCompare(wizard, "opened", true);
        const start = findChild(wizard.contentItem, "fanWizardStart");
        start.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        tryCompare(wizard, "step", "done");
        compare(fixture.scans, 1);
        compare(wizard.scanCompleted, data.available);
        compare(wizard.channelsFound, data.available && data.count > 0);
        const pulse = findChild(wizard.contentItem, "fanWizardTest");
        verify(!pulse.visible);
        const back = findChild(wizard.contentItem, "fanWizardBack");
        back.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        tryCompare(wizard, "step", "confirm");
        compare(fixture.scans, 1);
        compare(fixture.writes, []);
    }

    function test_studio_preserves_zero_and_locks_without_control() {
        Style.Motion.factor = 0;
        testTheme.darkMode = true;
        studio.uiScale = 1.5;
        studio.LayoutMirroring.enabled = true;
        studio.openForFan(fixture.systemFans[0]);
        tryCompare(studio, "opened", true);
        const close = findChild(studio.contentItem, "fanStudioClose");
        tryCompare(close, "activeFocus", true);
        verify(studio.width <= width && studio.height <= height);
        verify(studio.scrollActions);
        compare(studio.activeManualSpeed, 0);
        compare(studio.activeCurvePoints[0].speed, 0);
        const canvas = findChild(studio.contentItem, "fanStudioCanvas");
        tryCompare(canvas, "visible", true);
        const apply = findChild(studio.contentItem, "fanStudioApply");
        verify(apply.enabled);
        fixture.serviceAvailable = false;
        const notice = findChild(studio.contentItem, "fanStudioReadOnlyNotice");
        tryCompare(apply, "enabled", false);
        verify(!Number.isFinite(studio.liveSpeed));
        verify(!Number.isFinite(studio.liveRpm));
        verify(!Number.isFinite(studio.liveTemperature));
        verify(notice.text.includes("current sample"));
        studio.applyAllSettings();
        compare(fixture.writes, []);
        fixture.serviceAvailable = true;
        fixture.safetyOverrideActive = true;
        compare(notice.text, "Thermal protection is active.");
        fixture.safetyOverrideActive = false;
        verify(apply.enabled);
        fixture.systemFans = [];
        tryCompare(apply, "enabled", false);
        verify(!Number.isFinite(studio.liveSpeed));
        verify(!Number.isFinite(studio.liveRpm));
        verify(!Number.isFinite(studio.liveTemperature));
        keyClick(Qt.Key_Escape);
        tryCompare(studio, "visible", false);
    }

    function openStudio(mode) {
        Style.Motion.factor = 0;
        studio.uiScale = 1;
        studio.LayoutMirroring.enabled = false;
        studio.openForFan(fixture.systemFans[0]);
        tryCompare(studio, "opened", true);
        studio.activeMode = mode;
    }

    // Only what was chosen may be written: a manual speed after another
    // profile would switch the fan back to the manual mode.
    function test_studio_applies_what_was_chosen_data() {
        return [{tag: "profile", mode: "silent", limit: 80, writes: ["mode silent"]},
                {tag: "speed", mode: "manual", limit: 80, writes: ["speed 60"]},
                {tag: "curve", mode: "custom", limit: 80, writes: ["curve 40:0 55:50 70:70 85:100", "mode custom"]},
                {tag: "limit", mode: "balanced", limit: 90, writes: ["limit 90", "mode balanced"]}];
    }

    function test_studio_applies_what_was_chosen(data) {
        openStudio(data.mode);
        studio.activeManualSpeed = 60;
        studio.activeThermalThreshold = data.limit;
        findChild(studio.contentItem, "fanStudioApply").forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        compare(fixture.writes, data.writes);
        verify(studio.saveFeedbackVisible);
        compare(studio.operationError, "");
    }

    function test_studio_stops_at_the_first_refused_change() {
        openStudio("custom");
        fixture.failing = "curve";
        studio.applyAllSettings();
        compare(fixture.writes.length, 1);
        verify(!studio.saveFeedbackVisible);
        compare(studio.operationError, "Permission was not given, so nothing was changed.");
    }

    function test_studio_puts_the_fan_back_after_the_test() {
        openStudio("auto");
        const button = findChild(studio.contentItem, "fanStudioTest");
        button.clicked();
        verify(studio.testingFanActive);
        button.clicked();
        verify(!studio.testingFanActive);
        compare(fixture.writes, ["test 100", "restore"]);

        button.clicked();
        studio.applyAllSettings();
        compare(fixture.writes.slice(2), ["test 100", "restore", "mode auto"]);

        button.clicked();
        studio.close();
        tryCompare(studio, "visible", false);
        compare(fixture.writes.slice(5), ["test 100", "restore"]);

        openStudio("auto");
        fixture.failing = "test";
        button.clicked();
        verify(!studio.testingFanActive);
        verify(studio.operationError.length > 0);
        studio.close();
        compare(fixture.writes.slice(7), ["test 100"]);
    }

    function test_studio_respects_the_lowest_speed_of_the_card() {
        fixture.minFanSpeedPercent = 35;
        openStudio("manual");
        compare(studio.activeManualSpeed, 35);
        studio.applyAllSettings();
        compare(fixture.writes, ["speed 35"]);
    }

    Component {
        id: coolingPage
        Pages.FanPage {
            width: 900
            height: 700
            theme: testTheme
            systemInfo: ({onBattery: false, deviceType: "Desktop"})
            cpuMonitor: null
            gpuMonitor: null
            fanController: fixture
        }
    }

    function test_page_offers_only_what_the_hardware_allows() {
        const gpu = Object.assign({}, fixture.systemFans[0], {id: "gpu_0", type: "GPU", name: "GPU Fan"});
        const cpu = Object.assign({}, gpu, {id: "cpu_fan_0", type: "CPU", name: "CPU Fan", controllable: false});
        fixture.controlSupported = false;
        fixture.systemFans = [cpu, Object.assign({}, gpu, {controllable: false})];
        const page = createTemporaryObject(coolingPage, testCase);
        const reason = findChild(page, "fansReadOnlyReason");
        const profiles = findChild(page, "fanProfiles");
        const settings = findChild(page, "fanSettingsButton");
        const wizardButton = findChild(page, "fanWizardButton");
        verify(reason.visible);
        verify(!profiles.visible);
        verify(!settings.visible);
        verify(!wizardButton.visible);
        // Only the graphics card has a sample of its own.
        fixture.sampleAvailable = false;
        compare(reason.text, "The hardware of this computer runs its fans itself, so their speeds cannot be set here.");
        fixture.sampleAvailable = true;

        fixture.systemFans = [];
        compare(reason.text, "Reading the fans…");
        fixture.lastOperationCode = "ok";
        compare(reason.text, "This computer does not report any fans.");
        fixture.serviceAvailable = false;
        verify(reason.text.includes("control service"));

        fixture.serviceAvailable = true;
        fixture.controlSupported = true;
        fixture.fanMode = "custom";
        fixture.systemFans = [cpu, Object.assign({}, gpu, {rpm: -1})];
        verify(!reason.visible);
        verify(profiles.visible);
        verify(wizardButton.visible);
        compare(page.settableFan.id, "gpu_0");
        findChild(page, "editOwnFanSettings").clicked();
        const popup = findChild(page, "fanSettingsPopup");
        tryCompare(popup, "opened", true);
        compare(popup.currentFan.id, "gpu_0");
        compare(findChild(popup.contentItem, "fanSettingsRpm").text, "Unavailable");
        popup.close();
        tryCompare(popup, "visible", false);

        fixture.lastOperationCode = "unauthorized";
        verify(findChild(page, "fanChangeResult").text.startsWith("Permission was not given"));
    }

    function test_settings_button_stays_inside_its_card() {
        const fan = Object.assign({}, fixture.systemFans[0], {type: "GPU", name: "GPU Fan", speedAvailable: true, speedPercent: 100});
        fixture.systemFans = [fan].concat(["GPU", "SYS"].map(type =>
            Object.assign({}, fan, {id: type, type: type, controllable: false})));
        const page = createTemporaryObject(coolingPage, testCase, {width: 1000, uiScale: 1.5});
        const button = findChild(page, "fanSettingsButton");
        tryCompare(button, "visible", true);
        const header = button.parent;
        tryVerify(() => header.width > 0);
        verify(header.width <= header.parent.width, header.width + " > " + header.parent.width);
    }

    function test_fan_names() {
        compare(Status.fanName({type: "GPU", name: "GPU Fan"}), "Graphics card fan");
        compare(Status.fanName({type: "GPU", name: "NVIDIA GeForce RTX 5070 Fan"}), "RTX 5070 fan");
        compare(Status.fanName({type: "SYS", name: "Quiet one"}), "Quiet one");
    }

    function test_firmware_evidence_and_unknown_codes() {
        compare(Status.firmwareProvider("not_installed"), "The firmware update service is not installed.");
        compare(Status.firmwareProvider("access_denied"), "Permission to read firmware information was denied.");
        compare(Status.firmwareProvider("error"), "Could not read the firmware inventory.");
        compare(Status.firmwareProvider("new_code"), Status.firmwareProvider("unknown"));
        compare(Status.firmwareEligibility("blocked_battery_threshold"), "Charge the battery before updating.");
        compare(Status.firmwareEligibility("blocked_ac_power"), "Connect AC power before updating.");
        compare(Status.firmwareEligibility("no_update_available"), "No update candidate was found.");
        compare(Status.firmwareEligibility("read_only_device"),
                "Firmware updates are not supported for this device through this service.");
        compare(Status.firmwareEligibility("unknown_code"), Status.firmwareEligibility("unverified"));
        compare(Status.firmwarePower("unsatisfied"), "Requirement not met");
        compare(Status.firmwarePower("new_code"), "Unknown");
        compare(Status.firmwareUpdateState("needs-reboot"), "Restart to complete the firmware update.");
        compare(Status.firmwareUpdateState("new_code"), Status.firmwareUpdateState("unknown"));
    }
}
