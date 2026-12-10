import QtQuick
import QtQuick.Controls

TextField {
    id: field
    required property var theme
    property real uiScale: 1

    implicitHeight: Math.max(Math.round(theme.metrics.controlHeight * uiScale),
                             contentHeight + topPadding + bottomPadding)
    leftPadding: theme.tokens.spaceMd
    rightPadding: leftPadding
    color: enabled ? theme.text : theme.textMuted
    placeholderTextColor: theme.textMuted
    selectionColor: theme.accentA
    selectedTextColor: theme.onAccent
    Accessible.name: placeholderText

    background: Rectangle {
        radius: field.theme.tokens.radiusSm
        color: field.enabled ? field.theme.card : field.theme.cardStrong
        border.width: field.activeFocus ? 2 : 1
        border.color: field.activeFocus ? field.theme.accentA : field.theme.controlBorder
    }
}
