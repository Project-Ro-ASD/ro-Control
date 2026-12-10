import QtQuick
import QtQuick.Controls

CheckBox {
    id: control
    required property var theme
    spacing: theme.tokens.spaceSm
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    implicitHeight: Math.max(theme.metrics.controlHeight, contentItem.implicitHeight + topPadding + bottomPadding)

    indicator: Rectangle {
        implicitWidth: 18
        implicitHeight: 18
        x: control.mirrored ? control.width - control.rightPadding - width : control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: control.theme.tokens.radiusXs
        color: control.checked && control.enabled ? control.theme.accentA : control.theme.cardStrong
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? control.theme.text : control.theme.controlBorder

        Text {
            anchors.centerIn: parent
            text: control.checkState === Qt.PartiallyChecked ? "−" : control.checked ? "✓" : ""
            color: control.enabled ? control.theme.onAccent : control.theme.textMuted
            font.weight: Font.Bold
        }
    }

    contentItem: Text {
        leftPadding: control.mirrored ? 0 : control.indicator.width + control.spacing
        rightPadding: control.mirrored ? control.indicator.width + control.spacing : 0
        text: control.text
        color: control.enabled ? control.theme.text : control.theme.textMuted
        font: control.font
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
    }
}
