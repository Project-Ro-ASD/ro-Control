import QtQuick
import QtQuick.Controls

SpinBox {
    id: control
    required property var theme
    property real uiScale: 1

    implicitHeight: Math.round(theme.metrics.controlHeight * uiScale)
    palette.text: theme.text
    palette.buttonText: theme.text
    palette.base: theme.card
    palette.button: theme.cardStrong
    palette.highlight: theme.accentA
    palette.highlightedText: theme.onAccent

    background: Rectangle {
        radius: control.theme.tokens.radiusSm
        color: control.theme.card
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? control.theme.accentA : control.theme.controlBorder
    }
}
