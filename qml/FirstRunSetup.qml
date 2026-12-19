import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Full-window first-time setup: library folder → add games → covers and
// info → ready. Shown while window.firstRunStep >= 0.
Popup {
    id: setup

    readonly property int step: window.firstRunStep
    readonly property var steps: ["Library folder", "Add games", "Covers & info", "Ready"]
    readonly property var suggested: platformManager.suggestedLibraryLocation()
    // Item that controller and arrow-key navigation moves within.
    readonly property Item navigationRoot: stepContainer

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    modal: true
    closePolicy: Popup.NoAutoClose
    padding: 0
    visible: window.firstRunStep >= 0

    function canGoTo(index) {
        if (index < 0 || index >= step || gameImporter.importing)
            return false
        return !(index === 0 && !platformManager.libraryConfigured && step === 1)
    }
    function goTo(index) {
        if (canGoTo(index))
            window.firstRunStep = index
    }
    function goBack() {
        goTo(step - 1)
    }

    // The step row: the bubble shown as current lags behind the step while
    // the line between them fills (forward) or empties (back), 0.6 s; then
    // the new current bubble pulses. With Reduced motion, at once.
    readonly property int stepAnimationMs: settingsManager.reducedMotion ? 0 : 600
    property int displayStep: -1      // the bubble that pulses; -1 while moving
    property int doneBelow: 0         // bubbles below this show ✓
    property int lastStep: -1
    onStepChanged: {
        const from = lastStep
        lastStep = step
        if (from < 0 || stepAnimationMs === 0 || step < 0) {
            displayStep = step
            doneBelow = Math.max(0, step)
        } else {
            displayStep = -1
            doneBelow = step > from ? step : step + 1
            stepTimer.restart()
        }
        focusStep()
    }
    Timer {
        id: stepTimer
        interval: setup.stepAnimationMs
        onTriggered: {
            setup.displayStep = setup.step
            setup.doneBelow = setup.step
        }
    }
    Component.onCompleted: {
        lastStep = step
        displayStep = step
        doneBelow = Math.max(0, step)
    }
    function focusStep() {
        Qt.callLater(function() {
            if (step === 0) useSuggestedButton.forceActiveFocus()
            else if (step === 1) importPanel.focusFirst()
            else if (step === 2) (launchBoxDownloadButton.visible && launchBoxDownloadButton.enabled
                                  ? launchBoxDownloadButton : continueButton).forceActiveFocus()
            else finishButton.forceActiveFocus()
        })
    }
    onOpened: focusStep()

    component SetupButton: Button {
        id: setupButton
        // A small rounded button inside a card (Save key), like LaunchBox's Cancel.
        property bool pill: false
        activeFocusOnTab: true
        focusPolicy: Qt.StrongFocus
        leftPadding: pill ? 18 : 20
        rightPadding: pill ? 18 : 20
        implicitHeight: pill ? 36 : 44
        background: Rectangle {
            radius: setupButton.pill ? height / 2 : 11
            color: setupButton.highlighted && !setupButton.activeFocus ? theme.accent
                : setupButton.activeFocus ? theme.elevatedSurface : theme.surface
            border.color: theme.accent
            border.width: setupButton.activeFocus ? 2 : 0
            opacity: setupButton.enabled ? 1 : 0.5
        }
        contentItem: Label {
            text: setupButton.text
            color: setupButton.highlighted && !setupButton.activeFocus ? theme.accentText : theme.textPrimary
            font.pixelSize: 14 * theme.fontScale
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    background: Rectangle {
        gradient: Gradient {
            GradientStop { position: 0.0; color: theme.backgroundTop }
            GradientStop { position: 1.0; color: theme.backgroundBottom }
        }
    }

    contentItem: Item {
        // Header and step indicator.
        RowLayout {
            id: header
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 28
            Image {
                source: "qrc:/qt/qml/RecompStation/assets/logo/recompstation-mark.svg"
                sourceSize: Qt.size(128, 128)
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                fillMode: Image.PreserveAspectFit
                Accessible.ignored: true
            }
            Label {
                text: "RecompStation"
                color: theme.textPrimary
                font.pixelSize: 17 * theme.fontScale
                font.bold: true
            }
            Item { Layout.fillWidth: true }
            Label {
                text: "First-time setup"
                color: theme.textMuted
                font.pixelSize: 13 * theme.fontScale
            }
        }
        Row {
            id: stepIndicator
            anchors.top: header.bottom
            anchors.topMargin: 18
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 14
            Repeater {
                model: setup.steps
                delegate: Row {
                    id: stepDelegate
                    required property string modelData
                    required property int index
                    readonly property bool current: index === setup.displayStep
                    readonly property bool done: index < setup.doneBelow && !current
                    // A finished step: click to go back to it.
                    readonly property bool canReturn: setup.canGoTo(index)
                    spacing: 14
                    Item {
                        anchors.verticalCenter: parent.verticalCenter
                        width: stepNameRow.implicitWidth
                        height: stepNameRow.implicitHeight
                    Row {
                        id: stepNameRow
                        spacing: 8
                        Item {
                            width: 26; height: 26
                            // Pulse around the current step's bubble.
                            Rectangle {
                                id: pulseRing
                                anchors.centerIn: parent
                                width: 26; height: 26; radius: width / 2
                                color: "transparent"
                                border.width: 2
                                border.color: theme.accent
                                opacity: 0
                                SequentialAnimation {
                                    running: stepDelegate.current && setup.visible && !settingsManager.reducedMotion
                                    loops: Animation.Infinite
                                    onRunningChanged: if (!running) { pulseRing.opacity = 0; pulseRing.width = 26; pulseRing.height = 26 }
                                    ParallelAnimation {
                                        NumberAnimation { target: pulseRing; property: "width"; from: 26; to: 50; duration: 1100; easing.type: Easing.OutCubic }
                                        NumberAnimation { target: pulseRing; property: "height"; from: 26; to: 50; duration: 1100; easing.type: Easing.OutCubic }
                                        NumberAnimation { target: pulseRing; property: "opacity"; from: 0.7; to: 0; duration: 1100; easing.type: Easing.OutCubic }
                                    }
                                    PauseAnimation { duration: 500 }
                                }
                            }
                            Rectangle {
                                anchors.fill: parent
                                radius: 13
                                color: stepDelegate.current || stepDelegate.done ? theme.accent : theme.surface
                                Label {
                                    anchors.centerIn: parent
                                    text: stepDelegate.done ? "✓" : (stepDelegate.index + 1)
                                    color: stepDelegate.current || stepDelegate.done ? theme.accentText : theme.textMuted
                                    font.pixelSize: 12 * theme.fontScale
                                    font.bold: true
                                }
                            }
                        }
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData
                            color: index === setup.step ? theme.textPrimary
                                : stepReturnArea.containsMouse && stepDelegate.canReturn ? theme.textPrimary : theme.textMuted
                            font.pixelSize: 13 * theme.fontScale
                            font.weight: index === setup.step ? Font.DemiBold : Font.Normal
                            font.underline: stepDelegate.canReturn
                        }
                    }
                    MouseArea {
                        id: stepReturnArea
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: stepDelegate.canReturn
                        cursorShape: stepDelegate.canReturn ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: setup.goTo(stepDelegate.index)
                    }
                    }
                    Item {
                        visible: index < setup.steps.length - 1
                        anchors.verticalCenter: parent.verticalCenter
                        width: 44; height: 2
                        Rectangle { anchors.fill: parent; color: theme.surface }
                        Rectangle {
                            height: parent.height
                            width: parent.width * (stepDelegate.index < setup.step ? 1 : 0)
                            color: theme.accent
                            Behavior on width { NumberAnimation { duration: setup.stepAnimationMs; easing.type: Easing.InOutQuad } }
                        }
                    }
                }
            }
        }

        Item {
            id: stepContainer
            anchors.top: stepIndicator.bottom
            anchors.topMargin: 30
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 76
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width - 80, 1100)

            // ---- 1. Library folder ----
            // Just the folder choice, centred; the system folders are created
            // inside it without being listed here.
            ColumnLayout {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -30
                width: Math.min(parent.width, 860)
                visible: setup.step === 0
                spacing: 12
                Image {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 72
                    Layout.preferredHeight: 72
                    Layout.bottomMargin: 10
                    source: "qrc:/qt/qml/RecompStation/assets/logo/recompstation-mark.svg"
                    sourceSize: Qt.size(256, 256)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    Accessible.ignored: true
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "Welcome to RecompStation"
                    color: theme.textPrimary
                    font.pixelSize: 34 * theme.fontScale
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 18
                    horizontalAlignment: Text.AlignHCenter
                    text: "First, where should your games live? RecompStation keeps one folder per system inside it."
                    color: theme.textSecondary
                    font.pixelSize: 15 * theme.fontScale
                    wrapMode: Text.Wrap
                }
                SettingRow {
                    title: platformManager.displayPath(setup.suggested.path)
                    description: "Suggested · " + window.formatBytes(setup.suggested.freeBytes) + " free on this drive · "
                        + (setup.suggested.exists ? "already exists; nothing in it is changed or removed"
                                                  : "a new folder will be created")
                    SetupButton {
                        id: useSuggestedButton
                        text: "Use this folder"
                        highlighted: true
                        onClicked: {
                            if (platformManager.useLibraryLocation(setup.suggested.path)) {
                                // Windows: easy to find again in File Explorer.
                                platformManager.pinToQuickAccess(setup.suggested.path)
                                window.firstRunStep = 1
                            }
                            else
                                setupMessage.text = "Could not create that folder. Choose another one."
                        }
                    }
                }
                SettingRow {
                    title: "Choose another folder…"
                    description: "An existing folder, an external drive, or wherever your games already are."
                    SetupButton {
                        text: "Browse"
                        onClicked: window.openLibraryFolderBrowser()
                    }
                }
                Label {
                    id: setupMessage
                    Layout.fillWidth: true
                    visible: text.length > 0
                    color: theme.error
                    font.pixelSize: 13 * theme.fontScale
                }
                Label {
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    horizontalAlignment: Text.AlignHCenter
                    text: "You can change this later in Settings › Library."
                    color: theme.textMuted
                    font.pixelSize: 12.5 * theme.fontScale
                }
            }

            // ---- 2. Add games ----
            ColumnLayout {
                anchors.fill: parent
                visible: setup.step === 1
                spacing: 8
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "Bring in your games"
                    color: theme.textPrimary
                    font.pixelSize: 30 * theme.fontScale
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 12
                    horizontalAlignment: Text.AlignHCenter
                    text: "Point RecompStation at folders that already have games. It works out the system for each file and sorts them into your library."
                    color: theme.textSecondary
                    font.pixelSize: 14.5 * theme.fontScale
                    wrapMode: Text.Wrap
                }
                ImportGamesPanel {
                    id: importPanel
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    secondaryText: "Skip for now"
                    backText: "\u2190  Back"
                    onBackRequested: setup.goBack()
                    onSecondaryRequested: window.firstRunStep = 2
                    onImportStarted: window.firstRunStep = 2
                }
            }

            // ---- 3. Covers and info ----
            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                visible: setup.step === 2
                spacing: 12
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "Covers, descriptions and screenshots"
                    color: theme.textPrimary
                    font.pixelSize: 30 * theme.fontScale
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 14
                    horizontalAlignment: Text.AlignHCenter
                    text: gameImporter.importing
                        ? "Your games are being added in the background. Meanwhile, choose where game details come from."
                        : "Choose where game details come from. You can change this later in Settings › Metadata."
                    color: theme.textSecondary
                    font.pixelSize: 14.5 * theme.fontScale
                    wrapMode: Text.Wrap
                }
                Rectangle {
                    id: launchBoxSetupCard
                    Layout.fillWidth: true
                    implicitHeight: launchBoxSetupColumn.implicitHeight + 28
                    radius: 12
                    color: theme.sidebarBackground
                    border.width: window.isDescendantOf(window.activeFocusItem, launchBoxSetupCard) ? 2 : 0
                    border.color: theme.accent
                    ColumnLayout {
                        id: launchBoxSetupColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 14
                        anchors.leftMargin: 18
                        spacing: 10
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 14
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                Label {
                                    text: "LaunchBox Games Database · recommended"
                                    color: theme.textPrimary
                                    font.pixelSize: 14.5 * theme.fontScale
                                    font.weight: Font.DemiBold
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: launchBoxCatalogManager.catalogAvailable && settingsManager.launchBoxEnabled
                                            && !launchBoxCatalogManager.busy
                                        ? "Installed (" + window.formatBytes(launchBoxCatalogManager.catalogSizeBytes) + "). Games are matched offline."
                                        : "Offline catalog: no account or key. Downloads about 106 MB once, then matches games without internet."
                                    color: theme.textMuted
                                    font.pixelSize: 12 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                            }
                            SetupButton {
                                id: launchBoxDownloadButton
                                visible: !launchBoxCatalogManager.busy
                                highlighted: !launchBoxCatalogManager.catalogAvailable
                                enabled: !(launchBoxCatalogManager.catalogAvailable && settingsManager.launchBoxEnabled)
                                text: launchBoxCatalogManager.catalogAvailable && settingsManager.launchBoxEnabled ? "✓ Ready"
                                    : launchBoxCatalogManager.catalogAvailable ? "Turn on" : "Download"
                                onClicked: {
                                    // Start the download first: switching LaunchBox on
                                    // starts a lookup straight away.
                                    if (!launchBoxCatalogManager.catalogAvailable)
                                        launchBoxCatalogManager.updateCatalog()
                                    settingsManager.setLaunchBoxEnabled(true)
                                }
                            }
                        }
                        LaunchBoxProgress {
                            Layout.fillWidth: true
                        }
                    }
                }
                SettingRow {
                    title: "TheGamesDB · optional"
                    description: settingsManager.theGamesDbKeySource !== "none"
                        ? "Key saved. TheGamesDB fills in games LaunchBox doesn't know."
                        : "Online; fills in games LaunchBox doesn't know. Needs a free API key from the TheGamesDB forums."
                    RowLayout {
                        spacing: 8
                        TextField {
                            id: setupKeyField
                            visible: settingsManager.theGamesDbKeySource === "none"
                            Layout.preferredWidth: 260
                            activeFocusOnTab: true
                            placeholderText: "Paste API key"
                            echoMode: TextInput.Password
                            color: theme.textPrimary
                            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                            onAccepted: saveKeyButton.clicked()
                        }
                        SetupButton {
                            id: saveKeyButton
                            visible: settingsManager.theGamesDbKeySource === "none"
                            enabled: setupKeyField.text.trim().length > 0
                            text: "Save key"
                            pill: true
                            onClicked: {
                                if (settingsManager.saveTheGamesDbApiKey(setupKeyField.text)) {
                                    setupKeyField.text = ""
                                    keyMessage.text = ""
                                } else {
                                    keyMessage.text = "That doesn't look like a TheGamesDB key (16–128 letters and digits)."
                                }
                            }
                        }
                    }
                }
                Label {
                    id: keyMessage
                    Layout.fillWidth: true
                    visible: text.length > 0
                    color: theme.error
                    font.pixelSize: 12.5 * theme.fontScale
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 14
                    Layout.preferredHeight: 10
                    radius: 5
                    visible: gameImporter.importing
                    color: theme.surface
                    Rectangle {
                        width: parent.width * (gameImporter.bytesTotal > 0
                            ? Math.min(1, gameImporter.bytesDone / gameImporter.bytesTotal) : 0)
                        height: parent.height
                        radius: 5
                        color: theme.accent
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: gameImporter.importing || gameImporter.status.length > 0
                    text: gameImporter.importing
                        ? "Adding game " + (gameImporter.completedCount + 1) + " of " + gameImporter.totalCount
                            + (gameImporter.currentName.length > 0 ? " · " + gameImporter.currentName : "")
                        : gameImporter.status
                    color: theme.textMuted
                    font.pixelSize: 12.5 * theme.fontScale
                    elide: Text.ElideRight
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 14
                    Item { Layout.fillWidth: true }
                    SetupButton {
                        text: "\u2190  Back"
                        enabled: !gameImporter.importing
                        onClicked: setup.goBack()
                    }
                    SetupButton {
                        id: continueButton
                        text: "Continue"
                        highlighted: true
                        onClicked: window.firstRunStep = 3
                    }
                }
            }

            // ---- 4. Ready ----
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width, 640)
                visible: setup.step === 3
                spacing: 14
                Image {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 120
                    Layout.preferredHeight: 120
                    Layout.bottomMargin: 12
                    source: "qrc:/qt/qml/RecompStation/assets/logo/recompstation-mark.svg"
                    sourceSize: Qt.size(240, 240)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    Accessible.ignored: true
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "You're all set"
                    color: theme.textPrimary
                    font.pixelSize: 32 * theme.fontScale
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: (gameImporter.importing
                            ? "Your games are still being added; they appear in the Library as they arrive. "
                            : "")
                        + "Add more games any time from Settings › Library, or drop files onto RecompStation."
                    color: theme.textSecondary
                    font.pixelSize: 15 * theme.fontScale
                    wrapMode: Text.Wrap
                }
                // Where the library is, and a way to open it.
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "Your library: " + platformManager.displayPath(platformManager.libraryDirectory)
                        + (Qt.platform.os === "windows" ? " (pinned to Quick access in File Explorer)" : "")
                    color: theme.textMuted
                    font.pixelSize: 13 * theme.fontScale
                    wrapMode: Text.Wrap
                }
                SetupButton {
                    Layout.alignment: Qt.AlignHCenter
                    text: Qt.platform.os === "windows" ? "Open in File Explorer" : "Open folder"
                    onClicked: Qt.openUrlExternally(window.fileUrl(platformManager.libraryDirectory))
                }
                SetupButton {
                    id: finishButton
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 10
                    text: "Go to my library"
                    highlighted: true
                    onClicked: window.finishFirstRun()
                }
            }
        }

        // No hint bar in first-time setup: its buttons say what to do
        // (approved 2026-12-18). Esc and B go back a step.
        Keys.onPressed: function(event) {
            if ((event.key === Qt.Key_Escape || event.key === Qt.Key_Back)
                    && !(window.activeFocusItem instanceof TextInput)) {
                setup.goBack()
                event.accepted = true
            }
        }
    }
}
