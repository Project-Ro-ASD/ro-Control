pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style/StatusText.js" as Status

// What the selected application or process is, what it is doing and what the
// user can do about it.
ColumnLayout {
    id: details

    required property var theme
    property real uiScale: 1
    // The selected process, or null while a whole group is selected.
    property var process: null
    property var group: ({})

    signal endRequested()
    signal resumeRequested()
    signal groupRequested(string key)
    signal openServiceRequested(string serviceId)
    signal openLogsRequested(string serviceId)
    signal closeRequested()

    readonly property var subject: process ?? group ?? ({})
    // A process that is all there is of its application stands for it.
    readonly property bool wholeGroup: !process || group?.processCount === 1
    readonly property string kind: group?.kind ?? "program"
    readonly property string title: (wholeGroup ? group?.name : "")
        || process?.displayName || process?.name || qsTr("unknown")
    readonly property bool canEnd: !process ? group?.endObstacle === ""
        : process.processActionTarget !== false && process.ownedByCurrentUser !== false
          && !(wholeGroup && kind === "service")

    spacing: Math.round(theme.tokens.spaceMd * uiScale)

    function kindLine() {
        if (!wholeGroup) {
            const role = Status.processHelperRole(process.helperRole);
            const place = title === group?.name ? qsTr("One of %n process(es)", "", group.processCount)
                                                : qsTr("Part of %1").arg(group?.name || qsTr("unknown"));
            return role ? role + " · " + place : place;
        }
        const names = {
            application: qsTr("Application"),
            service: group?.section === "services" ? qsTr("System service") : qsTr("Background service"),
            session: qsTr("Desktop session"),
            container: qsTr("Container"),
            kernel: qsTr("Operating system core")
        };
        const name = names[kind] ?? qsTr("Background program");
        return group?.processCount > 1
            ? name + " · " + qsTr("%n process(es)", "", group.processCount) : name;
    }

    readonly property bool sessionPart: process
        ? process.sessionProcess === true : group?.endObstacle === "session"

    // Why something cannot be ended here, or what to keep in mind.
    function advice() {
        if (sessionPart)
            return qsTr("It runs your desktop: the windows, the panels and your sign-in. Ending it closes all open applications and signs you out.");
        if (kind === "kernel")
            return qsTr("It is part of Linux itself. It cannot be ended, and it needs no attention.");
        if (kind === "service")
            return qsTr("A service works without a window and is started again when it is needed. Stop or restart it on the Services page.");
        if (group?.endObstacle === "self" && wholeGroup)
            return qsTr("This is the application you are using now.");
        if (!canEnd)
            return qsTr("It belongs to the system or to another user, so it cannot be ended from here.");
        return "";
    }

    component Figure: ColumnLayout {
        id: figure
        required property string label
        required property string value
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: 0
        Label {
            Layout.fillWidth: true
            text: figure.label
            color: details.theme.textMuted
            font.pixelSize: Math.round(details.theme.metrics.caption * details.uiScale)
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            text: figure.value
            color: details.theme.text
            font.pixelSize: Math.round(details.theme.metrics.sectionTitle * details.uiScale)
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Math.round(details.theme.tokens.spaceMd * details.uiScale)

        ProcessIcon {
            Layout.alignment: Qt.AlignTop
            theme: details.theme
            size: Math.round(40 * details.uiScale)
            icon: (details.wholeGroup ? details.group?.icon : details.process?.icon) ?? ""
            kind: (details.wholeGroup ? details.kind : details.process?.iconKind) ?? "program"
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Label {
                objectName: "processDetailTitle"
                Layout.fillWidth: true
                text: details.title
                textFormat: Text.PlainText
                color: details.theme.text
                font.pixelSize: Math.round(details.theme.metrics.sectionTitle * details.uiScale)
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Label {
                Layout.fillWidth: true
                text: details.kindLine()
                textFormat: Text.PlainText
                color: details.theme.textMuted
                wrapMode: Text.Wrap
            }
        }
        ToolButton {
            id: closeButton
            Layout.alignment: Qt.AlignTop
            implicitWidth: Math.round(32 * details.uiScale)
            implicitHeight: implicitWidth
            text: "✕"
            Accessible.name: qsTr("Close details")
            ToolTip.visible: hovered || visualFocus
            ToolTip.delay: 500
            ToolTip.text: Accessible.name
            onClicked: details.closeRequested()
            contentItem: Label {
                text: closeButton.text
                color: details.theme.textMuted
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: details.theme.tokens.radiusSm
                color: closeButton.down ? details.theme.pressed : closeButton.hovered ? details.theme.hover : "transparent"
                border.width: closeButton.visualFocus ? 2 : 0
                border.color: details.theme.accentA
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Math.round(details.theme.tokens.spaceMd * details.uiScale)
        Figure {
            label: qsTr("CPU")
            value: details.subject.cpuValid === false ? "—" : Status.percent(details.subject.cpuPercent ?? 0, 1)
        }
        Figure {
            label: qsTr("Memory")
            value: Status.bytes(details.subject.memoryBytes)
        }
        Figure {
            label: details.process ? qsTr("PID") : qsTr("Processes")
            value: String((details.process ? details.process.pid : details.group?.processCount) ?? "—")
        }
    }

    Rectangle {
        objectName: "processStateExplanation"
        readonly property string text: stateHelp.text
        Layout.fillWidth: true
        implicitHeight: stateColumn.implicitHeight + 2 * Math.round(details.theme.tokens.spaceMd * details.uiScale)
        radius: details.theme.tokens.radiusSm
        color: details.theme.cardStrong

        ColumnLayout {
            id: stateColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: Math.round(details.theme.tokens.spaceMd * details.uiScale)
            spacing: Math.round(details.theme.tokens.spaceXs * details.uiScale)
            Label {
                objectName: "processStateName"
                Layout.fillWidth: true
                text: qsTr("State: %1").arg(Status.processState(details.subject.shownState))
                color: details.theme.text
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Label {
                id: stateHelp
                Layout.fillWidth: true
                text: Status.processStateHelp(details.subject.shownState)
                color: details.theme.textMuted
                wrapMode: Text.Wrap
            }
        }
    }

    Label {
        objectName: "processAdvice"
        Layout.fillWidth: true
        visible: text.length > 0
        text: details.advice()
        color: details.sessionPart ? details.theme.danger : details.theme.textMuted
        wrapMode: Text.Wrap
    }

    Flow {
        Layout.fillWidth: true
        spacing: Math.round(details.theme.tokens.spaceSm * details.uiScale)

        ActionButton {
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            tone: "primary"
            objectName: "openGroupServiceButton"
            visible: details.kind === "service"
            text: qsTr("Open in Services")
            onClicked: details.openServiceRequested(details.group.serviceId)
        }
        ActionButton {
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            visible: details.kind === "service"
            text: qsTr("Open service logs")
            onClicked: details.openLogsRequested(details.group.serviceId)
        }
        ActionButton {
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            tone: "primary"
            visible: details.process?.state === "T" && details.canEnd
            text: qsTr("Resume")
            onClicked: details.resumeRequested()
        }
        ActionButton {
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            tone: "danger"
            objectName: "selectedTerminateButton"
            visible: details.canEnd
            text: !details.wholeGroup ? qsTr("End process")
                : details.kind === "application" ? qsTr("End application") : qsTr("End program")
            onClicked: details.endRequested()
        }
        ActionButton {
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            objectName: "showGroupButton"
            visible: !details.wholeGroup && !!details.group?.key
            text: qsTr("Show all of %1").arg(details.group?.name ?? "")
            onClicked: details.groupRequested(details.group.key)
        }
    }
}
