import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SectionPanel {
    id: history
    title: qsTr("Telemetry history")
    property var preferences: null
    property var cpuMonitor: null
    property var gpuMonitor: null
    property var ramMonitor: null
    property var diskMonitor: null
    property var networkMonitor: null
    property string gpuIdentity: ""
    property bool active: visible
    readonly property var windows: [30, 60, 300]
    property int windowSeconds: preferences?.chartWindowSeconds ?? 60
    property int metricMask: preferences?.chartMetricMask ?? 31
    property var sharedBuffer: null
    readonly property var buffer: sharedBuffer ?? localBuffer.item

    function metricColor(key) {
        if (key.startsWith("cpu")) return theme.cpu;
        if (key.startsWith("gpu")) return theme.gpu;
        if (key.startsWith("disk")) return theme.storage;
        if (key === "ram") return theme.memory;
        if (key === "network") return theme.network;
        return theme.accentA;
    }

    Loader {
        id: localBuffer
        active: !history.sharedBuffer
        sourceComponent: TelemetryBuffer {
            active: history.active
            cpuMonitor: history.cpuMonitor
            gpuMonitor: history.gpuMonitor
            ramMonitor: history.ramMonitor
            diskMonitor: history.diskMonitor
            networkMonitor: history.networkMonitor
            gpuIdentity: history.gpuIdentity
        }
    }

    readonly property var metrics: [
        {key: "cpu", label: qsTr("CPU usage"), unit: "%", ceiling: 100},
        {key: "gpu", label: qsTr("GPU usage"), unit: "%", ceiling: 100},
        {key: "ram", label: qsTr("RAM usage"), unit: "%", ceiling: 100},
        {key: "disk", label: qsTr("Busiest physical disk"), unit: "%", ceiling: 100},
        {key: "network", label: qsTr("Network receive + transmit"), unit: qsTr("MiB/s")},
        {key: "cpuTemp", label: qsTr("CPU temperature"), unit: "°C"},
        {key: "gpuTemp", label: qsTr("GPU temperature"), unit: "°C"},
        {key: "gpuPower", label: qsTr("GPU power"), unit: "W"},
        {key: "cpuPower", label: qsTr("CPU package power"), unit: "W"},
        {key: "batteryPower", label: qsTr("Total battery power"), unit: "W"},
        {key: "diskTemp", label: qsTr("Highest disk temperature"), unit: "°C"}
    ]

    ThemedComboBox {
        theme: history.theme
        Accessible.name: qsTr("History time range")
        textRole: "label"
        model: [
            {label: qsTr("Last 30 seconds")},
            {label: qsTr("Last minute")},
            {label: qsTr("Last 5 minutes")}
        ]
        currentIndex: history.windows.indexOf(history.windowSeconds)
        onActivated: {
            if (history.preferences)
                history.preferences.chartWindowSeconds = history.windows[currentIndex];
            else
                history.windowSeconds = history.windows[currentIndex];
        }
    }

    DisclosureButton {
        id: showMetrics
        theme: history.theme
        caption: qsTr("Choose metrics")
    }

    Flow {
        Layout.fillWidth: true
        visible: showMetrics.checked
        Repeater {
            model: history.metrics
            ThemedCheckBox {
                theme: history.theme
                required property var modelData
                required property int index
                text: modelData.label
                checked: !!(history.metricMask & (1 << index))
                onToggled: {
                    const mask = history.metricMask ^ (1 << index);
                    if (history.preferences)
                        history.preferences.chartMetricMask = mask;
                    else
                        history.metricMask = mask;
                }
            }
        }
    }

    GridLayout {
        id: chartGrid
        Layout.fillWidth: true
        columns: width >= 600 ? 2 : 1

        Repeater {
            model: history.metrics
            delegate: ColumnLayout {
                id: plot
                required property var modelData
                required property int index
                visible: !!(history.metricMask & (1 << index))
                Layout.fillWidth: true
                Layout.minimumWidth: 0

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("%1 (%2)").arg(plot.modelData.label).arg(plot.modelData.unit)
                    color: history.theme.text
                }
                TelemetrySparkline {
                    id: chart
                    Layout.fillWidth: true
                    Layout.preferredHeight: 54
                    active: history.active && plot.visible && !!history.buffer
                    points: active ? history.buffer.points(plot.modelData.key, history.buffer.now,
                                                           history.windowSeconds, history.buffer.revision) : []
                    endTime: history.buffer?.now ?? 0
                    windowMs: history.windowSeconds * 1000
                    maxValue: plot.modelData.ceiling ?? 0
                    theme: history.theme
                    lineColor: history.metricColor(plot.modelData.key)
                    inspectionLabel: plot.modelData.label
                    unit: plot.modelData.unit
                }
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: history.theme.textMuted
                    text: chart.inspectionText
                }
            }
        }
    }
}
