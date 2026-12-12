import QtQuick
import "../style" as Style
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: entry
    required property var theme
    required property string title
    required property string iconName
    property bool compact: false
    property bool selected: false
    property real uiScale: 1

    text: title
    flat: true
    hoverEnabled: true
    readonly property int symbolSize: Math.round(theme.metrics.iconSize * uiScale)
    implicitWidth: compact ? symbolSize + 2 * theme.tokens.spaceSm : contentItem.implicitWidth + 2 * leftPadding
    implicitHeight: Math.max(Math.round(theme.metrics.controlHeight * uiScale),
                             contentItem.implicitHeight + topPadding + bottomPadding)
    leftPadding: compact ? 0 : theme.tokens.spaceMd
    rightPadding: leftPadding
    font.weight: selected ? Font.DemiBold : Font.Normal
    Accessible.name: title
    Accessible.selected: selected
    ToolTip.visible: compact && enabled && (hovered || visualFocus)
    ToolTip.text: title
    ToolTip.delay: 500

    contentItem: RowLayout {
        spacing: entry.theme.tokens.spaceSm

        NavIcon {
            Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
            visible: entry.iconName.length > 0
            name: entry.iconName
            tint: entry.selected ? entry.theme.accentA : entry.theme.textMuted
            size: entry.symbolSize
        }

        Label {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            visible: !entry.compact
            text: entry.title
            textFormat: Text.PlainText
            font: entry.font
            color: entry.theme.text
            wrapMode: Text.Wrap
            Accessible.ignored: true
        }
    }

    background: Rectangle {
        radius: entry.theme.tokens.radiusSm
        color: entry.down ? entry.theme.pressed
                              : entry.selected ? entry.theme.selected
                              : entry.hovered ? entry.theme.hover : "transparent"
        Behavior on color {
            enabled: entry.enabled && Style.Motion.fastMs > 0
            ColorAnimation { duration: Style.Motion.fastMs; easing.type: Style.Motion.exitEasing }
        }
        border.width: entry.visualFocus ? 2 * entry.theme.tokens.borderWidth : 0
        border.color: entry.theme.accentA

        Rectangle {
            visible: entry.selected
            anchors.left: parent.left
            anchors.leftMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: Math.round(parent.height / 2)
            radius: 2
            color: entry.theme.accentA
        }
    }
}
