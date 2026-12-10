import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: row

    required property var theme
    property string label: ""
    property string value: ""

    radius: Style.RoTokens.radiusMd
    color: theme.cardStrong
    border.width: 1
    border.color: theme.border
    implicitHeight: contentRow.implicitHeight + 2 * Style.RoTokens.spaceSm

    RowLayout {
        id: contentRow
        anchors.fill: parent
        anchors.margins: Style.RoTokens.spaceMd
        spacing: Style.RoTokens.spaceMd

        Label {
            Layout.preferredWidth: 178
            text: row.label
            color: row.theme.textMuted
            font.pixelSize: 13
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
        }

        Label {
            Layout.fillWidth: true
            text: row.value
            color: row.theme.text
            font.pixelSize: 14
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
        }
    }
}
