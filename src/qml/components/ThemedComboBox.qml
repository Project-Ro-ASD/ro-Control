import QtQuick
import QtQuick.Controls

ComboBox {
    id: box
    required property var theme
    property real uiScale: 1

    implicitContentWidthPolicy: ComboBox.WidestText
    implicitWidth: Math.max(Math.round(148 * uiScale), implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(Math.round(theme.metrics.controlHeight * uiScale),
                             contentItem.implicitHeight + topPadding + bottomPadding)
    leftPadding: mirrored ? indicator.width + 2 * theme.tokens.spaceSm : theme.tokens.spaceMd
    rightPadding: mirrored ? theme.tokens.spaceMd : indicator.width + 2 * theme.tokens.spaceSm
    palette.text: theme.text
    palette.window: theme.card
    palette.base: theme.card
    palette.light: theme.accentA
    palette.midlight: theme.accentA
    palette.mid: theme.controlBorder
    palette.dark: theme.accentA
    palette.highlight: theme.accentA
    palette.highlightedText: theme.onAccent

    contentItem: Label {
        text: box.displayText
        textFormat: Text.PlainText
        color: box.enabled ? box.theme.text : box.theme.textMuted
        horizontalAlignment: Text.AlignLeft
        LayoutMirroring.enabled: box.mirrored
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Label {
        x: box.mirrored ? box.theme.tokens.spaceSm : box.width - width - box.theme.tokens.spaceSm
        anchors.verticalCenter: parent.verticalCenter
        text: box.popup.visible ? "⌃" : "⌄"
        color: box.theme.text
        font.pixelSize: Math.round(box.theme.metrics.sectionTitle * box.uiScale)
        Accessible.ignored: true
    }

    background: Rectangle {
        radius: box.theme.tokens.radiusSm
        color: box.down ? box.theme.pressed : box.hovered ? box.theme.hover : box.theme.cardStrong
        border.width: box.visualFocus ? 2 : 1
        border.color: box.visualFocus ? box.theme.accentA : box.theme.controlBorder
    }
}
