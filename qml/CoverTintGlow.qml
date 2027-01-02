import QtQuick
import QtQuick.Shapes

// Soft light in the selected cover's colour (mockup Cover-Tinted-Glow, user
// 2027-01-02): a radial glow, strongest at (centerX, centerY) and gone by
// radius, drawn behind a panel's content. Gentler in Light so text stays easy
// to read. The colour eases over 0.4 s when the selection changes.
Item {
    id: glow

    property color tint: theme.accent
    property real centerX: width * 0.2
    property real centerY: height * 0.35
    property real radius: Math.max(width, height) * 0.6
    property real strength: theme.light ? 0.16 : 0.30

    Behavior on tint {
        enabled: !settingsManager.reducedMotion
        ColorAnimation { duration: 400; easing.type: Easing.OutCubic }
    }

    Shape {
        anchors.fill: parent
        ShapePath {
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: glow.centerX
                centerY: glow.centerY
                centerRadius: glow.radius
                focalX: glow.centerX
                focalY: glow.centerY
                GradientStop { position: 0.0; color: Qt.rgba(glow.tint.r, glow.tint.g, glow.tint.b, glow.strength) }
                GradientStop { position: 1.0; color: Qt.rgba(glow.tint.r, glow.tint.g, glow.tint.b, 0) }
            }
            PathSvg { path: "M 0 0 L " + glow.width + " 0 L " + glow.width + " " + glow.height + " L 0 " + glow.height + " Z" }
        }
    }
}
