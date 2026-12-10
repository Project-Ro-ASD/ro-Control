import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style/StatusText.js" as Status

Button {
    id: card
    required property var theme
    required property string title
    required property string iconName
    required property color metricColor
    property real uiScale: 1
    property real percent: NaN
    property string detail
    property var history: null
    property string historyKey
    property bool alwaysShowFill: false
    property string historyLabel
    property bool historyActive: false
    property string stateText
    property string reading: Status.percent(percent, 1)

    padding: Math.round(theme.tokens.spaceLg * uiScale)
    implicitWidth: 0
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    Accessible.name: qsTr("%1 · %2").arg(title).arg(stateText || reading)
    Accessible.description: detail

    background: Rectangle {
        radius: card.theme.tokens.radiusMd
        color: card.down ? card.theme.pressed : card.hovered ? card.theme.hover : card.theme.card
        border.width: card.visualFocus ? 2 : 1
        border.color: card.visualFocus ? card.theme.accentA : card.theme.border
    }

    contentItem: ColumnLayout {
        spacing: card.theme.tokens.spaceSm

        RowLayout {
            spacing: card.theme.tokens.spaceSm
            NavIcon {
                name: card.iconName
                tint: card.metricColor
                size: card.theme.metrics.iconSize
            }
            Label {
                Layout.fillWidth: true
                text: card.title
                color: card.theme.text
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Label {
                text: Qt.application.layoutDirection === Qt.RightToLeft ? "‹" : "›"
                color: card.theme.textMuted
                Accessible.ignored: true
            }
        }

        Label {
            objectName: "metricReading"
            Layout.fillWidth: true
            text: card.reading
            color: card.theme.text
            font.pixelSize: Math.round(card.theme.metrics.metricValue * card.uiScale)
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            Accessible.ignored: true
        }

        ThemedProgressBar {
            Layout.fillWidth: true
            theme: card.theme
            tint: card.metricColor
            visible: Number.isFinite(card.percent) && (card.alwaysShowFill || !spark.hasTrend)
            value: Number.isFinite(card.percent) ? card.percent : 0
            Accessible.ignored: true
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: spark.hasTrend
            spacing: card.theme.tokens.spaceXs

            Label {
                Layout.fillWidth: true
                text: card.historyLabel
                visible: text.length > 0
                color: card.theme.textMuted
                wrapMode: Text.Wrap
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 20

                TelemetrySparkline {
                    id: spark
                    objectName: "metricTrend"
                    readonly property bool hasTrend: points.filter(point => point.status === "ready").length >= 2
                    anchors.fill: parent
                    visible: hasTrend
                    active: card.historyActive && visible
                    interactive: false
                    theme: card.theme
                    lineColor: card.metricColor
                    points: card.historyActive && card.history && card.historyKey
                        ? card.history.points(card.historyKey, endTime, 30, card.history.revision) : []
                    endTime: card.history?.now ?? 0
                    windowMs: 30000
                }
            }
        }

        Label {
            Layout.fillWidth: true
            text: card.stateText || card.detail
            Layout.alignment: Qt.AlignTop
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: card.theme.textMuted
            font.pixelSize: Math.round(card.theme.metrics.caption * card.uiScale)
        }

        Item { Layout.fillHeight: true }
    }
}
