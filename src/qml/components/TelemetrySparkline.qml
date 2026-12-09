import QtQuick
import "../style" as Style

Canvas {
    id: sparkline

    property var values: []
    property var points: []
    property double endTime: 0
    property int windowMs: 0
    property var theme: fallbackTheme
    property color lineColor: theme.accentA
    property bool interactive: true
    Style.Theme { id: fallbackTheme; darkMode: nativeDark; followSystem: true }
    property color fillColor: Qt.rgba(lineColor.r, lineColor.g, lineColor.b, 0.09)
    property real maxValue: 100
    property bool active: visible
    property string inspectionLabel: ""
    property string unit: ""
    property int inspectedIndex: -1
    readonly property var inspected: points[inspectedIndex] ?? points[points.length - 1]
    readonly property string inspectionText: !inspected ? qsTr("No samples")
        : qsTr("%1 · %2").arg(new Date(inspected.time).toLocaleTimeString(Qt.locale(), Locale.ShortFormat))
            .arg(inspected.status === "ready" ? qsTr("%1 %2").arg(inspected.value.toLocaleString(Qt.locale(), "f", 1)).arg(unit)
                : inspected.status === "unsupported" ? qsTr("Unsupported")
                : inspected.status === "stale" ? qsTr("Stale")
                : inspected.status === "missing" ? qsTr("No sample") : qsTr("Unavailable"))

    activeFocusOnTab: interactive && windowMs > 0
    Accessible.ignored: !interactive
    Accessible.role: Accessible.StaticText
    Accessible.name: inspectionLabel
    Accessible.description: inspectionText

    renderTarget: Canvas.Image
    renderStrategy: Canvas.Immediate

    function schedulePaint() {
        if (active && visible)
            Qt.callLater(paintIfVisible);
    }

    function paintIfVisible() {
        if (active && visible && (points.length || values.length || paintedSamples))
            requestPaint();
    }

    property bool paintedSamples: false

    function inspectAt(x) {
        const desired = endTime - windowMs + windowMs * x / Math.max(1, width);
        let nearest = -1;
        let distance = Infinity;
        for (let i = 0; i < points.length; ++i) {
            const delta = Math.abs(points[i].time - desired);
            if (delta < distance) {
                nearest = i;
                distance = delta;
            }
        }
        inspectedIndex = nearest;
    }

    Keys.onLeftPressed: inspectedIndex = Math.max(0, (inspectedIndex < 0 ? points.length : inspectedIndex) - 1)
    Keys.onRightPressed: inspectedIndex = Math.min(points.length - 1, inspectedIndex + 1)
    HoverHandler {
        enabled: sparkline.interactive && sparkline.active && sparkline.windowMs > 0
        onPointChanged: if (hovered) sparkline.inspectAt(point.position.x)
        onHoveredChanged: if (!hovered) sparkline.inspectedIndex = -1
    }

    Rectangle {
        anchors.fill: parent
        visible: sparkline.interactive && sparkline.activeFocus
        color: "transparent"
        border.color: sparkline.theme.accentA
    }

    onValuesChanged: schedulePaint()
    onPointsChanged: schedulePaint()
    onWidthChanged: schedulePaint()
    onHeightChanged: schedulePaint()
    onEndTimeChanged: schedulePaint()
    onInspectedIndexChanged: schedulePaint()
    onActiveChanged: schedulePaint()
    onVisibleChanged: schedulePaint()
    onLineColorChanged: schedulePaint()
    onMaxValueChanged: schedulePaint()
    onFillColorChanged: schedulePaint()
    onWindowMsChanged: schedulePaint()

    onPaint: {
        if (!active || !visible)
            return;
        paintedSamples = points.length > 0 || values.length > 0;
        const ctx = getContext("2d");
        ctx.reset();
        ctx.clearRect(0, 0, width, height);
        if (width <= 0 || height <= 4)
            return;

        const timed = windowMs > 0;
        const samples = timed ? points : Array.from(values ?? []);
        const start = endTime - windowMs;
        let low = 0;
        let high = maxValue;
        if (high <= 0) {
            for (const sample of samples) {
                const value = timed ? sample.value : sample;
                if (Number.isFinite(value)) {
                    high = Math.max(high, value);
                    low = Math.min(low, value);
                }
            }
            high = Math.max(low + 1, high);
        }

        const floor = height - 2;
        const segments = [];
        let segment = [];
        for (let i = 0; i < samples.length; ++i) {
            const sample = samples[i];
            const value = timed ? sample.value : sample;
            if (!Number.isFinite(value) || (timed && (sample.gap || sample.status !== "ready"))) {
                if (segment.length)
                    segments.push(segment);
                segment = [];
            }
            if (!Number.isFinite(value) || (timed && sample.status !== "ready"))
                continue;
            const x = timed ? width * (sample.time - start) / windowMs
                            : width * i / Math.max(1, samples.length - 1);
            const y = floor - Math.max(0, Math.min(1, (value - low) / (high - low))) * (height - 4);
            segment.push({x, y, inspected: timed && i === inspectedIndex});
        }
        if (segment.length)
            segments.push(segment);

        ctx.strokeStyle = lineColor;
        ctx.lineWidth = 1.5;
        for (const run of segments) {
            const first = run[0];
            if (run.length > 1) {
                ctx.beginPath();
                ctx.moveTo(first.x, first.y);
                for (const point of run.slice(1))
                    ctx.lineTo(point.x, point.y);
                ctx.lineTo(run[run.length - 1].x, floor);
                ctx.lineTo(first.x, floor);
                ctx.closePath();
                ctx.fillStyle = fillColor;
                ctx.fill();

                ctx.beginPath();
                ctx.moveTo(first.x, first.y);
                for (const point of run.slice(1))
                    ctx.lineTo(point.x, point.y);
                ctx.stroke();
            }
            ctx.fillStyle = lineColor;
            if (run.length === 1)
                ctx.fillRect(first.x - 1, first.y - 1, 2, 2);
            for (const point of run) {
                if (point.inspected)
                    ctx.fillRect(point.x - 2, point.y - 2, 4, 4);
            }
        }
    }
}
