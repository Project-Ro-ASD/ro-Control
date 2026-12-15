import QtQuick
import "../style/StatusText.js" as Status

Flow {
    id: status
    required property var theme
    property real uiScale: 1
    property var client: null

    readonly property string connection: client?.connectionState ?? "unknown"
    readonly property bool connecting: connection === "connecting" || connection === "reconnecting"
    spacing: theme.tokens.spaceSm

    StatusIndicator {
        width: Math.min(implicitWidth, status.width)
        theme: status.theme
        tone: status.connection === "connected" ? "success"
              : status.connecting || status.connection === "unknown" ? "neutral" : "warning"
        text: qsTr("Control service · %1").arg(Status.label(status.connection))
    }

    ActionButton {
        objectName: "controlServiceRetry"
        visible: !!status.client && status.connection !== "connected"
        enabled: !status.connecting
        compact: true
        theme: status.theme
        uiScale: status.uiScale
        text: qsTr("Retry")
        onClicked: status.client.probeConnection()
    }
}
