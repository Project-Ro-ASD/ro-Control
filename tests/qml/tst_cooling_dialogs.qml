import QtQuick
import QtTest
import "../../src/qml/components" as Components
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
        property int writes: 0
        property bool denySpeed: false
        property string statusMessage: ""
        property var systemFans: []
        readonly property int systemFanCount: systemFans.length
        function runHardwareSetup() {
            ++scans;
            return { completed: serviceAvailable, channelCount: systemFanCount,
                     statusMessage: serviceAvailable ? "" : "Control1 unavailable" };
        }
        function setFanModeForFan() { ++writes; return true; }
        function setManualSpeedForFan() {
            ++writes;
            statusMessage = denySpeed ? "Permission denied" : "";
            return !denySpeed;
        }
        function setThermalThresholdForFan() { ++writes; statusMessage = ""; return true; }
        function setCustomCurvePointForFan() { ++writes; return true; }
        function applyFanConfiguration() { ++writes; return true; }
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
        fixture.denySpeed = false;
        fixture.statusMessage = "";
        fixture.scans = 0;
        fixture.writes = 0;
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
        verify(!pulse.enabled);
        const back = findChild(wizard.contentItem, "fanWizardBack");
        back.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        tryCompare(wizard, "step", "confirm");
        compare(fixture.scans, 1);
        compare(fixture.writes, 0);
    }

    function test_studio_preserves_zero_and_reports_partial_apply() {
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
        studio.applyAllSettings();
        compare(fixture.writes, 8);
        verify(studio.saveFeedbackVisible);
        fixture.denySpeed = true;
        studio.applyAllSettings();
        compare(fixture.writes, 16);
        verify(!studio.saveFeedbackVisible);
        verify(studio.operationError.includes("Permission denied"));

        fixture.serviceAvailable = false;
        const notice = findChild(studio.contentItem, "fanStudioReadOnlyNotice");
        tryCompare(apply, "enabled", false);
        verify(!Number.isFinite(studio.liveSpeed));
        verify(!Number.isFinite(studio.liveRpm));
        verify(!Number.isFinite(studio.liveTemperature));
        verify(notice.text.includes("current sample"));
        studio.applyAllSettings();
        compare(fixture.writes, 16);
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
