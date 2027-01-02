import QtQuick
import QtQuick.Effects
import QtQuick.Window
import "ArtworkLayout.js" as ArtworkLayout

// Shared cover-art presentation for Library views.
//
// The component fills the artwork viewport it is given and centers a cover
// frame inside it. Two frame modes are available:
//
//   "measured" (default) - the frame follows the loaded image's own aspect
//                          ratio, bounded by the viewport. This is the
//                          behavior the Grid has used to date.
//   "platform"           - the frame follows the platform's typical box-art
//                          shape (see ArtworkLayout.js), unless the image's
//                          measured ratio clearly differs, such as a PAL
//                          portrait N64 box. In this mode the image fills the
//                          frame edge to edge (small differences are cropped).
//                          Used by the artwork-forward Grid.
//
// Colors come from the application Theme object passed in themeTokens, so the
// component has no hidden dependency on ids declared in Main.qml.
Item {
    id: root

    // Inputs
    property string source: ""
    property string platform: ""
    // Title printed on the placeholder cover. Leave empty where the title is
    // already shown next to the cover; Shelves cards have no caption, so
    // they set it.
    property string placeholderTitle: ""
    property bool highlighted: false
    property bool reducedMotion: false
    property QtObject themeTokens: null
    property string frameMode: "measured"
    // Gutter between the cover frame and the viewport edge.
    property real frameInset: 4
    // Viewport background, blurred landscape backdrop and theme overlay.
    property bool showViewportBackground: true
    // "center" or "bottom": where the frame sits inside the viewport. Bottom
    // alignment lets mixed-shape covers share a baseline above their captions.
    property string frameAlignment: "center"
    // Focus ring drawn outside the frame (artwork-forward cards).
    property bool showFocusRing: false
    // The edge rim's shadow: its drop and softness, and whether it turns into a
    // soft accent glow while the cover is focused (Grid cards).
    property real rimShadowOffset: 14
    property real rimShadowBlurMax: 40
    property bool focusGlow: false
    // A fine rim around the cover, a faint highlight along its top and a
    // deeper shadow, so a cover whose edges are as dark (or, in Light, as
    // light) as the page never blends into it (Game Details, option A of
    // mockup Details-Cover-Border, user 2026-12-31).
    property bool edgeRim: false
    property bool focused: false
    property bool hovered: false
    property real focusRingGap: 4
    property real focusRingWidth: 3
    // Covers are decoded at the width they are shown at (in device pixels,
    // with room for the focused card's growth), not at their full size:
    // LaunchBox covers are often 1,500 px or more, and decoding dozens of
    // them at full size made the Library stutter. Decoding a fixed 640 px
    // and letting the graphics card shrink it left small print grainy and
    // fine lines soft (mockup Anti-Aliasing, option "smoothed to size", user
    // 2027-01-01). The width only grows (in 64 px steps, 128 to 1024), so a
    // card that shrinks or animates doesn't load its cover again. A page
    // can still set decodeWidth itself.
    property int decodeWidth: autoDecodeWidth
    property int autoDecodeWidth: 0
    function updateDecodeWidth() {
        if (width <= 0)
            return
        const wanted = Math.min(1024, Math.max(128,
            Math.ceil(width * Screen.devicePixelRatio * 1.1 / 64) * 64))
        if (wanted > autoDecodeWidth)
            autoDecodeWidth = wanted
    }
    onWidthChanged: updateDecodeWidth()
    Component.onCompleted: updateDecodeWidth()

    // Outputs
    // Set when the image finishes loading (updateImageShape), not bound:
    // as bindings, the shape fed the frame size, which resized the image and
    // fed back into the shape ("binding loop" warnings, user log 2026-12-06).
    property bool ready: false
    // Done loading, either way: shown, failed, or no cover to load. The intro
    // screen waits for the covers on screen to settle.
    readonly property bool settled: source.length === 0
        || cover.status === Image.Ready || cover.status === Image.Error
    // The loaded image's own shape. Read from its decoded size (implicit
    // size), not sourceSize: sourceSize holds the decodeWidth asked for, with
    // no height, so the shape read as unknown and every cover was cropped
    // to its system's frame.
    property real imageAspectRatio: 0
    property bool landscapeImage: false
    function updateImageShape() {
        const loaded = cover.status === Image.Ready
        const w = loaded ? cover.implicitWidth : 0
        const h = loaded ? cover.implicitHeight : 0
        const ratio = w > 0 && h > 0 ? w / h : 0
        if (root.ready !== loaded)
            root.ready = loaded
        if (root.imageAspectRatio !== ratio)
            root.imageAspectRatio = ratio
        if (root.landscapeImage !== (ratio > 1))
            root.landscapeImage = ratio > 1
    }

    readonly property real availableWidth: Math.max(1, width - frameInset * 2)
    readonly property real availableHeight: Math.max(1, height - frameInset * 2)

    readonly property real frameAspectRatio:
        ArtworkLayout.frameAspectRatio(frameMode, platform, imageAspectRatio,
                                       availableWidth / availableHeight)
    readonly property var frameSize:
        ArtworkLayout.fitFrame(availableWidth, availableHeight, frameAspectRatio)
    // A cover of another shape than its system's (a Japanese box) is shown
    // whole inside the system's frame, so the system's cards line up.
    readonly property bool showsWholeCover:
        ArtworkLayout.showsWholeCover(frameMode, platform, imageAspectRatio)

    // The blurred fill helps landscape covers that are letterboxed, but
    // duplicates portrait cover art. N64 artwork is displayed cleanly.
    readonly property bool useBlurredBackdrop:
        showViewportBackground && platform !== "N64" && landscapeImage

    Rectangle {
        anchors.fill: parent
        visible: root.showViewportBackground
        radius: root.themeTokens ? root.themeTokens.radiusSmall : 6
        color: root.themeTokens ? root.themeTokens.sidebarBackground : "transparent"
        clip: true

        // Built only for covers that use it: a blur effect for every card
        // in the Library, used or not, slowed it down.
        Loader {
            anchors.fill: parent
            active: root.useBlurredBackdrop
            sourceComponent: Item {
                Image {
                    id: backdropImage
                    anchors.fill: parent
                    // A blurred backdrop needs no detail.
                    source: root.source
                    sourceSize.width: 96
                    fillMode: Image.PreserveAspectCrop
                    horizontalAlignment: Image.AlignHCenter
                    verticalAlignment: Image.AlignVCenter
                    asynchronous: true
                    cache: true
                    opacity: 0.42
                }
                MultiEffect {
                    anchors.fill: parent
                    source: backdropImage
                    blurEnabled: true
                    blur: 0.8
                    blurMax: 16
                    autoPaddingEnabled: false
                }
            }
        }
        Rectangle {
            anchors.fill: parent
            color: root.themeTokens ? root.themeTokens.artworkOverlay : "transparent"
            visible: root.source.length > 0
        }
    }

    Rectangle {
        id: edgeRimShadowSource
        visible: false
        x: frame.x
        y: frame.y
        width: frame.width
        height: frame.height
        radius: frame.radius
        color: "black"
    }
    MultiEffect {
        id: rimShadowEffect
        visible: root.edgeRim
        source: edgeRimShadowSource
        anchors.fill: edgeRimShadowSource
        shadowEnabled: true
        shadowColor: root.focusGlow && root.focused && root.themeTokens
            ? Qt.rgba(root.themeTokens.accent.r, root.themeTokens.accent.g, root.themeTokens.accent.b, 0.6)
            : root.themeTokens ? root.themeTokens.coverShadow : Qt.rgba(0, 0, 0, 0.55)
        shadowBlur: 1.0
        blurMax: root.rimShadowBlurMax
        shadowVerticalOffset: root.focusGlow && root.focused ? 0 : root.rimShadowOffset
        autoPaddingEnabled: true
    }

    Rectangle {
        id: frame
        width: root.frameSize.width
        height: root.frameSize.height
        x: Math.round((root.width - width) / 2)
        y: root.frameAlignment === "bottom"
            ? Math.round(root.height - root.frameInset - height)
            : Math.round((root.height - height) / 2)
        radius: root.themeTokens ? root.themeTokens.radiusSmall : 6
        color: root.themeTokens ? root.themeTokens.sidebarBackground : "transparent"
        border.width: 1
        border.color: !root.themeTokens ? "transparent"
            : root.highlighted
                ? Qt.rgba(root.themeTokens.accent.r, root.themeTokens.accent.g,
                          root.themeTokens.accent.b, 0.78)
                : Qt.rgba(root.themeTokens.divider.r, root.themeTokens.divider.g,
                          root.themeTokens.divider.b, 0.34)
        clip: true
        Behavior on border.color {
            enabled: !root.reducedMotion
            ColorAnimation { duration: 170; easing.type: Easing.OutCubic }
        }

        // Behind a whole cover: a blurred copy filling the frame.
        // Built only when a whole cover is shown.
        Loader {
            anchors.fill: parent
            active: root.showsWholeCover
            sourceComponent: Item {
                Image {
                    id: wholeCoverBackdrop
                    anchors.fill: parent
                    source: root.source
                    sourceSize.width: 96
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                    visible: false
                }
                MultiEffect {
                    anchors.fill: parent
                    source: wholeCoverBackdrop
                    blurEnabled: true
                    blur: 1.0
                    blurMax: 32
                    autoPaddingEnabled: false
                    opacity: 0.6
                    visible: wholeCoverBackdrop.status === Image.Ready
                }
            }
        }
        // The fill mode never changes after the card is made: Qt reloads an
        // image when it switches between crop and fit, and the reload fed back
        // into showsWholeCover (binding loop, user log 2026-12-06). A whole
        // cover is shown by sizing the image to its own shape instead, which
        // a crop then leaves untouched.
        Image {
            id: cover
            anchors.centerIn: parent
            readonly property bool fitsOwnShape: root.showsWholeCover && root.imageAspectRatio > 0
            width: !fitsOwnShape ? parent.width
                : Math.min(parent.width, parent.height * root.imageAspectRatio)
            height: !fitsOwnShape ? parent.height
                : Math.min(parent.height, parent.width / root.imageAspectRatio)
            // Loaded once the card has its size, so the first load is at the
            // right width rather than a small one followed by a second.
            source: root.decodeWidth > 0 ? root.source : ""
            sourceSize.width: root.decodeWidth
            fillMode: root.frameMode === "platform"
                ? Image.PreserveAspectCrop : Image.PreserveAspectFit
            asynchronous: true
            cache: true
            // Settings › Display › Smoothing: Sharp draws covers to the
            // nearest pixel, without smoothing or mipmaps.
            smooth: settingsManager.smoothing !== "sharp"
            mipmap: settingsManager.smoothing !== "sharp"
            visible: status === Image.Ready
            onStatusChanged: root.updateImageShape()
            onImplicitWidthChanged: root.updateImageShape()
            onImplicitHeightChanged: root.updateImageShape()
        }
        // Placeholder cover at the frame's (the system's box) shape: the
        // theme's dark surface with the RecompStation mark, faintly, and the
        // title only where no caption shows it (placeholderTitle).
        Item {
            id: placeholder
            anchors.fill: parent
            visible: cover.status !== Image.Ready

            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Vertical
                    GradientStop { position: 0.0; color: "#2a2f48" }
                    GradientStop { position: 0.6; color: "#1a1d2c" }
                    GradientStop { position: 1.0; color: "#141724" }
                }
            }
            Image {
                anchors.centerIn: parent
                width: Math.round(Math.min(placeholder.width, placeholder.height) * 0.34)
                height: width
                source: "qrc:/qt/qml/RecompStation/assets/logo/recompstation-mark.svg"
                sourceSize: Qt.size(128, 128)
                fillMode: Image.PreserveAspectFit
                smooth: true
                opacity: 0.22
            }
            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: Math.round(Math.min(placeholder.width, placeholder.height) * 0.08)
                visible: root.placeholderTitle.length > 0 && placeholder.width >= 64
                text: root.placeholderTitle
                color: Qt.rgba(0.957, 0.961, 0.984, 0.9)
                font.pixelSize: Math.max(10, Math.round(Math.min(placeholder.width, placeholder.height) * 0.085))
                font.bold: true
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }

    Rectangle {
        visible: root.edgeRim
        x: frame.x
        y: frame.y
        width: frame.width
        height: frame.height
        radius: frame.radius
        color: "transparent"
        border.width: 1
        border.color: root.themeTokens ? root.themeTokens.coverRim : Qt.rgba(1, 1, 1, 0.22)
    }
    Rectangle {
        visible: root.edgeRim
        x: frame.x + frame.radius
        y: frame.y + 1
        width: Math.max(0, frame.width - frame.radius * 2)
        height: 1
        color: root.themeTokens ? root.themeTokens.coverHighlight : Qt.rgba(1, 1, 1, 0.18)
    }

    // The selected cover's polish (mockup Cover-Sheen-Glow, user 2027-01-02),
    // on covers whose shadow turns into the accent glow when selected (Grid,
    // Shelves). Both run on the render thread; Reduced motion turns them off.
    // A breathing glow: brightens and dims every 2.4 s; the ring stays steady.
    readonly property bool glowBreathes: focusGlow && focused && edgeRim && !reducedMotion && visible
    SequentialAnimation {
        id: glowBreath
        running: root.glowBreathes
        loops: Animation.Infinite
        OpacityAnimator { target: rimShadowEffect; from: 1.0; to: 0.45; duration: 1200; easing.type: Easing.InOutSine }
        OpacityAnimator { target: rimShadowEffect; from: 0.45; to: 1.0; duration: 1200; easing.type: Easing.InOutSine }
        onRunningChanged: if (!running) rimShadowEffect.opacity = 1.0
    }
    // A sheen: a soft band of light crosses the cover once when it is
    // selected (450 ms), like light catching a game box.
    Item {
        x: frame.x
        y: frame.y
        width: frame.width
        height: frame.height
        clip: true
        visible: root.focusGlow
        Rectangle {
            id: sheenBand
            width: Math.max(24, parent.width * 0.38)
            height: parent.height * 2
            y: -parent.height * 0.5
            x: -width * 2
            rotation: 22
            opacity: 0
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0) }
                GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.34) }
                GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0) }
            }
        }
        ParallelAnimation {
            id: sheenPass
            XAnimator {
                target: sheenBand
                from: -sheenBand.width * 1.6
                to: frame.width + sheenBand.width * 0.6
                duration: 450
                easing.type: Easing.InOutSine
            }
            SequentialAnimation {
                OpacityAnimator { target: sheenBand; from: 0; to: 1; duration: 90 }
                PauseAnimation { duration: 270 }
                OpacityAnimator { target: sheenBand; from: 1; to: 0; duration: 90 }
            }
        }
    }
    onFocusedChanged: {
        if (focused && focusGlow && !reducedMotion && visible && cover.status === Image.Ready)
            sheenPass.restart()
    }

    Rectangle {
        id: focusRing
        visible: root.showFocusRing
        x: frame.x - root.focusRingGap - root.focusRingWidth
        y: frame.y - root.focusRingGap - root.focusRingWidth
        width: frame.width + (root.focusRingGap + root.focusRingWidth) * 2
        height: frame.height + (root.focusRingGap + root.focusRingWidth) * 2
        radius: frame.radius + root.focusRingGap + root.focusRingWidth
        color: "transparent"
        border.width: root.focusRingWidth
        border.color: root.themeTokens ? root.themeTokens.accent : "white"
        opacity: root.focused ? 1 : root.hovered ? 0.4 : 0
        Behavior on opacity {
            enabled: !root.reducedMotion
            NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
        }
    }
}
