import QtQuick

Canvas {
    id: sparkline

    property var values: []
    property var points: []
    property double endTime: 0
    property int windowMs: 0
    property color lineColor: "#38bdf8"
    property color fillColor: Qt.rgba(lineColor.r, lineColor.g, lineColor.b, 0.15)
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

    activeFocusOnTab: windowMs > 0
    Accessible.role: Accessible.StaticText
    Accessible.name: inspectionLabel
    Accessible.description: inspectionText

    renderTarget: Canvas.Image
    renderStrategy: Canvas.Immediate

    function schedulePaint() {
        if (active && visible)
            requestPaint();
    }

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
        enabled: sparkline.active && sparkline.windowMs > 0
        onPointChanged: if (hovered) sparkline.inspectAt(point.position.x)
        onHoveredChanged: if (!hovered) sparkline.inspectedIndex = -1
    }

    onValuesChanged: schedulePaint()
    onPointsChanged: schedulePaint()
    onWidthChanged: schedulePaint()
    onHeightChanged: schedulePaint()
    onEndTimeChanged: schedulePaint()
    onInspectedIndexChanged: schedulePaint()
    onActiveChanged: schedulePaint()
    onLineColorChanged: schedulePaint()
    onMaxValueChanged: schedulePaint()
    onFillColorChanged: schedulePaint()
    onWindowMsChanged: schedulePaint()

    onPaint: {
        if (!active || !visible)
            return;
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

        ctx.beginPath();
        ctx.strokeStyle = lineColor;
        ctx.fillStyle = lineColor;
        ctx.lineWidth = 1.5;
        let segment = false;
        for (let i = 0; i < samples.length; ++i) {
            const sample = samples[i];
            const value = timed ? sample.value : sample;
            if (!Number.isFinite(value)) {
                segment = false;
                continue;
            }
            const x = timed ? width * (sample.time - start) / windowMs
                            : width * i / Math.max(1, samples.length - 1);
            const y = height - 2 - Math.max(0, Math.min(1, (value - low) / (high - low))) * (height - 4);
            if (segment && (!timed || !sample.gap))
                ctx.lineTo(x, y);
            else {
                ctx.fillRect(x - 1, y - 1, 2, 2);
                ctx.moveTo(x, y);
            }
            if (timed && i === inspectedIndex)
                ctx.fillRect(x - 2, y - 2, 4, 4);
            segment = true;
        }
        ctx.stroke();
        if (!timed && samples.length > 1 && samples.every(Number.isFinite)) {
            ctx.lineTo(width, height);
            ctx.lineTo(0, height);
            ctx.closePath();
            ctx.fillStyle = fillColor;
            ctx.fill();
        }
    }
}
