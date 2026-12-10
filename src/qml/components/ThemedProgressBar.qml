import QtQuick
import QtQuick.Controls

ProgressBar {
    id: bar
    required property var theme
    property color tint: theme.accentA

    from: 0
    to: 100
    padding: 0

    background: Rectangle {
        implicitWidth: bar.theme.tokens.spaceLg * 4
        implicitHeight: bar.theme.tokens.spaceXs
        radius: height / 2
        color: bar.theme.grid
    }

    contentItem: Item {
        Rectangle {
            x: bar.mirrored ? parent.width - width : 0
            width: bar.position * parent.width
            height: parent.height
            radius: height / 2
            color: bar.tint
        }
    }
}
