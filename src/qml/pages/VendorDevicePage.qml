pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../style" as Style

Item {
    id: page
    required property var theme
    property bool darkMode: false
    property bool showAdvancedInfo: true
    property real uiScale: 1.0
    property bool active: false
    property var oemCenter: null
    property var deviceManagement: null
    property var systemInfo: null

    readonly property var identity: (page.oemCenter && page.oemCenter.identity) ? page.oemCenter.identity : ({})
    readonly property var provider: (page.oemCenter && page.oemCenter.activeProvider) ? page.oemCenter.activeProvider : ({})
    readonly property var capabilities: (page.oemCenter && page.oemCenter.capabilities) ? page.oemCenter.capabilities : []
    readonly property var tools: (page.oemCenter && page.oemCenter.tools) ? page.oemCenter.tools : []
    readonly property var packageRecommendations: (page.oemCenter && page.oemCenter.packageRecommendations) ? page.oemCenter.packageRecommendations : []
    readonly property var roStoreBoundary: (page.oemCenter && page.oemCenter.roStoreBoundary) ? page.oemCenter.roStoreBoundary : ({})
    readonly property var performanceProfile: (page.oemCenter && page.oemCenter.performanceProfile) ? page.oemCenter.performanceProfile : ({})
    readonly property var batteryManagement: (page.oemCenter && page.oemCenter.batteryManagement) ? page.oemCenter.batteryManagement : ({})

    function statusLabel(status) {
        if (status === "supported" || status === "ready" || status === "compatible" || status === "installed" || status === "active")
            return qsTr("Supported");
        if (status === "read_only")
            return qsTr("Read-Only");
        if (status === "limited" || status === "degraded")
            return qsTr("Limited");
        if (status === "unavailable" || status === "missing_driver" || status === "not_installed" || status === "inactive")
            return qsTr("Unavailable");
        if (status === "unsupported" || status === "incompatible_hardware")
            return qsTr("Unsupported");
        return qsTr("Unknown");
    }

    function statusColor(status) {
        if (status === "supported" || status === "ready" || status === "compatible" || status === "active")
            return page.theme.success;
        if (status === "read_only" || status === "limited" || status === "degraded")
            return page.theme.accentA;
        if (status === "unavailable" || status === "missing_driver" || status === "incompatible_hardware")
            return page.theme.warning;
        return page.theme.textMuted;
    }

    function canControlPerformanceProfile() {
        return page.performanceProfile
               && page.performanceProfile.canControl === true
               && page.deviceManagement !== null
               && page.deviceManagement !== undefined;
    }

    function displayValue(value, fallbackText) {
        if (value === undefined || value === null)
            return fallbackText;
        const text = String(value).trim();
        return text.length > 0 ? text : fallbackText;
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

            // 1. Header & Identity Card
            Rectangle {
                objectName: "vendorHeaderCard"
                Layout.fillWidth: true
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                implicitHeight: headerCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                ColumnLayout {
                    id: headerCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                objectName: "vendorPageTitle"
                                text: page.displayValue(page.provider.displayName, qsTr("Vendor Device Center"))
                                color: page.theme.text
                                font.pixelSize: Math.round(18 * page.uiScale)
                                font.weight: Font.DemiBold
                            }

                            Label {
                                objectName: "vendorModelSubtitle"
                                text: page.displayValue(page.identity.canonicalVendorName, qsTr("Generic Linux"))
                                      + " • " + page.displayValue(page.identity.productModel, qsTr("Unknown Model"))
                                      + " (" + page.displayValue(page.identity.deviceClass, qsTr("unknown")) + ")"
                                color: page.theme.textMuted
                                font.pixelSize: Math.round(12 * page.uiScale)
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }

                        Rectangle {
                            radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                            color: page.theme.card
                            border.width: 1
                            border.color: page.statusColor(page.provider.status)
                            implicitHeight: Math.round(28 * page.uiScale)
                            implicitWidth: providerStatusBadge.implicitWidth + Math.round(18 * page.uiScale)

                            Label {
                                id: providerStatusBadge
                                objectName: "providerStatusBadge"
                                anchors.centerIn: parent
                                text: page.statusLabel(page.provider.status)
                                color: page.statusColor(page.provider.status)
                                font.pixelSize: Math.round(11 * page.uiScale)
                                font.weight: Font.DemiBold
                            }
                        }

                        Button {
                            objectName: "vendorRefreshButton"
                            text: (page.oemCenter && page.oemCenter.busy) ? qsTr("Refreshing…") : qsTr("Refresh")
                            enabled: page.oemCenter !== null && !page.oemCenter.busy
                            Accessible.name: qsTr("Refresh vendor hardware detection")
                            onClicked: if (page.oemCenter) page.oemCenter.refreshAsync(true)
                        }
                    }

                    Label {
                        objectName: "providerStatusSummary"
                        text: page.displayValue(page.provider.statusSummary, qsTr("Read-only OEM hardware detection active."))
                        color: page.theme.textSoft
                        font.pixelSize: Math.round(12 * page.uiScale)
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        rowSpacing: Math.round(Style.RoTokens.spaceXs * page.uiScale)

                        Label {
                            text: qsTr("System Vendor: %1").arg(page.displayValue(page.identity.sysVendorNormalized, qsTr("Unknown")))
                            color: page.theme.text
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                        }
                        Label {
                            text: qsTr("Product Family: %1").arg(page.displayValue(page.identity.productFamily, qsTr("Unknown")))
                            color: page.theme.text
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                        }
                        Label {
                            text: qsTr("Motherboard: %1 %2").arg(page.displayValue(page.identity.boardVendorNormalized, qsTr("Unknown"))).arg(page.displayValue(page.identity.boardName, ""))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                        }
                        Label {
                            text: qsTr("BIOS/UEFI: %1 %2").arg(page.displayValue(page.identity.biosVendor, qsTr("Unknown"))).arg(page.displayValue(page.identity.biosVersion, ""))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                        }
                        Label {
                            text: qsTr("Kernel Driver: %1").arg(page.displayValue(page.provider.activeKernelDriver, qsTr("None loaded")))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                        }
                        Label {
                            text: qsTr("Detection: %1 (%2)").arg(page.displayValue(page.identity.detectionSource, qsTr("unknown"))).arg(page.displayValue(page.identity.detectionConfidence, qsTr("unverified")))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            // 2. Performance Profile & Battery Management Row
            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(Style.RoTokens.spaceMd * page.uiScale)

                Rectangle {
                    objectName: "vendorPerformanceCard"
                    Layout.fillWidth: true
                    radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                    color: page.theme.cardStrong
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: perfCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                    ColumnLayout {
                        id: perfCol
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            text: qsTr("Performance Profile")
                            color: page.theme.text
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Label {
                            objectName: "vendorCurrentProfileLabel"
                            text: qsTr("Current: %1 (%2)")
                                  .arg(page.displayValue(page.performanceProfile.currentProfile, qsTr("Unavailable")))
                                  .arg(page.statusLabel(page.performanceProfile.status))
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Math.round(Style.RoTokens.spaceXs * page.uiScale)
                            visible: page.performanceProfile.availableProfiles && page.performanceProfile.availableProfiles.length > 0

                            Repeater {
                                model: page.performanceProfile.availableProfiles ? page.performanceProfile.availableProfiles : []
                                delegate: Button {
                                    required property string modelData
                                    text: modelData
                                    enabled: page.canControlPerformanceProfile()
                                    Accessible.name: qsTr("Set performance profile %1").arg(modelData)
                                    onClicked: {
                                        if (page.canControlPerformanceProfile()) {
                                            page.deviceManagement.setPowerProfile(modelData);
                                        }
                                    }
                                }
                            }
                        }

                        Label {
                            text: page.displayValue(page.performanceProfile.reason, "")
                            visible: text.length > 0
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(11 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                Rectangle {
                    objectName: "vendorBatteryCard"
                    Layout.fillWidth: true
                    radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                    color: page.theme.cardStrong
                    border.width: 1
                    border.color: page.theme.border
                    implicitHeight: batCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                    ColumnLayout {
                        id: batCol
                        anchors.fill: parent
                        anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                        Label {
                            text: qsTr("Battery Management")
                            color: page.theme.text
                            font.pixelSize: Math.round(14 * page.uiScale)
                            font.weight: Font.DemiBold
                        }

                        Label {
                            objectName: "vendorBatteryChargeLimitLabel"
                            text: page.batteryManagement.chargeEndThreshold >= 0
                                  ? qsTr("Charge Limit: %1% (%2)").arg(page.batteryManagement.chargeEndThreshold).arg(page.statusLabel(page.batteryManagement.chargeLimitStatus))
                                  : qsTr("Charge Limit: %1").arg(page.statusLabel(page.batteryManagement.chargeLimitStatus))
                            color: page.theme.textSoft
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Label {
                            text: page.batteryManagement.protectionMode && page.batteryManagement.protectionMode.length > 0
                                  ? qsTr("Protection: %1").arg(page.batteryManagement.protectionMode)
                                  : qsTr("Protection: %1").arg(page.statusLabel(page.batteryManagement.protectionStatus))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(12 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Label {
                            text: page.displayValue(page.batteryManagement.reason, qsTr("Read-only kernel telemetry; hardware charge limit writes are not enabled in ROC-OEM-001."))
                            color: page.theme.textMuted
                            font.pixelSize: Math.round(11 * page.uiScale)
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            // 3. Hardware Capabilities Card
            Rectangle {
                objectName: "vendorCapabilitiesCard"
                Layout.fillWidth: true
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                implicitHeight: capCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                ColumnLayout {
                    id: capCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    Label {
                        text: qsTr("Detected Hardware Capabilities")
                        color: page.theme.text
                        font.pixelSize: Math.round(14 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.capabilities
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                            color: page.theme.card
                            border.width: 1
                            border.color: page.theme.border
                            implicitHeight: capRowCol.implicitHeight + Math.round(Style.RoTokens.spaceSm * 2 * page.uiScale)

                            ColumnLayout {
                                id: capRowCol
                                anchors.fill: parent
                                anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                    Label {
                                        text: page.displayValue(modelData.label, modelData.id)
                                        color: page.theme.text
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: page.displayValue(modelData.currentValue, "")
                                        visible: text.length > 0
                                        color: page.theme.textSoft
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                    }

                                    Label {
                                        text: page.statusLabel(modelData.status)
                                        color: page.statusColor(modelData.status)
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }
                                }

                                Label {
                                    text: page.displayValue(modelData.reason, modelData.source ? qsTr("Source: %1").arg(modelData.source) : "")
                                    visible: text.length > 0
                                    color: page.theme.textMuted
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }
            }

            // 4. Community Tools & Missing Dependencies Card
            Rectangle {
                objectName: "vendorToolsCard"
                Layout.fillWidth: true
                radius: Math.round(Style.RoTokens.radiusMd * page.uiScale)
                color: page.theme.cardStrong
                border.width: 1
                border.color: page.theme.border
                implicitHeight: toolsCol.implicitHeight + Math.round(Style.RoTokens.spaceMd * 2 * page.uiScale)

                ColumnLayout {
                    id: toolsCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * page.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                    Label {
                        text: qsTr("Linux Community Tools & Ecosystem Readiness")
                        color: page.theme.text
                        font.pixelSize: Math.round(14 * page.uiScale)
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: page.tools
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            radius: Math.round(Style.RoTokens.radiusSm * page.uiScale)
                            color: page.theme.card
                            border.width: 1
                            border.color: page.theme.border
                            implicitHeight: toolRowCol.implicitHeight + Math.round(Style.RoTokens.spaceSm * 2 * page.uiScale)

                            ColumnLayout {
                                id: toolRowCol
                                anchors.fill: parent
                                anchors.margins: Math.round(Style.RoTokens.spaceSm * page.uiScale)
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Math.round(Style.RoTokens.spaceSm * page.uiScale)

                                    Label {
                                        text: page.displayValue(modelData.displayName, modelData.id)
                                        color: page.theme.text
                                        font.pixelSize: Math.round(12 * page.uiScale)
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: modelData.installStatus === "installed"
                                              ? qsTr("Installed (%1)").arg(page.displayValue(modelData.version, qsTr("unknown")))
                                              : qsTr("Not installed")
                                        color: page.theme.textSoft
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                    }

                                    Label {
                                        text: page.statusLabel(modelData.compatibilityStatus)
                                        color: page.statusColor(modelData.compatibilityStatus)
                                        font.pixelSize: Math.round(11 * page.uiScale)
                                        font.weight: Font.DemiBold
                                    }
                                }

                                Label {
                                    text: qsTr("Service: %1 • %2")
                                          .arg(page.displayValue(modelData.serviceStatus, qsTr("unknown")))
                                          .arg(page.displayValue(modelData.compatibilityReason, ""))
                                    color: page.theme.textMuted
                                    font.pixelSize: Math.round(11 * page.uiScale)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }

                    Label {
                        visible: page.provider.missingDependencies && page.provider.missingDependencies.length > 0
                        text: qsTr("Missing dependencies: %1").arg(page.provider.missingDependencies ? page.provider.missingDependencies.join(", ") : "")
                        color: page.theme.warning
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Label {
                        objectName: "vendorRoStoreNote"
                        text: page.roStoreBoundary && page.roStoreBoundary.reason
                              ? qsTr("RO Store handoff (%1): %2").arg(page.displayValue(page.roStoreBoundary.status, "not_integrated")).arg(page.roStoreBoundary.reason)
                              : qsTr("RO Store package handoff is not yet integrated; tools are never installed automatically.")
                        color: page.theme.textMuted
                        font.pixelSize: Math.round(11 * page.uiScale)
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
}
