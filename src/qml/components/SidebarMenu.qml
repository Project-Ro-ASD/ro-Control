pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: sidebar
    required property var theme
    required property var groups
    required property string currentPageId
    property real uiScale: 1
    property bool hasVendorPage: false
    property string vendorTitle
    property bool compact: false
    property bool canToggle: true
    property string serviceLabel
    property bool serviceConnected: false
    signal toggled()
    signal pageRequested(string pageId)
    color: theme.sidebar
    implicitWidth: Math.round((compact ? theme.metrics.sidebarCompact : theme.metrics.sidebarWide) * uiScale)

    function entryFor(pageId) {
        for (let i = 0; i < navigationGroups.count; ++i) {
            const item = navigationGroups.itemAt(i)?.entryFor(pageId);
            if (item)
                return item;
        }
        return null;
    }

    function focusCurrent() {
        entryFor(currentPageId)?.forceActiveFocus(Qt.OtherFocusReason);
    }

    function reveal(item) {
        const y = item.mapToItem(list.contentItem, 0, 0).y;
        if (y < list.contentY)
            list.contentY = y;
        else if (y + item.height > list.contentY + list.height)
            list.contentY = Math.max(0, y + item.height - list.height);
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: sidebar.theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: sidebar.theme.tokens.spaceMd
        spacing: sidebar.theme.tokens.spaceSm

        RowLayout {
            Layout.fillWidth: true
            Layout.bottomMargin: sidebar.theme.tokens.spaceXs
            spacing: sidebar.theme.tokens.spaceSm

            Image {
                visible: !sidebar.compact
                Layout.preferredWidth: sourceSize.width
                Layout.preferredHeight: sourceSize.height
                source: Qt.resolvedUrl(".").toString().startsWith("qrc:")
                    ? "qrc:/qt/qml/rocontrol/assets/ro-control-logo.svg" : "../assets/ro-control-logo.svg"
                sourceSize.width: Math.round(24 * sidebar.uiScale)
                sourceSize.height: Math.round(24 * sidebar.uiScale)
                Accessible.ignored: true
            }

            Label {
                visible: !sidebar.compact
                Layout.fillWidth: true
                text: qsTr("ro-Control")
                color: sidebar.theme.text
                font.pixelSize: Math.round(sidebar.theme.metrics.sectionTitle * sidebar.uiScale)
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            NavigationItem {
                objectName: "sidebarToggle"
                Layout.fillWidth: sidebar.compact
                theme: sidebar.theme
                uiScale: sidebar.uiScale
                compact: true
                enabled: sidebar.canToggle
                title: sidebar.compact ? qsTr("Expand sidebar") : qsTr("Collapse sidebar")
                iconName: "sidebar-show"
                onClicked: sidebar.toggled()
            }
        }

        Flickable {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: navContent.implicitHeight
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: navContent
                width: list.width
                spacing: sidebar.theme.tokens.spaceSm

                Repeater {
                    id: navigationGroups
                    model: sidebar.groups

                    delegate: ColumnLayout {
                        id: group
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: sidebar.theme.tokens.spaceXs

                        function entryFor(pageId) {
                            for (let i = 0; i < entries.count; ++i) {
                                const entry = entries.itemAt(i);
                                if (entry?.modelData.id === pageId)
                                    return entry;
                            }
                            return null;
                        }

                        Label {
                            Layout.fillWidth: true
                            Layout.leftMargin: sidebar.theme.tokens.spaceMd
                            Layout.topMargin: sidebar.theme.tokens.spaceXs
                            visible: !sidebar.compact
                            text: group.modelData.title
                            color: sidebar.theme.textMuted
                            font.pixelSize: Math.round(sidebar.theme.metrics.caption * sidebar.uiScale)
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.margins: sidebar.theme.tokens.spaceSm
                            visible: sidebar.compact && group.modelData.id !== "general"
                            implicitHeight: 1
                            color: sidebar.theme.border
                        }

                        Repeater {
                            id: entries
                            model: group.modelData.pages

                            NavigationItem {
                                id: entry
                                required property var modelData
                                objectName: "nav-" + modelData.id
                                Layout.fillWidth: true
                                visible: modelData.id !== "oem" || sidebar.hasVendorPage
                                theme: sidebar.theme
                                uiScale: sidebar.uiScale
                                title: modelData.id === "oem" && sidebar.vendorTitle ? sidebar.vendorTitle : modelData.title
                                iconName: modelData.icon
                                compact: sidebar.compact
                                selected: sidebar.currentPageId === modelData.id
                                onClicked: sidebar.pageRequested(modelData.id)
                                onActiveFocusChanged: if (activeFocus) sidebar.reveal(entry)
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !sidebar.compact && sidebar.serviceLabel.length > 0

            Rectangle {
                implicitWidth: sidebar.theme.tokens.spaceSm
                implicitHeight: implicitWidth
                radius: width / 2
                color: sidebar.serviceConnected ? sidebar.theme.success : sidebar.theme.warning
            }
            Label {
                Layout.fillWidth: true
                text: sidebar.serviceLabel
                color: sidebar.theme.textMuted
                font.pixelSize: Math.round(sidebar.theme.metrics.caption * sidebar.uiScale)
                wrapMode: Text.Wrap
            }
        }
    }
}
