import QtQuick
import QtQuick.Shapes

// A small line icon for a Library view (mockup Toolbar-View-Menu, user
// 2027-01-02): shelves (two rows), grid (four cards), list (rows with a
// thumbnail) and carousel (one card between two edges). Drawn in a 16 x 16 box.
Item {
    id: icon

    property string kind: "shelves"
    property color color: theme.accent

    implicitWidth: 16
    implicitHeight: 16

    function rect(x, y, w, h, r) {
        return "M " + (x + r) + " " + y + " L " + (x + w - r) + " " + y + " A " + r + " " + r + " 0 0 1 " + (x + w) + " " + (y + r)
            + " L " + (x + w) + " " + (y + h - r) + " A " + r + " " + r + " 0 0 1 " + (x + w - r) + " " + (y + h)
            + " L " + (x + r) + " " + (y + h) + " A " + r + " " + r + " 0 0 1 " + x + " " + (y + h - r)
            + " L " + x + " " + (y + r) + " A " + r + " " + r + " 0 0 1 " + (x + r) + " " + y + " Z "
    }
    readonly property string path: {
        switch (kind) {
        case "grid":
            return rect(2, 2, 5, 5, 1) + rect(9, 2, 5, 5, 1) + rect(2, 9, 5, 5, 1) + rect(9, 9, 5, 5, 1)
        case "list":
            return rect(2, 2.5, 3, 3, 0.8) + "M 7 4 L 14 4 " + rect(2, 10.5, 3, 3, 0.8) + "M 7 12 L 14 12"
        case "carousel":
            return rect(5, 2.5, 6, 11, 1.2) + "M 2 5 L 2 11 M 14 5 L 14 11"
        default:
            return rect(2, 2.5, 12, 4, 1) + rect(2, 9.5, 12, 4, 1)
        }
    }

    Shape {
        width: 16
        height: 16
        scale: Math.min(icon.width, icon.height) / 16
        transformOrigin: Item.TopLeft
        ShapePath {
            strokeColor: icon.color
            strokeWidth: 1.6
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: icon.path }
        }
    }
}
