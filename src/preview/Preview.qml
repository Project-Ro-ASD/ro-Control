import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    required property var snapshot
    title: qsTr("ro-Control Preview")
    width: 700
    height: 540
    minimumWidth: 340
    visible: true
    color: palette.window

    component Metric: ColumnLayout {
        required property string label
        required property string reading
        spacing: 4
        Label {
            Layout.fillWidth: true
            text: parent.label
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: parent.reading
            wrapMode: Text.WrapAnywhere
            textFormat: Text.PlainText
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 16
            Layout.margins: 16

            Label {
                Layout.fillWidth: true
                Layout.margins: 16
                text: qsTr("Hardware and telemetry")
                Accessible.role: Accessible.Heading
                font.pixelSize: 25
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Metric {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                label: qsTr("Operating system and kernel")
                reading: [window.snapshot.system, window.snapshot.kernel].filter(Boolean).join(" · ")
            }
            Metric {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                label: qsTr("CPU architecture and logical processors")
                reading: qsTr("%1 · %2").arg(window.snapshot.architecture || qsTr("Unknown"))
                    .arg(window.snapshot.logicalProcessors > 0
                         ? Number(window.snapshot.logicalProcessors).toLocaleString(Qt.locale(), "f", 0)
                         : qsTr("Unknown"))
            }
            Metric {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                label: qsTr("Available / total memory")
                reading: window.snapshot.memory.totalKiB > 0 && window.snapshot.memory.availableKiB >= 0
                    ? qsTr("%1 / %2 MiB")
                        .arg((window.snapshot.memory.availableKiB / 1024).toLocaleString(Qt.locale(), "f", 0))
                        .arg((window.snapshot.memory.totalKiB / 1024).toLocaleString(Qt.locale(), "f", 0))
                    : qsTr("Unknown")
            }
            Metric {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                label: qsTr("CPU pressure, last 10 seconds")
                reading: window.snapshot.cpuPressure.some?.avg10Percent >= 0
                    ? qsTr("%1%").arg(Number(window.snapshot.cpuPressure.some.avg10Percent).toLocaleString(Qt.locale(), "f", 2))
                    : qsTr("Unknown")
            }
            Metric {
                Layout.fillWidth: true
                Layout.margins: 16
                label: qsTr("Graphics devices")
                reading: window.snapshot.graphics.length
                    ? Array.from(window.snapshot.graphics, entry =>
                        [entry.id, entry.vendor, entry.device].filter(Boolean).join(" · ")).join("\n")
                    : qsTr("No graphics devices detected")
            }
        }
    }
}
