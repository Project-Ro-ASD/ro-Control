import QtQuick
import QtQuick.Controls

ThemedComboBox {
    id: range
    required property int seconds
    signal rangeSelected(int seconds)

    objectName: "historyRangeSelector"
    Accessible.name: qsTr("History time range")
    model: [30, 60, 300]
    currentIndex: model.indexOf(seconds)
    displayText: rangeLabel(seconds)
    implicitWidth: Math.max(Math.round(148 * uiScale), labelMetrics.width + leftPadding + rightPadding)
    onActivated: index => rangeSelected(model[index])

    function rangeLabel(seconds) {
        switch (seconds) {
        case 30: return qsTr("Last 30 seconds");
        case 300: return qsTr("Last 5 minutes");
        default: return qsTr("Last minute");
        }
    }

    TextMetrics {
        id: labelMetrics
        font: range.font
        text: range.displayText
    }

    delegate: ItemDelegate {
        required property int index
        required property int modelData
        width: range.popup.width
        text: range.rangeLabel(modelData)
        highlighted: range.highlightedIndex === index
    }
}
