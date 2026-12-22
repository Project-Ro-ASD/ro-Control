pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import "../style/StatusText.js" as Status

// Chooses between saving power and speed. Only a read-back from the system
// service changes which mode is shown as active.
StatusCard {
    id: card
    property var deviceManagement: null
    property string activeProfile: ""
    signal openServiceRequested()

    readonly property var snapshot: deviceManagement?.power ?? ({})
    readonly property var profiles: Array.from(snapshot.profiles ?? [])
    readonly property bool checked: snapshot.sampledAtUtcMs !== undefined
    readonly property string result: snapshot.operation?.result ?? ""
    // The mode the user asked for, until the service has answered. The choice
    // waits here when the current values are just being read.
    property string requested: ""
    property bool sent: false

    onSnapshotChanged: Qt.callLater(advanceRequest)

    function choose(profile) {
        requested = profile;
        advanceRequest();
    }

    function advanceRequest() {
        if (requested.length === 0 || snapshot.busy)
            return;
        sent = !sent;
        if (sent)
            deviceManagement.setPowerProfile(requested);
        else
            requested = "";
    }

    function sentence(profile) {
        switch (profile) {
        case "power-saver": return qsTr("Power saving is on");
        case "balanced": return qsTr("Balanced mode is on");
        case "performance": return qsTr("Performance mode is on");
        default: return profile;
        }
    }

    function meaning(profile) {
        switch (profile) {
        case "power-saver": return qsTr("Quieter and cooler, the battery lasts longer");
        case "balanced": return qsTr("Suits everyday work");
        case "performance": return qsTr("For games and heavy work, warmer and louder");
        default: return "";
        }
    }

    function limitation(reason) {
        switch (reason) {
        case "lap-detected": return qsTr("Performance is reduced because the computer is on a lap.");
        case "high-operating-temperature": return qsTr("Performance is reduced because the computer is hot.");
        default: return reason ? qsTr("Performance is reduced at the moment.") : "";
        }
    }

    subject: qsTr("Power mode")
    tone: profiles.length === 0 ? "neutral" : snapshot.degraded ? "warning" : "success"
    headline: profiles.length > 0 ? sentence(activeProfile)
            : checked ? qsTr("The mode cannot be changed") : qsTr("Checking…")
    explanation: profiles.length > 0 ? limitation(snapshot.degraded)
               : checked ? qsTr("The system service that switches modes is not running.") : ""
    actionText: profiles.length === 0 && checked ? qsTr("Show the service") : ""
    onActionTriggered: openServiceRequested()

    GridLayout {
        Layout.fillWidth: true
        visible: card.profiles.length > 0
        columns: width >= 520 * card.uiScale ? Math.max(1, card.profiles.length) : 1
        columnSpacing: card.theme.tokens.spaceSm
        rowSpacing: card.theme.tokens.spaceSm
        uniformCellWidths: true

        Repeater {
            model: card.profiles.length

            ChoiceTile {
                required property int index
                readonly property string profile: card.profiles[index] ?? ""
                objectName: "profileOption-" + profile
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: card.theme
                uiScale: card.uiScale
                text: Status.profile(profile)
                description: card.meaning(profile)
                selected: profile === card.activeProfile
                enabled: card.requested.length === 0
                onClicked: if (!selected) card.choose(profile)
            }
        }
    }

    StatusBanner {
        objectName: "profileRollbackStatus"
        Layout.fillWidth: true
        theme: card.theme
        tone: "warning"
        text: card.result === "denied" ? qsTr("Permission was not given, the mode stays as it was.")
            : card.result === "unconfirmed" ? qsTr("The mode was requested, but the system did not confirm it.")
            : card.snapshot.error ? qsTr("The mode could not be changed. Try again.") : ""
    }
}
