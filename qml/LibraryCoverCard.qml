import QtQuick
import QtQuick.Controls

// Artwork-forward Library card: the cover art is the card, with the focus
// ring drawn outside it and a two-line caption (title, then the launcher's
// status, if any). Shared by the platform-filtered Grid and the sectioned
// All Platforms Grid so both draw identical cards.
//
// projectCatalog is a context property; installed launcher ids are passed in
// so each card does not read the launcher directories itself.
Item {
    id: root

    property string title: ""
    property string platform: ""
    property string artworkPath: ""
    property string metadataTitle: ""
    property real artworkHeight: Math.round(width * 7 / 5)
    property bool focused: false
    property bool hovered: false
    property bool reducedMotion: false
    property QtObject themeTokens: null
    // Object keyed by project id: { "<projectId>": true }.
    property var installedProjectIds: ({})

    readonly property real fontScale: themeTokens ? themeTokens.fontScale : 1
    // Prefer the matched metadata title ("The Legend of Zelda: The Wind Waker")
    // over the ROM file name ("Legend of Zelda, The - The Wind Waker (USA)").
    readonly property string displayTitle:
        metadataTitle.length > 0 ? metadataTitle : title

    // The game's default launcher when several support it (Main.qml).
    readonly property var supportedProject: {
        root.installedProjectIds
        return window.defaultLauncherProject(window.gameProjects(
            root.metadataTitle.length > 0 ? root.metadataTitle : root.title,
            root.platform))
    }
    readonly property bool launcherInstalled:
        root.supportedProject !== null
        && root.installedProjectIds !== null
        && root.installedProjectIds[root.supportedProject.id] === true

    // Each game on a nearly solid card with the fine rim, as the List rows
    // (mockup Grid-Touch-Ups, option B, user 2026-12-31). The card takes the
    // focus ring; the cover sits inside it with a little padding.
    readonly property real cardPadding: 10
    Rectangle {
        anchors.fill: parent
        radius: root.themeTokens ? root.themeTokens.radiusCard : 12
        color: !root.themeTokens ? "transparent"
            : root.focused ? root.themeTokens.elevatedSurface
            : Qt.rgba(root.themeTokens.surface.r, root.themeTokens.surface.g, root.themeTokens.surface.b, 0.88)
        border.width: root.focused ? 2 : 1
        border.color: !root.themeTokens ? "transparent"
            : root.focused ? root.themeTokens.accent
            : root.hovered ? Qt.rgba(root.themeTokens.accent.r, root.themeTokens.accent.g, root.themeTokens.accent.b, 0.5)
            : root.themeTokens.coverRim
        Behavior on color {
            enabled: !root.reducedMotion
            ColorAnimation { duration: 170; easing.type: Easing.OutCubic }
        }
    }

    GameArtwork {
        id: artwork
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: root.cardPadding
        // The cover space shrinks with the card's padding, keeping its shape.
        height: Math.round(root.artworkHeight * (root.width - root.cardPadding * 2) / Math.max(1, root.width))
        source: root.artworkPath
        platform: root.platform
        highlighted: root.focused || root.hovered
        focused: root.focused
        hovered: root.hovered
        reducedMotion: root.reducedMotion
        themeTokens: root.themeTokens
        frameMode: "platform"
        frameAlignment: "bottom"
        frameInset: 0
        showViewportBackground: false
        showFocusRing: false
        // The edge rim and a soft shadow, so white covers keep an edge on light
        // pages; the focused cover glows in the accent (mockup Grid-Touch-Ups,
        // user 2026-12-31).
        edgeRim: true
        rimShadowOffset: 6
        rimShadowBlurMax: 24
        focusGlow: true
        // The focused cover grows from its bottom edge, so the title under
        // it stays level with its neighbours' titles.
        transformOrigin: Item.Bottom
        scale: 1.0
        Behavior on scale {
            enabled: !root.reducedMotion
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }
    }

    Column {
        anchors.top: artwork.bottom
        anchors.topMargin: 9
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.cardPadding
        anchors.rightMargin: root.cardPadding
        spacing: 3

        Label {
            width: parent.width
            text: root.displayTitle
            color: root.themeTokens ? root.themeTokens.textPrimary : "white"
            font.pixelSize: 16 * root.fontScale
            font.bold: true
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            // Keep the card status short, in the words the chips use
            // elsewhere; Game Details shows the full project name. Nothing
            // when there's no launcher: the section header names the system.
            text: root.launcherInstalled
                ? "Installed"
                : root.supportedProject !== null
                    ? "Launcher available"
                    : ""
            color: !root.themeTokens ? "white"
                : root.launcherInstalled ? root.themeTokens.success
                : root.supportedProject !== null ? root.themeTokens.accentHover
                : root.themeTokens.textSecondary
            font.pixelSize: 12 * root.fontScale
            font.bold: root.supportedProject !== null
            elide: Text.ElideRight
        }
    }
}
