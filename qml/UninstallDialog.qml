import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Uninstall one launcher or several, choosing what to keep of the files
// each one made: its saves, its saves and the game data it made, or
// nothing. Copies of the player's game in a launcher's folder are removed
// whatever is chosen; the game in the library is never touched. "Keep my
// saves" is only offered where RecompStation knows where the launcher keeps
// them. Like ConfirmDialog, it holds the controller and keyboard until it
// is answered; B / Esc cancels, and the safe choice is focused first.
Popup {
    id: dialog

    // One entry per launcher: projectId, name, savesKnown, savesElsewhere
    // (where it keeps its saves outside its folder, or ""), copiesBytes,
    // savesBytes, otherBytes, packagedBytes.
    property var entries: []
    // projectId → "saves" | "all" | "nothing".
    property var choices: ({})
    readonly property bool several: entries.length > 1

    signal accepted(var choices)
    signal rejected()

    function defaultChoice(entry) {
        return entry.savesKnown ? "saves" : "all"
    }
    function choiceOf(entry) {
        return dialog.choices[entry.projectId] || defaultChoice(entry)
    }
    function setChoice(entry, choice) {
        if (choice === "saves" && !entry.savesKnown)
            return
        const next = Object.assign({}, dialog.choices)
        next[entry.projectId] = choice
        dialog.choices = next
    }
    // Left / right in the list of several.
    // Saves outside its folder: uninstalling can't remove them, so
    // "Remove everything" isn't offered.
    function choicesFor(entry) {
        return entry.savesElsewhere ? ["saves", "all"]
             : entry.savesKnown ? ["saves", "all", "nothing"] : ["all", "nothing"]
    }
    function stepChoice(entry, step) {
        const order = choicesFor(entry)
        const index = order.indexOf(choiceOf(entry))
        setChoice(entry, order[(index + step + order.length) % order.length])
        uiSounds.play("cycle")
    }
    function madeBytes(entry) {
        return Number(entry.savesBytes || 0) + Number(entry.otherBytes || 0)
    }
    function freedBytes(entry, choice) {
        const base = Number(entry.packagedBytes || 0) + Number(entry.copiesBytes || 0)
        if (choice === "saves")
            return base + Number(entry.otherBytes || 0)
        if (choice === "nothing")
            return base + madeBytes(entry)
        return base
    }
    function totalFreed() {
        let sum = 0
        for (const entry of dialog.entries)
            sum += freedBytes(entry, choiceOf(entry))
        return sum
    }
    function choiceLabel(choice) {
        return choice === "saves" ? "Keep my saves"
             : choice === "nothing" ? "Remove everything" : "Keep saves and game data"
    }

    function accept() {
        const result = {}
        for (const entry of dialog.entries)
            result[entry.projectId] = choiceOf(entry)
        dialog.close()
        dialog.accepted(result)
    }
    function reject() {
        dialog.close()
        dialog.rejected()
    }
    // B / Esc.
    function back() {
        reject()
    }
    function focusFirst() {
        Qt.callLater(function() {
            if (dialog.several)
                launcherList.focusRow(0)
            else if (optionsColumn.visible)
                optionRepeater.itemAt(Math.max(0, ["saves", "all", "nothing"].indexOf(choiceOf(dialog.entries[0])))).forceActiveFocus()
            else
                cancelButton.forceActiveFocus()
        })
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    z: 500
    width: Math.min(several ? 740 : 660, (parent ? parent.width : 660) - 48)
    modal: true
    dim: true
    focus: true
    padding: 0
    closePolicy: Popup.NoAutoClose
    onAboutToShow: dialog.choices = ({})
    onOpened: {
        uiSounds.play("menu")
        focusFirst()
    }

    Overlay.modal: Rectangle { color: Qt.rgba(0.02, 0.03, 0.05, 0.62) }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: settingsManager.reducedMotion ? 0 : 160; easing.type: Easing.OutCubic }
        NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: settingsManager.reducedMotion ? 0 : 200; easing.type: Easing.OutCubic }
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
        implicitHeight: content.implicitHeight + 52
        Keys.onEscapePressed: function(event) {
            event.accepted = true
            uiSounds.play("back")
            dialog.reject()
        }

        ColumnLayout {
            id: content
            anchors.fill: parent
            anchors.margins: 28
            spacing: 12

            Label {
                Layout.fillWidth: true
                text: dialog.several
                      ? "Uninstall " + dialog.entries.length + " launchers?"
                      : "Uninstall " + (dialog.entries.length ? dialog.entries[0].name : "") + "?"
                color: theme.textPrimary
                font.pixelSize: 22 * theme.fontScale
                font.bold: true
                wrapMode: Text.Wrap
            }
            Label {
                Layout.fillWidth: true
                color: theme.textSecondary
                font.pixelSize: 14 * theme.fontScale
                lineHeight: 1.15
                wrapMode: Text.Wrap
                text: {
                    if (dialog.several)
                        return "Copies of your games in their folders are removed. The games in your library aren't touched. Choose what to keep for each."
                    const entry = dialog.entries.length ? dialog.entries[0] : null
                    if (!entry)
                        return ""
                    let text = Number(entry.copiesBytes) > 0
                        ? "Copies of your game in its folder are removed (" + window.formatBytes(entry.copiesBytes) + "). The game in your library isn't touched."
                        : "The game in your library isn't touched."
                    if (dialog.madeBytes(entry) <= 0)
                        text += " It didn't make any other files, so this frees " + window.formatBytes(dialog.freedBytes(entry, "all")) + "."
                    return text
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: !dialog.several && dialog.entries.length === 1 && !!dialog.entries[0].savesElsewhere
                implicitHeight: elsewhereLabel.implicitHeight + 20
                radius: 12
                color: theme.windowBackground
                border.color: theme.divider
                border.width: 1
                Label {
                    id: elsewhereLabel
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    wrapMode: Text.Wrap
                    color: theme.textSecondary
                    font.pixelSize: 13 * theme.fontScale
                    textFormat: Text.StyledText
                    text: "<font color=\"" + theme.success + "\">✓</font>&nbsp;&nbsp;Its saves are kept outside its folder, in "
                          + (dialog.entries.length ? dialog.entries[0].savesElsewhere : "")
                          + ". Uninstalling doesn't touch them, whichever you choose."
                }
            }

            Label {
                Layout.topMargin: 4
                visible: dialog.several || optionsColumn.visible
                text: "WHAT TO KEEP"
                color: theme.textMuted
                font.pixelSize: 11 * theme.fontScale
                font.bold: true
                font.letterSpacing: 1.4
            }

            // One launcher: three choices, up and down.
            ColumnLayout {
                id: optionsColumn
                Layout.fillWidth: true
                spacing: 8
                visible: !dialog.several && dialog.entries.length === 1 && dialog.madeBytes(dialog.entries[0]) > 0

                Repeater {
                    id: optionRepeater
                    // Saves outside its folder: no "Remove everything".
                    // Saves not known: "Keep my saves" shows, greyed out.
                    model: dialog.entries.length !== 1 ? []
                         : dialog.entries[0].savesElsewhere ? ["saves", "all"] : ["saves", "all", "nothing"]
                    delegate: Rectangle {
                        id: option
                        required property string modelData
                        required property int index
                        readonly property var entry: dialog.entries.length ? dialog.entries[0] : ({})
                        readonly property bool available: modelData !== "saves" || entry.savesKnown === true
                        readonly property bool chosen: dialog.entries.length > 0 && dialog.choiceOf(entry) === modelData
                        Layout.fillWidth: true
                        implicitHeight: optionRow.implicitHeight + 24
                        radius: 12
                        activeFocusOnTab: true
                        color: activeFocus ? theme.controlHover : theme.windowBackground
                        border.width: activeFocus ? 2 : 1
                        border.color: activeFocus || chosen ? theme.accent : theme.divider
                        opacity: available ? 1 : 0.55
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: dialog.choiceLabel(modelData)
                        Accessible.checked: chosen

                        function choose() {
                            if (!available)
                                return
                            dialog.setChoice(entry, modelData)
                            uiSounds.play("select")
                        }
                        // A on a controller.
                        function click() {
                            choose()
                        }
                        Keys.onUpPressed: function(event) {
                            event.accepted = true
                            if (index > 0)
                                optionRepeater.itemAt(index - 1).forceActiveFocus()
                        }
                        Keys.onDownPressed: function(event) {
                            event.accepted = true
                            if (index < optionRepeater.count - 1)
                                optionRepeater.itemAt(index + 1).forceActiveFocus()
                            else
                                confirmButton.forceActiveFocus()
                        }
                        Keys.onReturnPressed: function(event) { event.accepted = true; choose() }
                        Keys.onEnterPressed: function(event) { event.accepted = true; choose() }
                        Keys.onSpacePressed: function(event) { event.accepted = true; choose() }
                        onActiveFocusChanged: if (activeFocus) uiSounds.play("move")

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: option.available ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                option.forceActiveFocus()
                                option.choose()
                            }
                        }

                        RowLayout {
                            id: optionRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 14

                            Rectangle {
                                Layout.alignment: Qt.AlignTop
                                Layout.topMargin: 1
                                width: 20
                                height: 20
                                radius: 10
                                color: "transparent"
                                border.width: 2
                                border.color: option.chosen ? theme.accent : theme.textMuted
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 10
                                    height: 10
                                    radius: 5
                                    color: theme.accent
                                    visible: option.chosen
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                Label {
                                    Layout.fillWidth: true
                                    text: dialog.choiceLabel(option.modelData)
                                    color: theme.textPrimary
                                    font.pixelSize: 14 * theme.fontScale
                                    font.bold: true
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    lineHeight: 1.1
                                    wrapMode: Text.Wrap
                                    text: {
                                        const e = option.entry
                                        if (!e || !e.projectId)
                                            return ""
                                        if (option.modelData === "saves")
                                            return e.savesKnown
                                                ? "Removes the game data it made from your game (" + window.formatBytes(e.otherBytes) + "). It makes it again if you install it again."
                                                : "Not available yet: RecompStation doesn't know where this launcher keeps its saves, so it can't keep them apart from the game data."
                                        if (option.modelData === "all")
                                            return e.savesKnown
                                                ? "Installing again picks up where you left off, without making the game data again."
                                                : "Everything else it made (" + window.formatBytes(dialog.madeBytes(e)) + ") is set aside, and comes back if you install it again."
                                        return e.savesKnown
                                            ? "Your saves (" + window.formatBytes(e.savesBytes) + ") are deleted too and can't be brought back."
                                            : "Saves are deleted with the game data and can't be brought back."
                                    }
                                }
                            }
                            Label {
                                Layout.alignment: Qt.AlignTop
                                Layout.maximumWidth: 150 * theme.fontScale
                                visible: option.available
                                // Uninstalling removes the launcher too.
                                text: "Frees " + window.formatBytes(dialog.freedBytes(option.entry, option.modelData))
                                      + ", the launcher included"
                                horizontalAlignment: Text.AlignRight
                                wrapMode: Text.Wrap
                                color: theme.textMuted
                                font.pixelSize: 12.5 * theme.fontScale
                            }
                        }
                    }
                }
            }

            // Several launchers: one row each, left and right change its choice.
            ListView {
                id: launcherList
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 360)
                visible: dialog.several
                clip: true
                spacing: 8
                model: dialog.several ? dialog.entries : []
                boundsBehavior: Flickable.StopAtBounds
                function focusRow(index) {
                    const item = launcherList.itemAtIndex(index)
                    if (item) {
                        launcherList.positionViewAtIndex(index, ListView.Contain)
                        item.forceActiveFocus()
                    }
                }

                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool current: activeFocus
                    width: launcherList.width
                    activeFocusOnTab: true
                    Accessible.role: Accessible.ListItem
                    Accessible.name: modelData.name + ": " + dialog.choiceLabel(dialog.choiceOf(modelData))
                    // Left / right on a controller change the choice (the
                    // window's value-stepper handling), A steps it on.
                    readonly property bool canStepBack: true
                    function stepValue(step) {
                        if (dialog.madeBytes(modelData) > 0)
                            dialog.stepChoice(modelData, step)
                    }
                    function click() {
                        stepValue(1)
                    }
                    onActiveFocusChanged: if (activeFocus) {
                        launcherList.currentIndex = index
                        launcherList.positionViewAtIndex(index, ListView.Contain)
                    }
                    Keys.onLeftPressed: function(event) { event.accepted = true; stepValue(-1) }
                    Keys.onRightPressed: function(event) { event.accepted = true; stepValue(1) }
                    Keys.onReturnPressed: function(event) { event.accepted = true; stepValue(1) }
                    Keys.onEnterPressed: function(event) { event.accepted = true; stepValue(1) }
                    Keys.onUpPressed: function(event) {
                        event.accepted = true
                        if (index > 0) {
                            launcherList.focusRow(index - 1)
                            uiSounds.play("move")
                        }
                    }
                    Keys.onDownPressed: function(event) {
                        event.accepted = true
                        if (index < launcherList.count - 1) {
                            launcherList.focusRow(index + 1)
                            uiSounds.play("move")
                        } else {
                            confirmButton.forceActiveFocus()
                        }
                    }
                    implicitHeight: rowLayout.implicitHeight + 20
                    radius: 12
                    color: current ? theme.controlHover : theme.windowBackground
                    border.width: current ? 2 : 1
                    border.color: current ? theme.accent : theme.divider

                    RowLayout {
                        id: rowLayout
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 14
                        anchors.rightMargin: 10
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                Layout.fillWidth: true
                                text: row.modelData.name
                                color: theme.textPrimary
                                font.pixelSize: 14 * theme.fontScale
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                color: theme.textMuted
                                font.pixelSize: 12 * theme.fontScale
                                elide: Text.ElideRight
                                text: dialog.madeBytes(row.modelData) <= 0
                                      ? "It made no other files"
                                      : row.modelData.savesElsewhere
                                        ? "Saves kept outside its folder · game data " + window.formatBytes(dialog.madeBytes(row.modelData))
                                      : row.modelData.savesKnown
                                        ? "Saves " + window.formatBytes(row.modelData.savesBytes) + " · game data " + window.formatBytes(row.modelData.otherBytes)
                                        : "Saves location not known · " + window.formatBytes(dialog.madeBytes(row.modelData)) + " it made"
                            }
                        }
                        Rectangle {
                            visible: dialog.madeBytes(row.modelData) > 0
                            Layout.preferredWidth: 260
                            Layout.preferredHeight: 34
                            radius: 9
                            color: theme.controlBackground
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 4
                                anchors.rightMargin: 4
                                spacing: 4
                                Label {
                                    text: "◀"
                                    color: theme.accent
                                    Layout.preferredWidth: 22
                                    horizontalAlignment: Text.AlignHCenter
                                    MouseArea {
                                        anchors.fill: parent
                                        anchors.margins: -6
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: dialog.stepChoice(row.modelData, -1)
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: dialog.choiceLabel(dialog.choiceOf(row.modelData))
                                    color: theme.textPrimary
                                    font.pixelSize: 13 * theme.fontScale
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Label {
                                    text: "▶"
                                    color: theme.accent
                                    Layout.preferredWidth: 22
                                    horizontalAlignment: Text.AlignHCenter
                                    MouseArea {
                                        anchors.fill: parent
                                        anchors.margins: -6
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: dialog.stepChoice(row.modelData, 1)
                                    }
                                }
                            }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        z: -1
                        onClicked: row.forceActiveFocus()
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: dialog.several
                color: theme.textMuted
                font.pixelSize: 12.5 * theme.fontScale
                wrapMode: Text.Wrap
                text: "This frees " + window.formatBytes(dialog.totalFreed())
                      + ", the launchers included. Files you keep are set aside and come back if you install again. \"Keep my saves\" only shows for launchers whose save locations RecompStation knows."
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8
                spacing: 16

                SettingsButton {
                    id: cancelButton
                    prominentFocus: true
                    text: dialog.several ? "Cancel" : "Keep the launcher"
                    KeyNavigation.right: confirmButton
                    Keys.onUpPressed: function(event) {
                        event.accepted = true
                        if (dialog.several)
                            launcherList.focusRow(Math.max(0, launcherList.currentIndex))
                        else if (optionsColumn.visible)
                            optionRepeater.itemAt(optionRepeater.count - 1).forceActiveFocus()
                    }
                    Keys.onReturnPressed: function(event) { event.accepted = true; clicked() }
                    Keys.onEnterPressed: function(event) { event.accepted = true; clicked() }
                    onClicked: dialog.reject()
                }
                Item { Layout.fillWidth: true }
                SettingsButton {
                    id: confirmButton
                    prominentFocus: true
                    danger: true
                    text: dialog.several ? "Uninstall " + dialog.entries.length + " launchers" : "Uninstall"
                    KeyNavigation.left: cancelButton
                    Keys.onUpPressed: function(event) {
                        event.accepted = true
                        if (dialog.several)
                            launcherList.focusRow(Math.max(0, launcherList.currentIndex))
                        else if (optionsColumn.visible)
                            optionRepeater.itemAt(optionRepeater.count - 1).forceActiveFocus()
                    }
                    Keys.onReturnPressed: function(event) { event.accepted = true; clicked() }
                    Keys.onEnterPressed: function(event) { event.accepted = true; clicked() }
                    onClicked: dialog.accept()
                }
            }
        }
    }
}
