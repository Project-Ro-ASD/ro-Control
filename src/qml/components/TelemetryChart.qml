pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style/StatusText.js" as Status

ColumnLayout {
    id: chart
    required property var theme
    property string title
    property string accessibleTitle: title
    property bool compactWhenEmpty: false
    property var buffer: null
    property var preferences: null
    property var series: []
    property bool active: false
    property real uiScale: 1
    property string unit: "%"
    property real ceiling: 100
    property int plotHeight: 140
    property bool showRangeSelector: true
    readonly property real axisMax: {
        if (ceiling > 0)
            return ceiling;
        let peak = 0;
        for (const trace of traces)
            for (const point of trace.points)
                if (point.status === "ready")
                    peak = Math.max(peak, point.value);
        return Math.max(1, Math.ceil(peak));
    }
    function axisLabel(value) {
        return Status.measurement(value, unit, value % 1 ? 1 : 0);
    }
    property int windowSeconds: preferences?.chartWindowSeconds ?? 60
    readonly property double endTime: buffer?.now ?? 0
    readonly property double startTime: endTime - windowSeconds * 1000
    readonly property var traces: active && buffer ? series.map(row => ({
        label: row.label,
        tint: row.tint,
        status: buffer.currentStatus(row.key, endTime, buffer.revision),
        points: buffer.points(row.key, endTime, windowSeconds, buffer.revision)
    })) : []
    function collectInspectionTimes() {
        const times = new Set();
        for (const trace of traces)
            for (const point of trace.points)
                times.add(point.time);
        return Array.from(times).sort((a, b) => a - b);
    }
    readonly property bool hasPlottablePoints: traces.some(trace => trace.points.length > 0)
    function latestValue(trace) {
        if (trace?.status !== "ready")
            return Status.label(trace?.status ?? "missing");
        const point = trace.points[trace.points.length - 1];
        return point?.status === "ready" ? axisLabel(point.value) : Status.label("missing");
    }

    readonly property string emptyStatus: {
        const statuses = traces.map(trace => trace.status);
        if (statuses.includes("loading"))
            return Status.label("loading");
        if (statuses.includes("disconnected"))
            return Status.label("disconnected");
        if (statuses.includes("stale"))
            return Status.label("stale");
        return qsTr("No live samples in this range");
    }
    readonly property bool hasSamples: traces.some(trace => trace.points.some(point => point.status === "ready"))
    readonly property bool hasHistory: traces.some(trace => {
        let readyCount = 0;
        for (const point of trace.points) {
            if (point.status === "ready" && ++readyCount >= 2)
                return true;
        }
        return false;
    })
    property double inspectedTime: 0
    readonly property double displayedTime: {
        if (inspectedTime > 0)
            return inspectedTime;
        let latest = 0;
        for (const trace of traces) {
            const lastPoint = trace.points[trace.points.length - 1];
            if (lastPoint && lastPoint.time > latest)
                latest = lastPoint.time;
        }
        return latest;
    }
    spacing: theme.tokens.spaceSm

    function inspectAt(fraction) {
        const candidates = collectInspectionTimes();
        const time = startTime + Math.max(0, Math.min(1, fraction)) * windowSeconds * 1000;
        let best = 0;
        for (const candidate of candidates) {
            if (!best || Math.abs(candidate - time) < Math.abs(best - time))
                best = candidate;
        }
        inspectedTime = best;
    }

    function step(direction) {
        const candidates = collectInspectionTimes();
        const index = candidates.indexOf(displayedTime);
        const next = Math.max(0, Math.min(candidates.length - 1, index + direction));
        inspectedTime = candidates[next] ?? 0;
    }

    function tick(time) {
        return new Date(time).toLocaleTimeString(Qt.locale(), Locale.LongFormat);
    }

    function axisTimeLabel(fraction) {
        const offset = Math.round((1 - fraction) * windowSeconds);
        return offset === 0 ? qsTr("Now") : qsTr("%1 s ago").arg(Status.number(offset, 0));
    }

    onWindowSecondsChanged: inspectedTime = 0
    onStartTimeChanged: if (inspectedTime < startTime) inspectedTime = 0
    onActiveChanged: inspectedTime = 0
    onSeriesChanged: inspectedTime = 0

    GridLayout {
        Layout.fillWidth: true
        columns: chart.title.length > 0 && width >= 340 * chart.uiScale ? 2 : 1
        columnSpacing: chart.theme.tokens.spaceSm
        rowSpacing: chart.theme.tokens.spaceSm

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: chart.title
            color: chart.theme.text
            font.weight: Font.DemiBold
            font.pixelSize: Math.round(chart.theme.metrics.sectionTitle * chart.uiScale)
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
        }

        HistoryRangeSelector {
            Layout.alignment: Qt.AlignRight
            Layout.minimumWidth: 0
            Layout.maximumWidth: chart.width
            visible: chart.showRangeSelector
            theme: chart.theme
            uiScale: chart.uiScale
            seconds: chart.windowSeconds
            onRangeSelected: seconds => {
                if (chart.preferences)
                    chart.preferences.chartWindowSeconds = seconds;
                else
                    chart.windowSeconds = seconds;
            }
        }
    }

    EmptyState {
        Layout.fillWidth: true
        theme: chart.theme
        visible: chart.compactWhenEmpty && !chart.hasSamples
        text: chart.emptyStatus
    }

    GridLayout {
        Layout.fillWidth: true
        visible: !chart.compactWhenEmpty || chart.hasSamples
        columns: 2
        columnSpacing: chart.theme.tokens.spaceSm
        rowSpacing: chart.theme.tokens.spaceXs

        Item {
            id: axis
            Layout.fillHeight: true
            Layout.preferredWidth: Math.ceil(Math.max(axisText.width, axisMidText.width))

            TextMetrics {
                id: axisText
                text: chart.axisLabel(chart.axisMax)
                font.pixelSize: Math.round(chart.theme.metrics.caption * chart.uiScale)
            }

            TextMetrics {
                id: axisMidText
                text: chart.axisLabel(chart.axisMax / 2)
                font: axisText.font
            }

            Repeater {
                model: [chart.axisMax, chart.axisMax / 2, 0]
                Label {
                    required property real modelData
                    required property int index
                    anchors.right: parent.right
                    y: 2 + (axis.height - 4) * index / 2 - height / 2
                    text: chart.axisLabel(modelData)
                    font.pixelSize: Math.round(chart.theme.metrics.caption * chart.uiScale)
                    color: chart.theme.textMuted
                }
            }
        }

        FocusScope {
            id: plot
            objectName: "overviewResourcePlot"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.round(chart.plotHeight * chart.uiScale)
            activeFocusOnTab: chart.hasPlottablePoints
            Accessible.role: Accessible.StaticText
            Accessible.name: chart.accessibleTitle
            Accessible.description: inspection.text
            Keys.onLeftPressed: chart.step(-1)
            Keys.onRightPressed: chart.step(1)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Home) {
                    chart.inspectedTime = chart.collectInspectionTimes()[0] ?? 0;
                    event.accepted = true;
                } else if (event.key === Qt.Key_End) {
                    chart.inspectedTime = 0;
                    event.accepted = true;
                }
            }

            Rectangle {
                anchors.fill: parent
                radius: chart.theme.tokens.radiusXs
                color: chart.theme.window
                border.width: plot.activeFocus ? 2 : 1
                border.color: plot.activeFocus ? chart.theme.accentA : chart.theme.grid
            }

            Repeater {
                model: [0.25, 0.5, 0.75]
                delegate: Item {
                    id: guide
                    required property real modelData
                    anchors.fill: plot
                    Rectangle {
                        y: Math.round(parent.height * guide.modelData)
                        width: parent.width
                        height: 1
                        color: chart.theme.grid
                    }
                    Rectangle {
                        x: Math.round(parent.width * guide.modelData)
                        width: 1
                        height: parent.height
                        color: chart.theme.grid
                    }
                }
            }

            Item {
                anchors.fill: parent
                clip: true

                Repeater {
                    model: chart.series
                    TelemetrySparkline {
                        required property var modelData
                        required property int index
                        anchors.fill: parent
                        interactive: false
                        active: chart.active && visible
                        maxValue: chart.axisMax
                        theme: chart.theme
                        points: chart.traces[index]?.points ?? []
                        inspectedIndex: chart.inspectedTime > 0 ? points.findIndex(sample => sample.time === chart.inspectedTime) : -1
                        lineColor: modelData.tint
                        windowMs: chart.windowSeconds * 1000
                        endTime: chart.endTime
                    }
                }

                Rectangle {
                    visible: chart.inspectedTime > 0
                    x: parent.width * (chart.inspectedTime - chart.startTime) / (chart.windowSeconds * 1000)
                    height: parent.height
                    width: 1
                    color: chart.theme.textMuted
                }
            }

            Label {
                width: parent.width - 2 * chart.theme.tokens.spaceMd
                anchors.centerIn: parent
                visible: !chart.hasHistory
                text: chart.hasSamples ? qsTr("Collecting more samples…") : chart.emptyStatus
                color: chart.theme.text
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }

            HoverHandler {
                onPointChanged: if (hovered) chart.inspectAt(point.position.x / Math.max(1, plot.width))
                onHoveredChanged: if (!hovered && !plot.activeFocus) chart.inspectedTime = 0
            }
            TapHandler {
                onTapped: point => {
                    plot.forceActiveFocus(Qt.MouseFocusReason);
                    chart.inspectAt(point.position.x / Math.max(1, plot.width));
                }
            }
        }

        Item {}
        RowLayout {
            Layout.fillWidth: true
            // The canvas and inspection coordinates advance left to right.
            LayoutMirroring.enabled: false
            LayoutMirroring.childrenInherit: true
            Repeater {
                model: [0, 0.5, 1]
                Label {
                    required property real modelData
                    objectName: "chartTimeTick" + modelData
                    Layout.fillWidth: true
                    visible: chart.endTime > 0
                    horizontalAlignment: modelData === 0 ? Text.AlignLeft
                                       : modelData === 1 ? Text.AlignRight : Text.AlignHCenter
                    text: chart.axisTimeLabel(modelData)
                    color: chart.theme.textMuted
                    font.pixelSize: Math.round(chart.theme.metrics.caption * chart.uiScale)
                    elide: Text.ElideRight
                }
            }
        }
    }

    Flow {
        Layout.fillWidth: true
        visible: !chart.compactWhenEmpty || chart.hasSamples
        spacing: chart.theme.tokens.spaceMd

        Label {
            text: qsTr("Latest plotted samples")
            color: chart.theme.textMuted
            font.weight: Font.DemiBold
        }

        Repeater {
            model: chart.series

            RowLayout {
                required property var modelData
                required property int index
                spacing: chart.theme.tokens.spaceXs
                Rectangle {
                    implicitWidth: chart.theme.tokens.spaceMd
                    implicitHeight: 3
                    radius: 1
                    color: parent.modelData.tint
                }
                Label {
                    text: parent.modelData.label + "  " + chart.latestValue(chart.traces[parent.index])
                    color: chart.theme.text
                }
            }
        }
    }

    Label {
        id: inspection
        Layout.fillWidth: true
        visible: chart.hasSamples
        color: chart.theme.textMuted
        font.pixelSize: Math.round(chart.theme.metrics.caption * chart.uiScale)
        wrapMode: Text.Wrap
        text: {
            if (chart.inspectedTime <= 0)
                return qsTr("Hover or use arrow keys to inspect samples.");
            const readings = chart.traces.map(trace => {
                const sample = trace.points.find(point => point.time === chart.displayedTime);
                return qsTr("%1: %2").arg(trace.label).arg(sample?.status === "ready"
                    ? chart.axisLabel(sample.value)
                    : Status.label(sample?.status ?? "missing"));
            });
            return chart.tick(chart.displayedTime) + "  ·  " + readings.join("  ·  ");
        }
    }
}
