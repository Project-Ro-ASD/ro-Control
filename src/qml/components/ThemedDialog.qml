import QtQuick
import QtQuick.Controls
import "../style" as Style

Dialog {
    id: dialog

    required property var theme
    property real uiScale: 1

    focus: true
    palette.window: theme.card
    palette.windowText: theme.text
    palette.base: theme.shellAlt
    palette.text: theme.text
    palette.button: theme.cardStrong
    palette.buttonText: theme.text
    palette.highlight: theme.accentA
    palette.highlightedText: theme.onAccent
    padding: Math.round(theme.tokens.spaceLg * uiScale)

    Connections {
        target: dialog.parent
        function onVisibleChanged() {
            if (!dialog.parent.visible && dialog.visible)
                dialog.close();
        }
    }

    background: Rectangle {
        radius: Math.round(dialog.theme.tokens.radiusLg * dialog.uiScale)
        color: dialog.theme.card
        border.width: dialog.theme.tokens.borderWidth
        border.color: dialog.theme.border
    }

    enter: Transition {
        enabled: Style.Motion.fastMs > 0
        NumberAnimation {
            property: "opacity"
            from: 0.88
            to: 1
            duration: Style.Motion.fastMs
            easing.type: Style.Motion.exitEasing
        }
    }

    exit: Transition {
        enabled: Style.Motion.fastMs > 0
        NumberAnimation {
            property: "opacity"
            to: 0
            duration: Style.Motion.fastMs
            easing.type: Style.Motion.exitEasing
        }
    }
}
