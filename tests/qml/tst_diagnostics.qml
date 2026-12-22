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

    readonly property real gib: 1024 * 1024 * 1024

    Style.Theme { id: colors }

    QtObject {
        id: fixture
        property int refreshes: 0
        property var counts: ({normal: 1, warning: 1, critical: 0, informational: 0, unknown: 0})
        property var checks: []
        property var events: [
            {eventId: "1", rule: "memory.pressure", severity: "warning", validity: "valid", state: "active", hidden: false},
            {eventId: "2", rule: "cpu.temperature", severity: "critical", validity: "valid", state: "resolved", hidden: true}
        ]
        function refresh() { refreshes += 1; }
        function reportPreview() { return '{"checks":[]}'; }
    }

    QtObject {
        id: client
        property string connectionState: "connected"
        property int requests: 0
        function probeConnection() {
            ++requests;
            connectionState = "connecting";
        }
    }

    SignalSpy {
        id: opened
        signalName: "openRelated"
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

    function check(rule, severity, measurements, more) {
        return Object.assign({id: rule, rule, severity, validity: "valid", route: "", subject: "",
                              capturedAtUtcMs: 1766437200000, measurements: measurements ?? {}}, more ?? {});
    }

    function healthyComputer(memoryPercent) {
        return [
            check("cpu.temperature", "normal", {temperatureC: 61}, {route: "telemetry"}),
            check("cpu.usage", "normal", {usagePercent: 12}, {route: "telemetry"}),
            check("memory.usage", "normal", {usagePercent: memoryPercent ?? 40, availableBytes: 9 * gib, totalBytes: 15 * gib},
                  {route: "telemetry"}),
            check("battery.capacity", "normal", {healthPercent: 79}, {route: "power"}),
            check("service.inventory", "normal", {failedUnits: 0}, {subject: "system", route: "services"}),
            check("control.connection", "normal", {connected: true}, {route: "services"})
        ];
    }

    function init() {
        fixture.checks = healthyComputer();
        client.connectionState = "connected";
        client.requests = 0;
        opened.target = null;
        opened.clear();
    }

    function test_healthyComputerShowsMeasuredValues() {
        const page = createTemporaryObject(workspace, testCase.parent);
        verify(page);
        const verdict = findChild(page, "diagnosticsVerdict");
        compare(verdict.headline, "Everything is fine");
        compare(verdict.tone, "success");
        verify(!findChild(page, "diagnosticsConcern"));
        verify(findChild(page, "diagnosticsArea-cpu").reading.includes("61"));
        verify(findChild(page, "diagnosticsArea-memory").reading.includes("40"));
        verify(findChild(page, "diagnosticsArea-battery").reading.includes("79"));
        compare(findChild(page, "diagnosticsArea-service").reading, "No errors");

        opened.target = page;
        findChild(page, "diagnosticsArea-battery").clicked();
        compare(Array.from(opened.signalArguments[0]), ["power", "battery.capacity", ""]);
    }

    function test_onlyAMeasuredTemperatureIsCalledFine() {
        const cpu = check("cpu.usage", "normal", {usagePercent: 12});
        const card = measurements => check("gpu.telemetry", "normal", measurements, {id: "gpu", subject: "card"});
        fixture.checks = [cpu, card({memoryUsagePercent: 25})];
        const page = createTemporaryObject(workspace, testCase.parent);
        const processor = findChild(page, "diagnosticsArea-cpu");
        const graphics = findChild(page, "diagnosticsArea-gpu:card");
        compare(processor.sentence, "Load 12%, the temperature is not reported.");
        compare(processor.reading, "");
        compare(graphics.sentence, "25% of its memory is in use, the temperature is not reported.");
        compare(graphics.reading, "");

        fixture.checks = [cpu, card({frequencyMHz: 300})];
        compare(graphics.sentence, "The temperature is not reported.");
        fixture.checks = [cpu, check("cpu.temperature", "normal", {temperatureC: 61}), card({temperatureC: 50, memoryUsagePercent: 25})];
        compare(processor.sentence, "Load 12%, the temperature is fine.");
        compare(graphics.sentence, "25% of its memory is in use, the temperature is fine.");
        fixture.checks = [check("cpu.temperature", "normal", {temperatureC: 61})];
        compare(processor.sentence, "The temperature is fine.");
    }

    function test_warningComesFirstAndSaysWhatToDo() {
        fixture.checks = healthyComputer().map(row => row.rule !== "cpu.temperature" ? row
            : check("cpu.temperature", "warning", {temperatureC: 88, configuredWarningC: 85}, {route: "telemetry"}));
        const page = createTemporaryObject(workspace, testCase.parent);
        const verdict = findChild(page, "diagnosticsVerdict");
        compare(verdict.tone, "warning");
        verify(verdict.headline.includes("1"));
        const concern = findChild(page, "diagnosticsConcern");
        verify(concern && concern.visible);
        compare(concern.subject, "Processor");
        compare(concern.headline, "Running hot");
        verify(concern.reading.includes("88"));
        verify(concern.explanation.includes("85"));
        const memory = findChild(page, "diagnosticsArea-memory");
        tryVerify(() => memory.mapToItem(page, 0, 0).y > concern.mapToItem(page, 0, 0).y);
        // It is not told twice.
        verify(!findChild(page, "diagnosticsArea-cpu"));

        opened.target = page;
        findChild(concern, "statusCardAction").clicked();
        compare(Array.from(opened.signalArguments[0]), ["cooling", "cpu.temperature", ""]);
    }

    function test_failedServicesAreToldOnce() {
        const unit = name => check("service.unit", "warning", {}, {id: name, subject: "system:" + name, route: "services"});
        const inventory = count => check("service.inventory", "warning", {failedUnits: count}, {subject: "system", route: "services"});
        fixture.checks = [inventory(2), unit("bluetooth.service"), unit("cups.service")];
        const page = createTemporaryObject(workspace, testCase.parent);
        compare(page.concerns.map(row => page.concern(row).subject), ["bluetooth", "cups"]);
        fixture.checks = [inventory(4), unit("a.service"), unit("b.service"), unit("c.service"), unit("d.service")];
        compare(page.concerns.length, 1);
        verify(page.concern(page.concerns[0]).headline.includes("4"));
    }

    // Measurements arrive every second.
    function test_newMeasurementsKeepCardsAndFocus() {
        const page = createTemporaryObject(workspace, testCase.parent);
        const memory = findChild(page, "diagnosticsArea-memory");
        memory.forceActiveFocus(Qt.TabFocusReason);
        tryCompare(memory, "activeFocus", true);
        fixture.checks = healthyComputer(41);
        compare(findChild(page, "diagnosticsArea-memory"), memory);
        verify(memory.reading.includes("41"));
        verify(memory.activeFocus);
    }

    function test_missingControlServiceCanBeTriedAgain() {
        client.connectionState = "connecting";
        fixture.checks = healthyComputer().map(row => row.rule !== "control.connection" ? row
            : check("control.connection", "unknown", {connected: false}, {route: "services", validity: "unavailable"}));
        const page = createTemporaryObject(workspace, testCase.parent, {controlClient: client});
        const card = findChild(page, "diagnosticsControlCard");
        const verdict = findChild(page, "diagnosticsVerdict");
        // The first attempt has not failed yet.
        verify(!card.visible);
        compare(verdict.tone, "success");

        client.connectionState = "unavailable";
        verify(card.visible);
        compare(card.tone, "warning");
        verify(verdict.headline.includes("1"));
        const retry = findChild(card, "controlServiceRetry");
        verify(retry.enabled);
        retry.clicked();
        compare(client.requests, 1);
        verify(card.visible && !retry.enabled);
        verify(verdict.headline.includes("1"));
        client.connectionState = "unavailable";
        verify(retry.enabled);
        client.connectionState = "connected";
        verify(!card.visible);
        compare(verdict.headline, "Everything is fine");
    }

    function test_filterHistoryAndPreview() {
        fixture.checks = [
            check("cpu.temperature", "normal", {temperatureC: 0}),
            check("memory.pressure", "warning", {}, {route: "telemetry"})
        ];
        const refreshes = fixture.refreshes;
        const page = createTemporaryObject(workspace, testCase.parent);
        verify(page);
        tryCompare(page, "visible", true);
        verify(fixture.refreshes > refreshes);
        page.view = "checks";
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
        // The list of all checks belongs to the advanced view.
        page.showAdvancedInfo = false;
        compare(page.view, "summary");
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
