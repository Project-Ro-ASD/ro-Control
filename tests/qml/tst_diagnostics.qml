import QtQuick
import QtTest
import "../../src/qml/pages" as Pages
import "../../src/qml/style" as Style

TestCase {
    id: testCase
    name: "DiagnosticsWorkspace"
    when: windowShown
    width: 920
    height: 720

    Style.Theme { id: colors }

    QtObject {
        id: fixture
        property int refreshes: 0
        property var counts: ({normal: 1, warning: 1, critical: 0, informational: 0, unknown: 0})
        property var checks: [
            {id: "cpu:0", rule: "cpu.temperature", severity: "normal", validity: "valid", measurements: {temperatureC: 0}},
            {id: "ram:0", rule: "memory.pressure", severity: "warning", validity: "valid", route: "telemetry"}
        ]
        property var events: [
            {eventId: "1", rule: "memory.pressure", severity: "warning", validity: "valid", state: "active", hidden: false},
            {eventId: "2", rule: "cpu.temperature", severity: "critical", validity: "valid", state: "resolved", hidden: true}
        ]
        function refresh() { refreshes += 1; }
        function reportPreview() { return '{"checks":[]}'; }
    }

    Component {
        id: workspace
        Pages.DiagnosticsPage {
            width: testCase.width
            height: testCase.height
            diagnostics: fixture
            theme: colors
        }
    }

    function test_filterHistoryAndPreview() {
        const page = createTemporaryObject(workspace, testCase.parent);
        verify(page);
        tryCompare(page, "visible", true);
        verify(fixture.refreshes > 0);
        compare(page.rows.length, 2);
        const filter = findChild(page, "diagnosticsSeverityFilter");
        verify(filter);
        compare(filter.Accessible.name, "Filter by severity");
        filter.forceActiveFocus(Qt.TabFocusReason);
        tryCompare(filter, "activeFocus", true);
        page.severityFilter = "warning";
        compare(page.rows.length, 1);
        compare(page.rows[0].rule, "memory.pressure");
        page.view = "events";
        page.severityFilter = "all";
        compare(page.rows.length, 1);
        page.showHidden = true;
        compare(page.rows.length, 2);
        page.LayoutMirroring.enabled = true;
        tryCompare(filter, "mirrored", true);
        page.view = "checks";
        const original = fixture.checks;
        const longSubject = "Dienst mit sehr langer Bezeichnung ".repeat(16);
        fixture.checks = [Object.assign({}, original[0], {subject: longSubject})];
        compare(page.rows[0].subject, longSubject);
        const list = findChild(page, "diagnosticsResults");
        tryVerify(() => list.contentHeight > 0 && list.contentWidth <= page.width);
        fixture.checks = original;
        page.LayoutMirroring.enabled = false;
        const exportButton = findChild(page, "diagnosticsReportButton");
        verify(exportButton);
        exportButton.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        const preview = findChild(page, "diagnosticsReportDialog");
        tryCompare(preview, "opened", true);
        compare(preview.preview, '{"checks":[]}');
        preview.close();
    }
}
