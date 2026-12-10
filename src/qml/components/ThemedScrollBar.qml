import QtQuick
import QtQuick.Controls

ScrollBar {
    id: control
    required property var theme
    policy: ScrollBar.AsNeeded
    padding: 2
    minimumSize: 0.08

    contentItem: Rectangle {
        implicitWidth: 6
        implicitHeight: 6
        radius: 3
        color: control.pressed || control.hovered ? control.theme.accentA : control.theme.controlBorder
        visible: control.size < 1
    }
}
