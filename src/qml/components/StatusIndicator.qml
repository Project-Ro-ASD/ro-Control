import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Control {
    id: indicator
    required property var theme
    required property string text
    property string tone: "neutral"
    readonly property color statusColor: tone === "error" ? theme.danger
        : tone === "warning" ? theme.warning : tone === "success" ? theme.success : theme.textMuted
    padding: theme.tokens.spaceSm
    Accessible.role: Accessible.StaticText
    Accessible.name: text

    background: Rectangle {
        radius: indicator.theme.tokens.radiusSm
        color: indicator.tone === "error" ? indicator.theme.dangerBg
             : indicator.tone === "warning" ? indicator.theme.warningBg
             : indicator.tone === "success" ? indicator.theme.successBg : indicator.theme.card
        border.color: indicator.theme.border
    }

    contentItem: RowLayout {
        spacing: indicator.theme.tokens.spaceSm
        Rectangle {
            implicitWidth: indicator.theme.tokens.spaceSm
            implicitHeight: implicitWidth
            radius: width / 2
            color: indicator.statusColor
        }
        Label {
            Layout.fillWidth: true
            text: indicator.text
            textFormat: Text.PlainText
            color: indicator.theme.text
            wrapMode: Text.Wrap
            Accessible.ignored: true
        }
    }
}
