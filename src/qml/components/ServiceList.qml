pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style/StatusText.js" as Status

// The services by what they are doing. Each row says in plain words what the
// service is and what it is for.
Rectangle {
    id: card

    required property var theme
    property real uiScale: 1
    property alias model: list.model
    // Tells the row of a service, or -1 if the list does not hold it.
    required property var rowOf
    // How many services each section holds
    property var counts: ({})
    property string selectedId: ""
    // Why there is nothing to see
    property string emptyText: ""
    readonly property alias keyboardUsed: list.keyboardUsed
    // Packages describe their services in English only.
    readonly property bool describesUnknown: Qt.uiLanguage.startsWith("en")

    signal serviceSelected(string serviceId)
    signal closeRequested()
    signal showAllRequested()

    readonly property int rowHeight: Math.round(52 * uiScale)
    readonly property int sectionHeight: Math.round(34 * uiScale)
    readonly property int sideMargin: Math.round(theme.tokens.spaceMd * uiScale)
    // Leaves room for the scroll bar, so that no text runs under it.
    readonly property int endMargin: Math.round((theme.tokens.spaceMd + 6) * uiScale)

    // The service to bring into view as soon as the list holds it
    property string wantedId: ""

    onSelectedIdChanged: if (wantedId !== selectedId) wantedId = ""

    function focusList() { list.forceActiveFocus(Qt.TabFocusReason); }
    function scrollToTop() {
        wantedId = "";
        list.positionViewAtBeginning();
    }
    function reveal(serviceId) {
        wantedId = serviceId;
        Qt.callLater(showWanted);
    }
    function showWanted() {
        const row = wantedId ? rowOf(wantedId) : -1;
        if (row < 0)
            return;
        wantedId = "";
        list.currentIndex = row;
        list.showCurrent();
    }
    // A selected service that is on screen stays there when the list changes.
    function keepSelected() {
        if (wantedId || !selectedId)
            return;
        const top = list.itemAtIndex(rowOf(selectedId))?.y ?? -Infinity;
        if (top >= list.contentY && top + rowHeight <= list.contentY + list.height)
            wantedId = selectedId;
    }

    Connections {
        target: list.model
        function onRowsAboutToBeRemoved() { card.keepSelected(); }
        function onRowsAboutToBeInserted() { card.keepSelected(); }
        function onRowsRemoved() { Qt.callLater(card.showWanted); }
        function onRowsInserted() { Qt.callLater(card.showWanted); }
        function onModelReset() { Qt.callLater(card.showWanted); }
    }

    function sectionName(section) {
        switch (section) {
        case "failed": return qsTr("Stopped with an error");
        case "running": return qsTr("Running");
        case "finished": return qsTr("Finished their work");
        default: return qsTr("Off");
        }
    }

    radius: theme.tokens.radiusMd
    color: theme.card
    border.width: 1
    border.color: theme.border

    ListView {
        id: list
        objectName: "servicesListView"
        anchors.fill: parent
        anchors.margins: card.theme.tokens.spaceSm
        clip: true
        activeFocusOnTab: count > 0
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Services")
        // Moving by keyboard is done below: the built-in way glides behind on a
        // long list and leaves the current row under the section header.
        keyNavigationEnabled: false
        highlightFollowsCurrentItem: false
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        ScrollBar.vertical: ThemedScrollBar { theme: card.theme }

        // The frame around the current row is of use only to the keyboard.
        property bool keyboardUsed: false
        onActiveFocusChanged: keyboardUsed = activeFocus

        function showCurrent() {
            if (currentIndex < 0)
                return;
            positionViewAtIndex(currentIndex, ListView.Contain);
            // Rows and section headers on the way were only estimated so far.
            forceLayout();
            positionViewAtIndex(currentIndex, currentIndex === count - 1 ? ListView.End : ListView.Contain);
            // The section header covers the first row.
            const hidden = contentY + card.sectionHeight - (currentItem?.y ?? contentY + card.sectionHeight);
            if (hidden > 0)
                contentY = Math.max(originY, contentY - hidden);
        }

        function moveCurrent(rows) {
            keyboardUsed = true;
            currentIndex = Math.max(0, Math.min(count - 1, currentIndex + rows));
            showCurrent();
        }

        readonly property int page: Math.max(1, Math.floor(height / card.rowHeight) - 2)
        Keys.onUpPressed: event => {
            event.accepted = currentIndex > 0;
            moveCurrent(-1);
        }
        Keys.onDownPressed: moveCurrent(1)
        Keys.onReturnPressed: currentItem?.select()
        Keys.onEnterPressed: currentItem?.select()
        Keys.onSpacePressed: currentItem?.select()
        Keys.onEscapePressed: event => {
            event.accepted = card.selectedId.length > 0;
            card.closeRequested();
        }
        Keys.onPressed: event => {
            const rows = {[Qt.Key_PageUp]: -page, [Qt.Key_PageDown]: page,
                          [Qt.Key_Home]: -count, [Qt.Key_End]: count}[event.key];
            event.accepted = rows !== undefined;
            if (event.accepted)
                moveCurrent(rows);
        }

        section.property: "section"
        section.labelPositioning: ViewSection.InlineLabels | ViewSection.CurrentLabelAtStart
        section.delegate: Rectangle {
            id: sectionHeader
            required property string section
            width: list.width
            height: card.sectionHeight
            // Rows scroll beneath the header that stays at the top.
            z: 2
            color: card.theme.card

            Label {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: card.sideMargin
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Math.round(card.theme.tokens.spaceXs * card.uiScale)
                text: "%1 (%2)".arg(card.sectionName(sectionHeader.section))
                               .arg(card.counts?.[sectionHeader.section] ?? 0)
                textFormat: Text.PlainText
                color: card.theme.textMuted
                font.weight: Font.DemiBold
                font.pixelSize: Math.round(card.theme.metrics.caption * card.uiScale)
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
        }

        delegate: Rectangle {
            id: row
            required property int index
            required property string serviceId
            required property string name
            required property string title
            required property string purpose
            required property string description
            required property bool known
            required property string section
            required property string activeState
            required property string subState
            required property string unitFileState

            readonly property bool selected: card.selectedId.length > 0 && card.selectedId === serviceId
            readonly property bool keyboardCurrent: list.keyboardUsed && ListView.isCurrentItem
            readonly property string stateName: Status.serviceState(activeState, subState, unitFileState)
            readonly property string about: purpose || (card.describesUnknown ? description : "")

            function select() {
                list.currentIndex = index;
                card.serviceSelected(serviceId);
            }

            width: list.width
            height: card.rowHeight
            radius: card.theme.tokens.radiusSm
            color: selected ? card.theme.selected : rowHover.hovered ? card.theme.hover : "transparent"
            border.width: keyboardCurrent ? 2 : 0
            border.color: card.theme.accentA

            Accessible.role: Accessible.ListItem
            Accessible.name: "%1, %2".arg(title).arg(stateName)
            Accessible.description: about
            Accessible.selected: selected
            Accessible.onPressAction: select()

            ToolTip.visible: rowHover.hovered && (titleLabel.truncated || aboutLabel.truncated)
            ToolTip.delay: 500
            ToolTip.text: about ? title + "\n" + about : title

            HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                onTapped: {
                    list.forceActiveFocus(Qt.MouseFocusReason);
                    list.keyboardUsed = false;
                    row.select();
                }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: card.sideMargin
                anchors.rightMargin: card.endMargin
                spacing: Math.round(card.theme.tokens.spaceMd * card.uiScale)

                Rectangle {
                    implicitWidth: Math.round(10 * card.uiScale)
                    implicitHeight: implicitWidth
                    radius: width / 2
                    color: row.section === "failed" ? card.theme.danger
                         : row.section === "running" ? card.theme.success : card.theme.textMuted
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 1

                    RowLayout {
                        id: nameLine
                        Layout.fillWidth: true
                        spacing: Math.round(card.theme.tokens.spaceSm * card.uiScale)

                        Label {
                            id: titleLabel
                            // Rounded up: a fraction of a pixel less would cut the name.
                            readonly property int fullWidth: Math.ceil(implicitWidth) + 1
                            Layout.maximumWidth: fullWidth
                            Layout.fillWidth: true
                            Layout.minimumWidth: unitLabel.visible ? fullWidth : 0
                            text: row.title
                            textFormat: Text.PlainText
                            color: card.theme.text
                            font.weight: Font.DemiBold
                            font.pixelSize: Math.round(card.theme.metrics.body * card.uiScale)
                            elide: Text.ElideRight
                        }

                        Label {
                            id: unitLabel
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            // An extra for those who look for it: the plain name comes first.
                            visible: row.known && nameLine.width - titleLabel.fullWidth >= 90 * card.uiScale
                            text: row.name.replace(/\.service$/, "")
                            textFormat: Text.PlainText
                            color: card.theme.textMuted
                            font.pixelSize: Math.round(card.theme.metrics.caption * card.uiScale)
                            elide: Text.ElideRight
                        }

                        // Keeps the line as wide as the row where both names are short.
                        Item { Layout.fillWidth: true; Layout.preferredWidth: 0 }
                    }

                    Label {
                        id: aboutLabel
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: row.about
                        textFormat: Text.PlainText
                        color: card.theme.textMuted
                        font.pixelSize: Math.round(card.theme.metrics.body * card.uiScale)
                        elide: Text.ElideRight
                    }
                }

                Label {
                    text: row.stateName
                    textFormat: Text.PlainText
                    color: row.section === "failed" ? card.theme.danger : card.theme.textMuted
                    font.pixelSize: Math.round(card.theme.metrics.body * card.uiScale)
                }
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * card.theme.tokens.spaceLg, Math.round(360 * card.uiScale))
        visible: list.count === 0 && card.emptyText.length > 0
        spacing: card.theme.tokens.spaceMd

        Label {
            objectName: "servicesEmptyText"
            Layout.fillWidth: true
            text: card.emptyText
            textFormat: Text.PlainText
            color: card.theme.textMuted
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }

        ActionButton {
            objectName: "showAllServicesButton"
            Layout.alignment: Qt.AlignHCenter
            theme: card.theme
            uiScale: card.uiScale
            compact: true
            text: qsTr("Show all services")
            onClicked: card.showAllRequested()
        }
    }
}
