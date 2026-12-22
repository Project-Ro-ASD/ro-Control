import QtQuick
import QtQuick.Controls

// The icon of an application or process: the one from its desktop entry, or a
// drawing that tells what kind of process it is.
Item {
    id: root
    required property var theme
    // Name in the icon theme or a file URL; empty when there is none.
    property string icon: ""
    property string kind: "program"
    property int size: 24
    readonly property bool drawn: icon.length === 0
    readonly property bool symbolic: icon.endsWith("-symbolic")
    readonly property int drawingSize: drawn ? Math.round(size * 0.75) : size
    readonly property string drawing: ({
        application: "process-application",
        terminal: "process-terminal",
        service: "process-service",
        kernel: "cpu",
        session: "computer",
        container: "package-x-generic"
    })[kind] ?? "process-program"

    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true

    Rectangle {
        anchors.fill: parent
        visible: root.drawn
        radius: Math.round(root.size / 5)
        color: root.theme.cardStrong
    }

    // A tool button resolves theme icons the same way as the rest of the page.
    ToolButton {
        anchors.centerIn: parent
        width: root.size
        height: root.size
        padding: 0
        background: null
        enabled: false
        opacity: 1
        focusPolicy: Qt.NoFocus
        display: AbstractButton.IconOnly
        icon.name: root.icon.includes(":") ? "" : root.icon
        icon.source: root.drawn ? Qt.resolvedUrl("../assets/navigation/" + root.drawing + ".svg")
                   : root.icon.includes(":") ? root.icon : ""
        icon.width: root.drawingSize
        icon.height: root.drawingSize
        icon.color: root.drawn || root.symbolic ? root.theme.textMuted : "transparent"
        Accessible.ignored: true
    }
}
