pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components" as Components

ScrollView {
    id: page
    objectName: "settingsPage"
    required property var theme
    property real uiScale: 1
    property var languageManager: null
    property var preferences: null
    clip: true
    contentWidth: availableWidth

    component SettingRow: GridLayout {
        id: row
        required property string label
        property string description
        Layout.fillWidth: true
        columns: width >= 480 * page.uiScale ? 2 : 1
        columnSpacing: page.theme.tokens.spaceLg
        rowSpacing: page.theme.tokens.spaceXs

        ColumnLayout {
            Layout.fillWidth: true
            spacing: page.theme.tokens.spaceXs

            Label {
                Layout.fillWidth: true
                text: row.label
                color: page.theme.text
                font.weight: Font.Medium
                wrapMode: Text.Wrap
            }

            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: row.description
                color: page.theme.textMuted
                wrapMode: Text.Wrap
            }
        }
    }

    ColumnLayout {
        width: Math.min(page.availableWidth, 760 * page.uiScale)
        spacing: page.theme.tokens.spaceLg

        Components.PageHeader {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Settings")
        }

        Components.SurfaceCard {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Language")

            SettingRow {
                label: qsTr("Interface language")
                Components.ThemedComboBox {
                    theme: page.theme
                    uiScale: page.uiScale
                    objectName: "languageSelector"
                    Layout.fillWidth: parent.columns === 1
                    Accessible.name: qsTr("Interface language")
                    model: page.languageManager?.availableLanguages ?? []
                    textRole: "nativeLabel"
                    valueRole: "code"
                    enabled: count > 0
                    currentIndex: Array.from(model).findIndex(row => row.code === page.languageManager?.effectiveLanguage)
                    onActivated: page.languageManager.setCurrentLanguage(currentValue)
                }
            }

            Components.ThemedSwitch {
                theme: page.theme
                Layout.fillWidth: true
                text: qsTr("Follow system language")
                enabled: !!page.languageManager
                checked: page.languageManager?.followsSystem ?? false
                onToggled: page.languageManager.setFollowsSystem(checked)
            }
        }

        Components.SurfaceCard {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Appearance")

            SettingRow {
                label: qsTr("Theme")
                description: qsTr("System uses the desktop’s current color palette.")
                Components.ThemedComboBox {
                    theme: page.theme
                    uiScale: page.uiScale
                    objectName: "themeSelector"
                    Layout.fillWidth: parent.columns === 1
                    Accessible.name: qsTr("Theme")
                    model: [
                        {code: "system", label: qsTr("System")},
                        {code: "light", label: qsTr("Light")},
                        {code: "dark", label: qsTr("Dark")}
                    ]
                    textRole: "label"
                    valueRole: "code"
                    enabled: !!page.preferences
                    currentIndex: model.findIndex(row => row.code === (page.preferences?.selectedThemeMode ?? "system"))
                    onActivated: page.preferences.setThemeMode(currentValue)
                }
            }

            Components.ThemedSwitch {
                theme: page.theme
                objectName: "compactSidebarSetting"
                Layout.fillWidth: true
                text: qsTr("Compact sidebar")
                enabled: !!page.preferences
                checked: page.preferences?.sidebarCompact ?? false
                onToggled: page.preferences.sidebarCompact = checked
            }

            Components.ThemedSwitch {
                theme: page.theme
                Layout.fillWidth: true
                text: qsTr("Reduce motion")
                enabled: !!page.preferences
                checked: page.preferences?.reducedMotion ?? false
                onToggled: page.preferences.reducedMotion = checked
            }

            Components.ActionButton {
                theme: page.theme
                uiScale: page.uiScale
                compact: true
                tone: "tertiary"
                text: qsTr("Reset appearance settings")
                enabled: !!page.preferences
                onClicked: page.preferences.resetAppearance()
            }
        }

        Components.SurfaceCard {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Monitoring")

            Components.ThemedSwitch {
                theme: page.theme
                Layout.fillWidth: true
                text: qsTr("Show advanced information")
                enabled: !!page.preferences
                checked: page.preferences?.showAdvancedInfo ?? true
                onToggled: page.preferences.setShowAdvancedInfo(checked)
            }

            SettingRow {
                label: qsTr("Monitor refresh (ms)")
                description: qsTr("Controls how often the interface samples resources.")
                Components.ThemedSpinBox {
                    theme: page.theme
                    uiScale: page.uiScale
                    from: 250
                    to: 10000
                    stepSize: 250
                    editable: true
                    enabled: !!page.preferences
                    Accessible.name: qsTr("Monitor refresh interval in milliseconds")
                    value: page.preferences?.monitorRefreshInterval ?? 1000
                    onValueModified: page.preferences.monitorRefreshInterval = value
                }
            }
        }
    }
}
