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
            // Controls resolves the KDE icon first, then the bundled symbolic icon.
            anchors.centerIn: parent
            width: control.size
            height: control.size
            focusPolicy: Qt.NoFocus
            hoverEnabled: false
            background: null
            padding: 0
            icon.name: control.name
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
