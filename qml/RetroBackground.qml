import QtQuick

// The "Still" background: the theme gradient, dithered so it fades smoothly,
// or a retro pattern, all drawn by shaders/retro.frag (CRT glow, pixel
// starfield, circuit board, a checkered floor, and the game screens: attract
// mode and high scores (the overworld map was replaced 2027-01-02); the dithered sunset was removed 2026-12-31). The pattern is drawn once into a layer and kept, so it is
// redrawn only when the size, the theme colors or the pattern change, never
// while the Library scrolls. With Qt's software renderer, which has no
// shaders, the gradient is shown.
Item {
    id: root

    // "gradient", "crt", "circuit", "checker", "attract" or "scores" ("sunset",
    // "stars" and "map" are no longer offered; Main.qml shows a saved "map" as
    // "checker").
    property string pattern: "gradient"
    property color accent: "#55a8f5"
    property color topColor: "#172b40"
    property color bottomColor: "#0b111b"
    // The gradient's middle stop; by default halfway between the two.
    property color midColor: Qt.rgba((topColor.r + bottomColor.r) / 2, (topColor.g + bottomColor.g) / 2,
                                     (topColor.b + bottomColor.b) / 2, 1)

    readonly property real pixelRatio: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
    readonly property bool shaderSupported: GraphicsInfo.api !== GraphicsInfo.Software
    readonly property int patternIndex: ["gradient", "crt", "sunset", "stars", "circuit", "map", "attract", "scores", "checker"].indexOf(pattern)
    // The gradient is drawn by the shader too, dithered, so it fades
    // smoothly; QML's own gradient showed bands on 8-bit screens.
    readonly property bool drawsPattern: shaderSupported && patternIndex >= 0 && pattern !== "map"

    Rectangle {
        anchors.fill: parent
        visible: !root.drawsPattern
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.topColor }
            GradientStop { position: 1.0; color: root.bottomColor }
        }
    }

    Item {
        anchors.fill: parent
        visible: root.drawsPattern
        layer.enabled: visible
        layer.smooth: false

        ShaderEffect {
            anchors.fill: parent
            property size resolution: Qt.size(Math.max(1, width * root.pixelRatio),
                                              Math.max(1, height * root.pixelRatio))
            property real pattern: root.patternIndex
            property real pixel: root.pixelRatio
            property color accent: root.accent
            property color topColor: root.topColor
            property color bottomColor: root.bottomColor
            property color midColor: root.midColor
            property real lightMode: theme.light ? 1 : 0
            fragmentShader: "qrc:/shaders/retro.frag.qsb"
        }
    }
}
