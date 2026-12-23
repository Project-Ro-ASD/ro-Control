pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components
import "../style" as Style
import "../style/StatusText.js" as Status

// Does everything that works in the background run, what is each service for,
// and what can be done about one that stopped?
Item {
    id: page

    property var controlClient: null
    required property var serviceManager
    property var theme: fallbackTheme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1
    property bool windowVisible: visible

    signal openLogsRequested(string serviceId)

    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    readonly property bool ownSession: serviceManager?.activeScope === "user"
    readonly property string providerState: serviceManager?.providerState ?? "idle"
    readonly property bool unreadable: ["unavailable", "not_found", "disconnected", "access_denied", "error"].includes(providerState)
    readonly property string selectedId: serviceManager?.selectedServiceId ?? ""
    readonly property var failures: Array.from(serviceManager?.failures ?? [])
    readonly property var verdict: judge()

    onWindowVisibleChanged: if (windowVisible) checkAgain()
    Component.onCompleted: {
        checkAgain();
        if (selectedId)
            showService(selectedId);
    }

    Style.Theme { id: fallbackTheme; darkMode: page.darkMode }

    Connections {
        target: page.serviceManager
        ignoreUnknownSignals: true
        function onServiceOpened(serviceId) { page.showService(serviceId); }
        function onSelectedServiceIdChanged() { detailsScroll.contentY = 0; }
        function onSearchTextChanged() { serviceList.scrollToTop(); }
        function onStatusFilterChanged() { serviceList.scrollToTop(); }
        function onActiveScopeChanged() { serviceList.scrollToTop(); }
    }

    function checkAgain() {
        serviceManager?.refreshAll?.();
    }

    function showAll() {
        serviceManager.setSearchText("");
        serviceManager.setStatusFilter("all");
    }

    function showService(serviceId) {
        serviceList.reveal(serviceId);
        Qt.callLater(showList);
    }

    // Where the page itself has to scroll, the list and the details are at its end.
    function showList() {
        const view = pageScroll.contentItem;
        view.contentY = Math.max(0, view.contentHeight - view.height);
    }

    function closeDetails() {
        serviceManager.clearSelection();
        serviceList.focusList();
    }

    // ─── The one sentence at the top ────────────────────────────────────────

    // { subject, tone, headline, explanation, note, action, run, secondary, log }
    function judge() {
        const overall = qsTr("Overall");
        if (unreadable)
            return {subject: overall, tone: "warning", headline: qsTr("The services cannot be read"),
                explanation: providerState === "access_denied" ? qsTr("You are not allowed to see them.")
                    : providerState === "disconnected" ? qsTr("The system does not answer at the moment. The list comes back by itself.")
                    : qsTr("The system does not answer at the moment. Try again in a little while."),
                action: qsTr("Try again"), run: () => page.checkAgain()};
        if (failures.length > 1)
            return {subject: overall, tone: "error",
                headline: qsTr("%n service(s) stopped with an error", "", failures.length),
                explanation: page.nameList(failures.map(item => item.title)),
                action: qsTr("Show"), run: () => page.serviceManager.openService(page.failures[0].serviceId)};
        if (failures.length === 1)
            return page.judgeFailure(failures[0]);
        if (providerState === "empty")
            return {subject: overall, tone: "neutral", headline: qsTr("No services were found"),
                explanation: qsTr("The system did not report any.")};
        if (providerState !== "ready")
            return {subject: overall, tone: "neutral", headline: qsTr("Reading the services…"),
                explanation: qsTr("This takes a moment.")};
        return {subject: overall, tone: "success", headline: qsTr("Everything is fine"),
            explanation: qsTr("%n service(s) run in the background, none of them stopped with an error. Last checked at %1.", "", serviceManager.runningCount)
                .arg(serviceManager.lastChecked.toLocaleTimeString(Qt.locale(), Locale.ShortFormat))};
    }

    function judgeFailure(service) {
        const starting = ["pending", "settling"].includes(service.result);
        const manageable = page.serviceManager.canManageService(service.serviceId);
        const openLog = () => page.openLogsRequested(service.serviceId);
        const text = {subject: service.title, tone: starting ? "info" : "error",
            headline: starting ? qsTr("Being restarted…")
                : service.restarting ? qsTr("This service stops and starts again all the time")
                : service.program ? qsTr("This program stopped with an error") : qsTr("This service stopped with an error"),
            explanation: service.program ? service.purpose
                : service.purpose ? qsTr("Its task: %1 This is not done until it runs again.").arg(service.purpose)
                : qsTr("What it does for the system is missing until it runs again."),
            // The details below say the same about the service that is open.
            note: starting || service.serviceId === page.selectedId ? "" : Status.serviceProblem(service)};
        if (service.restarting && !starting || !manageable)
            return Object.assign(text, {action: qsTr("Open its log"), run: openLog,
                note: service.restarting ? qsTr("Its log says why.") : ""});
        return Object.assign(text, {action: qsTr("Restart"), busy: starting,
            run: () => page.request(service, "start", true), secondary: qsTr("Open its log"), log: openLog});
    }

    function nameList(names) {
        const shown = names.slice(0, 5).join(", ");
        return names.length > 5 ? qsTr("%1 and %n more", "", names.length - 5).arg(shown) : shown;
    }

    // ─── Questions ──────────────────────────────────────────────────────────

    // Runs an action, or asks first if that could cost the user something.
    function request(service, action, again) {
        const question = page.question(service, action, again);
        if (!question) {
            page.serviceManager.runServiceAction(service.serviceId, action);
            return;
        }
        confirmDialog.serviceId = service.serviceId;
        confirmDialog.action = action;
        confirmDialog.question = question;
        confirmDialog.open();
    }

    // { heading, lines, confirm }, or null if there is nothing to ask. A failed
    // service is started, but for the user that is starting it again.
    function question(service, action, again) {
        const name = service.title;
        const restarting = action === "restart" || again === true;
        const startsWithSystem = service.unitFileState?.startsWith("enabled") === true;
        const unknown = !service.known && !service.program;
        const about = unknown && service.description ? [qsTr("Its package describes it as: %1").arg(service.description)] : [];
        if (action === "disable")
            return !service.holdsSession ? null
                : {heading: qsTr("Should “%1” no longer start with the computer?").arg(name),
                   lines: [qsTr("The next time the computer starts, the sign-in screen or the desktop may be missing.")],
                   confirm: qsTr("Turn off")};
        if (action === "stop")
            return {heading: qsTr("Stop “%1”?").arg(name), confirm: qsTr("Stop"),
                    lines: [page.stopEffect(service)].concat(about, page.comesBack(service, startsWithSystem))};
        const heading = (restarting ? qsTr("Restart “%1”?") : qsTr("Start “%1”?")).arg(name);
        const confirm = restarting ? qsTr("Restart") : qsTr("Start");
        if (service.startEffect && action !== "enable")
            return {heading, confirm, lines: [service.startEffect]};
        if (action === "restart" && service.delicate || restarting && service.holdsSession)
            return {heading, confirm, lines: [service.stopEffect || qsTr("Your session can close at once. Save your work first.")]};
        if (action === "start" && !restarting && unknown && !startsWithSystem)
            return {heading, confirm, lines: [qsTr("This application does not know what this service does. Start it only if you need it.")].concat(about)};
        return null;
    }

    // What the user goes without once the service is stopped.
    function stopEffect(service) {
        return service.stopEffect ? service.stopEffect
            : service.section === "finished" ? qsTr("It has already done its work. Stopping it can undo what it set up.")
            : service.purpose ? qsTr("Its task: %1 This is not done until it runs again.").arg(service.purpose)
            : qsTr("This application does not know what this service does. Programs that need it can stop working.");
    }

    function comesBack(service, startsWithSystem) {
        return service.holdsSession || service.program ? []
            : service.startsOnDemand ? [qsTr("It starts again by itself when a program needs it.")]
            : !startsWithSystem ? []
            : page.ownSession ? [qsTr("It starts again the next time you sign in.")]
                              : [qsTr("It starts again the next time the computer starts.")];
    }

    Components.ThemedDialog {
        id: confirmDialog
        objectName: "serviceConfirmDialog"
        property string serviceId: ""
        property string action: ""
        property var question: ({})
        property Item previousFocus
        theme: page.theme
        uiScale: page.uiScale
        modal: true
        header: null
        footer: null
        anchors.centerIn: parent
        width: Math.min(Math.max(0, page.width - 40), Math.round(460 * page.uiScale))
        padding: Math.round(Style.RoTokens.spaceXl * page.uiScale)
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onAboutToShow: previousFocus = page.Window.window?.activeFocusItem ?? null
        onOpened: cancelButton.forceActiveFocus()
        onClosed: {
            if (previousFocus?.visible && previousFocus.enabled)
                previousFocus.forceActiveFocus();
            previousFocus = null;
        }

        contentItem: ColumnLayout {
            spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            Label {
                objectName: "serviceQuestion"
                Layout.fillWidth: true
                text: confirmDialog.question.heading ?? ""
                textFormat: Text.PlainText
                color: page.theme.text
                font.pixelSize: Math.round(page.theme.metrics.sectionTitle * page.uiScale)
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
            }

            Repeater {
                model: confirmDialog.question.lines ?? []

                Label {
                    required property int index
                    required property string modelData
                    objectName: "serviceQuestionLine"
                    Layout.fillWidth: true
                    text: modelData
                    textFormat: Text.PlainText
                    color: index === 0 ? page.theme.text : page.theme.textMuted
                    font.pixelSize: Math.round(page.theme.metrics.body * page.uiScale)
                    wrapMode: Text.Wrap
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                Item { Layout.fillWidth: true }

                Components.ActionButton {
                    id: cancelButton
                    objectName: "cancelServiceAction"
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    text: qsTr("Cancel")
                    onClicked: confirmDialog.close()
                }

                Components.ActionButton {
                    objectName: "confirmServiceAction"
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    tone: "danger"
                    text: confirmDialog.question.confirm ?? ""
                    onClicked: {
                        confirmDialog.close();
                        page.serviceManager.runServiceAction(confirmDialog.serviceId, confirmDialog.action);
                    }
                }
            }
        }
    }

    // ─── Page ───────────────────────────────────────────────────────────────

    // The list scrolls by itself. All of the page does so only where large
    // letters in a small window would leave the list no room.
    ScrollView {
        id: pageScroll
        objectName: "servicesScroll"
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: pageScroll.availableWidth
            height: Math.max(pageScroll.availableHeight, implicitHeight)
            spacing: page.theme.tokens.spaceMd

            RowLayout {
                Layout.fillWidth: true
                spacing: page.theme.tokens.spaceMd

                Components.PageHeader {
                    Layout.fillWidth: true
                    theme: page.theme
                    uiScale: page.uiScale
                    title: qsTr("Services")
                }

                Components.ActionButton {
                    objectName: "servicesRefreshButton"
                    Layout.alignment: Qt.AlignVCenter
                    theme: page.theme
                    uiScale: page.uiScale
                    compact: true
                    tone: "secondary"
                    text: qsTr("Check again")
                    onClicked: page.checkAgain()
                }
            }

            Components.ControlServiceStatus {
                // Connecting takes a moment and is not worth a line that comes and goes.
                property bool missing: false
                onConnectionChanged: if (!connecting && connection !== "unknown") missing = connection !== "connected"
                Layout.fillWidth: true
                visible: missing
                theme: page.theme
                uiScale: page.uiScale
                client: page.controlClient
            }

            Components.StatusCard {
                objectName: "servicesVerdict"
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                subject: page.verdict.subject
                tone: page.verdict.tone
                headline: page.verdict.headline
                explanation: page.verdict.explanation ?? ""
                note: page.verdict.note ?? ""
                actionText: page.verdict.action ?? ""
                actionTone: "primary"
                actionEnabled: !page.verdict.busy
                secondaryText: page.verdict.secondary ?? ""
                onActionTriggered: page.verdict.run()
                onSecondaryTriggered: page.verdict.log()
            }

            GridLayout {
                id: tools
                readonly property bool stacked: width < scopeSelector.fullWidth + filterBox.fullWidth + Math.round(240 * page.uiScale)
                Layout.fillWidth: true
                enabled: !!page.serviceManager
                columns: stacked ? 2 : 3
                columnSpacing: page.theme.tokens.spaceMd
                rowSpacing: page.theme.tokens.spaceSm

                Components.ViewSelector {
                    id: scopeSelector
                    // As wide as its tabs are, so that the search field gets the rest.
                    readonly property int fullWidth: Math.ceil(Array.from(children).reduce(
                        (sum, tab) => sum + (tab.title ? tab.implicitWidth + spacing : 0), 0))
                    Layout.preferredWidth: fullWidth
                    Layout.columnSpan: tools.stacked ? 2 : 1
                    theme: page.theme
                    uiScale: page.uiScale
                    currentView: page.ownSession ? "user" : "system"
                    views: [{id: "system", label: qsTr("Whole system")},
                            {id: "user", label: qsTr("Your own session")}]
                    onActivated: id => page.serviceManager.setActiveScope(id)
                }

                Components.ThemedTextField {
                    id: searchField
                    objectName: "servicesSearchField"
                    Layout.fillWidth: true
                    theme: page.theme
                    uiScale: page.uiScale
                    rightPadding: clearSearch.visible ? clearSearch.width + 4 : leftPadding
                    placeholderText: qsTr("Search: printer, sound, Bluetooth…")
                    Accessible.name: qsTr("Search the services")
                    text: page.serviceManager?.searchText ?? ""
                    onTextChanged: {
                        if (page.serviceManager && page.serviceManager.searchText !== text)
                            page.serviceManager.setSearchText(text);
                    }
                    Keys.onDownPressed: serviceList.focusList()
                    Keys.onEscapePressed: event => {
                        event.accepted = text.length > 0;
                        clear();
                    }

                    ToolButton {
                        id: clearSearch
                        anchors.right: parent.right
                        anchors.rightMargin: 2
                        anchors.verticalCenter: parent.verticalCenter
                        height: parent.height - 4
                        width: height
                        visible: searchField.text.length > 0
                        text: "✕"
                        Accessible.name: qsTr("Clear search")
                        onClicked: {
                            searchField.clear();
                            searchField.forceActiveFocus();
                        }
                        contentItem: Label {
                            text: clearSearch.text
                            color: page.theme.textMuted
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: Style.RoTokens.radiusXs
                            color: clearSearch.hovered ? page.theme.hover : "transparent"
                        }
                    }
                }

                Components.ThemedComboBox {
                    id: filterBox
                    objectName: "servicesFilterBox"
                    readonly property string current: page.serviceManager?.statusFilter ?? "all"
                    // By itself the box is as wide as the filter it shows, too narrow for the others.
                    readonly property int fullWidth: Math.ceil(leftPadding + rightPadding + model.reduce(
                        (widest, filter) => Math.max(widest, filterMetrics.advanceWidth(filter.label)), 0))
                    Layout.preferredWidth: Math.max(implicitWidth, fullWidth)
                    FontMetrics { id: filterMetrics; font: filterBox.font }
                    function follow() { currentIndex = Math.max(0, model.findIndex(filter => filter.code === current)); }
                    theme: page.theme
                    uiScale: page.uiScale
                    textRole: "label"
                    Accessible.name: qsTr("Which services are shown")
                    model: [
                        {code: "all", label: qsTr("All")},
                        {code: "active", label: qsTr("Running", "several services")},
                        {code: "failed", label: qsTr("Stopped with an error", "several services")},
                        {code: "finished", label: qsTr("Finished their work", "several services")},
                        {code: "inactive", label: qsTr("Off", "several services")},
                        {code: "enabled", label: page.ownSession ? qsTr("Start when you sign in", "several services")
                                                                 : qsTr("Start with the computer", "several services")},
                        {code: "disabled", label: qsTr("Do not start by themselves", "several services")},
                        {code: "static", label: qsTr("Start when they are needed", "several services")},
                        {code: "masked", label: qsTr("Blocked", "several services")},
                        {code: "unloaded", label: qsTr("Not used at all", "several services")}
                    ]
                    onModelChanged: follow()
                    onCurrentChanged: follow()
                    Component.onCompleted: follow()
                    onActivated: index => page.serviceManager.setStatusFilter(model[index].code)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: Math.round(200 * page.uiScale)
                spacing: page.theme.tokens.spaceMd

                Components.ServiceList {
                    id: serviceList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    theme: page.theme
                    uiScale: page.uiScale
                    model: page.serviceManager?.servicesModel ?? null
                    rowOf: serviceId => page.serviceManager?.rowOf?.(serviceId) ?? -1
                    counts: page.serviceManager?.sectionCounts ?? ({})
                    selectedId: page.selectedId
                    emptyText: page.providerState !== "ready" ? ""
                        : searchField.text ? qsTr("No service matches “%1”.").arg(searchField.text)
                        : filterBox.current === "failed" ? qsTr("No service stopped with an error.")
                        : qsTr("There is no such service.")
                    onServiceSelected: serviceId => page.serviceManager.selectService(serviceId)
                    onKeyboardUsedChanged: if (keyboardUsed) page.showList()
                    onCloseRequested: page.closeDetails()
                    onShowAllRequested: page.showAll()
                }

                Rectangle {
                    objectName: "serviceDetailsPanel"
                    Layout.preferredWidth: Math.round(Math.min(372 * page.uiScale, page.width * 0.45))
                    Layout.fillHeight: true
                    visible: page.selectedId.length > 0
                    radius: page.theme.tokens.radiusMd
                    color: page.theme.card
                    border.width: 1
                    border.color: page.theme.border
                    Keys.onEscapePressed: page.closeDetails()

                    Flickable {
                        id: detailsScroll
                        readonly property int margin: Math.round(page.theme.tokens.spaceLg * page.uiScale)
                        anchors.fill: parent
                        anchors.margins: 1
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        contentWidth: width
                        contentHeight: serviceDetails.implicitHeight + 2 * margin
                        ScrollBar.vertical: Components.ThemedScrollBar { theme: page.theme }

                        Components.ServiceDetails {
                            id: serviceDetails
                            x: detailsScroll.margin
                            y: detailsScroll.margin
                            width: detailsScroll.width - 2 * detailsScroll.margin
                            theme: page.theme
                            uiScale: page.uiScale
                            showAdvancedInfo: page.showAdvancedInfo
                            service: page.serviceManager?.detail ?? null
                            action: page.serviceManager?.selectedAction ?? ({})
                            manageable: page.serviceManager?.canManageService?.(page.selectedId) ?? false
                            onActionRequested: (action, again) => page.request(service, action, again)
                            onOpenLogsRequested: page.openLogsRequested(page.selectedId)
                            onCloseRequested: page.closeDetails()
                        }
                    }
                }
            }
        }
    }
}
