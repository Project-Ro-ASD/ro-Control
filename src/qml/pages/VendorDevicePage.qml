pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style/StatusText.js" as Status
import "../components" as Components

// What only this maker's computers offer: one card per setting.
Item {
    id: page
    required property var theme
    property string currentView: "device"
    property bool showAdvancedInfo: true
    property real uiScale: 1.0
    property bool active: false
    property var oemCenter: null
    property var deviceManagement: null
    property string activePowerProfile: deviceManagement?.power?.activeProfile ?? ""
    property string previousPowerProfile: ""
    signal openCoolingRequested()
    signal openPowerServiceRequested()

    readonly property var identity: page.oemCenter?.identity ?? ({})
    readonly property var provider: page.oemCenter?.activeProvider ?? ({})
    readonly property var capabilities: Array.from(page.oemCenter?.capabilities ?? [])
    readonly property var tools: Array.from(page.oemCenter?.tools ?? [])
    readonly property var packageRecommendations: Array.from(page.oemCenter?.packageRecommendations ?? [])
    readonly property var roStoreBoundary: page.oemCenter?.roStoreBoundary ?? ({})
    readonly property var batteryManagement: page.oemCenter?.batteryManagement ?? ({})
    readonly property var keyboardBacklight: page.oemCenter?.keyboardBacklight ?? ({})
    readonly property var cooling: page.oemCenter?.cooling ?? ({})
    readonly property var graphics: page.oemCenter?.graphics ?? ({})
    readonly property var lastActionResult: page.oemCenter?.lastActionResult ?? ({})
    readonly property bool actionBusy: page.oemCenter?.actionBusy === true
    readonly property string vendorName: page.identity.canonicalVendorName || page.provider.vendorName || ""
    // Some makers write the model twice: "GA403UV_GA403UV".
    readonly property string modelName: String(page.identity.productModel || "").replace(/\b(\w+)_\1\b/, "$1")
    // Programs of this maker only; another maker's are of no use here.
    readonly property var vendorTools: page.tools.filter(tool => tool.hardwareCompatible === true && tool.vendorId !== "generic")
    readonly property var graphicsTool: page.vendorTools.find(tool => tool.id === page.graphics.recommendedToolId && tool.installStatus === "installed") ?? null
    readonly property bool isAsus: page.oemCenter?.vendorId === "asus"
    readonly property bool batteryLimitChangeable: page.batteryManagement.canControlChargeLimit === true
    readonly property bool keyboardLightChangeable: page.keyboardBacklight.canControl === true
    // "Off" is the first level.
    readonly property int keyboardLevelCount: page.keyboardBacklight.maxLevel > 0 ? Math.min(page.keyboardBacklight.maxLevel, 6) + 1 : 0

    // Keys, the desktop and the maker's own program change these settings too.
    onActiveChanged: page.refresh()
    Component.onCompleted: page.refresh()
    onActivePowerProfileChanged: {
        if (page.previousPowerProfile)
            fansFollowMode.restart();
        page.previousPowerProfile = page.activePowerProfile;
    }

    // The fans take on a new mode a moment later.
    Timer {
        id: fansFollowMode
        interval: 1000
        onTriggered: page.refresh()
    }

    function refresh() {
        if (!page.active)
            return;
        page.oemCenter?.refreshAsync(false);
        page.deviceManagement?.refreshPower();
    }

    function canLaunchTool(tool) {
        return !page.actionBusy && tool?.canLaunch === true;
    }

    function levelName(level) {
        if (level === 0)
            return qsTr("Off");
        return page.keyboardBacklight.maxLevel === 3 ? [qsTr("Low"), qsTr("Medium"), qsTr("High")][level - 1] : String(level);
    }

    function toolPurpose(id) {
        switch (id) {
        case "asusctl": return qsTr("The service that applies the ASUS settings.");
        case "rog-control-center": return qsTr("A separate program for fan curves, keyboard colors and the graphics card.");
        case "supergfxctl": return qsTr("Switches between graphics cards. It is no longer developed and not needed.");
        case "lenovolegionlinux": return qsTr("Fan curves and power settings for Legion computers.");
        case "mcontrolcenter": return qsTr("Fan and charging settings for MSI computers.");
        case "tlp": return qsTr("Makes the battery last longer in the background.");
        case "fwupd-hp": case "fwupd-acer": return qsTr("Brings firmware updates from the maker.");
        case "framework-tool": case "fw-ectool": case "smbios-utils": return qsTr("Reads and changes settings in the terminal.");
        default: return "";
        }
    }

    // Each maker's driver has its own words for what the fans do.
    function fanSentence(behavior) {
        if (/^silent/i.test(behavior))
            return qsTr("The fans run quietly");
        if (/^(performance|full|disengaged)/i.test(behavior))
            return qsTr("The fans cool as much as they can");
        return /^(balanced|auto)/i.test(behavior) ? qsTr("The fans run balanced") : qsTr("The fans follow a fixed setting");
    }

    function toolName(tool) {
        return String(tool.displayName || tool.id).replace(/ \(.*\)$/, "");
    }

    function chargeLimitObstacle() {
        const asusctl = page.isAsus && page.vendorTools.find(tool => tool.id === "asusctl" && tool.installStatus === "installed");
        if (!asusctl)
            return qsTr("You can change it in the system settings, under Power Management.");
        return ["inactive", "not_found"].includes(asusctl.serviceStatus)
            ? qsTr("It cannot be changed now because the ASUS service (asusd) is not running.")
            : qsTr("It cannot be changed at the moment.");
    }

    function resultText(result) {
        // What worked is visible in its card.
        if (!result.actionId || result.success)
            return "";
        switch (result.actionId) {
        case "set_battery_charge_limit": return qsTr("The charge limit could not be changed. Try again.");
        case "set_keyboard_backlight": return qsTr("The keyboard light could not be changed. Try again.");
        case "launch_vendor_tool": return qsTr("The program could not be opened.");
        case "open_ro_store": return qsTr("Ro-Store could not be opened.");
        default: return qsTr("That did not work. Try again.");
        }
    }

    function statusLabel(status) {
        switch (status) {
        case "supported": case "ready": case "native_control": return qsTr("Can be changed here");
        case "read_only": return qsTr("Shown only");
        case "tool_handoff": return qsTr("In a separate program");
        case "unsupported": case "unavailable": case "missing_driver": case "incompatible_hardware": return qsTr("Not on this computer");
        default: return qsTr("Unknown");
        }
    }

    function capabilityName(id) {
        switch (id) {
        case "platform_performance_profile": return qsTr("Power mode");
        case "battery_charge_limit": return qsTr("Battery charge limit");
        case "battery_protection": return qsTr("Battery protection mode");
        case "fan_profile": return qsTr("Fan behavior");
        case "hardware_temperature_sensors": return qsTr("Temperature sensors");
        case "keyboard_backlight": return qsTr("Keyboard light");
        case "rgb_lighting": return qsTr("Colored lighting");
        case "graphics_mode": return qsTr("Graphics cards");
        case "mux_render_offload": return qsTr("Screen connection (MUX)");
        case "vendor_power_management": return qsTr("Driver of the maker");
        default: return id;
        }
    }

    component SmallButton: Components.ActionButton {
        theme: page.theme
        uiScale: page.uiScale
        compact: true
    }

    component SettingCard: Components.StatusCard {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.alignment: Qt.AlignTop
        theme: page.theme
        uiScale: page.uiScale
    }

    ScrollView {
        id: pageScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: pageScroll.availableWidth
            spacing: page.theme.tokens.spaceMd

            RowLayout {
                Layout.fillWidth: true
                spacing: page.theme.tokens.spaceMd

                Components.PageHeader {
                    objectName: "vendorPageTitle"
                    Layout.fillWidth: true
                    theme: page.theme
                    uiScale: page.uiScale
                    // Some models already carry the maker's name.
                    title: page.modelName.toLowerCase().startsWith(page.vendorName.toLowerCase()) ? page.modelName
                         : [page.vendorName, page.modelName].filter(Boolean).join(" ")
                }

                SmallButton {
                    objectName: "vendorRefreshButton"
                    text: page.oemCenter?.busy ? qsTr("Checking…") : qsTr("Check again")
                    enabled: !!page.oemCenter && !page.oemCenter.busy && !page.actionBusy
                    onClicked: page.oemCenter.refreshAsync(true)
                }
            }

            Components.ViewSelector {
                Layout.fillWidth: true
                theme: page.theme
                uiScale: page.uiScale
                currentView: page.currentView
                views: [{id: "device", label: qsTr("Settings")}, {id: "capabilities", label: qsTr("Programs and technical information")}]
                onActivated: id => { page.currentView = id; pageScroll.contentItem.contentY = 0; }
            }

            Components.StatusBanner {
                objectName: "vendorActionFeedbackBanner"
                Layout.fillWidth: true
                theme: page.theme
                tone: "warning"
                text: page.actionBusy ? "" : page.resultText(page.lastActionResult)
            }

            // ─── Settings ───────────────────────────────────────────────────
            Components.PowerModeCard {
                Layout.fillWidth: true
                visible: page.currentView === "device"
                theme: page.theme
                uiScale: page.uiScale
                deviceManagement: page.deviceManagement
                activeProfile: page.activePowerProfile
                onOpenServiceRequested: page.openPowerServiceRequested()
            }

            GridLayout {
                Layout.fillWidth: true
                visible: page.currentView === "device"
                // Narrower cards would break the longest words of the choices.
                columns: width >= 900 * page.uiScale ? 2 : 1
                columnSpacing: page.theme.tokens.spaceMd
                rowSpacing: page.theme.tokens.spaceMd
                uniformCellWidths: true

                SettingCard {
                    objectName: "vendorBatteryCard"
                    readonly property int limit: page.batteryManagement.chargeEndThreshold ?? -1
                    // Some Lenovo computers only know "stop early" and "charge completely".
                    readonly property string mode: page.batteryManagement.protectionMode ?? ""
                    readonly property bool offered: limit >= 0 || mode.startsWith("Conservation Mode")
                    readonly property bool complete: limit >= 0 ? limit === 100 : mode === "Conservation Mode Off"
                    visible: page.batteryManagement.batteryPresent === true
                    subject: qsTr("Battery charge limit")
                    reading: limit >= 0 ? Status.percent(limit, 0) : ""
                    tone: offered ? "success" : "neutral"
                    headline: !offered ? qsTr("This computer has no charge limit")
                            : complete ? qsTr("The battery is charged completely")
                            : limit >= 0 ? qsTr("Charging stops at %1").arg(Status.percent(limit, 0)) : qsTr("Charging stops early")
                    explanation: offered ? qsTr("A lower limit makes the battery age more slowly.") : ""
                    note: !offered || page.batteryLimitChangeable ? "" : page.chargeLimitObstacle()

                    GridLayout {
                        Layout.fillWidth: true
                        visible: page.batteryManagement.chargeEndThreshold >= 0
                        columns: 3
                        columnSpacing: page.theme.tokens.spaceSm
                        uniformCellWidths: true

                        Repeater {
                            model: [{value: 60, use: qsTr("Always plugged in")}, {value: 80, use: qsTr("Everyday use")}, {value: 100, use: qsTr("Before a trip")}]

                            Components.ChoiceTile {
                                required property var modelData
                                objectName: "batteryLimitButton_" + modelData.value
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                theme: page.theme
                                uiScale: page.uiScale
                                text: Status.percent(modelData.value, 0)
                                description: modelData.use
                                selected: page.batteryManagement.chargeEndThreshold === modelData.value
                                enabled: page.batteryLimitChangeable && !page.actionBusy
                                onClicked: if (!selected) page.oemCenter.setBatteryChargeLimitAsync(modelData.value, true)
                            }
                        }
                    }
                }

                SettingCard {
                    objectName: "vendorKeyboardCard"
                    readonly property int level: Math.max(0, page.keyboardBacklight.currentLevel ?? 0)
                    visible: page.keyboardLevelCount > 0
                    subject: qsTr("Keyboard light")
                    reading: page.levelName(level)
                    tone: level > 0 ? "success" : "neutral"
                    headline: level > 0 ? qsTr("The keyboard is lit") : qsTr("The light is off")
                    explanation: qsTr("A brighter light uses a little more battery.")
                    note: page.keyboardLightChangeable ? "" : qsTr("It can only be changed with the keyboard's own keys.")

                    GridLayout {
                        Layout.fillWidth: true
                        columns: Math.min(width >= 480 * page.uiScale ? 4 : 2, Math.max(1, page.keyboardLevelCount))
                        columnSpacing: page.theme.tokens.spaceSm
                        rowSpacing: page.theme.tokens.spaceSm
                        uniformCellWidths: true

                        Repeater {
                            model: page.keyboardLevelCount

                            Components.ChoiceTile {
                                required property int index
                                objectName: "kbdLevelButton_" + index
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                theme: page.theme
                                uiScale: page.uiScale
                                text: page.levelName(index)
                                selected: page.keyboardBacklight.currentLevel === index
                                enabled: page.keyboardLightChangeable && !page.actionBusy
                                onClicked: if (!selected) page.oemCenter.setKeyboardBacklightLevelAsync(index, true)
                            }
                        }
                    }
                }

                SettingCard {
                    objectName: "vendorCoolingCard"
                    readonly property string behavior: String(page.cooling.currentFanProfile ?? "")
                    visible: behavior.length > 0
                    subject: qsTr("Fans")
                    tone: "info"
                    headline: page.fanSentence(behavior)
                    explanation: page.isAsus && page.deviceManagement?.power?.profiles?.length > 0 ? qsTr("They follow the power mode you choose above.") : ""
                    actionText: qsTr("Open cooling")
                    onActionTriggered: page.openCoolingRequested()
                }

                SettingCard {
                    objectName: "vendorGraphicsCard"
                    readonly property string mux: String(page.graphics.muxMode ?? "")
                    readonly property bool direct: mux.startsWith("Discrete")
                    readonly property bool off: mux.startsWith("dGPU Disabled")
                    // On most computers the two cards share the work and nothing can be chosen.
                    readonly property bool switchable: !mux.startsWith("Render offload")
                    visible: mux.length > 0
                    subject: qsTr("Graphics card")
                    tone: "info"
                    headline: direct ? qsTr("The screen uses the fast card directly")
                            : off ? qsTr("The fast card is switched off") : qsTr("The fast card only works when needed")
                    explanation: direct ? qsTr("Best speed in games, but the battery drains faster.")
                               : off ? qsTr("The battery lasts longer, but games run slower.") : qsTr("This saves battery in everyday work.")
                    note: switchable ? qsTr("Changing this needs a restart and is done in a separate program.") : ""
                    actionText: switchable && page.graphicsTool ? qsTr("Open %1").arg(page.toolName(page.graphicsTool)) : ""
                    actionEnabled: page.canLaunchTool(page.graphicsTool)
                    onActionTriggered: page.oemCenter.launchVendorTool(page.graphicsTool.id, true)
                }
            }

            // ─── Programs and technical information ─────────────────────────
            Components.SurfaceCard {
                objectName: "vendorToolsCard"
                Layout.fillWidth: true
                visible: page.currentView === "capabilities"
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Programs for %1 computers").arg(page.vendorName)

                Repeater {
                    model: page.vendorTools.length

                    RowLayout {
                        id: toolRow
                        required property int index
                        readonly property var tool: page.vendorTools[index] ?? ({})
                        readonly property bool installed: tool.installStatus === "installed"
                        readonly property var offer: page.packageRecommendations.find(row => row.toolId === tool.id) ?? null
                        Layout.fillWidth: true
                        Layout.topMargin: page.theme.tokens.spaceXs
                        spacing: page.theme.tokens.spaceMd

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                Layout.fillWidth: true
                                text: page.toolName(toolRow.tool)
                                textFormat: Text.PlainText
                                color: page.theme.text
                                font.weight: Font.DemiBold
                                wrapMode: Text.Wrap
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: text.length > 0
                                text: page.toolPurpose(toolRow.tool.id)
                                textFormat: Text.PlainText
                                color: page.theme.textMuted
                                wrapMode: Text.Wrap
                            }
                        }
                        Label {
                            text: !toolRow.installed ? qsTr("Not installed")
                                : /^\d/.test(toolRow.tool.version) ? qsTr("Installed · %1").arg(toolRow.tool.version) : qsTr("Installed")
                            color: page.theme.textMuted
                        }
                        SmallButton {
                            objectName: "launchToolButton_" + toolRow.tool.id
                            visible: toolRow.installed && !!toolRow.tool.desktopId
                            enabled: page.canLaunchTool(toolRow.tool)
                            text: qsTr("Open")
                            onClicked: page.oemCenter.launchVendorTool(toolRow.tool.id, true)
                        }
                        SmallButton {
                            objectName: "roStoreHandoffButton_" + toolRow.tool.id
                            visible: !toolRow.installed && toolRow.offer?.packageIdValid === true && toolRow.tool.id !== "supergfxctl"
                            enabled: !page.actionBusy && page.roStoreBoundary.available === true
                            text: qsTr("Find in Ro-Store")
                            onClicked: page.oemCenter.requestRoStorePackageHandoff(toolRow.offer.packageId, true, true)
                        }
                    }
                }
            }

            Components.SurfaceCard {
                objectName: "vendorCapabilitiesCard"
                Layout.fillWidth: true
                visible: page.currentView === "capabilities"
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("What this computer offers")

                Repeater {
                    model: page.capabilities

                    Components.InfoRow {
                        required property var modelData
                        readonly property string mode: ["unsupported", "unavailable", "missing_driver", "incompatible_hardware"].includes(modelData.status)
                            ? modelData.status : modelData.controlMode || modelData.status
                        Layout.fillWidth: true
                        theme: page.theme
                        label: page.capabilityName(modelData.id)
                        value: page.statusLabel(mode)
                    }
                }
            }

            Components.SurfaceCard {
                objectName: "vendorTechnicalCard"
                Layout.fillWidth: true
                visible: page.currentView === "capabilities" && page.showAdvancedInfo
                theme: page.theme
                uiScale: page.uiScale
                title: qsTr("Technical information")

                Repeater {
                    model: [
                        {label: qsTr("Model"), value: page.identity.productModel},
                        {label: qsTr("Mainboard"), value: [page.identity.boardVendorNormalized, page.identity.boardName].filter(Boolean).join(" ")},
                        {label: qsTr("BIOS/UEFI"), value: [page.identity.biosVersion, page.identity.biosDate].filter(Boolean).join(" · ")},
                        {label: qsTr("Kernel driver"), value: page.provider.activeKernelDriver},
                        {label: qsTr("Recognized through"), value: page.identity.detectionSource}
                    ].filter(row => !!row.value)

                    Components.InfoRow {
                        required property var modelData
                        Layout.fillWidth: true
                        theme: page.theme
                        label: modelData.label
                        value: modelData.value
                    }
                }
            }
        }
    }
}
