import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// One button or key in a hint: a round chip for face buttons, a rounded
// box for everything else. PlayStation face buttons (✕ ○ □ △) are drawn as
// shapes, because the font characters sit at different heights and never
// centre in the circle. The two small buttons in the middle of a pad (View /
// Menu, Create / Options, − / +) are drawn as their own icons in a round chip
// (user, 2026-12-31: words there read as labels, not buttons). Other keys are
// text.
Rectangle {
    id: chip

    property string key: ""          // text shown ("A", "LB / RB", "Esc")
    property string token: ""        // controller input ("a", "b", "x", "y", …)
    property color keyColor: theme.textSecondary
    property bool round: false
    property real size: 23
    property bool bare: false        // no fill or border, for use inside another chip
    property bool strikeout: false

    // A generic pad's Select and Start show as words; its face buttons as
    // position symbols (four dots, the one to press filled), as printed
    // labels vary from pad to pad (mockup Controller-Icons, user 2027-01-01).
    readonly property bool genericLayout: window.controllerLayout === "generic"
    readonly property bool faceButton: ["a", "b", "x", "y"].indexOf(token) >= 0
    readonly property bool systemButton: (token === "back" || token === "start") && !genericLayout
    // "dpad": the hint bar's Navigate, a filled d-pad in a round chip.
    readonly property bool dpadSymbol: token === "dpad"
    readonly property bool drawsSymbol: systemButton || dpadSymbol
        || (round && faceButton && (window.controllerLayout === "playstation" || genericLayout))
    readonly property bool roundChip: round || systemButton || dpadSymbol

    // Symbol chips are all one round size, as on the mockup (Controller-
    // Icons, user 2027-01-01): Menu and the toolbar's button were wide pills,
    // sized for their hidden text.
    implicitWidth: drawsSymbol ? size - 1
        : bare ? keyLabel.implicitWidth : Math.max(size - 1, keyLabel.implicitWidth + 12)
    implicitHeight: size
    radius: roundChip ? size / 2 : 5
    color: bare ? "transparent" : roundChip ? Qt.rgba(0.22, 0.68, 0.50, 0.16) : Qt.rgba(0.58, 0.68, 0.82, 0.12)
    border.color: keyColor
    border.width: bare ? 0 : 1

    Label {
        id: keyLabel
        anchors.centerIn: parent
        visible: !chip.drawsSymbol
        text: chip.key
        color: chip.keyColor
        font.pixelSize: Math.round(chip.size * (chip.bare ? 0.52 : 0.43)) * theme.fontScale
        font.weight: Font.Bold
        font.strikeout: chip.strikeout
    }

    // The symbol, centred, in a box 40% of the chip.
    Shape {
        id: symbol
        visible: chip.drawsSymbol
        anchors.centerIn: parent
        width: chip.size
        height: chip.size
        // Smooth edges at this small size.
        layer.enabled: chip.drawsSymbol
        layer.samples: 4
        readonly property real c: chip.size / 2
        readonly property real s: chip.size * 0.2
        ShapePath {
            strokeColor: chip.keyColor
            strokeWidth: Math.max(1.4, chip.size * 0.072)
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: {
                    const c = symbol.c
                    const s = symbol.s
                    if (chip.systemButton) {
                        const layout = window.controllerLayout
                        const lines = function() {   // ≡: Menu, Options
                            let d = ""
                            for (const dy of [-0.72, 0, 0.72])
                                d += " M " + (c - s * 1.05) + " " + (c + dy * s) + " L " + (c + s * 1.05) + " " + (c + dy * s)
                            return d
                        }
                        if (layout === "nintendo") {
                            const minus = "M " + (c - s) + " " + c + " L " + (c + s) + " " + c
                            return chip.token === "back" ? minus
                                : minus + " M " + c + " " + (c - s) + " L " + c + " " + (c + s)
                        }
                        if (chip.token === "start")
                            return lines()
                        if (layout === "playstation") {
                            // Create: three short rays fanning up and right.
                            const ox = c - s * 1.05
                            const oy = c + s * 1.05
                            let d = ""
                            for (const degrees of [10, 45, 80]) {
                                const dx = Math.cos(degrees * Math.PI / 180)
                                const dy = -Math.sin(degrees * Math.PI / 180)
                                d += " M " + (ox + dx * s * 1.15) + " " + (oy + dy * s * 1.15)
                                    + " L " + (ox + dx * s * 2.15) + " " + (oy + dy * s * 2.15)
                            }
                            return d
                        }
                        // View (Xbox, and most other pads): two overlapping windows.
                        const w = s * 1.3
                        const h = s * 1.05
                        const x0 = c - s * 1.0
                        const y0 = c - s * 0.85
                        const x1 = x0 + s * 0.7
                        const y1 = y0 + s * 0.6
                        return "M " + (x0 + w) + " " + y1 + " L " + (x0 + w) + " " + y0 + " L " + x0 + " " + y0
                            + " L " + x0 + " " + (y0 + h) + " L " + x1 + " " + (y0 + h)
                            + " M " + x1 + " " + y1 + " L " + (x1 + w) + " " + y1 + " L " + (x1 + w) + " " + (y1 + h)
                            + " L " + x1 + " " + (y1 + h) + " Z"
                    }
                    if (chip.dpadSymbol)
                        return ""
                    if (chip.genericLayout) {
                        // Four dots in a diamond; the one to press gets a dot inside.
                        const spots = { y: [0, -1], b: [1, 0], a: [0, 1], x: [-1, 0] }
                        const d = s * 1.15
                        const r = s * 0.42
                        let out = ""
                        for (const key of ["y", "b", "a", "x"]) {
                            const px = c + spots[key][0] * d
                            const py = c + spots[key][1] * d
                            out += " M " + (px - r) + " " + py + " A " + r + " " + r + " 0 1 0 " + (px + r) + " " + py
                                + " A " + r + " " + r + " 0 1 0 " + (px - r) + " " + py
                            if (key === chip.token) {
                                const ri = r * 0.35
                                out += " M " + (px - ri) + " " + py + " A " + ri + " " + ri + " 0 1 0 " + (px + ri) + " " + py
                                    + " A " + ri + " " + ri + " 0 1 0 " + (px - ri) + " " + py
                            }
                        }
                        return out
                    }
                    switch (chip.token) {
                    case "a":   // cross
                        return "M " + (c - s) + " " + (c - s) + " L " + (c + s) + " " + (c + s)
                            + " M " + (c + s) + " " + (c - s) + " L " + (c - s) + " " + (c + s)
                    case "b": { // circle
                        const r = s * 1.05
                        return "M " + (c - r) + " " + c + " A " + r + " " + r + " 0 1 0 " + (c + r) + " " + c
                            + " A " + r + " " + r + " 0 1 0 " + (c - r) + " " + c
                    }
                    case "x": { // square
                        const h = s * 0.95
                        return "M " + (c - h) + " " + (c - h) + " L " + (c + h) + " " + (c - h)
                            + " L " + (c + h) + " " + (c + h) + " L " + (c - h) + " " + (c + h) + " Z"
                    }
                    case "y":   // triangle, centred by its middle, not its base
                        return "M " + c + " " + (c - s * 1.15) + " L " + (c + s * 1.1) + " " + (c + s * 0.75)
                            + " L " + (c - s * 1.1) + " " + (c + s * 0.75) + " Z"
                    default:
                        return ""
                    }
                }
            }
        }
        // The d-pad, filled (Navigate).
        ShapePath {
            strokeColor: "transparent"
            fillColor: chip.dpadSymbol ? chip.keyColor : "transparent"
            PathSvg {
                path: {
                    const c = symbol.c
                    const a = chip.size * 0.085
                    const b = chip.size * 0.27
                    return "M " + (c - a) + " " + (c - b) + " L " + (c + a) + " " + (c - b) + " L " + (c + a) + " " + (c - a)
                        + " L " + (c + b) + " " + (c - a) + " L " + (c + b) + " " + (c + a) + " L " + (c + a) + " " + (c + a)
                        + " L " + (c + a) + " " + (c + b) + " L " + (c - a) + " " + (c + b) + " L " + (c - a) + " " + (c + a)
                        + " L " + (c - b) + " " + (c + a) + " L " + (c - b) + " " + (c - a) + " L " + (c - a) + " " + (c - a) + " Z"
                }
            }
        }
    }
}
