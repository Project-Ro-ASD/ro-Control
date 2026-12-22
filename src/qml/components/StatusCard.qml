pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One subject: its name, its state in one sentence and the one thing worth
// doing about it. What belongs to it (choices, a bar) goes between the two.
SurfaceCard {
    id: card

    required property string subject
    property string reading: ""
    // "success", "warning", "error", "info" or "neutral"
    property string tone: "neutral"
    property string headline: ""
    property string explanation: ""
    property string note: ""
    property string actionText: ""
    property string actionTone: "neutral"
    property bool actionEnabled: true
    property string secondaryText: ""
    // [{ label, value }]
    property var details: []
    default property alias controls: slot.data

    signal actionTriggered()
    signal secondaryTriggered()

    readonly property color toneColor: tone === "success" ? theme.success
                                     : tone === "warning" ? theme.warning
                                     : tone === "error" ? theme.danger
                                     : tone === "info" ? theme.accentA : theme.textMuted

    headingSpacing: 0

    RowLayout {
        Layout.fillWidth: true
        spacing: card.theme.tokens.spaceMd

        Label {
            Layout.fillWidth: true
            text: card.subject
            textFormat: Text.PlainText
            color: card.theme.text
            font.pixelSize: Math.round(card.theme.metrics.sectionTitle * card.uiScale)
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
        }

        Label {
            objectName: "statusCardReading"
            Layout.alignment: Qt.AlignTop
            visible: text.length > 0
            text: card.reading
            textFormat: Text.PlainText
            color: card.theme.text
            font.pixelSize: Math.round(card.theme.metrics.sectionTitle * card.uiScale)
            font.weight: Font.DemiBold
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: card.theme.tokens.spaceMd

        Rectangle {
            Layout.preferredWidth: Math.round(10 * card.uiScale)
            Layout.preferredHeight: Layout.preferredWidth
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: Math.round(5 * card.uiScale)
            radius: width / 2
            color: card.toneColor
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: card.theme.tokens.spaceXs

            Label {
                objectName: "statusCardHeadline"
                Layout.fillWidth: true
                text: card.headline
                textFormat: Text.PlainText
                color: card.theme.text
                font.pixelSize: Math.round(card.theme.metrics.actionText * card.uiScale)
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }

            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: card.explanation
                textFormat: Text.PlainText
                color: card.theme.textMuted
                font.pixelSize: Math.round(card.theme.metrics.body * card.uiScale)
                wrapMode: Text.Wrap
            }

            ColumnLayout {
                id: slot
                Layout.fillWidth: true
                Layout.topMargin: visibleChildren.length > 0 ? card.theme.tokens.spaceSm : 0
                spacing: card.theme.tokens.spaceSm
            }

            Label {
                Layout.fillWidth: true
                Layout.topMargin: slot.visibleChildren.length > 0 ? card.theme.tokens.spaceXs : 0
                visible: text.length > 0
                text: card.note
                textFormat: Text.PlainText
                color: card.theme.textMuted
                font.pixelSize: Math.round(card.theme.metrics.body * card.uiScale)
                wrapMode: Text.Wrap
            }

            Flow {
                Layout.fillWidth: true
                Layout.topMargin: card.theme.tokens.spaceSm
                visible: card.actionText.length > 0 || card.secondaryText.length > 0
                spacing: card.theme.tokens.spaceSm

                ActionButton {
                    objectName: "statusCardAction"
                    visible: card.actionText.length > 0
                    theme: card.theme
                    uiScale: card.uiScale
                    compact: true
                    tone: card.actionTone
                    text: card.actionText
                    enabled: card.actionEnabled
                    onClicked: card.actionTriggered()
                }

                ActionButton {
                    objectName: "statusCardSecondaryAction"
                    visible: card.secondaryText.length > 0
                    theme: card.theme
                    uiScale: card.uiScale
                    compact: true
                    text: card.secondaryText
                    onClicked: card.secondaryTriggered()
                }
            }

            DisclosureButton {
                id: detailsButton
                objectName: "statusCardDetails"
                visible: card.details.length > 0
                Layout.leftMargin: -leftPadding
                theme: card.theme
                uiScale: card.uiScale
                caption: qsTr("Details")
            }

            GridLayout {
                Layout.fillWidth: true
                visible: detailsButton.visible && detailsButton.checked
                columns: 2
                columnSpacing: card.theme.tokens.spaceLg
                rowSpacing: card.theme.tokens.spaceXs

                Repeater {
                    model: detailsButton.checked ? card.details.length * 2 : 0

                    Label {
                        required property int index
                        readonly property var row: card.details[Math.floor(index / 2)]
                        readonly property bool isValue: index % 2 === 1
                        Layout.fillWidth: isValue
                        Layout.alignment: Qt.AlignTop
                        text: row ? (isValue ? row.value : row.label) : ""
                        textFormat: Text.PlainText
                        color: isValue ? card.theme.text : card.theme.textMuted
                        font.pixelSize: Math.round(card.theme.metrics.body * card.uiScale)
                        wrapMode: isValue ? Text.WrapAtWordBoundaryOrAnywhere : Text.NoWrap
                    }
                }
            }
        }
    }
}
