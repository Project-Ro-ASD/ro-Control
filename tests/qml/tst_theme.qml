import QtQuick
import QtTest
import "../../src/qml/style" as Style
import "../../src/qml/components" as Components

TestCase {
    id: testCase
    name: "RoTheme"
    visible: true
    when: windowShown
    width: 640
    height: 480
    Style.Theme { id: testTheme }
    Components.ActionButton {
        id: action
        theme: testTheme
        text: "Apply"
        tone: "primary"
    }
    SignalSpy { id: clicked; target: action; signalName: "clicked" }
    Component {
        id: rtlCombo
        Components.ThemedComboBox {
            theme: testTheme
            model: ["Markdown", "Plain text", "JSON"]
            LayoutMirroring.enabled: true
        }
    }
    Components.StatusBanner {
        id: status
        y: 70
        width: parent.width
        theme: testTheme
        tone: "error"
    }
    Components.MetricCard {
        id: stat
        y: 150
        width: parent.width
        theme: testTheme
        title: "CPU"
        iconName: "cpu"
        metricColor: testTheme.cpu
        stateText: "Unavailable"
    }
    function luminance(c) {
        function linear(v) { return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); }
        return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b);
    }
    function contrast(a, b) {
        let x = luminance(a), y = luminance(b);
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
    }
    function init() { clicked.clear(); action.enabled = true; status.text = ""; stat.stateText = "Unavailable"; }
    function test_palette_data() { return [{tag: "light", dark: false}, {tag: "dark", dark: true}]; }
    function test_palette(data) {
        testTheme.darkMode = data.dark;
        for (let surface of [testTheme.window, testTheme.card, testTheme.cardStrong, testTheme.sidebar, testTheme.selected]) {
            verify(contrast(testTheme.text, surface) >= 4.5);
            verify(contrast(testTheme.textMuted, surface) >= 4.5);
        }
        verify(contrast(testTheme.onAccent, testTheme.accentA) >= 4.5);
        for (let series of [testTheme.cpu, testTheme.gpu, testTheme.memory, testTheme.storage, testTheme.network])
            verify(contrast(series, testTheme.card) >= 3);
        verify(contrast(testTheme.controlBorder, testTheme.card) >= 3);
        for (let state of [testTheme.success, testTheme.warning, testTheme.danger])
            verify(contrast(state, testTheme.card) >= 4.5);
    }
    function test_reducedMotion() {
        Style.Motion.factor = 0;
        compare(Style.Motion.fastMs, 0);
        compare(Style.Motion.standardMs, 0);
        Style.Motion.factor = 1;
        compare(Style.Motion.fastMs, Style.RoTokens.motionFastMs);
        compare(Style.Motion.standardMs, Style.RoTokens.motionWindowOpenMs);
    }
    function test_keyboardAction() {
        action.forceActiveFocus(Qt.TabFocusReason);
        verify(action.activeFocus);
        verify(action.visualFocus);
        verify(findChild(action, "keyboardFocusRing").visible);
        keyClick(Qt.Key_Space);
        compare(clicked.count, 1);
        action.enabled = false;
        keyClick(Qt.Key_Space);
        compare(clicked.count, 1);
    }
    function test_rtlDropdownKeyboardAndEscape() {
        const combo = createTemporaryObject(rtlCombo, testCase, {x: 250, width: 220});
        verify(combo);
        verify(combo.mirrored);
        verify(combo.leftPadding > combo.rightPadding);
        verify(combo.indicator.x < combo.width / 2);
        compare(combo.contentItem.effectiveHorizontalAlignment, Text.AlignRight);
        verify(contrast(combo.palette.highlightedText, combo.palette.light) >= 4.5);
        combo.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        tryCompare(combo.popup, "opened", true);
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Escape);
        tryCompare(combo.popup, "visible", false);
        compare(combo.currentIndex, 0);
        verify(combo.activeFocus);
        keyClick(Qt.Key_Down);
        compare(combo.currentIndex, 1);
    }
    function test_loadingEmptyError() {
        verify(stat.Accessible.name.includes("Unavailable"));
        stat.stateText = "Loading";
        verify(stat.Accessible.name.includes("Loading"));
        verify(!status.visible);
        status.text = "Driver installation failed. Retry after checking the package source.";
        verify(status.visible);
        compare(status.tone, "error");
        for (let width of [320, 600]) {
            status.width = width;
            wait(30);
            verify(status.implicitHeight > 0);
            let screenshot = grabImage(status);
            compare(screenshot.width, width);
        }
    }
}
