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

            Components.ThemedComboBox {
                theme: page.theme
                uiScale: page.uiScale
                id: language
                objectName: "languageSelector"
                Layout.fillWidth: true
                Accessible.name: qsTr("Language")
                model: page.languageManager?.availableLanguages ?? []
                textRole: "nativeLabel"
                valueRole: "code"
                enabled: !!page.languageManager
                currentIndex: Array.from(model).findIndex(row => row.code === page.languageManager?.effectiveLanguage)
                onActivated: page.languageManager.setCurrentLanguage(currentValue)
            }

            Switch {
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

            Components.ThemedComboBox {
                theme: page.theme
                uiScale: page.uiScale
                objectName: "themeSelector"
                Layout.fillWidth: true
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

        Components.SurfaceCard {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Navigation")

            Switch {
                objectName: "compactSidebarSetting"
                text: qsTr("Compact sidebar")
                enabled: !!page.preferences
                checked: page.preferences?.sidebarCompact ?? false
                onToggled: page.preferences.sidebarCompact = checked
            }

        }

        Components.SurfaceCard {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Accessibility")

            Switch {
                text: qsTr("Reduce motion")
                enabled: !!page.preferences
                checked: page.preferences?.reducedMotion ?? false
                onToggled: page.preferences.reducedMotion = checked
            }


        }

        Components.SurfaceCard {
            Layout.fillWidth: true
            theme: page.theme
            uiScale: page.uiScale
            title: qsTr("Monitoring")

            Switch {
                text: qsTr("Show advanced information")
                enabled: !!page.preferences
                checked: page.preferences?.showAdvancedInfo ?? true
                onToggled: page.preferences.setShowAdvancedInfo(checked)
            }

            Label {
                text: qsTr("Monitor refresh (ms)")
                color: page.theme.text
            }

            SpinBox {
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

        Components.ActionButton {
            theme: page.theme
            uiScale: page.uiScale
            compact: true
            text: qsTr("Reset appearance settings")
            enabled: !!page.preferences
            onClicked: page.preferences.resetToDefaults()
        }
    }
}
