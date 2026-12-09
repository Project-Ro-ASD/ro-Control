pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

Flow {
    id: selector
    required property var theme
    required property var views
    required property string currentView
    property real uiScale: 1
    signal activated(string id)
    spacing: theme.tokens.spaceXs

    Repeater {
        model: selector.views

        NavigationItem {
            required property var modelData
            objectName: "view-" + modelData.id
            theme: selector.theme
            uiScale: selector.uiScale
            width: Math.min(implicitWidth, selector.width)
            title: modelData.label
            iconName: modelData.icon ?? ""
            selected: modelData.id === selector.currentView
            onClicked: selector.activated(modelData.id)
        }
    }
}
