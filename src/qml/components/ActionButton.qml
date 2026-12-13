import QtQuick
import "../style" as Style
import QtQuick.Controls

Button {
    id: control
    required property var theme
    property string tone: "neutral"
    property bool compact: false
    property bool selected: false
    Accessible.name: text
    Accessible.selected: selected || checked
    property real uiScale: 1

    readonly property color fillColor: tone === "primary" ? theme.accentA : tone === "tertiary" ? "transparent"
                                     : tone === "danger" ? theme.dangerBg : theme.cardStrong
    readonly property color borderColor: tone === "danger" ? theme.danger
                                         : tone === "warning" ? theme.warning
                                         : tone === "success" ? theme.success
                                         : tone === "primary" ? theme.accentA : theme.controlBorder
    readonly property color textColor: !enabled ? theme.textSoft
                                       : tone === "primary" ? theme.onAccent
                                       : tone === "danger" ? theme.danger
                                       : tone === "warning" ? theme.warning
                                       : tone === "success" ? theme.success : theme.text
    activeFocusOnTab: true
    hoverEnabled: true

    implicitHeight: compact ? Math.max(Math.round(theme.metrics.controlHeight * uiScale),
                                       contentItem.implicitHeight + topPadding + bottomPadding) : Math.max(Math.round((theme.metrics.controlHeight + Style.RoTokens.spaceSm) * uiScale),
                                                          contentItem.implicitHeight + topPadding + bottomPadding)
    implicitWidth: Math.max(compact ? 0 : 160, contentItem.implicitWidth + leftPadding + rightPadding)
    leftPadding: Math.round((compact ? Style.RoTokens.spaceMd : Style.RoTokens.spaceLg) * uiScale)
    rightPadding: leftPadding
    topPadding: Math.round((compact ? Style.RoTokens.spaceXs : Style.RoTokens.spaceMd) * uiScale)
    bottomPadding: topPadding

    contentItem: Text {
        text: control.text
        color: control.textColor
        font.pixelSize: control.compact ? Math.round(control.theme.metrics.body * control.uiScale) : Math.round(control.theme.metrics.actionText * control.uiScale)
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }

    background: Rectangle {
        radius: control.compact ? Style.RoTokens.radiusSm : Style.RoTokens.radiusMd
        color: !control.enabled ? (control.selected ? control.theme.infoBg : control.theme.cardStrong)
            : control.down ? control.theme.mix(control.fillColor.a ? control.fillColor : control.theme.card, control.textColor, 0.18)
            : control.selected || control.checked || control.hovered ? control.theme.mix(control.fillColor.a ? control.fillColor : control.theme.card, control.textColor, 0.10)
            : control.fillColor
        Behavior on color {
            enabled: control.visible && control.enabled && Style.Motion.fastMs > 0
            ColorAnimation { duration: Style.Motion.fastMs; easing.type: Style.Motion.exitEasing }
        }
        border.width: control.visualFocus ? 2 * Style.RoTokens.borderWidth : Style.RoTokens.borderWidth
        border.color: control.visualFocus || control.selected ? control.theme.accentA : !control.enabled ? control.theme.border
            : control.tone === "tertiary" ? "transparent" : control.borderColor
        Rectangle {
            objectName: "keyboardFocusRing"
            anchors.fill: parent
            anchors.margins: -Style.RoTokens.spaceXs
            radius: parent.radius + Style.RoTokens.spaceXs
            color: "transparent"
            border.width: 2 * Style.RoTokens.borderWidth
            border.color: control.theme.accentA
            visible: control.visualFocus
        }
    }
}
