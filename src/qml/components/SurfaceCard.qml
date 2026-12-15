import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Control {
    id: card
    required property var theme
    property real uiScale: 1
    property string title
    property real headingSpacing: theme.tokens.spaceMd
    property string subtitle
    default property alias content: body.data
    padding: Math.round(theme.tokens.spaceLg * uiScale)
    implicitWidth: 0
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding

    background: Rectangle {
        radius: card.theme.tokens.radiusMd
        color: card.theme.card
        border.color: card.theme.border
    }

    contentItem: ColumnLayout {
        spacing: card.headingSpacing

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: card.title
            color: card.theme.text
            font.weight: Font.DemiBold
            font.pixelSize: Math.round(card.theme.metrics.sectionTitle * card.uiScale)
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: card.subtitle
            textFormat: Text.PlainText
            color: card.theme.textMuted
            wrapMode: Text.Wrap
        }

        ColumnLayout {
            id: body
            Layout.fillWidth: true
            spacing: card.theme.tokens.spaceSm
        }

        Item { Layout.fillHeight: true }
    }
}
