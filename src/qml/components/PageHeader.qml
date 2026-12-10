import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: header
    required property var theme
    required property string title
    property string subtitle
    property real uiScale: 1
    spacing: theme.tokens.spaceXs

    Label {
        Layout.fillWidth: true
        text: header.title
        color: header.theme.text
        font.pixelSize: Math.round(header.theme.metrics.pageTitle * header.uiScale)
        font.weight: Font.DemiBold
        wrapMode: Text.WordWrap
        Accessible.role: Accessible.Heading
    }

    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        text: header.subtitle
        textFormat: Text.PlainText
        color: header.theme.textMuted
        wrapMode: Text.Wrap
    }
}
