import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// New games turned up in the games folder. "ask": the question, with a count
// per system, Yes / No and "Do not ask again". "importing" (after Yes) and
// "wait" (Yes remembered): one overlay from found to ready (mockup
// New-Games-Overlay, user 2027-01-01), its heading and three steps following
// along: "Adding N new games", then "Getting covers and game info" (with a
// count), then "N new games added" before it closes by itself. The Library
// behind it redraws once, at the end. Main.qml decides what each answer does.
Popup {
    id: overlay

    // "ask", "importing" or "wait".
    property string mode: "ask"
    // [{ name, count }] per system, and the total.
    property var systems: []
    property int total: 0
    // While importing: "adding", "info" or "done", and a line of progress.
    property string phase: "adding"
    property string progress: ""
    // 0..1 across adding (by system scanned) and info (by game looked up).
    property real scanFraction: 0
    readonly property bool importing: mode !== "ask"
    readonly property real fraction: phase === "done" ? 1
        : phase === "info"
            ? 0.5 + 0.5 * (metadataMatcher.totalCount > 0
                ? metadataMatcher.completedCount / metadataMatcher.totalCount : 0)
        : 0.05 + 0.45 * scanFraction
    // "GBA 2, SNES 1".
    readonly property string systemsSummary: systems.map(s => s.name + " " + s.count).join(", ")
    property bool rememberChoice: false

    signal answered(bool importNow, bool remember)
    signal hideRequested()

    // B / Esc: No while asking; otherwise hide (the import keeps going).
    function back() {
        if (overlay.mode === "ask")
            overlay.answered(false, overlay.rememberChoice)
        else
            overlay.hideRequested()
    }
    function focusFirst() {
        Qt.callLater(function() {
            if (overlay.mode === "ask")
                yesButton.forceActiveFocus()
            else if (overlay.importing && overlay.phase !== "done")
                hideButton.forceActiveFocus()
            else
                panel.forceActiveFocus()
        })
    }
    onModeChanged: if (visible) focusFirst()

    parent: Overlay.overlay
    anchors.centerIn: parent
    z: 450
    width: Math.min(overlay.mode === "ask" ? 620 : 540,
                    (parent ? parent.width : 620) - 48)
    modal: true
    dim: true
    focus: true
    padding: 0
    closePolicy: Popup.NoAutoClose
    onOpened: {
        uiSounds.play("menu")
        focusFirst()
    }

    Overlay.modal: Rectangle { color: Qt.rgba(0.02, 0.03, 0.05, 0.66) }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: settingsManager.reducedMotion ? 0 : 160; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: settingsManager.reducedMotion ? 0 : 120 }
    }

    background: Rectangle {
        radius: 18
        color: theme.surface
        border.color: theme.divider
        border.width: 1
    }

    contentItem: FocusScope {
        id: panel
        implicitHeight: content.implicitHeight + 56
        Keys.onEscapePressed: function(event) {
            event.accepted = true
            uiSounds.play("back")
            overlay.back()
        }
        Keys.onReturnPressed: function(event) {
            event.accepted = true
            const focused = window.focusedActionItem(window.activeFocusItem)
            if (focused && typeof focused.click === "function")
                focused.click()
        }

        ColumnLayout {
            id: content
            anchors.fill: parent
            anchors.margins: 28
            spacing: 12

            // The spinner turns on the render thread, so it keeps moving even
            // while the interface is busy adding games.
            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 64
                Layout.preferredHeight: 64
                visible: overlay.importing && overlay.phase !== "done"
                running: overlay.visible && visible
                palette.dark: theme.accent
            }
            // Done: a tick in place of the spinner.
            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 60
                Layout.preferredHeight: 60
                Layout.topMargin: 2
                Layout.bottomMargin: 2
                visible: overlay.importing && overlay.phase === "done"
                radius: width / 2
                color: theme.success
                Label {
                    anchors.centerIn: parent
                    text: "✓"
                    color: theme.windowBackground
                    font.pixelSize: 30
                    font.bold: true
                }
            }

            Label {
                Layout.fillWidth: true
                Layout.topMargin: overlay.mode === "ask" ? 0 : 8
                horizontalAlignment: overlay.mode === "ask" ? Text.AlignLeft : Text.AlignHCenter
                text: overlay.mode === "ask" ? "New games have been detected in your library"
                    : overlay.phase === "info" ? "Getting covers and game info"
                    : overlay.phase === "done"
                        ? (overlay.total === 1 ? "1 new game added" : overlay.total + " new games added")
                    : (overlay.total === 1 ? "Adding 1 new game" : "Adding " + overlay.total + " new games")
                color: theme.textPrimary
                font.pixelSize: 22 * theme.fontScale
                font.bold: true
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: overlay.mode === "ask" ? Text.AlignLeft : Text.AlignHCenter
                visible: text.length > 0
                text: overlay.mode === "ask"
                    ? "Would you like to import them now? RecompStation adds them and fetches their covers and info."
                    : ""
                color: theme.textSecondary
                font.pixelSize: 14 * theme.fontScale
                wrapMode: Text.Wrap
            }

            // Ask: how many per system.
            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 4
                visible: overlay.mode === "ask"
                radius: 12
                color: theme.windowBackground
                border.color: theme.divider
                implicitHeight: systemColumn.implicitHeight + 24
                ColumnLayout {
                    id: systemColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 12
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 4
                    Repeater {
                        model: overlay.systems
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                text: modelData.name
                                color: theme.textSecondary
                                font.pixelSize: 13.5 * theme.fontScale
                            }
                            Label {
                                text: modelData.count
                                color: theme.textPrimary
                                font.pixelSize: 13.5 * theme.fontScale
                                font.bold: true
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        visible: overlay.systems.length > 1
                        implicitHeight: 1
                        color: theme.divider
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: overlay.systems.length > 1
                        Label {
                            Layout.fillWidth: true
                            text: "In total"
                            color: theme.textSecondary
                            font.pixelSize: 13.5 * theme.fontScale
                        }
                        Label {
                            text: overlay.total + (overlay.total === 1 ? " game" : " games")
                            color: theme.textPrimary
                            font.pixelSize: 13.5 * theme.fontScale
                            font.bold: true
                        }
                    }
                }
            }

            // Ask: remember the answer.
            Button {
                id: rememberButton
                Layout.topMargin: 4
                visible: overlay.mode === "ask"
                activeFocusOnTab: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.CheckBox
                Accessible.checkable: true
                Accessible.checked: overlay.rememberChoice
                Accessible.name: "Do not ask again"
                onClicked: overlay.rememberChoice = !overlay.rememberChoice
                leftPadding: 6
                rightPadding: 10
                topPadding: 6
                bottomPadding: 6
                background: Rectangle {
                    radius: 8
                    color: rememberButton.activeFocus ? theme.elevatedSurface : "transparent"
                    border.width: rememberButton.activeFocus ? 2 : 0
                    border.color: theme.accent
                }
                contentItem: Row {
                    spacing: 10
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 20
                        height: 20
                        radius: 6
                        color: overlay.rememberChoice ? theme.accent : "transparent"
                        border.width: 2
                        border.color: overlay.rememberChoice ? theme.accent : theme.textMuted
                        Label {
                            anchors.centerIn: parent
                            visible: overlay.rememberChoice
                            text: "✓"
                            color: theme.accentText
                            font.pixelSize: 12 * theme.fontScale
                            font.bold: true
                        }
                    }
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Do not ask again"
                        color: theme.textPrimary
                        font.pixelSize: 13.5 * theme.fontScale
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 36
                visible: overlay.mode === "ask"
                text: "With Yes, new games are then imported by themselves; with No, they wait until you press Scan now. You can change it in Settings › Library › Scanning."
                color: theme.textMuted
                font.pixelSize: 12 * theme.fontScale
                wrapMode: Text.Wrap
            }

            // Importing: the steps.
            ColumnLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 6
                visible: overlay.importing
                spacing: 6
                Repeater {
                    model: [
                        { key: "found", text: (overlay.total === 1 ? "1 new game found" : overlay.total + " new games found")
                              + (overlay.systemsSummary.length > 0 ? " · " + overlay.systemsSummary : "") },
                        { key: "adding", text: overlay.phase === "adding"
                              ? (overlay.progress.length > 0 ? "Adding them to your library · " + overlay.progress
                                                             : "Adding them to your library")
                              : "Added to your library" },
                        { key: "info", text: overlay.phase === "info" && metadataMatcher.totalCount > 0
                              ? "Covers and game info · " + Math.min(metadataMatcher.completedCount, metadataMatcher.totalCount)
                                  + " of " + metadataMatcher.totalCount
                              : "Covers and game info" }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        readonly property bool done: modelData.key === "found" || overlay.phase === "done"
                            || (modelData.key === "adding" && overlay.phase === "info")
                        readonly property bool current: modelData.key === overlay.phase
                        spacing: 10
                        Label {
                            Layout.preferredWidth: 18
                            horizontalAlignment: Text.AlignHCenter
                            text: parent.done ? "✓" : parent.current ? "●" : "○"
                            color: parent.done ? theme.success : parent.current ? theme.accent : theme.textMuted
                            font.pixelSize: 13 * theme.fontScale
                            font.bold: true
                        }
                        Label {
                            Layout.maximumWidth: 380
                            text: modelData.text
                            color: parent.current ? theme.textPrimary : theme.textSecondary
                            font.pixelSize: 13.5 * theme.fontScale
                            elide: Text.ElideRight
                        }
                    }
                }
            }
            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 8
                Layout.preferredWidth: 320
                Layout.preferredHeight: 4
                visible: overlay.importing
                radius: 2
                color: Qt.rgba(theme.textPrimary.r, theme.textPrimary.g, theme.textPrimary.b, 0.12)
                Rectangle {
                    height: parent.height
                    radius: parent.radius
                    width: Math.max(parent.height, parent.width * Math.max(0, Math.min(1, overlay.fraction)))
                    color: overlay.phase === "done" ? theme.success : theme.accent
                    Behavior on width {
                        enabled: !settingsManager.reducedMotion
                        NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 6
                horizontalAlignment: Text.AlignHCenter
                visible: overlay.importing
                text: overlay.phase === "done" ? "Closes by itself in a moment."
                    : "It keeps going in the background if you hide it. The Library refreshes once, when it's done."
                color: theme.textMuted
                font.pixelSize: 12 * theme.fontScale
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 10
                visible: overlay.mode === "ask" || overlay.phase !== "done"
                spacing: 16
                Item { Layout.fillWidth: overlay.importing }
                PromptChoiceButton {
                    id: yesButton
                    visible: overlay.mode === "ask"
                    primary: true
                    text: "Yes, import them"
                    KeyNavigation.right: noButton
                    KeyNavigation.up: rememberButton
                    onClicked: overlay.answered(true, overlay.rememberChoice)
                }
                PromptChoiceButton {
                    id: noButton
                    visible: overlay.mode === "ask"
                    text: "No"
                    KeyNavigation.left: yesButton
                    KeyNavigation.up: rememberButton
                    onClicked: overlay.answered(false, overlay.rememberChoice)
                }
                SettingsButton {
                    id: hideButton
                    visible: overlay.importing
                    prominentFocus: true
                    text: "Hide"
                    onClicked: overlay.hideRequested()
                }
                Item { Layout.fillWidth: true }
            }
        }
    }
}
