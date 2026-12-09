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
        id: cpu
        property bool available: true
        property real usagePercent: 0
        property int temperatureC: 42
        property var metrics: ({})
        property var batteryMetrics: ({})
    }

    QtObject {
        id: network
        property bool available: true
        property int interfaceCount: 1
        property int totalRxBytesPerSec: 0
        property int totalTxBytesPerSec: 0
        property var interfaces: []
    }

    Component {
        id: overview
        Pages.OverviewPage {
            anchors.fill: parent
            cpuMonitor: cpu
            networkMonitor: network
        }
    }

    function test_overviewDistinguishesZeroFromMissing() {
        const page = createTemporaryObject(overview, testCase);
        verify(page);
        compare(page.cpuValueText(), "—");
        compare(page.networkValueText(), "—");

        cpu.metrics = {usagePercent: 0};
        cpu.batteryMetrics = {meta: {valid: true}, batteries: [{chargePercent: 72}]};
        network.interfaces = [{rateValid: true}];
        compare(page.cpuValueText(), "0.0%");
        compare(page.cpuSubtitleText(), "Battery 72%");
        compare(page.networkValueText(), "0 B/s");

        cpu.batteryMetrics = {meta: {valid: false}, batteries: [{chargePercent: 72}]};
        verify(page.cpuSubtitleText().includes("42 °C"));
    }
}
