import QtQuick
import "../style" as Style
import "../style/StatusText.js" as Status
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: popup
    Style.Theme { id: fallbackTheme; darkMode: popup.darkMode }
    required property var fanController
    property var theme: fallbackTheme
    property bool darkMode: false
    property real uiScale: 1.0

    // Step 1: "confirm", Step 2: "scanning", Step 3: "done"
    property string step: "confirm"
    property int scanProgress: 0
    property string currentPhaseText: qsTr("Initializing Hardware Probe...")
    property bool phase1Done: false
    property bool phase2Done: false
    property bool phase3Done: false
    property int scannedChannelCount: 0
    property bool scanCompleted: false
    property string scanError: ""
    property bool acousticTestFailed: false
    readonly property bool channelsFound: scanCompleted && scannedChannelCount > 0
    property bool testRunning: false
    property int testRemainingSeconds: 4
    readonly property int controllableFanCount: {
        var fans = popup.fanController ? popup.fanController.systemFans : [];
        var count = 0;
        for (var i = 0; i < fans.length; ++i) {
            if (fans[i].controllable)
                ++count;
        }
        return count;
    }

    readonly property color bgColor: theme.card
    readonly property color cardColor: theme && theme.cardStrong ? theme.cardStrong : (popup.darkMode ? theme.cardStrong : theme.text)
    readonly property color borderColor: theme && theme.border ? theme.border : (popup.darkMode ? theme.border : theme.cardStrong)
    readonly property color textColor: theme.text
    readonly property color softTextColor: theme && theme.textSoft ? theme.textSoft : (theme.textMuted)
    readonly property color accentColor: theme.accentA
    readonly property color accentButtonText: theme.onAccent
    readonly property color successBg: theme.successBg
    readonly property color successText: theme.success
    readonly property color warningBg: theme.warningBg
    readonly property color warningText: theme.warning
    readonly property color infoBg: theme.infoBg
    readonly property color infoText: theme.accentA

    modal: true
    focus: true
    closePolicy: (step === "scanning" || testRunning) ? Popup.NoAutoClose : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)
    width: Math.max(0, Math.min(parent ? parent.width - 32 : 540, Math.round(540 * popup.uiScale)))
    height: Math.max(0, Math.min(parent ? parent.height - 40 : 620, contentColumn.implicitHeight + topPadding + bottomPadding))
    x: Math.round(((parent ? parent.width : 600) - width) / 2)
    y: Math.max(16, Math.round(((parent ? parent.height : 600) - height) / 2))
    padding: Math.round(Style.RoTokens.spaceLg * popup.uiScale)

    Behavior on height {
        NumberAnimation { duration: Style.Motion.fastMs; easing.type: Easing.OutCubic }
    }
    Behavior on y {
        NumberAnimation { duration: Style.Motion.fastMs; easing.type: Easing.OutCubic }
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Style.Motion.fastMs; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: Style.Motion.fastMs; easing.type: Easing.OutCubic }
        }
    }

    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Style.Motion.fastMs; easing.type: Easing.InCubic }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.96; duration: Style.Motion.fastMs }
        }
    }

    onOpened: cancelBtn.forceActiveFocus(Qt.TabFocusReason)
    onStepChanged: {
        if (!visible)
            return;
        contentScroll.contentItem.contentY = 0;
        if (step === "done")
            closeBtn.forceActiveFocus(Qt.TabFocusReason);
        else if (step === "confirm")
            cancelBtn.forceActiveFocus(Qt.TabFocusReason);
    }

    function openWizard() {
        step = "confirm";
        scanProgress = 0;
        phase1Done = false;
        phase2Done = false;
        phase3Done = false;
        scannedChannelCount = 0;
        scanCompleted = false;
        scanError = "";
        acousticTestFailed = false;
        testRunning = false;
        testRemainingSeconds = 4;
        testCountdownTimer.stop();
        currentPhaseText = qsTr("Initializing Hardware Probe...");
        contentScroll.contentItem.contentY = 0;
        popup.open();
    }

    function startScanProcess() {
        step = "scanning";
        scanProgress = 5;
        currentPhaseText = qsTr("Preparing a read-only hardware probe...");
        Qt.callLater(function() {
            if (popup.step !== "scanning")
                return;

            popup.scanProgress = 35;
            popup.currentPhaseText = qsTr("Probing Linux HWMON, ACPI, and NVIDIA fan interfaces...");
            var result = popup.fanController ? popup.fanController.runHardwareSetup() : null;
            popup.scannedChannelCount = result && result.channelCount !== undefined
                    ? Number(result.channelCount)
                    : (popup.fanController ? popup.fanController.systemFanCount : 0);
            popup.scanCompleted = result?.completed === true;
            popup.scanError = popup.scanCompleted ? "" : (result?.statusMessage ?? "");
            popup.phase1Done = true;
            popup.phase2Done = true;
            popup.phase3Done = true;
            popup.scanProgress = 100;
            popup.currentPhaseText = !popup.scanCompleted ? qsTr("The cooling hardware scan could not be completed.")
                    : popup.channelsFound
                    ? qsTr("Scan complete: %1 readable fan channel(s) found.").arg(popup.scannedChannelCount)
                    : qsTr("Scan complete: no readable fan channels were exposed.");
            popup.step = "done";
        });
    }

    function triggerAcousticValidation() {
        if (testRunning || !popup.fanController || popup.controllableFanCount === 0)
            return;
        acousticTestFailed = false;
        testRunning = true;
        testRemainingSeconds = 4;
        
        var fans = popup.fanController.systemFans || [];
        for (var i = 0; i < fans.length; ++i) {
            if (fans[i].controllable) {
                if (!popup.fanController.testFanSpeedForFan(fans[i].id, 100))
                    acousticTestFailed = true;
            }
        }
        testCountdownTimer.start();
    }

    function stopAcousticValidation() {
        testCountdownTimer.stop();
        testRunning = false;
        if (popup.fanController) {
            var fans = popup.fanController.systemFans || [];
            for (var i = 0; i < fans.length; ++i) {
                if (fans[i].controllable) {
                    popup.fanController.restoreFanControlForFan(fans[i].id);
                }
            }
            popup.fanController.refresh();
        }
    }

    Timer {
        id: testCountdownTimer
        interval: 1000
        repeat: true
        onTriggered: {
            popup.testRemainingSeconds -= 1;
            if (popup.testRemainingSeconds <= 0) {
                popup.stopAcousticValidation();
            }
        }
    }

    background: Rectangle {
        radius: Style.RoTokens.radiusMd
        color: popup.bgColor
        border.width: 1
        border.color: popup.borderColor
    }

    contentItem: ScrollView {
        id: contentScroll
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            id: contentColumn
            width: contentScroll.availableWidth
            spacing: Math.round(Style.RoTokens.spaceMd * popup.uiScale)

        // ---------------- HEADER ----------------
        RowLayout {
            Layout.fillWidth: true
            spacing: Math.round(Style.RoTokens.spaceMd * popup.uiScale)

            Rectangle {
                implicitWidth: Math.round(38 * popup.uiScale)
                implicitHeight: Math.round(38 * popup.uiScale)
                radius: Math.round(Style.RoTokens.radiusSm * popup.uiScale)
                color: popup.step === "done" ? popup.successBg : (popup.darkMode ? theme.cardStrong : theme.accentC)
                border.width: 1
                border.color: popup.step === "done" ? (popup.channelsFound ? popup.successText : popup.warningText) : popup.accentColor

                Label {
                    anchors.centerIn: parent
                    text: popup.step === "done" ? (popup.channelsFound ? "✓" : "!") : (popup.step === "scanning" ? "⚡" : "⚙")
                    color: popup.step === "done" ? (popup.channelsFound ? popup.successText : popup.warningText) : popup.accentColor
                    font.pixelSize: Math.round(16 * popup.uiScale)
                    font.weight: Font.Bold
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    text: popup.step === "confirm"
                          ? qsTr("Fan Setup & Discovery Wizard")
                          : (popup.step === "scanning"
                             ? qsTr("Scanning Thermal & Fan Controllers...")
                             : qsTr("Cooling Scan Results"))
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: popup.textColor
                    font.pixelSize: Math.round(15 * popup.uiScale)
                    font.weight: Font.DemiBold
                }

                Label {
                    visible: popup.step !== "done"
                    text: popup.step === "confirm"
                          ? qsTr("Enumerate cooling fans and refresh exposed sensor telemetry")
                          : qsTr("Please wait while hardware sensors are probed...")
                    color: popup.softTextColor
                    font.pixelSize: Math.round(11 * popup.uiScale)
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }

            ToolButton {
                id: closeBtn
                Accessible.name: qsTr("Close")
                visible: popup.step !== "scanning" && !popup.testRunning
                Layout.alignment: Qt.AlignTop | Qt.AlignRight
                implicitWidth: Math.round(28 * popup.uiScale)
                implicitHeight: Math.round(28 * popup.uiScale)
                hoverEnabled: true

                background: Rectangle {
                    radius: Math.round(Style.RoTokens.radiusMd * popup.uiScale)
                    color: closeBtn.hovered ? theme.hover : "transparent"
                    border.width: closeBtn.visualFocus ? 2 : 0
                    border.color: popup.accentColor
                }

                contentItem: Text {
                    text: "✕"
                    color: closeBtn.hovered ? popup.textColor : popup.softTextColor
                    font.pixelSize: Math.round(13 * popup.uiScale)
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                ToolTip {
                    visible: closeBtn.hovered
                    text: qsTr("Close")
                    delay: 400
                }

                onClicked: {
                    if (popup.testRunning)
                        popup.stopAcousticValidation();
                    popup.close();
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: popup.borderColor
            opacity: 0.6
        }

        // ================= STEP 1: CONFIRMATION =================
        ColumnLayout {
            visible: popup.step === "confirm"
            Layout.fillWidth: true
            spacing: Math.round(Style.RoTokens.spaceMd * popup.uiScale)

            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusSm
                color: popup.cardColor
                border.width: 1
                border.color: popup.borderColor
                implicitHeight: confirmContentCol.implicitHeight + Math.round(24 * popup.uiScale)

                ColumnLayout {
                    id: confirmContentCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * popup.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * popup.uiScale)

                    Label {
                        text: qsTr("What will this hardware setup wizard do?")
                        color: popup.textColor
                        font.pixelSize: Math.round(12 * popup.uiScale)
                        font.weight: Font.DemiBold
                    }

                    // Feature row 1
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceMd
                        Rectangle {
                            implicitWidth: Math.round(24 * popup.uiScale)
                            implicitHeight: Math.round(24 * popup.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: popup.darkMode ? theme.cardStrong : theme.infoBg
                            Label {
                                anchors.centerIn: parent
                                text: "🌡️"
                                font.pixelSize: Math.round(11 * popup.uiScale)
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                text: qsTr("Kernel & HWMON Thermal Zones")
                                color: popup.textColor
                                font.pixelSize: Math.round(11 * popup.uiScale)
                                font.weight: Font.DemiBold
                            }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: qsTr("Scans /sys/class/thermal and motherboard hardware monitoring chips")
                                color: popup.softTextColor
                                font.pixelSize: Math.round(11 * popup.uiScale)
                            }
                        }
                    }

                    // Feature row 2
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceMd
                        Rectangle {
                            implicitWidth: Math.round(24 * popup.uiScale)
                            implicitHeight: Math.round(24 * popup.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: popup.darkMode ? theme.hover : theme.accentC
                            Label {
                                anchors.centerIn: parent
                                text: "⚡"
                                font.pixelSize: Math.round(11 * popup.uiScale)
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: qsTr("Graphics card fans")
                                color: popup.textColor
                                font.pixelSize: Math.round(11 * popup.uiScale)
                                font.weight: Font.DemiBold
                            }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: qsTr("Asks the graphics driver for its fans and whether their speed can be set")
                                color: popup.softTextColor
                                font.pixelSize: Math.round(11 * popup.uiScale)
                            }
                        }
                    }

                }
            }

            // Safe Operation Note
            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusSm
                color: popup.infoBg
                implicitHeight: safeNoteCol.implicitHeight + Math.round(14 * popup.uiScale)

                RowLayout {
                    id: safeNoteCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceSm * popup.uiScale)
                    spacing: Style.RoTokens.spaceSm

                    Label {
                        text: "ℹ️"
                        font.pixelSize: Math.round(12 * popup.uiScale)
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Non-intrusive probe: Fan speeds will not be interrupted during this scan.")
                        color: popup.infoText
                        font.pixelSize: Math.round(11 * popup.uiScale)
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // Actions
            GridLayout {
                Layout.fillWidth: true
                columns: popup.availableWidth < Math.round(400 * popup.uiScale) ? 1 : 2
                columnSpacing: Math.round(Style.RoTokens.spaceSm * popup.uiScale)
                rowSpacing: columnSpacing

                ActionButton {
                    id: cancelBtn
                    objectName: "fanWizardCancel"
                    theme: popup.theme
                    uiScale: popup.uiScale
                    compact: true
                    tone: "neutral"
                    Layout.fillWidth: true
                    text: qsTr("Cancel")

                    onClicked: popup.close()
                }

                ActionButton {
                    id: startScanBtn
                    objectName: "fanWizardStart"
                    theme: popup.theme
                    uiScale: popup.uiScale
                    compact: true
                    tone: "primary"
                    Layout.fillWidth: true
                    text: qsTr("Run Setup Wizard")

                    onClicked: popup.startScanProcess()
                }
            }
        }

        // ================= STEP 2: SCANNING =================
        ColumnLayout {
            visible: popup.step === "scanning"
            Layout.fillWidth: true
            spacing: Math.round(Style.RoTokens.spaceMd * popup.uiScale)

            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusSm
                color: popup.cardColor
                border.width: 1
                border.color: popup.borderColor
                implicitHeight: scanningContentCol.implicitHeight + Math.round(24 * popup.uiScale)

                ColumnLayout {
                    id: scanningContentCol
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * popup.uiScale)
                    spacing: Math.round(Style.RoTokens.spaceMd * popup.uiScale)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.RoTokens.spaceSm

                        Label {
                            text: popup.currentPhaseText
                            color: popup.textColor
                            font.pixelSize: Math.round(12 * popup.uiScale)
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            text: popup.scanProgress + "%"
                            color: popup.accentColor
                            font.pixelSize: Math.round(12 * popup.uiScale)
                            font.weight: Font.Bold
                        }
                    }

                    // Progress Bar
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: Math.round(8 * popup.uiScale)
                        radius: Style.RoTokens.radiusXs
                        color: theme.cardStrong
                        clip: true

                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: parent.width * (popup.scanProgress / 100.0)
                            radius: Style.RoTokens.radiusXs
                            color: popup.accentColor

                            Behavior on width {
                                NumberAnimation { duration: Style.Motion.fastMs; easing.type: Easing.OutQuad }
                            }
                        }
                    }

                    // Checklist
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Math.round(Style.RoTokens.spaceSm * popup.uiScale)

                        RowLayout {
                            spacing: Style.RoTokens.spaceMd
                            Rectangle {
                                implicitWidth: Math.round(18 * popup.uiScale)
                                implicitHeight: Math.round(18 * popup.uiScale)
                                radius: Style.RoTokens.radiusXs
                                color: popup.phase1Done ? popup.successBg : (popup.darkMode ? theme.cardStrong : theme.accentC)
                                Label {
                                    anchors.centerIn: parent
                                    text: popup.phase1Done ? "✓" : "1"
                                    color: popup.phase1Done ? popup.successText : popup.accentColor
                                    font.pixelSize: Math.round(11 * popup.uiScale)
                                    font.weight: Font.Bold
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: qsTr("Linux HWMON & ACPI Controllers")
                                color: popup.phase1Done ? popup.textColor : popup.softTextColor
                                font.pixelSize: Math.round(11 * popup.uiScale)
                                font.weight: popup.phase1Done ? Font.DemiBold : Font.Normal
                            }
                        }

                        RowLayout {
                            spacing: Style.RoTokens.spaceMd
                            Rectangle {
                                implicitWidth: Math.round(18 * popup.uiScale)
                                implicitHeight: Math.round(18 * popup.uiScale)
                                radius: Style.RoTokens.radiusXs
                                color: popup.phase2Done ? popup.successBg : (popup.phase1Done ? (popup.darkMode ? theme.cardStrong : theme.accentC) : (theme.cardStrong))
                                Label {
                                    anchors.centerIn: parent
                                    text: popup.phase2Done ? "✓" : "2"
                                    color: popup.phase2Done ? popup.successText : (popup.phase1Done ? popup.accentColor : popup.softTextColor)
                                    font.pixelSize: Math.round(11 * popup.uiScale)
                                    font.weight: Font.Bold
                                }
                            }
                            Label {
                                text: qsTr("Graphics card fans")
                                color: popup.phase2Done ? popup.textColor : popup.softTextColor
                                font.pixelSize: Math.round(11 * popup.uiScale)
                                font.weight: popup.phase2Done ? Font.DemiBold : Font.Normal
                            }
                        }

                        RowLayout {
                            spacing: Style.RoTokens.spaceMd
                            Rectangle {
                                implicitWidth: Math.round(18 * popup.uiScale)
                                implicitHeight: Math.round(18 * popup.uiScale)
                                radius: Style.RoTokens.radiusXs
                                color: popup.phase3Done ? popup.successBg : (popup.phase2Done ? (popup.darkMode ? theme.cardStrong : theme.accentC) : (theme.cardStrong))
                                Label {
                                    anchors.centerIn: parent
                                    text: popup.phase3Done ? "✓" : "3"
                                    color: popup.phase3Done ? popup.successText : (popup.phase2Done ? popup.accentColor : popup.softTextColor)
                                    font.pixelSize: Math.round(11 * popup.uiScale)
                                    font.weight: Font.Bold
                                }
                            }
                            Label {
                                text: qsTr("Telemetry Refresh & Sensor Sync")
                                color: popup.phase3Done ? popup.textColor : popup.softTextColor
                                font.pixelSize: Math.round(11 * popup.uiScale)
                                font.weight: popup.phase3Done ? Font.DemiBold : Font.Normal
                            }
                        }
                    }
                }
            }
        }

        // ================= STEP 3: RESULTS =================
        ColumnLayout {
            visible: popup.step === "done"
            Layout.fillWidth: true
            spacing: Math.round(Style.RoTokens.spaceMd * popup.uiScale)

            // Success Summary Banner
            Rectangle {
                Layout.fillWidth: true
                radius: Style.RoTokens.radiusSm
                color: popup.channelsFound ? popup.successBg : popup.warningBg
                border.width: 1
                border.color: popup.channelsFound ? popup.successText : popup.warningText
                implicitHeight: doneLayout.implicitHeight + Math.round(16 * popup.uiScale)

                ColumnLayout {
                    id: doneLayout
                    anchors.fill: parent
                    anchors.margins: Math.round(Style.RoTokens.spaceMd * popup.uiScale)
                    spacing: 3

                    RowLayout {
                        spacing: Style.RoTokens.spaceSm
                        Label {
                            text: popup.channelsFound ? "✓" : "!"
                            color: popup.channelsFound ? popup.successText : popup.warningText
                            font.pixelSize: Math.round(14 * popup.uiScale)
                            font.weight: Font.Bold
                        }
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: !popup.scanCompleted ? qsTr("The cooling hardware scan could not be completed.")
                                  : popup.channelsFound ? qsTr("Hardware Scan Completed")
                                  : qsTr("Scan Completed Without Readable Fan Channels")
                            color: popup.channelsFound ? popup.successText : popup.warningText
                            font.pixelSize: Math.round(12 * popup.uiScale)
                            font.weight: Font.Bold
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        visible: text.length > 0
                        text: !popup.scanCompleted ? popup.scanError
                              : popup.channelsFound
                                ? qsTr("%1 cooling channel(s) were detected.").arg(popup.scannedChannelCount)
                                : qsTr("The scan is complete, but firmware or the driver did not expose readable fan telemetry.")
                        color: popup.textColor
                        font.pixelSize: Math.round(11 * popup.uiScale)
                    }
                }
            }

            // Discovered Channels Section
            RowLayout {
                visible: popup.channelsFound
                Layout.fillWidth: true
                Label {
                    text: qsTr("Discovered Cooling Channels")
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: popup.textColor
                    font.pixelSize: Math.round(12 * popup.uiScale)
                    font.weight: Font.DemiBold
                }
                Label {
                    text: popup.scannedChannelCount + " " + qsTr("found")
                    color: popup.softTextColor
                    font.pixelSize: Math.round(11 * popup.uiScale)
                }
            }

            // List of Channels (ListView avoids ScrollView layout loop / zero-width collapse)
            ListView {
                id: channelListView
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(180, count * Math.round(52 * popup.uiScale))
                implicitHeight: Layout.preferredHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                spacing: Math.round(Style.RoTokens.spaceSm * popup.uiScale)
                model: popup.fanController ? popup.fanController.systemFans : []
                visible: popup.channelsFound

                delegate: Rectangle {
                    required property var modelData
                    width: channelListView.width
                    height: Math.round(46 * popup.uiScale)
                    radius: Style.RoTokens.radiusSm
                    color: popup.cardColor
                    border.width: 1
                    border.color: popup.borderColor

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Math.round(Style.RoTokens.spaceMd * popup.uiScale)
                        anchors.rightMargin: Math.round(Style.RoTokens.spaceMd * popup.uiScale)
                        spacing: Math.round(Style.RoTokens.spaceMd * popup.uiScale)

                        // Type Icon Badge
                        Rectangle {
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: Math.round(28 * popup.uiScale)
                            implicitHeight: Math.round(28 * popup.uiScale)
                            radius: Style.RoTokens.radiusSm
                            color: popup.darkMode ? theme.hover : theme.accentC

                            Label {
                                anchors.centerIn: parent
                                text: modelData.type === "CPU" ? "▦" : (modelData.type === "GPU" ? "▰" : "✣")
                                color: popup.accentColor
                                font.pixelSize: Math.round(12 * popup.uiScale)
                                font.weight: Font.Bold
                            }
                        }

                        // Fan Name & RPM/Speed
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 1

                            Label {
                                text: Status.fanName(modelData)
                                color: popup.textColor
                                font.pixelSize: Math.round(12 * popup.uiScale)
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Label {
                                text: modelData.rpm > 0 ? qsTr("%1 RPM • %2%").arg(modelData.rpm).arg(modelData.speedPercent || 0)
                                                        : qsTr("0 RPM • Zero-dB / Passive")
                                color: popup.softTextColor
                                font.pixelSize: Math.round(11 * popup.uiScale)
                            }
                        }

                        // Status Badge
                        Rectangle {
                            Layout.alignment: Qt.AlignVCenter
                            implicitHeight: Math.round(22 * popup.uiScale)
                            implicitWidth: statusBadgeText.implicitWidth + Math.round(14 * popup.uiScale)
                            radius: Style.RoTokens.radiusXs
                            color: modelData.controllable ? popup.successBg : (theme.warningBg)
                            border.width: 1
                            border.color: modelData.controllable ? popup.successText : popup.warningText

                            Label {
                                id: statusBadgeText
                                anchors.centerIn: parent
                                text: modelData.controllable ? qsTr("Controllable") : qsTr("Monitored")
                                color: modelData.controllable ? popup.successText : popup.warningText
                                font.pixelSize: Math.round(11 * popup.uiScale)
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: popup.acousticTestFailed || (popup.channelsFound && popup.controllableFanCount === 0)
                text: popup.acousticTestFailed
                      ? qsTr("Airflow testing could not start on every fan.")
                      : qsTr("A readable fan channel was found, but this hardware does not expose manual fan control.")
                color: popup.warningText
                wrapMode: Text.Wrap
            }

            // Bottom Action Bar
            GridLayout {
                Layout.fillWidth: true
                columns: popup.availableWidth < Math.round(240 * popup.uiScale) ? 1 : 2
                columnSpacing: Math.round(Style.RoTokens.spaceSm * popup.uiScale)
                rowSpacing: columnSpacing

                ActionButton {
                    objectName: "fanWizardBack"
                    theme: popup.theme
                    uiScale: popup.uiScale
                    compact: true
                    Layout.fillWidth: true
                    enabled: !popup.testRunning
                    text: qsTr("Back")
                    onClicked: popup.step = "confirm"
                }

                ActionButton {
                    id: testPulseBtn
                    objectName: "fanWizardTest"
                    visible: popup.channelsFound && popup.controllableFanCount > 0
                    Layout.row: parent.columns === 1 ? 2 : 1
                    Layout.column: 0
                    Layout.columnSpan: parent.columns
                    theme: popup.theme
                    uiScale: popup.uiScale
                    compact: true
                    tone: "warning"
                    Layout.fillWidth: true
                    text: popup.testRunning ? qsTr("Stop Airflow Test (%1s)").arg(popup.testRemainingSeconds) : qsTr("Quick Acoustic Test (4s)")
                    enabled: popup.testRunning || popup.controllableFanCount > 0

                    onClicked: {
                        if (popup.testRunning)
                            popup.stopAcousticValidation();
                        else
                            popup.triggerAcousticValidation();
                    }

                }

                ActionButton {
                    id: finishBtn
                    objectName: "fanWizardDone"
                    Layout.row: parent.columns === 1 ? 1 : 0
                    Layout.column: parent.columns - 1
                    theme: popup.theme
                    uiScale: popup.uiScale
                    compact: true
                    tone: "primary"
                    Layout.fillWidth: true
                    text: qsTr("Done")

                    onClicked: {
                        if (popup.testRunning)
                            popup.stopAcousticValidation();
                        popup.close();
                    }
                }
            }
        }
    }

}

}
