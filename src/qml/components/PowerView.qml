pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style/StatusText.js" as Status

// The Power page: how fast, how long and where the power goes.
ColumnLayout {
    id: view
    required property var theme
    property real uiScale: 1
    property bool active: visible
    property bool showAdvancedInfo: true
    property var deviceManagement: null
    property string activeProfile: ""
    property var oemCenter: null
    property var cpuMonitor: null
    property var gpuMonitor: null
    property var gameModeStatus: null
    signal openVendorRequested()
    signal openServiceRequested()

    readonly property var snapshot: deviceManagement?.power ?? ({})
    readonly property var batteries: active ? Array.from(snapshot.batteries ?? []) : []
    readonly property var sensors: active ? Array.from(snapshot.sensors ?? []) : []
    readonly property bool pluggedIn: Array.from(snapshot.externalPowerSources ?? []).some(source => source.online)
    readonly property int chargeLimit: oemCenter?.batteryManagement?.chargeEndThreshold ?? -1

    spacing: Math.round(theme.tokens.spaceLg * uiScale)

    // Charge and mode change without the user doing anything here.
    Timer {
        interval: 30000
        repeat: true
        running: view.active && !!view.deviceManagement && !view.snapshot.busy
        onTriggered: view.deviceManagement.refreshPower()
    }

    function duration(seconds) {
        const hours = Math.floor(seconds / 3600);
        const minutes = Math.floor(seconds % 3600 / 60);
        return hours > 0 ? qsTr("%1 h %2 min").arg(hours).arg(minutes) : qsTr("%1 min").arg(minutes);
    }

    function batterySentence(battery) {
        const time = Number.isFinite(battery.remainingSeconds) && battery.remainingSeconds >= 60
            ? duration(battery.remainingSeconds) : "";
        switch (battery.status) {
        case "Charging": return time ? qsTr("Charging, full in about %1").arg(time) : qsTr("Charging");
        case "Discharging": return time ? qsTr("Running on battery, about %1 left").arg(time) : qsTr("Running on battery");
        case "Full": return view.pluggedIn ? qsTr("Full and plugged in") : qsTr("Full");
        case "Not charging": return view.pluggedIn ? qsTr("Plugged in, charging is paused") : qsTr("Not charging");
        default: return view.pluggedIn ? qsTr("Plugged in") : qsTr("The battery does not report its state");
        }
    }

    function batteryHealth(battery) {
        if (!Number.isFinite(battery.healthPercent))
            return "";
        const design = battery.designMicrowattHours / 1000000;
        return Number.isFinite(battery.energyFullWh) && Number.isFinite(design)
            ? qsTr("The battery holds %1 of its original charge: %2 Wh instead of %3 Wh.")
                .arg(Status.percent(battery.healthPercent, 0)).arg(Status.number(battery.energyFullWh, 0)).arg(Status.number(design, 0))
            : qsTr("The battery holds %1 of its original charge.").arg(Status.percent(battery.healthPercent, 0));
    }

    // Only what the battery really reports.
    function batteryDetails(battery) {
        const rows = [];
        const add = (label, value) => { if (value) rows.push({label, value}); };
        add(qsTr("Model"), [battery.model, battery.name].filter(Boolean).join(" · "));
        add(qsTr("Charge now"), Number.isFinite(battery.energyNowWh) ? Status.measurement(battery.energyNowWh, "Wh", 1) : "");
        add(qsTr("Holds when full"), Number.isFinite(battery.energyFullWh) ? Status.measurement(battery.energyFullWh, "Wh", 1) : "");
        add(qsTr("Held when new"), Number.isFinite(battery.designMicrowattHours)
            ? Status.measurement(battery.designMicrowattHours / 1000000, "Wh", 1) : "");
        add(qsTr("Charge cycles"), battery.cycles > 0 ? Status.number(battery.cycles, 0) : "");
        add(battery.status === "Charging" ? qsTr("Charging with") : qsTr("Power drawn from the battery"),
            battery.microwatts > 0 ? Status.measurement(battery.microwatts / 1000000, "W", 1) : "");
        return rows;
    }

    PowerModeCard {
        Layout.fillWidth: true
        theme: view.theme
        uiScale: view.uiScale
        deviceManagement: view.deviceManagement
        activeProfile: view.activeProfile
        onOpenServiceRequested: view.openServiceRequested()
    }

    Repeater {
        // Counted, so that opened details stay open when the values change.
        model: view.batteries.length

        StatusCard {
            id: battery
            required property int index
            readonly property var values: view.batteries[index] ?? ({})
            readonly property real percent: Number(values.percent)
            objectName: "batteryMonitoring"
            Layout.fillWidth: true
            theme: view.theme
            uiScale: view.uiScale
            subject: qsTr("Battery")
            reading: Number.isFinite(percent) ? Status.percent(percent, 0) : ""
            tone: values.status === "Discharging" && percent <= 15 ? "warning" : "success"
            headline: view.batterySentence(values)
            explanation: view.batteryHealth(values)
            note: view.chargeLimit <= 0 || view.chargeLimit >= 100 ? ""
                : (percent > view.chargeLimit + 1 ? qsTr("From the next charge on, charging stops at %1 so that the battery ages more slowly.")
                                                  : qsTr("Charging stops at %1 so that the battery ages more slowly."))
                    .arg(Status.percent(view.chargeLimit, 0))
            actionText: view.oemCenter?.showVendorTab && view.chargeLimit > 0 ? qsTr("Change the charge limit") : ""
            onActionTriggered: view.openVendorRequested()
            details: view.batteryDetails(values)

            ThemedProgressBar {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.round(6 * view.uiScale)
                theme: view.theme
                tint: battery.tone === "warning" ? view.theme.warning : view.theme.success
                visible: Number.isFinite(battery.percent)
                value: Number.isFinite(battery.percent) ? battery.percent : 0
                Accessible.name: qsTr("Charge")
            }
        }
    }

    StatusCard {
        id: consumption
        readonly property var hardware: view.active ? view.cpuMonitor?.metrics?.hardware : null
        readonly property var gpu: view.active ? view.gpuMonitor?.metrics : null
        readonly property real cpuWatts: {
            const domains = Array.from(hardware?.energyDomains ?? []).filter(row => /^package[-_ ]?\d*$/.test(row.name));
            return hardware?.meta?.valid && domains.length > 0 && domains.every(row => Number.isFinite(row.powerW))
                ? domains.reduce((total, row) => total + row.powerW, 0) : NaN;
        }
        readonly property real gpuWatts: gpu?.meta?.valid && Number.isFinite(gpu.powerDrawW) ? gpu.powerDrawW : NaN
        readonly property bool known: Number.isFinite(cpuWatts) || Number.isFinite(gpuWatts)
        readonly property string cpuText: Status.measurement(cpuWatts, "W", 1)
        readonly property string gpuText: Status.measurement(gpuWatts, "W", 1)

        Layout.fillWidth: true
        theme: view.theme
        uiScale: view.uiScale
        subject: qsTr("Power use right now")
        tone: known ? "info" : "neutral"
        headline: Number.isFinite(cpuWatts) && Number.isFinite(gpuWatts)
                    ? qsTr("The processor draws %1, the graphics card %2").arg(cpuText).arg(gpuText)
                : Number.isFinite(cpuWatts) ? qsTr("The processor draws %1").arg(cpuText)
                : Number.isFinite(gpuWatts) ? qsTr("The graphics card draws %1").arg(gpuText)
                : gpu?.meta?.valid ? qsTr("This computer does not report its power use")
                : qsTr("The power use cannot be read at the moment")
        explanation: Number.isFinite(cpuWatts) || !known ? ""
                   : qsTr("The power use of the processor is not shown: Linux only lets the administrator read it.")
    }

    StatusCard {
        readonly property string code: view.gameModeStatus?.state ?? "unknown"
        Layout.fillWidth: true
        visible: ["available", "external", "registered", "unreachable", "denied", "incompatible", "error"].includes(code)
        theme: view.theme
        uiScale: view.uiScale
        subject: qsTr("Game mode")
        tone: ["external", "registered"].includes(code) ? "success" : code === "available" ? "neutral" : "warning"
        headline: ["external", "registered"].includes(code) ? qsTr("On, a game is using it")
                : code === "available" ? qsTr("Ready") : qsTr("It does not respond")
        explanation: ["external", "registered"].includes(code) ? qsTr("The computer gives the game more of its speed until you close it.")
                   : code === "available" ? qsTr("Games that support GameMode switch it on when they start.")
                   : qsTr("Games still run, but without the extra speed.")
        actionText: code === "available" || code === "external" || code === "registered" ? "" : qsTr("Check again")
        onActionTriggered: view.gameModeStatus?.refresh()
    }

    SurfaceCard {
        id: technical
        Layout.fillWidth: true
        visible: view.showAdvancedInfo
        theme: view.theme
        uiScale: view.uiScale
        title: qsTr("Technical information")

        InfoRow {
            Layout.fillWidth: true
            theme: view.theme
            label: qsTr("Power mode service")
            value: view.snapshot.providerId || qsTr("Not running")
        }

        InfoRow {
            Layout.fillWidth: true
            theme: view.theme
            label: qsTr("Power source")
            value: view.pluggedIn ? qsTr("Mains") : view.batteries.length > 0 ? qsTr("Battery") : qsTr("Unknown")
        }

        DisclosureButton {
            id: sensorsButton
            visible: view.sensors.length > 0
            Layout.leftMargin: -leftPadding
            theme: view.theme
            uiScale: view.uiScale
            caption: qsTr("Temperature sensors (%1)").arg(view.sensors.length)
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: sensorsButton.checked
            spacing: view.theme.tokens.spaceXs

            Repeater {
                model: view.sensors

                InfoRow {
                    required property var modelData
                    Layout.fillWidth: true
                    theme: view.theme
                    label: [modelData.chip, modelData.label].filter(Boolean).join(" · ")
                    value: Status.measurement(Number(modelData.celsius), "°C", 1)
                }
            }
        }
    }
}
