import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A subject that needs nothing from the user: its state at a glance. Clicking
// opens the page that knows more.
Button {
    id: tile
    required property var theme
    property real uiScale: 1
    property string subject: ""
    property string reading: ""
    property string sentence: ""
    // "success", "warning", "error", "info" or "neutral"
    property string tone: "neutral"

    readonly property color toneColor: tone === "success" ? theme.success
                                     : tone === "warning" ? theme.warning
                                     : tone === "error" ? theme.danger
                                     : tone === "info" ? theme.accentA : theme.textMuted

    Accessible.name: [subject, reading].filter(Boolean).join(" · ")
    Accessible.description: sentence
    activeFocusOnTab: true
    hoverEnabled: true
    padding: Math.round(theme.tokens.spaceMd * uiScale)
    leftPadding: Math.round(theme.tokens.spaceLg * uiScale)
    rightPadding: leftPadding
    implicitWidth: 0
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding

    background: Rectangle {
        radius: tile.theme.tokens.radiusMd
        color: tile.down ? tile.theme.pressed : tile.hovered ? tile.theme.hover : tile.theme.card
        border.width: tile.visualFocus ? 2 : 1
        border.color: tile.visualFocus ? tile.theme.accentA : tile.theme.border
    }

    contentItem: RowLayout {
        spacing: tile.theme.tokens.spaceMd

        Rectangle {
            Layout.preferredWidth: Math.round(10 * tile.uiScale)
            Layout.preferredHeight: Layout.preferredWidth
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: Math.round(5 * tile.uiScale)
            radius: width / 2
            color: tile.toneColor
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: tile.theme.tokens.spaceMd

                Label {
                    Layout.fillWidth: true
                    text: tile.subject
                    textFormat: Text.PlainText
                    color: tile.theme.text
                    font.pixelSize: Math.round(tile.theme.metrics.actionText * tile.uiScale)
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }

                Label {
                    Layout.alignment: Qt.AlignTop
                    visible: text.length > 0
                    text: tile.reading
                    textFormat: Text.PlainText
                    color: tile.theme.text
                    font.pixelSize: Math.round(tile.theme.metrics.actionText * tile.uiScale)
                    font.weight: Font.DemiBold
                }

                Label {
                    Layout.alignment: Qt.AlignTop
                    text: tile.mirrored ? "‹" : "›"
                    color: tile.theme.textMuted
                    font.pixelSize: Math.round(tile.theme.metrics.actionText * tile.uiScale)
                    Accessible.ignored: true
                }
            }

            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: tile.sentence
                textFormat: Text.PlainText
                color: tile.theme.textMuted
                font.pixelSize: Math.round(tile.theme.metrics.body * tile.uiScale)
                wrapMode: Text.Wrap
            }

            Item { Layout.fillHeight: true }
        }
    }
}
