import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: row
    required property var theme
    required property string label
    required property string value
    property bool numeric: false
    spacing: theme.tokens.spaceMd

    Label {
        Layout.preferredWidth: 170
        Layout.maximumWidth: 240
        Layout.minimumWidth: 60
        text: row.label
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        color: row.theme.textMuted
    }
    Label {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        text: row.value
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        horizontalAlignment: row.numeric ? Text.AlignRight : Text.AlignLeft
        color: row.theme.text
    }
}
