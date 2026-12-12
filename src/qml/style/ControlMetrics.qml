pragma Singleton
import QtQuick

QtObject {
    // Application roles layered on the pinned Ro-Theme tokens and status colors.
    readonly property int pageTitle: 28
    readonly property int sectionTitle: 17
    readonly property int body: 13
    readonly property int actionText: 15
    readonly property int caption: 12
    readonly property int metricValue: 30
    readonly property int spaceXXl: 32
    readonly property int controlHeight: 36
    readonly property int iconSize: 16
    readonly property int sidebarWide: 224
    readonly property int sidebarCompact: 64
    readonly property int sidebarBreakpoint: 1120
    readonly property int workspaceContentMax: 1920
    readonly property int overviewContentMax: 1440
    readonly property int overviewWideGrid: 960
    readonly property int overviewMetricTwoColumns: 420
    readonly property int overviewResourcePlotMin: 100
    readonly property int overviewResourcePlotMax: 220
    readonly property real chartStroke: 1.5
    readonly property var light: ({
        window: "#F4F6F9", sidebar: "#E9EDF3", surface: "#FFFFFF", raised: "#EEF2F7",
        border: "#DCE1E8", accent: "#3059A5", selected: "#D8E3F7",
        text: "#18212D", secondary: "#566273",
        cpu: "#3468AB", gpu: "#16785F", memory: "#7156AE", storage: "#906011", network: "#15758C"
    })
    readonly property var dark: ({
        window: "#111418", sidebar: "#171B21", surface: "#1E242C", raised: "#252C36",
        border: "#303844", accent: "#80A6EA", selected: "#283A54",
        text: "#F1F4F8", secondary: "#A7B0BE",
        cpu: "#6199E8", gpu: "#48B99A", memory: "#A28AE5", storage: "#D9A454", network: "#50B5D0"
    })
}
