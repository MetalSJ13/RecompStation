import QtQuick
import QtQuick.Controls

// On-screen keyboard for Library search with a controller (mockup
// Nav-OnScreenKeyboard, approved 2026-12-30). It types into `target`, which
// keeps keyboard focus the whole time, so a physical keyboard still works
// and the keys never take focus themselves. Main.qml routes the controller
// to it while it is open: A types the focused key, X deletes, Y adds a
// space, LB / RB move the cursor, and B, R2 / RT or Menu are Done (user,
// 2026-12-30). Search ignores case and punctuation, so there is no Shift
// or symbols page. The text is repeated above the keys with a clear
// cursor, since the header's field is small from across the room.
Item {
    id: keyboard

    property Item target: null
    // Open or closing. While it fades out it is still visible, so Main.qml
    // routes the controller by `shown`, not `visible`.
    property bool shown: false
    // The focused key: a row and a column in `rows`.
    property int row: 1
    property int column: 0

    // Done, or Up from the top row: go to the results.
    signal doneRequested()

    // Interface scale already applies to the whole window. Keys also follow
    // Text size, so large labels keep their room, but never grow past 90%
    // of the window's width or 62% of its height.
    readonly property real sizeScale: Math.max(0.6, Math.min(theme.fontScale,
        parent ? parent.width * 0.9 / 828 : 1,
        parent ? parent.height * 0.62 / 414 : 1))
    readonly property int keyWidth: Math.round(72 * sizeScale)
    readonly property int keyHeight: Math.round(54 * sizeScale)
    readonly property int gap: Math.round(8 * sizeScale)
    // Every key is one or more units wide; one unit is a key plus its gap.
    readonly property int unit: keyWidth + gap
    readonly property int textRowHeight: Math.round(52 * sizeScale)
    readonly property var rows: [
        "1234567890".split("").map(c => ({ label: c, value: c, units: 1 })),
        "qwertyuiop".split("").map(c => ({ label: c, value: c, units: 1 })),
        "asdfghjkl'".split("").map(c => ({ label: c, value: c, units: 1 })),
        "zxcvbnm-.:".split("").map(c => ({ label: c, value: c, units: 1 })),
        [
            { label: "Clear", action: "clear", units: 2 },
            { label: "Space", action: "space", units: 4 },
            { label: "⌫ Delete", action: "delete", units: 2 },
            { label: "Done ↑", action: "done", units: 2 }
        ]
    ]

    // Rises and fades in; sinks and fades out a little faster.
    visible: shown || opacity > 0
    enabled: shown
    opacity: shown ? 1 : 0
    Behavior on opacity {
        enabled: !settingsManager.reducedMotion
        NumberAnimation { duration: keyboard.shown ? 200 : 140; easing.type: Easing.OutCubic }
    }
    transform: Translate {
        y: keyboard.shown ? 0 : Math.round(36 * keyboard.sizeScale)
        Behavior on y {
            enabled: !settingsManager.reducedMotion
            NumberAnimation { duration: keyboard.shown ? 220 : 140; easing.type: Easing.OutCubic }
        }
    }
    width: 10 * unit - gap + 36
    height: textRowHeight + gap * 3 + rows.length * (keyHeight + gap) - gap + 36

    function open() {
        row = 1
        column = 0
        shown = true
    }

    function keyCenter(rowIndex, columnIndex) {
        const keys = rows[rowIndex]
        let start = 0
        for (let i = 0; i < columnIndex; ++i)
            start += keys[i].units
        return start * unit + (keys[columnIndex].units * unit - gap) / 2
    }

    // The key in `rowIndex` closest to the horizontal centre `x`.
    function nearestColumn(rowIndex, x) {
        let best = 0
        let bestDistance = Number.POSITIVE_INFINITY
        for (let i = 0; i < rows[rowIndex].length; ++i) {
            const distance = Math.abs(keyCenter(rowIndex, i) - x)
            if (distance < bestDistance) {
                bestDistance = distance
                best = i
            }
        }
        return best
    }

    // Left and right wrap inside a row; Down from the bottom row returns
    // to the top; Up from the top row goes to the results.
    function navigate(direction) {
        const count = rows[row].length
        if (direction === "left") {
            column = (column - 1 + count) % count
        } else if (direction === "right") {
            column = (column + 1) % count
        } else if (direction === "up" || direction === "down") {
            if (direction === "up" && row === 0) {
                doneRequested()
                return
            }
            const x = keyCenter(row, column)
            row = direction === "down" ? (row + 1) % rows.length : row - 1
            column = nearestColumn(row, x)
        }
        uiSounds.play("move")
    }

    function insert(text) {
        if (!target)
            return
        const position = target.cursorPosition
        target.text = target.text.slice(0, position) + text + target.text.slice(position)
        target.cursorPosition = position + text.length
        // Glass key sounds (approved 2026-12-30); a physical keyboard
        // types straight into the field and stays silent.
        uiSounds.play(text === " " ? "type-space" : "type")
    }

    // Deletes the letter before the cursor; false when there was none.
    function deleteBack() {
        if (!target || target.cursorPosition === 0)
            return target && target.text.length > 0
        const position = target.cursorPosition
        target.text = target.text.slice(0, position - 1) + target.text.slice(position)
        target.cursorPosition = position - 1
        uiSounds.play("type-delete")
        return true
    }

    function moveCursor(delta) {
        if (target)
            target.cursorPosition = Math.max(0, Math.min(target.text.length,
                target.cursorPosition + delta))
    }

    function pressKey(rowIndex, columnIndex) {
        const key = rows[rowIndex][columnIndex]
        if (key.value !== undefined)
            insert(key.value)
        else if (key.action === "space")
            insert(" ")
        else if (key.action === "delete")
            deleteBack()
        else if (key.action === "clear" && target && target.text.length > 0) {
            target.text = ""
            uiSounds.play("type-delete")
        }
        else if (key.action === "done")
            doneRequested()
    }

    function press() {
        pressKey(row, column)
    }

    Rectangle {
        anchors.fill: parent
        radius: 20
        color: Qt.rgba(theme.sidebarBackground.r, theme.sidebarBackground.g,
                       theme.sidebarBackground.b, 0.96)
        border.color: theme.divider
    }

    // Clicks on the panel's gaps should not reach the Library behind it.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
    }

    Column {
        anchors.centerIn: parent
        spacing: keyboard.gap

        // What has been typed, with the cursor LB / RB move.
        Rectangle {
            width: 10 * keyboard.unit - keyboard.gap
            height: keyboard.textRowHeight
            radius: height / 2
            color: theme.surface
            border.color: theme.accent
            border.width: 2

            Row {
                id: typedRow
                anchors.left: parent.left
                anchors.leftMargin: 22
                anchors.verticalCenter: parent.verticalCenter
                readonly property string typed: keyboard.target ? keyboard.target.text : ""
                readonly property int cursor: keyboard.target ? keyboard.target.cursorPosition : 0
                spacing: 1

                Label {
                    visible: typedRow.typed.length === 0
                    text: "Search games"
                    color: theme.textMuted
                    font.pixelSize: 20 * keyboard.sizeScale
                }
                Label {
                    text: typedRow.typed.slice(0, typedRow.cursor)
                    color: theme.textPrimary
                    font.pixelSize: 20 * keyboard.sizeScale
                    font.weight: Font.DemiBold
                }
                Rectangle {
                    id: caret
                    width: 2
                    height: 26 * keyboard.sizeScale
                    anchors.verticalCenter: parent.verticalCenter
                    color: theme.accent
                    SequentialAnimation on opacity {
                        running: keyboard.shown && !settingsManager.reducedMotion
                        loops: Animation.Infinite
                        NumberAnimation { to: 1; duration: 0 }
                        PauseAnimation { duration: 530 }
                        NumberAnimation { to: 0.15; duration: 120 }
                        PauseAnimation { duration: 400 }
                        NumberAnimation { to: 1; duration: 120 }
                    }
                }
                Label {
                    text: typedRow.typed.slice(typedRow.cursor)
                    color: theme.textPrimary
                    font.pixelSize: 20 * keyboard.sizeScale
                    font.weight: Font.DemiBold
                }
            }
        }

        Item { width: 1; height: keyboard.gap }

        Repeater {
            model: keyboard.rows.length
            delegate: Row {
                id: keyRow
                required property int index
                readonly property int rowIndex: index
                spacing: keyboard.gap

                Repeater {
                    model: keyboard.rows[keyRow.rowIndex]
                    delegate: Rectangle {
                        id: key
                        required property var modelData
                        required property int index
                        readonly property bool focused: keyboard.row === keyRow.rowIndex
                            && keyboard.column === index
                        readonly property bool done: modelData.action === "done"
                        width: modelData.units * keyboard.unit - keyboard.gap
                        height: keyboard.keyHeight
                        radius: 10
                        // Focus: a white key in Dark; in Light (where the main
                        // text colour is near-black) a raised white key with the
                        // accent ring instead of a black one.
                        color: focused ? (theme.light ? theme.elevatedSurface : theme.textPrimary)
                            : done ? theme.accent
                            : keyMouse.containsMouse ? theme.controlHover : theme.controlBackground
                        border.width: focused ? 3 : 0
                        border.color: theme.accent
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.label

                        Label {
                            anchors.centerIn: parent
                            text: key.modelData.label
                            color: key.focused ? (theme.light ? theme.textPrimary : theme.windowBackground)
                                : key.done ? theme.accentText : theme.textPrimary
                            font.pixelSize: (key.modelData.units > 1 ? 16 : 19) * keyboard.sizeScale
                            font.bold: true
                        }

                        MouseArea {
                            id: keyMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: {
                                keyboard.row = keyRow.rowIndex
                                keyboard.column = key.index
                                keyboard.pressKey(keyRow.rowIndex, key.index)
                            }
                        }
                    }
                }
            }
        }
    }
}
