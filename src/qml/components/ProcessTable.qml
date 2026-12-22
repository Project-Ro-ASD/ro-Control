pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style" as Style
import "../style/StatusText.js" as Status

// Applications, background programs and services with their processes. A group
// opens with its arrow, a double click or the right arrow key.
ColumnLayout {
    id: table

    required property var theme
    property real uiScale: 1
    // Rows with the roles rowData, isGroup and section, and groupRow(row)
    property var model: []
    property var summary: ({})
    property int sortMode: 0
    property string selectedGroup: ""
    property int selectedPid: -1
    property real selectedStart: 0
    property real listHeight: 320
    readonly property alias view: list

    signal sortRequested(int mode)
    signal groupToggled(string key, bool expanded)
    signal groupSelected(string key)
    signal processSelected(int pid, real startTimeTicks)
    // Delete was pressed on the selected row.
    signal endRequested()

    readonly property bool wide: width >= 680 * uiScale
    // Names matter more than the state, which the details show as well.
    readonly property bool roomy: width >= 560 * uiScale
    readonly property int groupHeight: Math.round(40 * uiScale)
    readonly property int sectionHeight: Math.round(34 * uiScale)
    readonly property int processHeight: Math.round(34 * uiScale)
    readonly property int sideMargin: Math.round(theme.tokens.spaceMd * uiScale)
    // Leaves room for the scroll bar, so that no number runs under it.
    readonly property int endMargin: Math.round((theme.tokens.spaceMd + 6) * uiScale)
    readonly property int gap: Math.round(theme.tokens.spaceMd * uiScale)
    function columnWidth(width) { return Math.round(width * uiScale); }

    spacing: theme.tokens.spaceXs

    function sectionName(section) {
        switch (section) {
        case "applications": return qsTr("Applications");
        case "background": return qsTr("Running in the background");
        case "services": return qsTr("System services");
        case "kernel": return qsTr("Operating system core");
        default: return section;
        }
    }

    function cpuText(data) {
        return data?.cpuValid === false ? "—" : Status.number(data?.cpuPercent ?? 0, 1);
    }

    function focusList() { list.forceActiveFocus(Qt.TabFocusReason); }
    function scrollToTop() { list.positionViewAtBeginning(); }

    component SortHeader: ToolButton {
        id: header
        required property int mode
        property bool numeric: false
        property string help: ""
        readonly property bool sorted: table.sortMode === mode
        readonly property bool descending: mode < 2
        Layout.minimumWidth: 0
        Layout.fillHeight: true
        padding: 0
        ToolTip.visible: (hovered || visualFocus) && (help.length > 0 || headerLabel.truncated)
        ToolTip.text: help || text
        ToolTip.delay: 500
        Accessible.name: text
        Accessible.description: !sorted ? qsTr("Sort by this column")
            : descending ? qsTr("Sorted descending") : qsTr("Sorted ascending")
        onClicked: table.sortRequested(mode)

        contentItem: Label {
            id: headerLabel
            text: header.text + (header.sorted ? (header.descending ? " ↓" : " ↑") : "")
            color: header.sorted ? table.theme.accentA : table.theme.textMuted
            font.weight: Font.DemiBold
            font.pixelSize: Math.round(table.theme.metrics.caption * table.uiScale)
            horizontalAlignment: header.numeric ? Text.AlignRight : Text.AlignLeft
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: table.theme.tokens.radiusXs
            color: header.down ? table.theme.pressed : header.hovered ? table.theme.hover : "transparent"
            border.width: header.visualFocus ? 2 : 0
            border.color: table.theme.accentA
        }
    }

    component Number: Label {
        horizontalAlignment: Text.AlignRight
        color: table.theme.text
        font.pixelSize: Math.round(table.theme.metrics.body * table.uiScale)
        font.features: ({"tnum": 1})
        elide: Text.ElideRight
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.round(30 * table.uiScale)
        Layout.leftMargin: table.sideMargin
        Layout.rightMargin: table.endMargin
        spacing: table.gap

        SortHeader { mode: 3; text: qsTr("Name"); Layout.fillWidth: true }
        SortHeader {
            mode: 5
            text: qsTr("State")
            visible: table.roomy
            Layout.preferredWidth: table.columnWidth(124)
        }
        SortHeader {
            mode: 0
            numeric: true
            text: qsTr("CPU %")
            help: qsTr("100% means that one processor core is fully busy.")
            Layout.preferredWidth: table.columnWidth(66)
        }
        SortHeader {
            mode: 1
            numeric: true
            text: qsTr("Memory")
            help: qsTr("Memory that several processes share is counted for each of them.")
            Layout.preferredWidth: table.columnWidth(84)
        }
        SortHeader {
            mode: 2
            numeric: true
            text: qsTr("PID")
            help: qsTr("The number the system gives to a process")
            visible: table.wide
            Layout.preferredWidth: table.columnWidth(60)
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: table.theme.border
    }

    ListView {
        id: list
        objectName: "processList"
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(table.listHeight, contentHeight)
        clip: true
        activeFocusOnTab: count > 0
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Processes")
        // Moving by keyboard is done below: the built-in way glides behind on a
        // long list and leaves the current row under the section header.
        keyNavigationEnabled: false
        highlightFollowsCurrentItem: false
        onHeightChanged: if (table.selectedPid > 0 || table.selectedGroup) showCurrent()

        function showCurrent() {
            if (currentIndex < 0)
                return;
            positionViewAtIndex(currentIndex, ListView.Contain);
            // Rows and section headers on the way were only estimated so far.
            forceLayout();
            positionViewAtIndex(currentIndex, currentIndex === count - 1 ? ListView.End : ListView.Contain);
            // The section header covers the first row.
            const hidden = contentY + table.sectionHeight - (currentItem?.y ?? contentY + table.sectionHeight);
            if (hidden > 0)
                contentY = Math.max(originY, contentY - hidden);
        }

        function moveCurrent(rows) {
            currentIndex = Math.max(0, Math.min(count - 1, currentIndex + rows));
            showCurrent();
        }

        readonly property int page: Math.max(1, Math.floor(height / table.groupHeight) - 2)
        Keys.onUpPressed: event => {
            event.accepted = currentIndex > 0;
            moveCurrent(-1);
        }
        Keys.onDownPressed: moveCurrent(1)
        Keys.onPressed: event => {
            const rows = {[Qt.Key_PageUp]: -page, [Qt.Key_PageDown]: page,
                          [Qt.Key_Home]: -count, [Qt.Key_End]: count}[event.key];
            event.accepted = rows !== undefined;
            if (event.accepted)
                moveCurrent(rows);
        }
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        model: table.model
        ScrollBar.vertical: ScrollBarForList {}

        component ScrollBarForList: ThemedScrollBar { theme: table.theme }

        Keys.onReturnPressed: currentItem?.select()
        Keys.onEnterPressed: currentItem?.select()
        Keys.onSpacePressed: currentItem?.select()
        Keys.onDeletePressed: {
            if (!currentItem)
                return;
            currentItem.select();
            table.endRequested();
        }
        Keys.onRightPressed: event => {
            event.accepted = currentItem?.expandable && !currentItem.expanded;
            if (event.accepted)
                currentItem.toggle();
        }
        Keys.onLeftPressed: event => {
            event.accepted = !!currentItem;
            if (currentItem?.expanded)
                currentItem.toggle();
            else if (currentItem && !currentItem.isGroup)
                moveCurrent(model.groupRow(currentIndex) - currentIndex);
        }

        section.property: "section"
        section.labelPositioning: ViewSection.InlineLabels | ViewSection.CurrentLabelAtStart
        section.delegate: Rectangle {
            id: sectionHeader
            required property string section
            width: list.width
            height: table.sectionHeight
            // Rows scroll beneath the header that stays at the top.
            z: 2
            color: table.theme.card

            Label {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: table.sideMargin
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Math.round(table.theme.tokens.spaceXs * table.uiScale)
                text: table.summary?.sections?.[sectionHeader.section]
                    ? "%1 (%2)".arg(table.sectionName(sectionHeader.section))
                               .arg(table.summary.sections[sectionHeader.section].groups)
                    : table.sectionName(sectionHeader.section)
                textFormat: Text.PlainText
                color: table.theme.textMuted
                font.weight: Font.DemiBold
                font.pixelSize: Math.round(table.theme.metrics.caption * table.uiScale)
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
        }

        delegate: Rectangle {
            id: row
            required property int index
            required property var rowData
            required property bool isGroup

            readonly property bool expandable: isGroup && rowData.processCount > 1
            readonly property bool expanded: expandable && rowData.expanded === true
            // The one process this row stands for; undefined for several.
            readonly property var process: isGroup ? rowData.process : rowData
            readonly property string title: (isGroup ? rowData.name : rowData.displayName || rowData.name)
                                            || qsTr("unknown")
            readonly property bool selected: process
                ? table.selectedPid === process.pid && table.selectedStart === process.startTimeTicks
                : table.selectedGroup.length > 0 && table.selectedGroup === rowData.key
            readonly property bool keyboardCurrent: list.activeFocus && ListView.isCurrentItem

            function select() {
                list.currentIndex = index;
                if (process)
                    table.processSelected(process.pid, process.startTimeTicks);
                else
                    table.groupSelected(rowData.key);
            }
            function toggle() {
                if (expandable)
                    table.groupToggled(rowData.key, !expanded);
            }

            width: list.width
            height: isGroup ? table.groupHeight : table.processHeight
            radius: Style.RoTokens.radiusSm
            color: selected ? table.theme.selected : rowHover.hovered ? table.theme.hover : "transparent"
            border.width: keyboardCurrent ? 2 : 0
            border.color: table.theme.accentA

            Accessible.role: Accessible.ListItem
            Accessible.name: (isGroup && !process
                ? qsTr("%1, %n process(es), %2, CPU %3, memory %4", "", rowData.processCount ?? 0)
                : qsTr("%1, process, %2, CPU %3, memory %4"))
                .arg(title).arg(Status.processState(rowData.shownState))
                .arg(table.cpuText(rowData)).arg(Status.bytes(rowData.memoryBytes))
            Accessible.description: !expandable ? "" : expanded ? qsTr("Expanded") : qsTr("Collapsed")
            Accessible.selected: selected
            Accessible.onPressAction: select()

            HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                onTapped: {
                    list.forceActiveFocus(Qt.MouseFocusReason);
                    row.select();
                }
                onDoubleTapped: row.toggle()
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: table.sideMargin
                anchors.rightMargin: table.endMargin
                spacing: table.gap

                RowLayout {
                    id: nameCell
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: Math.round(table.theme.tokens.spaceSm * table.uiScale)

                    AbstractButton {
                        id: arrow
                        objectName: "groupArrow"
                        Layout.preferredWidth: Math.round(24 * table.uiScale)
                        Layout.preferredHeight: Math.round(28 * table.uiScale)
                        Layout.leftMargin: -Math.round(4 * table.uiScale)
                        opacity: row.expandable ? 1 : 0
                        enabled: row.expandable
                        // The keyboard uses the left and right arrows of the list.
                        focusPolicy: Qt.NoFocus
                        hoverEnabled: true
                        Accessible.ignored: !row.expandable
                        Accessible.name: row.expanded ? qsTr("Hide the processes of %1").arg(row.title)
                                                      : qsTr("Show the processes of %1").arg(row.title)
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: Accessible.name
                        onClicked: row.toggle()
                        background: Rectangle {
                            radius: Style.RoTokens.radiusXs
                            color: arrow.down ? table.theme.pressed : arrow.hovered ? table.theme.hover : "transparent"
                        }
                        contentItem: Item {
                            Label {
                                anchors.centerIn: parent
                                text: "›"
                                color: table.theme.text
                                font.pixelSize: Math.round(19 * table.uiScale)
                                rotation: row.expanded ? 90 : 0
                                Behavior on rotation {
                                    enabled: Style.Motion.fastMs > 0
                                    NumberAnimation { duration: Style.Motion.fastMs }
                                }
                            }
                        }
                    }

                    ProcessIcon {
                        theme: table.theme
                        Layout.leftMargin: row.isGroup ? 0 : Math.round(28 * table.uiScale)
                        size: Math.round((row.isGroup ? 24 : 18) * table.uiScale)
                        icon: row.rowData.icon ?? ""
                        kind: (row.isGroup ? row.rowData.kind : row.rowData.iconKind) ?? "program"
                    }

                    Label {
                        id: nameLabel
                        // Rounded up: a fraction of a pixel less would cut the name.
                        readonly property int fullWidth: Math.ceil(implicitWidth) + 1
                        Layout.maximumWidth: fullWidth
                        Layout.fillWidth: true
                        Layout.minimumWidth: detailLabel.visible ? fullWidth : 0
                        text: row.title
                        textFormat: Text.PlainText
                        color: table.theme.text
                        font.pixelSize: Math.round(table.theme.metrics.body * table.uiScale)
                        font.weight: row.isGroup && row.rowData.section === "applications" || row.selected
                            ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        visible: row.expandable
                        implicitWidth: Math.max(countLabel.implicitWidth + 14, implicitHeight)
                        implicitHeight: Math.round(20 * table.uiScale)
                        radius: height / 2
                        color: table.theme.cardStrong
                        Label {
                            id: countLabel
                            anchors.centerIn: parent
                            text: row.rowData.processCount ?? ""
                            color: table.theme.textMuted
                            font.pixelSize: Math.round(table.theme.metrics.caption * table.uiScale)
                        }
                        HoverHandler { id: countHover }
                        ToolTip.visible: countHover.hovered
                        ToolTip.delay: 500
                        ToolTip.text: qsTr("%n process(es)", "", row.rowData.processCount ?? 0)
                    }

                    Label {
                        id: detailLabel
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        // An extra for those who look for it: the name comes first.
                        visible: text.length > 0
                                 && nameCell.width - nameLabel.fullWidth >= 190 * table.uiScale
                        text: !row.isGroup ? Status.processHelperRole(row.rowData.helperRole)
                            : row.rowData.kind === "service" ? row.rowData.detail ?? "" : ""
                        textFormat: Text.PlainText
                        color: table.theme.textMuted
                        font.pixelSize: Math.round(table.theme.metrics.caption * table.uiScale)
                        elide: Text.ElideRight
                    }

                    Item { Layout.fillWidth: true; Layout.preferredWidth: 0 }
                }

                RowLayout {
                    visible: table.roomy
                    Layout.fillWidth: false
                    Layout.preferredWidth: table.columnWidth(124)
                    Layout.minimumWidth: table.columnWidth(124)
                    spacing: Math.round(6 * table.uiScale)

                    Rectangle {
                        implicitWidth: Math.round(7 * table.uiScale)
                        implicitHeight: implicitWidth
                        radius: width / 2
                        color: {
                            switch (row.rowData.shownState) {
                            case "R": return table.theme.success;
                            case "D": case "T": case "t": return table.theme.warning;
                            default: return table.theme.controlBorder;
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: Status.processState(row.rowData.shownState)
                        color: table.theme.textMuted
                        font.pixelSize: Math.round(table.theme.metrics.body * table.uiScale)
                        elide: Text.ElideRight
                    }
                    HoverHandler { id: stateHover }
                    ToolTip.visible: stateHover.hovered
                    ToolTip.delay: 400
                    ToolTip.text: "%1: %2".arg(Status.processState(row.rowData.shownState))
                                          .arg(Status.processStateHelp(row.rowData.shownState))
                }
                Number {
                    Layout.preferredWidth: table.columnWidth(66)
                    text: table.cpuText(row.rowData)
                    font.weight: (row.rowData.cpuPercent ?? 0) >= 50 ? Font.DemiBold : Font.Normal
                    color: (row.rowData.cpuPercent ?? 0) >= 0.05 ? table.theme.text : table.theme.textMuted
                }
                Number {
                    Layout.preferredWidth: table.columnWidth(84)
                    text: Status.bytes(row.rowData.memoryBytes)
                }
                Number {
                    visible: table.wide
                    Layout.preferredWidth: table.columnWidth(60)
                    text: row.process ? String(row.process.pid) : ""
                    color: table.theme.textMuted
                }
            }
        }
    }
}
