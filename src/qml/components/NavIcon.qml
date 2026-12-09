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

    contentItem: ToolButton {
        // Controls resolves the KDE icon first, then the bundled symbolic icon.
        focusPolicy: Qt.NoFocus
        hoverEnabled: false
        background: null
        padding: 0
        icon.name: control.name
        icon.source: Qt.resolvedUrl("../assets/navigation/" + control.name + ".svg")
        icon.width: control.size
        icon.height: control.size
        icon.color: control.tint
        Accessible.ignored: true
        enabled: false
        opacity: 1
    }
}
