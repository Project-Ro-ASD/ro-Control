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
}
