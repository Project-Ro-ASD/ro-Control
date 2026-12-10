import QtQuick
import "../style" as Style
import QtQuick.Controls

ToolButton {
    id: control

    required property var theme
    property real uiScale: 1.0
    property bool busy: false
    property bool darkMode: false
    property string tooltip: qsTr("Refresh")

    implicitWidth: Math.round(theme.metrics.controlHeight * uiScale)
    implicitHeight: implicitWidth
    Accessible.name: tooltip
    Accessible.description: busy ? qsTr("Refreshing…") : ""
    display: AbstractButton.IconOnly
    opacity: enabled ? 1.0 : 0.55
    ToolTip {
        id: refreshTip
        visible: control.tooltip.length > 0 && (control.hovered || control.visualFocus)
        text: control.tooltip
        delay: 300
        timeout: 5000
        topPadding: Math.round(Style.RoTokens.spaceSm * control.uiScale)
        bottomPadding: Math.round(Style.RoTokens.spaceSm * control.uiScale)
        leftPadding: Math.round(Style.RoTokens.spaceMd * control.uiScale)
        rightPadding: Math.round(Style.RoTokens.spaceMd * control.uiScale)

        contentItem: Label {
            text: refreshTip.text
            color: control.theme && control.theme.text ? control.theme.text : (theme.text)
            font.pixelSize: Math.round(11 * control.uiScale)
            font.weight: Font.Medium
        }

        background: Rectangle {
            radius: Style.RoTokens.radiusSm
            color: theme.card
            border.width: 1
            border.color: control.darkMode ? theme.border : theme.textMuted

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.margins: 3
                width: 3
                radius: Math.min(width, height) / 2
                color: control.theme && control.theme.accentA ? control.theme.accentA : theme.accentA
            }
        }
    }

    contentItem: Item {
        implicitWidth: Math.round(22 * control.uiScale)
        implicitHeight: Math.round(22 * control.uiScale)

        Image {
            id: refreshIcon
            anchors.centerIn: parent
            width: Math.round(20 * control.uiScale)
            height: Math.round(20 * control.uiScale)
            source: {
                const name = control.darkMode ? "icon-refresh-light.svg" : "icon-refresh.svg";
                return Qt.resolvedUrl(".").toString().startsWith("qrc:")
                    ? "qrc:/qt/qml/rocontrol/assets/" + name : Qt.resolvedUrl("../assets/" + name);
            }
            fillMode: Image.PreserveAspectFit
            smooth: true
            antialiasing: true
            opacity: control.enabled ? 1.0 : 0.65
            scale: control.down ? 0.92 : control.hovered && control.enabled ? 1.06 : 1.0

            Behavior on scale {
                NumberAnimation { duration: Style.Motion.fastMs; easing.type: Easing.OutCubic }
            }

            RotationAnimation {
                id: busySpin
                target: refreshIcon
                property: "rotation"
                running: control.visible && control.busy && Style.Motion.factor > 0
                from: 0
                to: 360
                duration: 900 * Style.Motion.factor
                loops: Animation.Infinite
            }

            NumberAnimation {
                id: clickSpin
                target: refreshIcon
                property: "rotation"
                from: refreshIcon.rotation
                to: refreshIcon.rotation + 180
                duration: Style.Motion.fastMs
                easing.type: Easing.OutCubic
            }
        }
    }

    background: Rectangle {
        radius: control.theme.tokens.radiusSm
        color: control.down ? control.theme.pressed : control.hovered ? control.theme.hover : control.theme.cardStrong
        border.width: control.visualFocus ? 2 : 1
        border.color: control.visualFocus ? control.theme.accentA : control.theme.controlBorder
    }

    onClicked: {
        if (!busy)
            clickSpin.restart();
    }
}
