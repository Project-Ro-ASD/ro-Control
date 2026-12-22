import QtQuick
import QtQuick.Controls

Control {
    id: control
    required property string name
    required property color tint
    property int size: 20
    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true

    contentItem: Item {
        ToolButton {
            // Always the bundled drawing: the icon theme may only have a coloured
            // one, and tinting turns that into a solid square.
            anchors.centerIn: parent
            width: control.size
            height: control.size
            focusPolicy: Qt.NoFocus
            hoverEnabled: false
            background: null
            padding: 0
            icon.source: control.name.length ? Qt.resolvedUrl("../assets/navigation/" + control.name + ".svg") : ""
            icon.width: control.size
            icon.height: control.size
            icon.color: control.tint
            Accessible.ignored: true
            display: AbstractButton.IconOnly
            enabled: false
        }
    }
}
