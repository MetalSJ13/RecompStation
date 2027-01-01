import QtQuick
import QtQuick.Shapes

// The connected controller's picture for Settings › Controller (mockup
// Controller-Icons, user 2027-01-01): a filled drawing in theme colours,
// the same shapes as the hint bar's badge, larger. RecompStation's own
// generic shapes, without any maker's logo or controller design:
//   xbox, nintendo   offset sticks (left stick up top, d-pad below it)
//   playstation      the d-pad up top, both sticks side by side below
//   joycon-pair      two tall halves
//   generic          a plain pad: d-pad and four buttons, no sticks
//   keyboard         no controller: keyboard and mouse
Item {
    id: picture

    property string kind: "generic"
    property color lineColor: theme.textSecondary
    property color accentColor: theme.accent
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

    // Each layer: the shell, the sticks and small buttons, the d-pad (filled
    // in the line colour), the face-button rings, and the bottom face button
    // (filled in the accent, as on the mockup).
    readonly property var layers: {
        let body = "", parts = "", dpad = "", rings = "", bottom = "", small = ""
        // Face buttons around (cx, cy): the bottom one filled.
        const face = function(cx, cy, r) {
            rings += circle(cx, cy - 8, r) + circle(cx + 8, cy, r) + circle(cx - 8, cy, r)
            bottom += circle(cx, cy + 8, r)
        }
        switch (kind) {
        case "xbox":
        case "nintendo":
            body = padBody
            parts = circle(30, 29, 7) + circle(74, 44, 7)
            dpad = cross(46, 44)
            face(90, 29, 3.6)
            small = roundedRect(53, 24, 5, 3, 1.5) + roundedRect(62, 24, 5, 3, 1.5)
            break
        case "playstation":
            body = padBody
            parts = circle(46, 48, 7) + circle(74, 48, 7)
            dpad = cross(30, 33)
            face(88, 33, 3.6)
            small = roundedRect(53, 24, 5, 3, 1.5) + roundedRect(62, 24, 5, 3, 1.5)
            break
        case "joycon-pair":
            body = roundedRect(24, 6, 30, 66, 12) + roundedRect(66, 6, 30, 66, 12)
            // Sticks, and the left half's four direction buttons.
            parts = circle(39, 22, 7) + circle(81, 46, 7)
                + circle(39, 39, 3) + circle(46, 46, 3) + circle(39, 53, 3) + circle(32, 46, 3)
            face(81, 22, 3)
            small = roundedRect(36, 62, 6, 2.6, 1.3) + roundedRect(78, 62, 6, 2.6, 1.3)
            break
        case "keyboard": {
            body = roundedRect(8, 18, 104, 40, 6)
            for (let row = 0; row < 3; ++row)
                for (let key = 0; key < 8; ++key)
                    small += roundedRect(16 + key * 12, 26 + row * 10, 9, 7, 1.5)
            break
        }
        default:
            body = roundedRect(6, 16, 108, 44, 22)
            dpad = cross(31, 38)
            face(88, 38, 3.6)
            small = roundedRect(53, 36, 5, 3, 1.5) + roundedRect(62, 36, 5, 3, 1.5)
            break
        }
        return { body: body, parts: parts, dpad: dpad, rings: rings, bottom: bottom, small: small }
    }

    Shape {
        width: 120
        height: 74
        anchors.centerIn: parent
        scale: Math.min(picture.width / 120, picture.height / 74)
        // Each path needs something to draw; "M 0 0" draws nothing.
        ShapePath {
            strokeColor: picture.lineColor
            strokeWidth: 2
            fillColor: picture.bodyColor
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: picture.layers.body || "M 0 0" }
        }
        ShapePath {
            strokeColor: picture.lineColor
            strokeWidth: 1.6
            fillColor: picture.partColor
            PathSvg { path: picture.layers.parts || "M 0 0" }
        }
        ShapePath {
            strokeColor: "transparent"
            fillColor: picture.kind === "keyboard" ? picture.partColor : picture.lineColor
            PathSvg { path: picture.layers.small || "M 0 0" }
        }
        ShapePath {
            strokeColor: "transparent"
            fillColor: picture.lineColor
            PathSvg { path: picture.layers.dpad || "M 0 0" }
        }
        ShapePath {
            strokeColor: picture.accentColor
            strokeWidth: 1.5
            fillColor: "transparent"
            PathSvg { path: picture.layers.rings || "M 0 0" }
        }
        ShapePath {
            strokeColor: picture.accentColor
            strokeWidth: 1.5
            fillColor: picture.accentColor
            PathSvg { path: picture.layers.bottom || "M 0 0" }
        }
    }
}
