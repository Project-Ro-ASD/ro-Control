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
        property bool wrongIdentity: false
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
                hardwareId: wrongIdentity ? "other" : id, name: "Radeon", pciAddress: "0000:02:00.0",
                vendor: "AMD", providerId: "amd.amdgpu", driver: "amdgpu",
                memoryKind: "shared", memoryTotalMiB: 512, fanRpm: 1600,
                meta: {valid: true}, utilizationPercent: 10
            };
        }
        function setSelectedGpuIndex() { fail("Control target change during monitoring"); }
        function killGpuProcessVerified(pid, ticks, id) {
            compare(pid, 123);
            compare(ticks, 900);
            compare(id, "one");
            statusMessage = "Fixture: process identity could no longer be verified.";
            return false;
        }
    }

    QtObject {
        id: fan
        property bool serviceAvailable: false
        property bool sampleAvailable: false
        property bool controlSupported: false
        property string appliedMode: "auto"
        property string primaryDeviceId: "gpu_fan"
    }
    QtObject {
        id: power
        property bool serviceAvailable: false
        property bool controlSupported: false
        property string verifiedControlTarget: ""
        property bool systemPowerProfileSupported: false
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
            fanController: fan
            powerController: power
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

    Component {
        id: telemetryChart
        Components.TelemetryChart {
            width: 420
            theme: testTheme
            title: "CPU"
            series: [{key: "cpu", label: "CPU", tint: testTheme.cpu}]
            active: true
        }
    }

    function test_chartKeyboardTravelsBetweenRealSamples() {
        const time = Date.now();
        const history = createTemporaryObject(chartPanel, testCase, {now: time});
        history.append("cpu", {capturedAtUtcMs: time - 2000, valid: true}, 21);
        history.append("cpu", {capturedAtUtcMs: time - 1000, valid: true}, 23);
        ++history.revision;
        const chart = createTemporaryObject(telemetryChart, testCase, {buffer: history});
        const plot = findChild(chart, "overviewResourcePlot");
        verify(plot.activeFocusOnTab);
        plot.forceActiveFocus();
        verify(plot.activeFocus);
        keyClick(Qt.Key_Left);
        compare(chart.inspectedTime, time - 2000);
        keyClick(Qt.Key_Right);
        compare(chart.inspectedTime, time - 1000);
        keyClick(Qt.Key_End);
        compare(chart.inspectedTime, 0);
    }

    Component {
        id: historyPreferences
        QtObject { property int chartWindowSeconds: 60 }
    }

    function test_rangeSelectorMatchesPlotAndTicks() {
        const time = Date.now();
        const history = createTemporaryObject(chartPanel, testCase, {now: time});
        history.append("cpu", {capturedAtUtcMs: time - 120000, valid: true}, 1);
        history.append("cpu", {capturedAtUtcMs: time - 45000, valid: true}, 2);
        history.append("cpu", {capturedAtUtcMs: time - 5000, valid: true}, 0);
        ++history.revision;
        const preferences = createTemporaryObject(historyPreferences, testCase);
        const chart = createTemporaryObject(telemetryChart, testCase, {buffer: history, preferences});
        const selector = findChild(chart, "historyRangeSelector");
        const firstTick = findChild(chart, "chartTimeTick0");
        verify(selector);
        verify(firstTick);
        compare(selector.displayText, "Last minute");
        compare(chart.traces[0].points.length, 2);

        selector.forceActiveFocus();
        keyClick(Qt.Key_Up);
        compare(preferences.chartWindowSeconds, 30);
        compare(selector.displayText, "Last 30 seconds");
        compare(chart.endTime - chart.startTime, 30000);
        compare(firstTick.text, "30 s ago");
        compare(chart.traces[0].points.length, 1);
        compare(chart.traces[0].points[0].value, 0);

        preferences.chartWindowSeconds = 300;
        compare(selector.currentIndex, 2);
        compare(selector.displayText, "Last 5 minutes");
        compare(chart.endTime - chart.startTime, 300000);
        compare(firstTick.text, "300 s ago");
        compare(chart.traces[0].points.length, 3);
    }

    function test_timeAxisFollowsPlotInRightToLeftLayout() {
        const time = Date.now();
        const history = createTemporaryObject(chartPanel, testCase, {now: time});
        history.append("cpu", {capturedAtUtcMs: time - 1000, valid: true}, 21);
        ++history.revision;
        const chart = createTemporaryObject(telemetryChart, testCase, {buffer: history});
        chart.LayoutMirroring.enabled = true;
        chart.LayoutMirroring.childrenInherit = true;
        const first = findChild(chart, "chartTimeTick0");
        const last = findChild(chart, "chartTimeTick1");
        verify(first && last);
        tryVerify(() => first.x < last.x);
        compare(first.text, "60 s ago");
        compare(last.text, "Now");
    }

    function test_currentStatusDoesNotRewriteHistory() {
        const time = Date.now();
        const history = createTemporaryObject(chartPanel, testCase, {now: time});
        history.append("cpu", {capturedAtUtcMs: time - 3500, valid: true}, 0, "missing", 3000);
        compare(history.currentStatus("cpu", time - 1000, history.revision), "ready");
        compare(history.currentStatus("cpu", time, history.revision), "stale");
        history.append("cpu", {valid: false, status: "disconnected"}, undefined);
        compare(history.currentStatus("cpu", time, history.revision), "disconnected");
        const recorded = history.points("cpu", time, 30, history.revision);
        compare(recorded.length, 1);
        compare(recorded[0].status, "ready");
        compare(recorded[0].value, 0);
        history.append("cpu", {capturedAtUtcMs: time, valid: true}, 2);
        verify(history.points("cpu", time, 30, history.revision)[1].gap);
    }

    function test_networkFirstSampleZeroAndConnectionLoss() {
        const history = createTemporaryObject(chartPanel, testCase);
        const time = Date.now();
        const network = Qt.createQmlObject('import QtQuick; QtObject { property var interfaces; property var metrics; signal networkStatsChanged() }', history);
        const baseline = {name: "eth0", kind: "ethernet", ifIndex: 5, linkState: "up", rateValid: false};
        network.interfaces = [baseline];
        network.metrics = {meta: {valid: true, capturedAtUtcMs: time - 2000}};
        history.networkMonitor = network;
        history.captureNetwork();
        compare(history.buffers["rx:5:eth0"][0].status, "loading");
        compare(history.buffers["rx:5:eth0"][0].value, null);

        network.interfaces = [Object.assign({}, baseline, {rateValid: true, rxBytesPerSec: 0, txBytesPerSec: 0})];
        network.metrics = {meta: {valid: true, capturedAtUtcMs: time - 1000}};
        history.captureNetwork();
        compare(history.buffers["rx:5:eth0"][1].status, "ready");
        compare(history.buffers["rx:5:eth0"][1].value, 0);

        network.interfaces = [Object.assign({}, baseline, {linkState: "down"})];
        network.metrics = {meta: {valid: true, capturedAtUtcMs: time}};
        history.captureNetwork();
        compare(history.buffers["rx:5:eth0"].length, 3);
        compare(history.buffers["rx:5:eth0"][2].status, "disconnected");
        compare(history.buffers["rx:5:eth0"][2].value, null);

        network.interfaces = [{name: "eth1", ifIndex: 6, linkState: "up", rateValid: false}];
        network.metrics = {meta: {valid: false, status: "missing"}};
        history.captureNetwork();
        compare(history.currentStatus("rx:5:eth0", time, history.revision), "missing");
        compare(history.currentStatus("rx:6:eth1", time, history.revision), "missing");
        compare(history.buffers["rx:5:eth0"], undefined);

        network.interfaces = [];
        history.captureNetwork();
        compare(history.currentSamples["rx:6:eth1"], undefined);
    }

    function test_stalePeriodBreaksLineOnRecovery() {
        const time = Date.now();
        const history = createTemporaryObject(chartPanel, testCase, {now: time});
        history.append("cpu", {valid: true, capturedAtUtcMs: time - 1000}, 10, "missing", 3000);
        history.append("cpu", {valid: true, capturedAtUtcMs: time}, 15, "missing", 3000);
        history.append("cpu", {valid: true, capturedAtUtcMs: time + 3000}, 20, "missing", 3000);
        const rows = history.points("cpu", time + 3000, 30, history.revision);
        compare(rows.length, 3);
        compare(rows[1].gap, false);
        compare(rows[2].gap, true);
    }

    function test_diskSelectionDoesNotFollowReusedName() {
        const disk = Qt.createQmlObject('import QtQuick; QtObject { property var metrics; signal diskStatsChanged() }', testCase);
        disk.metrics = {blockDevices: [{name: "sda", kind: "physical", deviceNumber: "8:0", generation: "42"}]};
        const page = createTemporaryObject(monitor, testCase, {diskMonitor: disk, currentView: "storage"});
        page.storageId = page.storageSelectionKey(page.storageRows[0]);
        compare(page.storageHistoryKey, "8:0:42");
        disk.metrics = {blockDevices: [{name: "sda", kind: "physical", deviceNumber: "8:0", generation: "43"}]};
        compare(page.selectedStorage, undefined);
        compare(page.storageHistoryKey, "");
        disk.destroy();
    }

    Component {
        id: resourceCard
        Components.MetricCard {
            width: 240
            theme: testTheme
            title: "Memory"
            iconName: "media-memory"
            metricColor: testTheme.memory
            percent: 27
            historyKey: "ram"
            historyActive: true
        }
    }

    function test_resourceCardUsesHistoryAfterSecondValidSample() {
        const time = Date.now();
        const history = createTemporaryObject(chartPanel, testCase, {now: time});
        const card = createTemporaryObject(resourceCard, testCase, {history});
        const trend = findChild(card, "metricTrend");
        verify(trend);
        history.append("ram", {capturedAtUtcMs: time - 2000, valid: true}, 27);
        history.append("ram", {capturedAtUtcMs: time - 1000, valid: false}, 100);
        ++history.revision;
        compare(trend.points.length, 2);
        compare(trend.hasTrend, false);
        history.append("ram", {capturedAtUtcMs: time, valid: true}, 0);
        ++history.revision;
        compare(trend.hasTrend, true);
        compare(trend.points[2].value, 0);
    }

    function test_deviceHistoryRequiresVerifiedIdentity() {
        const history = createTemporaryObject(chartPanel, testCase);
        compare(history.diskIdentity({deviceNumber: "8:0"}), "");
        compare(history.diskIdentity({deviceNumber: "8:0", generation: "42"}), "8:0:42");
        compare(history.diskIdentity({deviceNumber: "8:0", generation: "43"}), "8:0:43");
        compare(history.interfaceIdentity({name: "eth0"}), "");
        compare(history.interfaceIdentity({name: "eth0", ifIndex: 4}), "4:eth0");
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

    function test_processConfirmationEscapeAndFocus() {
        processRows.clear();
        processRows.append({processData: {pid: 123, startTimeTicks: 900,
                                          name: "fixture", state: "S", nice: 2}});
        processes.actions = 0;
        const page = createTemporaryObject(resources, testCase);
        verify(page);
        const list = findChild(page, "processList");
        const dialog = findChild(page, "killConfirmDialog");
        list.forceActiveFocus(Qt.TabFocusReason);
        page.requestProcessConfirmation(123, 900, "fixture", null);
        tryCompare(dialog, "opened", true);
        verify(findChild(page, "cancelProcessAction").activeFocus);
        keyClick(Qt.Key_Escape);
        tryCompare(dialog, "visible", false);
        tryCompare(list, "activeFocus", true);
        compare(processes.actions, 0);
    }

    function test_gpuProcessConfirmationPreservesError() {
        const page = createTemporaryObject(monitor, testCase, {currentView: "gpu"});
        verify(page);
        page.pendingTerminationPid = 123;
        page.pendingTerminationStart = 900;
        page.pendingTerminationGpu = "one";
        page.pendingTerminationName = "Fixture renderer";
        const dialog = findChild(page, "terminateGpuProcessDialog");
        dialog.open();
        tryCompare(dialog, "opened", true);
        compare(page.Window.window.activeFocusItem.text, "Cancel");
        keyClick(Qt.Key_Tab);
        compare(page.Window.window.activeFocusItem.text, "End process");
        keyClick(Qt.Key_Space);
        compare(page.terminationError, gpu.statusMessage);
        verify(dialog.opened);
        keyClick(Qt.Key_Escape);
        tryCompare(dialog, "visible", false);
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

        // Issue #107: an update without an identity is a gap, not another GPU.
        gpu.metrics = {};
        panel.captureGpu();
        compare(panel.buffers.gpu.length, 1);
        compare(panel.currentSamples.gpu.status, "missing");
        gpu.metrics = {hardwareId: "one", meta: {valid: true, capturedAtUtcMs: now + 1000},
                       utilizationPercent: 7};
        panel.captureGpu();
        compare(panel.buffers.gpu.length, 2);
        compare(panel.buffers.gpu[1].value, 7);
        gpu.metrics = {hardwareId: "other", meta: {valid: true, capturedAtUtcMs: now + 2000},
                       utilizationPercent: 9};
        panel.captureGpu();
        compare(panel.buffers.gpu.length, 1);
        gpu.metrics = {hardwareId: "one", meta: {valid: true, capturedAtUtcMs: now},
                       utilizationPercent: 5};
        panel.captureGpu();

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
        const page = createTemporaryObject(monitor, testCase.parent, {currentView: "gpu"});
        verify(page);
        compare(page.inventory.length, 2);
        page.monitoredGpuId = "two";
        compare(page.monitoredGpu.hardwareId, "two");
        compare(page.controlGpuMetrics.hardwareId, "one");
        const fanTarget = findChild(page, "gpuFanControlTarget");
        const powerTarget = findChild(page, "gpuPowerControlTarget");
        compare(fanTarget.value, "No verified control target");
        compare(powerTarget.value, "No verified control target");
        const details = findChild(page, "gpuTechnicalDetails");
        verify(details && !details.checked);
        const measurements = details.parent.children.filter(item => item.objectName === "gpuMeasurementRow");
        verify(measurements.some(row => row.label === "Shared system memory"));
        verify(measurements.some(row => row.value.includes("RPM")));
        verify(measurements.some(row => row.value.includes("Unknown")));
        details.checked = true;
        verify(details.parent.children.some(item => item.objectName === "gpuTechnicalRow" && item.value === "amd.amdgpu"));
        compare(page.metric({valid: true}, 0, "%"), "0%");
        compare(page.metric({valid: false, status: "stale"}, 42, "%"), "Stale");
        compare(page.metric({valid: false, status: "suspended"}, 0, "°C"), "Suspended");
        compare(page.metric({valid: true}, undefined, "%"), "Unsupported");
        compare(page.gpuMetric({meta: {valid: true}, metricEvidence: {powerDrawW: {measurementState: "invalid"}}},
                               undefined, "W", "powerDrawW"), "Invalid measurement");
        compare(page.gpuMetric({meta: {valid: false, status: "unavailable"},
                                metricEvidence: {fanRpm: {measurementState: "unsupported"}}},
                               undefined, "RPM", "fanRpm"), "Not supported");
        compare(page.gpuClassLabel("integrated"), "Integrated");
        compare(page.gpuClassLabel("discrete"), "Discrete");
        compare(page.gpuClassLabel("virtual"), "Virtual");
        compare(page.compatibilityStatusLabel("limited"), "Limited");
    }

    function test_controlTargetsRequireIndependentVerification() {
        const page = createTemporaryObject(monitor, testCase, {currentView: "gpu", monitoredGpuId: "two"});
        fan.controlSupported = true;
        fan.serviceAvailable = true;
        compare(page.fanControlTarget, "");
        fan.sampleAvailable = true;
        compare(page.fanControlTarget, "gpu_fan");
        power.controlSupported = true;
        power.serviceAvailable = true;
        compare(page.powerControlTarget, "");
        power.verifiedControlTarget = "gpu_power";
        compare(page.powerControlTarget, "gpu_power");
        compare(page.monitoredGpu.hardwareId, "two");
        fan.serviceAvailable = false;
        power.serviceAvailable = false;
        compare(page.fanControlTarget, "");
        compare(page.powerControlTarget, "");
        fan.sampleAvailable = false;
        fan.controlSupported = false;
        power.controlSupported = false;
        power.verifiedControlTarget = "";
    }

    function test_rejectsGpuSampleForDifferentIdentity() {
        const history = createTemporaryObject(chartPanel, testCase, {gpuMonitor: gpu, gpuIdentity: "two"});
        const page = createTemporaryObject(monitor, testCase, {currentView: "gpu", monitoredGpuId: "two"});
        gpu.wrongIdentity = true;
        gpu.metricsChanged();
        history.captureGpu();
        compare(page.monitoredGpu.hardwareId, undefined);
        verify(!history.buffers.gpu);
        gpu.wrongIdentity = false;
        gpu.metricsChanged();
    }

}
