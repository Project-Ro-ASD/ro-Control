pragma Singleton
import QtQuick

QtObject {
    property real factor: 1
    readonly property int standardMs: Math.round(RoTokens.motionWindowOpenMs * factor)
    readonly property int exitEasing: Easing.OutCubic
    readonly property int fastMs: Math.round(RoTokens.motionFastMs * factor)
}
