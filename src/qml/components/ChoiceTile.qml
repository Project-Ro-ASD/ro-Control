import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style" as Style

// One of several choices of which exactly one applies: its name and, in a few
// words, what it means.
Button {
    id: tile
    required property var theme
    property real uiScale: 1
    property string description: ""
    property bool selected: false

    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.description: description
    Accessible.checked: selected
    activeFocusOnTab: true
    hoverEnabled: true
    padding: Math.round(theme.tokens.spaceMd * uiScale)
    implicitWidth: 0
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding

    background: Rectangle {
        radius: tile.theme.tokens.radiusMd
        color: tile.selected ? tile.theme.infoBg
             : tile.down ? tile.theme.pressed
             : tile.hovered && tile.enabled ? tile.theme.hover : tile.theme.card
        border.width: tile.selected || tile.visualFocus ? 2 : 1
        border.color: tile.selected || tile.visualFocus ? tile.theme.accentA
                    : tile.enabled ? tile.theme.controlBorder : tile.theme.border
    }

    contentItem: RowLayout {
        spacing: Math.round(tile.theme.tokens.spaceSm * tile.uiScale)

        Rectangle {
            Layout.alignment: tile.description.length > 0 ? Qt.AlignTop : Qt.AlignVCenter
            Layout.topMargin: tile.description.length > 0 ? 1 : 0
            implicitWidth: Math.round(16 * tile.uiScale)
            implicitHeight: implicitWidth
            radius: width / 2
            color: "transparent"
            border.width: tile.selected ? 2 : 1
            border.color: tile.selected ? tile.theme.accentA
                        : tile.enabled ? tile.theme.controlBorder : tile.theme.border

            Rectangle {
                anchors.centerIn: parent
                width: parent.width / 2
                height: width
                radius: width / 2
                visible: tile.selected
                color: tile.theme.accentA
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: tile.text
                textFormat: Text.PlainText
                color: tile.enabled || tile.selected ? tile.theme.text : tile.theme.textMuted
                font.pixelSize: Math.round(tile.theme.metrics.body * tile.uiScale)
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }

            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: tile.description
                textFormat: Text.PlainText
                color: tile.theme.textMuted
                font.pixelSize: Math.round(tile.theme.metrics.caption * tile.uiScale)
                wrapMode: Text.Wrap
            }

            // Keeps both lines at the top; a name alone stays in the middle.
            Item {
                Layout.fillHeight: true
                visible: tile.description.length > 0
            }
        }
    }
}
