import QtQuick
import QtQuick.Shapes

// The connected controller's picture (mockup Controller-Icons, user
// 2027-01-01): a filled drawing in theme colours, the same shapes as the
// hint bar's badge, larger. Used by Settings › Controller's card and its
// button test, where the parts whose input is in activeInputs light up.
// RecompStation's own generic shapes, without any maker's logo or design:
//   xbox, nintendo   offset sticks (left stick up top, d-pad below it)
//   playstation      the d-pad up top, both sticks side by side below
//   joycon-pair      two tall halves
//   generic          a plain pad: d-pad and four buttons, no sticks
//   keyboard         no controller: keyboard and mouse
Item {
    id: picture

    property string kind: "generic"
    property var activeInputs: []
    property color lineColor: theme.textSecondary
    property color accentColor: theme.accent
    property color litColor: theme.accentHover
    property color bodyColor: theme.surface
    property color partColor: theme.elevatedSurface

    implicitWidth: 120
    implicitHeight: 74

    function circle(cx, cy, r) {
        return "M " + (cx - r) + " " + cy + " A " + r + " " + r + " 0 1 0 " + (cx + r) + " " + cy
            + " A " + r + " " + r + " 0 1 0 " + (cx - r) + " " + cy + " Z"
    }
    function cross(cx, cy) {
        return "M " + (cx - 8) + " " + (cy - 2.5) + " h 5 v -5 h 6 v 5 h 5 v 6 h -5 v 5 h -6 v -5 h -5 Z"
    }
    function roundedRect(x, y, w, h, r) {
        return "M " + (x + r) + " " + y + " L " + (x + w - r) + " " + y + " A " + r + " " + r + " 0 0 1 " + (x + w) + " " + (y + r)
            + " L " + (x + w) + " " + (y + h - r) + " A " + r + " " + r + " 0 0 1 " + (x + w - r) + " " + (y + h)
            + " L " + (x + r) + " " + (y + h) + " A " + r + " " + r + " 0 0 1 " + x + " " + (y + h - r)
            + " L " + x + " " + (y + r) + " A " + r + " " + r + " 0 0 1 " + (x + r) + " " + y + " Z"
    }
    readonly property string padBody: "M 28 10 h 64 c 14 0 22 12 25 30 c 3 17 -3 30 -13 30 c -8 0 -12 -8 -18 -14 "
        + "H 34 c -6 6 -10 14 -18 14 C 6 70 0 57 3 40 C 6 22 14 10 28 10 Z"
    readonly property var leftStick: ["leftstick-click", "leftstick", "leftstick-up", "leftstick-down", "leftstick-left", "leftstick-right"]
    readonly property var rightStick: ["rightstick-click", "rightstick", "rightstick-up", "rightstick-down", "rightstick-left", "rightstick-right"]
    readonly property var dpadTokens: ["dpad-up", "dpad-down", "dpad-left", "dpad-right"]

    // Parts in drawing order: { path, role, tokens }. Roles: body (the
    // shell), part (a stick or button, filled), fill (filled in the line
    // colour: d-pads, small buttons), ring (a face button, ringed in the
    // accent), bottom (the bottom face button, filled in the accent) and key
    // (a keyboard key).
    readonly property var parts: {
        const list = []
        const add = function(path, role, tokens) { list.push({ path: path, role: role, tokens: tokens || [] }) }
        // Positional tokens, as SDL names them: y top, b right, a bottom, x left.
        const face = function(cx, cy, r) {
            add(circle(cx, cy - 8, r), "ring", ["y"])
            add(circle(cx + 8, cy, r), "ring", ["b"])
            add(circle(cx - 8, cy, r), "ring", ["x"])
            add(circle(cx, cy + 8, r), "bottom", ["a"])
        }
        const middle = function(y) {
            add(roundedRect(53, y, 5, 3, 1.5), "fill", ["back"])
            add(roundedRect(62, y, 5, 3, 1.5), "fill", ["start"])
        }
        switch (kind) {
        case "xbox":
        case "nintendo":
            add(padBody, "body")
            add(circle(30, 29, 7), "part", leftStick)
            add(cross(46, 44), "fill", dpadTokens)
            add(circle(74, 44, 7), "part", rightStick)
            face(90, 29, 3.6)
            middle(24)
            add(circle(60, 17, 2.2), "fill", ["guide"])
            break
        case "playstation":
            add(padBody, "body")
            add(cross(30, 33), "fill", dpadTokens)
            add(circle(46, 48, 7), "part", leftStick)
            add(circle(74, 48, 7), "part", rightStick)
            face(88, 33, 3.6)
            middle(24)
            add(circle(60, 36, 2.2), "fill", ["guide"])
            break
        case "joycon-pair":
            add(roundedRect(24, 6, 30, 66, 12), "body")
            add(roundedRect(66, 6, 30, 66, 12), "body")
            add(circle(39, 22, 7), "part", leftStick)
            add(circle(39, 39, 3), "part", ["dpad-up"])
            add(circle(46, 46, 3), "part", ["dpad-right"])
            add(circle(39, 53, 3), "part", ["dpad-down"])
            add(circle(32, 46, 3), "part", ["dpad-left"])
            add(circle(81, 46, 7), "part", rightStick)
            face(81, 22, 3)
            add(roundedRect(36, 62, 6, 2.6, 1.3), "fill", ["back"])
            add(roundedRect(78, 62, 6, 2.6, 1.3), "fill", ["start"])
            break
        case "keyboard":
            add(roundedRect(8, 18, 104, 40, 6), "body")
            for (let row = 0; row < 3; ++row)
                for (let key = 0; key < 8; ++key)
                    add(roundedRect(16 + key * 12, 26 + row * 10, 9, 7, 1.5), "key")
            break
        default:
            add(roundedRect(6, 16, 108, 44, 22), "body")
            add(cross(31, 38), "fill", dpadTokens)
            face(88, 38, 3.6)
            middle(36)
            break
        }
        return list
    }

    function isLit(tokens) {
        for (let i = 0; i < tokens.length; ++i) {
            if (picture.activeInputs.indexOf(tokens[i]) >= 0)
                return true
        }
        return false
    }

    readonly property real drawingScale: Math.min(width / 120, height / 74)
    // Lines keep about the mockup's weight when the picture is drawn large
    // (the button test), instead of growing with it.
    readonly property real lineScale: 1 / Math.max(1, drawingScale / 1.4)

    Item {
        width: 120
        height: 74
        anchors.centerIn: parent
        scale: picture.drawingScale

        Repeater {
            model: picture.parts
            delegate: Shape {
                required property var modelData
                readonly property string role: modelData.role
                readonly property bool lit: modelData.tokens.length > 0 && picture.isLit(modelData.tokens)
                width: 120
                height: 74
                ShapePath {
                    strokeColor: parent.role === "fill" || parent.role === "key" ? "transparent"
                        : parent.lit ? picture.litColor
                        : parent.role === "ring" || parent.role === "bottom" ? picture.accentColor
                        : picture.lineColor
                    strokeWidth: (parent.role === "body" ? 2 : 1.5) * picture.lineScale
                    fillColor: parent.lit ? picture.litColor
                        : parent.role === "body" ? picture.bodyColor
                        : parent.role === "part" || parent.role === "key" ? picture.partColor
                        : parent.role === "fill" ? picture.lineColor
                        : parent.role === "bottom" ? picture.accentColor
                        : "transparent"
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: modelData.path }
                }
            }
        }
    }
}
