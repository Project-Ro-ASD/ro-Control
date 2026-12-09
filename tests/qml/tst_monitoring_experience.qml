import QtQuick
import QtTest
import "../../src/qml/components" as Components
import "../../src/qml/pages" as Pages
import "../../src/qml/style" as Style

TestCase {
    id: testCase
    name: "MonitoringExperience"
    when: windowShown
    width: 900
    height: 720

    Style.Theme { id: testTheme }

    Component {
        id: chartPanel
        Components.TelemetryBuffer {
            active: true
        }
    }

    QtObject {
        id: gpu
        property bool available: true
        property bool running: false
        property var gpuDevices: [
            {uuid: "one", name: "GPU A"},
            {uuid: "two", name: "GPU B"}
        ]
        property var metrics: ({hardwareId: "one", name: "GPU A", meta: {valid: true},
                                   utilizationPercent: 0})
        property int gpuProcessCount: 0
        property var gpuProcesses: []
        property string statusMessage: ""
        function monitoringMetrics(id) {
            return id === "one" ? metrics : {
                hardwareId: id, name: "Radeon", pciAddress: "0000:02:00.0",
                vendor: "AMD", providerId: "amd.amdgpu", driver: "amdgpu",
                memoryKind: "shared", memoryTotalMiB: 512, fanRpm: 1600,
                meta: {valid: true}, utilizationPercent: 10
            };
        }
        function setSelectedGpuIndex() { fail("Control target change during monitoring"); }
    }

    Component {
        id: monitor
        Pages.MonitorPage {
            anchors.fill: parent
            theme: testTheme
            systemInfo: null
            cpuMonitor: null
            gpuMonitor: gpu
            ramMonitor: null
            fanController: null
            nvidiaDetector: null
        }
    }

    ListModel { id: processRows }

    QtObject {
        id: processes
        property var processModel: processRows
        property bool available: true
        property bool hasSelection: false
        property int processCount: processRows.count
        property int matchedProcessCount: processRows.count
        property int displayedProcessCount: processRows.count
        property int sortMode: 0
        property string searchText: ""
        property string userFilter: ""
        property var selectedProcess: ({})
        property string selectedServiceState: "idle"
        property string selectedServiceId: ""
        property string selectedServiceScope: ""
        property string selectedServiceName: ""
        property string selectedServiceMessage: ""
        property int selectedPid: -1
        property real selectedStartTimeTicks: 0
        property int actions: 0
        function setListLimit(limit) {}
        function verifyIdentity(pid, ticks) { return pid === 123 && ticks === 900; }
        function setProcessPriorityVerified(pid, ticks, nice) {
            compare(pid, 123);
            compare(ticks, 900);
            compare(nice, 3);
            ++actions;
            return {ok: true};
        }
    }

    Component {
        id: resources
        Pages.SystemMonitorPage {
            anchors.fill: parent
            theme: testTheme
            processMonitor: processes
            diskMonitor: null
            networkMonitor: null
        }
    }

    Component {
        id: sparkline
        Components.TelemetrySparkline { width: 300; height: 54 }
    }

    function test_chartInspectionUsesTimestamps() {
        const chart = createTemporaryObject(sparkline, testCase, {
            endTime: 30000,
            windowMs: 30000,
            points: [{time: 3000, value: 0, status: "ready"},
                     {time: 6000, value: null, status: "missing"},
                     {time: 27000, value: 40, status: "ready"}]
        });
        verify(chart);
        chart.inspectAt(63);
        compare(chart.inspected.time, 6000);
        verify(chart.inspectionText.includes("No sample"));
        chart.inspectAt(265);
        compare(chart.inspected.time, 27000);
        waitForRendering(chart);
    }

    function test_priorityConfirmationKeepsProcessIdentity() {
        processRows.clear();
        processRows.append({processData: {pid: 123, startTimeTicks: 900,
                                          name: "fixture", state: "S", cpuValid: false,
                                          memoryBytes: 2048, nice: 2}});
        processes.actions = 0;
        const page = createTemporaryObject(resources, testCase);
        verify(page);
        const list = findChild(page, "processList");
        compare(list.count, 1);
        const popup = findChild(page, "killConfirmDialog");
        page.requestProcessConfirmation(123, 901, "fixture", 3);
        verify(!popup.visible);
        page.requestProcessConfirmation(123, 900, "fixture", 3);
        tryCompare(popup, "visible", true);
        processRows.clear();
        const accept = findChild(page, "killConfirmAcceptButton");
        verify(accept);
        mouseClick(accept);
        compare(processes.actions, 1);
        tryCompare(popup, "visible", false);
    }

    function test_sparklineUsesTheme() {
        const chart = createTemporaryObject(sparkline, testCase, {theme: testTheme});
        verify(chart);
        testTheme.darkMode = false;
        compare(chart.lineColor, testTheme.accentA);
        const light = String(chart.lineColor);
        testTheme.darkMode = true;
        compare(chart.lineColor, testTheme.accentA);
        verify(String(chart.lineColor) !== light);
        testTheme.darkMode = false;
    }

    function test_historyLimitsAndGaps() {
        const panel = createTemporaryObject(chartPanel, testCase);
        verify(panel);
        const now = Date.now();
        panel.append("cpu", {capturedAtUtcMs: now - 59000, valid: true}, 0);
        panel.append("cpu", {capturedAtUtcMs: now - 15000, valid: false, status: "stale"}, 70);
        panel.append("cpu", {capturedAtUtcMs: now - 9000, valid: true}, NaN);
        panel.append("cpu", {capturedAtUtcMs: now - 8000, valid: true}, 40);
        panel.append("cpu", {capturedAtUtcMs: now - 8000, valid: true}, 80);
        const points = panel.points("cpu", now, 60, panel.revision);
        compare(points.length, 4);
        compare(points[0].value, 0);
        compare(points[1].time, now - 15000);
        compare(points[1].value, null);
        compare(points[1].status, "stale");
        compare(points[2].status, "unsupported");
        compare(points[3].value, 40);
        compare(panel.points("cpu", now, 30, panel.revision).length, 3);

        panel.active = false;
        panel.append("cpu", {capturedAtUtcMs: now - 5000, valid: true}, 55);
        compare(panel.points("cpu", now, 60, panel.revision).length, 4);
        panel.active = true;
        panel.append("cpu", {capturedAtUtcMs: now, valid: true}, 1);
        verify(panel.points("cpu", now, 60, panel.revision)[4].gap);

        for (let i = 1; i <= panel.maxSamples + 30; ++i)
            panel.append("limits", {capturedAtUtcMs: now + i, valid: true}, 0);
        compare(panel.buffers.limits.length, panel.maxSamples);
        panel.append("limits", {capturedAtUtcMs: now + 310000, valid: true}, 0);
        compare(panel.buffers.limits.length, 1);
    }

    function test_historyFollowsActualGpuIdentity() {
        const panel = createTemporaryObject(chartPanel, testCase);
        const now = Date.now();
        gpu.metrics = {hardwareId: "one", meta: {valid: true, capturedAtUtcMs: now},
                       utilizationPercent: 5};
        panel.gpuMonitor = gpu;
        panel.captureGpu();
        compare(panel.buffers.gpu[0].value, 5);

        panel.gpuIdentity = "one";
        compare(panel.buffers.gpu.length, 1);
        panel.gpuIdentity = "two";
        verify(!panel.buffers.gpu);
        panel.gpuIdentity = "";
        compare(panel.buffers.gpu[0].value, 5);
        gpu.metrics = {hardwareId: "one", name: "GPU A", meta: {valid: true},
                       utilizationPercent: 0};
    }

    function test_monitoringSelectionIsLocal() {
        const page = createTemporaryObject(monitor, testCase);
        verify(page);
        compare(page.inventory.length, 2);
        page.monitoredGpuId = "two";
        compare(page.monitoredGpu.hardwareId, "two");
        compare(page.controlGpuMetrics.hardwareId, "one");
        const details = findChild(page, "gpuProviderTelemetry");
        verify(details.text.includes("amd.amdgpu"));
        verify(details.text.includes("Shared system memory"));
        verify(details.text.includes("RPM"));
        verify(details.text.includes("Unsupported"));
        compare(page.metric({valid: true}, 0, "%"), "0 %");
        compare(page.metric({valid: false, status: "stale"}, 42, "%"), "Stale");
        compare(page.metric({valid: false, status: "suspended"}, 0, "°C"), "Suspended");
        compare(page.metric({valid: true}, undefined, "%"), "Unsupported");
        compare(page.gpuClassLabel("integrated"), "Integrated");
        compare(page.gpuClassLabel("discrete"), "Discrete");
        compare(page.gpuClassLabel("virtual"), "Virtual");
        compare(page.compatibilityStatusLabel("limited"), "Limited");
    }
}
