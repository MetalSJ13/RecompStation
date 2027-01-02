import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// The connected controller's kind, at the start of the hint bar (mockup
// Controller-Icons, user 2027-01-01): a small drawing and a short name, then
// a divider. The drawings are RecompStation's own generic shapes, without
// any maker's logo or controller design:
//   xbox, nintendo   offset sticks (left stick up top, d-pad below it)
//   playstation      the d-pad up top, both sticks side by side below
//   joycon-pair      two tall halves
//   generic          a plain pad: d-pad and four buttons, no sticks
Row {
    id: badge

    property string kind: "generic"
    property color lineColor: theme.textPrimary
    // The drawing's height; it is 26 / 16 as wide. And the name's size.
    property real iconHeight: 16
    property real fontSize: 11 * theme.fontScale

    readonly property string name: ({
        xbox: "Xbox", playstation: "PlayStation", nintendo: "Nintendo",
        "joycon-pair": "Joy-Con pair", generic: "Controller"
    })[kind] || "Controller"

    spacing: 7

    // Drawn in a 120 x 74 box.
    function circle(cx, cy, r) {
        return "M " + (cx - r) + " " + cy + " A " + r + " " + r + " 0 1 0 " + (cx + r) + " " + cy
            + " A " + r + " " + r + " 0 1 0 " + (cx - r) + " " + cy
    }
    function cross(cx, cy) {
        return "M " + (cx - 8) + " " + (cy - 2.5) + " h 5 v -5 h 6 v 5 h 5 v 6 h -5 v 5 h -6 v -5 h -5 Z"
    }
    function faceButtons(cx, cy) {
        return circle(cx, cy - 8, 3.6) + circle(cx + 8, cy, 3.6) + circle(cx - 8, cy, 3.6) + circle(cx, cy + 8, 3.6)
    }
    function roundedRect(x, y, w, h, r) {
        return "M " + (x + r) + " " + y + " L " + (x + w - r) + " " + y + " A " + r + " " + r + " 0 0 1 " + (x + w) + " " + (y + r)
            + " L " + (x + w) + " " + (y + h - r) + " A " + r + " " + r + " 0 0 1 " + (x + w - r) + " " + (y + h)
            + " L " + (x + r) + " " + (y + h) + " A " + r + " " + r + " 0 0 1 " + x + " " + (y + h - r)
            + " L " + x + " " + (y + r) + " A " + r + " " + r + " 0 0 1 " + (x + r) + " " + y + " Z"
    }
    readonly property string padBody: "M 28 10 h 64 c 14 0 22 12 25 30 c 3 17 -3 30 -13 30 c -8 0 -12 -8 -18 -14 "
        + "H 34 c -6 6 -10 14 -18 14 C 6 70 0 57 3 40 C 6 22 14 10 28 10 Z"
    // Lines, and the filled parts (d-pads).
    readonly property string strokes: {
        switch (kind) {
        case "xbox":
        case "nintendo":
            return padBody + circle(30, 29, 7) + circle(74, 44, 7) + faceButtons(90, 29)
        case "playstation":
            return padBody + circle(46, 48, 7) + circle(74, 48, 7) + faceButtons(88, 33)
        case "joycon-pair":
            return roundedRect(24, 6, 30, 66, 12) + roundedRect(66, 6, 30, 66, 12)
                + circle(39, 24, 7) + circle(81, 46, 7) + faceButtons(81, 24)
                + circle(39, 39, 2.6) + circle(46, 46, 2.6) + circle(39, 53, 2.6) + circle(32, 46, 2.6)
        default:
            return roundedRect(6, 16, 108, 44, 22) + faceButtons(88, 38)
        }
    }
    readonly property string fills: {
        switch (kind) {
        case "xbox":
        case "nintendo":
            return cross(46, 44)
        case "playstation":
            return cross(30, 33)
        case "joycon-pair":
            return ""
        default:
            return cross(31, 38)
        }
    }

    Item {
        width: Math.round(badge.iconHeight * 26 / 16)
        height: badge.iconHeight
        anchors.verticalCenter: parent.verticalCenter
        Shape {
            width: 120
            height: 74
            scale: parent.width / 120
            transformOrigin: Item.TopLeft
            ShapePath {
                strokeColor: badge.lineColor
                strokeWidth: 5
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: badge.strokes }
            }
            ShapePath {
                strokeColor: "transparent"
                fillColor: badge.lineColor
                PathSvg { path: badge.fills.length > 0 ? badge.fills : "M 0 0" }
            }
        }
    }
    Label {
        text: badge.name
        color: theme.textSecondary
        font.pixelSize: badge.fontSize
        font.weight: Font.DemiBold
        anchors.verticalCenter: parent.verticalCenter
    }
    Rectangle {
        width: 1
        height: Math.round(badge.iconHeight * 1.1)
        color: theme.divider
        anchors.verticalCenter: parent.verticalCenter
    }
}
