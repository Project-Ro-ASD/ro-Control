pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style/StatusText.js" as Status

// What the selected service is for, what it is doing and what the user can do
// about it.
ColumnLayout {
    id: details

    required property var theme
    property real uiScale: 1
    property bool showAdvancedInfo: true
    // ServiceManager.detail and ServiceManager.selectedAction
    property var service: null
    property var action: ({})
    // False for the services of this application itself
    property bool manageable: true

    // "again" means that a service which stopped with an error starts anew.
    signal actionRequested(string action, bool again)
    signal openLogsRequested()
    signal closeRequested()

    readonly property bool loading: service?.state === "loading"
    // The list already knows what the service is doing while the rest is read.
    readonly property bool readable: loading || service?.state === "ready"
    readonly property string section: service?.section ?? "stopped"
    readonly property string bootState: service?.unitFileState ?? ""
    readonly property bool ownSession: service?.scope === "user"
    readonly property bool restartLoop: section === "failed" && service?.activeState !== "failed"
    readonly property bool pending: action?.result === "pending"
    // What is being done to the service at the moment
    readonly property string progress: !pending ? "" : action.action === "stop" ? qsTr("Stopping…")
        : action.action === "restart" || action.again && action.action === "start" ? qsTr("Restarting…")
        : action.action === "start" ? qsTr("Starting…") : ""
    // Says more about the state than the usual advice does.
    readonly property bool startFailed: section === "failed" && action?.action !== "stop"
                                        && ["crashed", "job_failed"].includes(action?.result)
    readonly property bool startsAtBoot: pending && ["enable", "disable"].includes(action.action)
        ? action.action === "enable" : bootState.startsWith("enabled")
    readonly property bool mayStart: readable && manageable && (loading || !!service?.canStart)
                                     && !bootState.startsWith("masked")
    readonly property bool mayStop: readable && manageable && (loading || !!service?.canStop)

    spacing: Math.round(theme.tokens.spaceMd * uiScale)

    function stateSentence() {
        if (progress)
            return qsTr("This can take a moment.");
        const since = service?.activeSince;
        switch (section) {
        case "failed":
            return restartLoop ? qsTr("It stops with an error each time it starts. Its log says why. If you do not need it, stop it.")
                : startFailed ? Status.serviceProblem(action)
                : qsTr("Try to restart it. If it stops again, its log says why.");
        case "running":
            return service?.activeState === "activating" ? qsTr("It is getting ready. This can take a moment.")
                : since && !isNaN(since)
                    ? qsTr("Since %1. There is nothing you need to do.").arg(since.toLocaleString(Qt.locale(), Locale.ShortFormat))
                    : qsTr("There is nothing you need to do.");
        case "finished":
            return qsTr("It ran once and did its work. It does not need to stay open.");
        }
        if (service?.activeState === "deactivating")
            return qsTr("It is closing. This can take a moment.");
        if (bootState.startsWith("masked"))
            return qsTr("It is blocked, so nothing can start it.");
        if (service?.skipped)
            return qsTr("It did not start, because it is not needed at the moment.");
        if (service?.startsOnDemand)
            return qsTr("It is not running now. It starts by itself when it is needed.");
        if (startsAtBoot)
            return ownSession ? qsTr("It is not running now. It starts the next time you sign in.")
                              : qsTr("It is not running now. It starts the next time the computer starts.");
        return qsTr("It is not running. It starts only when you or a program starts it.");
    }

    // Why nothing can be read, or what came of the last action.
    function message() {
        switch (service?.state) {
        case "not_found": return qsTr("This service is not installed on this computer.");
        case "access_denied": return qsTr("You are not allowed to see the details of this service.");
        case "disconnected": return qsTr("The system does not answer at the moment. The details come back when it does.");
        case "error": return qsTr("The details of this service could not be read. Check again in a moment.");
        }
        if (action?.result === "ok" && section === "stopped" && ["start", "restart"].includes(action.action))
            return service?.skipped ? "" : qsTr("It ran, did its work and ended.");
        if (action?.result === "ok" && section === "running" && action.action === "stop")
            return qsTr("It stopped, but a program started it again right away.");
        return startFailed || action?.result === "crashed" ? "" : Status.serviceProblem(action);
    }

    readonly property var technicalRows: {
        if (!service)
            return [];
        const rows = [
            {label: qsTr("Unit"), value: service.name},
            {label: qsTr("Belongs to"), value: ownSession ? qsTr("Your own session") : qsTr("The whole system")},
            {label: qsTr("Description from its package"), value: service.description},
            {label: qsTr("Runtime state"), value: service.subState ? "%1 (%2)".arg(service.activeState).arg(service.subState)
                                                                   : service.activeState},
            {label: qsTr("Startup state"), value: service.unitFilePreset ? "%1 (preset: %2)".arg(bootState).arg(service.unitFilePreset)
                                                                         : bootState},
            {label: qsTr("Load state"), value: service.loadState},
            {label: qsTr("Last result"), value: service.result},
            {label: qsTr("Main process (PID)"), value: service.hasMainPid ? String(service.mainPid) : ""},
            {label: qsTr("Last started"), value: service.activeEnterTime},
            {label: qsTr("Unit file"), value: showAdvancedInfo ? service.fragmentPath : ""},
            {label: qsTr("Message from the system"), value: service.errorMessage || action?.error}
        ];
        return rows.filter(row => row.value);
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Math.round(details.theme.tokens.spaceMd * details.uiScale)

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Label {
                objectName: "serviceDetailTitle"
                Layout.fillWidth: true
                text: details.service?.title ?? ""
                textFormat: Text.PlainText
                color: details.theme.text
                font.pixelSize: Math.round(details.theme.metrics.sectionTitle * details.uiScale)
                font.weight: Font.DemiBold
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                maximumLineCount: 3
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }

            Label {
                readonly property string unit: (details.service?.name ?? "").replace(/\.service$/, "")
                Layout.fillWidth: true
                // A service that is not in the guide goes by the name of its unit already.
                text: details.service?.title === unit
                    ? (details.ownSession ? qsTr("Service of your session") : qsTr("System service"))
                    : (details.service?.program ? qsTr("%1 · program")
                       : details.ownSession ? qsTr("%1 · service of your session") : qsTr("%1 · system service")).arg(unit)
                textFormat: Text.PlainText
                color: details.theme.textMuted
                font.pixelSize: Math.round(details.theme.metrics.caption * details.uiScale)
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            }
        }

        ToolButton {
            id: closeButton
            objectName: "closeServiceDetails"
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

    Label {
        objectName: "servicePurpose"
        Layout.fillWidth: true
        visible: text.length > 0
        text: details.service?.purpose
            || (details.service?.description ? qsTr("Its package describes it as: %1").arg(details.service.description) : "")
        textFormat: Text.PlainText
        color: details.theme.text
        wrapMode: Text.Wrap
    }

    Rectangle {
        objectName: "serviceStateBox"
        Layout.fillWidth: true
        visible: details.readable
        implicitHeight: stateRow.implicitHeight + 2 * Math.round(details.theme.tokens.spaceMd * details.uiScale)
        radius: details.theme.tokens.radiusSm
        color: details.theme.cardStrong

        RowLayout {
            id: stateRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: Math.round(details.theme.tokens.spaceMd * details.uiScale)
            spacing: Math.round(details.theme.tokens.spaceMd * details.uiScale)

            Rectangle {
                Layout.alignment: Qt.AlignTop
                Layout.topMargin: Math.round(4 * details.uiScale)
                implicitWidth: Math.round(10 * details.uiScale)
                implicitHeight: implicitWidth
                radius: width / 2
                color: details.progress ? details.theme.accentA
                     : details.section === "failed" ? details.theme.danger
                     : details.section === "running" ? details.theme.success : details.theme.textMuted
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Math.round(details.theme.tokens.spaceXs * details.uiScale)

                Label {
                    objectName: "serviceStateName"
                    Layout.fillWidth: true
                    text: details.progress || Status.serviceState(details.service?.activeState, details.service?.subState, details.bootState)
                    color: details.theme.text
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }

                Label {
                    objectName: "serviceStateSentence"
                    Layout.fillWidth: true
                    // Its place is kept while it is not certain yet.
                    opacity: details.loading ? 0 : 1
                    text: details.stateSentence()
                    color: details.theme.textMuted
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    StatusBanner {
        objectName: "serviceDetailBanner"
        Layout.fillWidth: true
        theme: details.theme
        tone: details.action?.result === "ok" ? "info" : "warning"
        text: details.message()
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: details.readable && details.manageable && ["enabled", "disabled"].includes(details.bootState)
        spacing: 0

        ThemedSwitch {
            id: bootSwitch
            objectName: "serviceBootSwitch"
            Layout.fillWidth: true
            theme: details.theme
            text: details.ownSession ? qsTr("Start when I sign in") : qsTr("Start with the computer")
            checked: details.startsAtBoot
            enabled: !details.pending
            onToggled: {
                const wanted = checked ? "enable" : "disable";
                // The switch shows what the system reports, not what was asked for.
                checked = Qt.binding(() => details.startsAtBoot);
                details.actionRequested(wanted, false);
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: bootSwitch.indicator.width + bootSwitch.spacing + bootSwitch.leftPadding
            visible: !details.startsAtBoot && !!details.service?.startsOnDemand && details.section !== "stopped"
            text: qsTr("Even when this is off, it starts when a program needs it.")
            color: details.theme.textMuted
            font.pixelSize: Math.round(details.theme.metrics.caption * details.uiScale)
            wrapMode: Text.Wrap
        }
    }

    Flow {
        Layout.fillWidth: true
        spacing: Math.round(details.theme.tokens.spaceSm * details.uiScale)

        ActionButton {
            objectName: "startServiceButton"
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            tone: "primary"
            visible: details.section === "stopped" && details.mayStart
            enabled: !details.pending
            text: qsTr("Start")
            onClicked: details.actionRequested("start", false)
        }

        ActionButton {
            objectName: "restartServiceButton"
            // One that stopped already only has to start.
            readonly property bool starts: details.section === "failed" && !details.restartLoop
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            tone: starts ? "primary" : "neutral"
            visible: details.section !== "stopped" && details.mayStart && (starts || details.mayStop)
            enabled: !details.pending
            text: qsTr("Restart")
            onClicked: details.actionRequested(starts ? "start" : "restart", starts)
        }

        ActionButton {
            objectName: "stopServiceButton"
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            tone: "danger"
            visible: details.mayStop && (["running", "finished"].includes(details.section) || details.restartLoop)
            enabled: !details.pending
            text: qsTr("Stop")
            onClicked: details.actionRequested("stop", false)
        }

        ActionButton {
            objectName: "openServiceLogsButton"
            theme: details.theme
            uiScale: details.uiScale
            compact: true
            text: qsTr("Open its log")
            onClicked: details.openLogsRequested()
        }
    }

    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        text: !details.manageable ? qsTr("It belongs to this application, so it cannot be changed here.")
            : details.service?.state === "ready" && details.section === "running" && !details.mayStop
                ? qsTr("The system does not let this service be stopped by hand.") : ""
        color: details.theme.textMuted
        wrapMode: Text.Wrap
    }

    DisclosureButton {
        id: technicalButton
        objectName: "serviceTechnicalDetails"
        Layout.leftMargin: -leftPadding
        visible: details.technicalRows.length > 0
        theme: details.theme
        uiScale: details.uiScale
        caption: qsTr("Technical details")
    }

    GridLayout {
        Layout.fillWidth: true
        visible: technicalButton.visible && technicalButton.checked
        columns: 2
        columnSpacing: details.theme.tokens.spaceLg
        rowSpacing: details.theme.tokens.spaceXs

        Repeater {
            model: technicalButton.checked ? details.technicalRows.length * 2 : 0

            Label {
                required property int index
                readonly property var row: details.technicalRows[Math.floor(index / 2)]
                readonly property bool isValue: index % 2 === 1
                Layout.fillWidth: true
                Layout.preferredWidth: isValue ? 3 : 2
                Layout.alignment: Qt.AlignTop
                text: (isValue ? row?.value : row?.label) ?? ""
                textFormat: Text.PlainText
                color: isValue ? details.theme.text : details.theme.textMuted
                font.pixelSize: Math.round(details.theme.metrics.caption * details.uiScale)
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            }
        }
    }
}
