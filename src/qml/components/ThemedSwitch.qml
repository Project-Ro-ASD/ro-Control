import QtQuick
import QtQuick.Controls

Switch {
    id: control
    required property var theme

    implicitHeight: Math.max(theme.metrics.controlHeight, contentItem.implicitHeight + topPadding + bottomPadding)
    implicitWidth: Math.max(indicator.width, contentItem.implicitWidth) + leftPadding + rightPadding
    spacing: theme.tokens.spaceMd

    indicator: Rectangle {
        implicitWidth: 36
        implicitHeight: 20
        x: control.mirrored ? control.width - control.rightPadding - width : control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: height / 2
        color: control.checked && control.enabled ? control.theme.accentA : control.theme.cardStrong
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? control.theme.text : control.theme.controlBorder

        Rectangle {
            width: 12
            height: width
            radius: width / 2
            x: control.checked !== control.mirrored ? parent.width - width - 4 : 4
            anchors.verticalCenter: parent.verticalCenter
            color: control.checked && control.enabled ? control.theme.onAccent : control.theme.textMuted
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
