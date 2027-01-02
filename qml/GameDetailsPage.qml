import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import "LibraryGridLayout.js" as LibraryGridLayout

// Game Details: the full-window page opened from every Library view (A / Y /
// Enter / click). Moved out of Main.qml unchanged; it still reads application
// state (window, theme, gameGrid, launcher helpers) from the Main.qml scope
// it is created in.
Popup {
    id: gameDetailsPopup

    // Inner items used by Main.qml for controller navigation and scrolling.
    property alias contentFrame: detailsContentFrame
    property alias infoScroll: gameInfoScroll
    // The ⋯ menu, so Main.qml's controller routing can move and close it.
    property alias moreMenu: detailsMoreMenu

    parent: Overlay.overlay
    x: 0
    y: 0
    width: window.width
    height: window.height
    modal: true
    focus: true
    // Escape opens the Menu here too (as ≡ does); Backspace or B closes
    // Details (user, 2026-12-30).
    closePolicy: Popup.NoAutoClose
    padding: 0

    // Part of the Library, not a sheet over it (mockup Details-Transition,
    // option B, user 2027-01-01): no dimming; the chosen cover glides and
    // grows from its place in the Library to its place here while the
    // Library's other covers fade under this page's copy of the same
    // background, and the details fade in around the cover. Closing plays it
    // in reverse, landing the cover in its card. "flight" runs 0 (Library) to
    // 1 (settled) and drives everything, so the two directions match.
    dim: false
    enter: Transition {
        SequentialAnimation {
            ScriptAction { script: gameDetailsPopup.prepareFlight(true) }
            NumberAnimation {
                target: gameDetailsPopup
                property: "flight"
                from: 0
                to: 1
                duration: settingsManager.reducedMotion ? 0 : 800
                easing.type: Easing.OutCubic
            }
            ScriptAction { script: gameDetailsPopup.coverInFlight = false }
        }
    }
    exit: Transition {
        SequentialAnimation {
            ScriptAction { script: gameDetailsPopup.prepareFlight(false) }
            NumberAnimation {
                target: gameDetailsPopup
                property: "flight"
                from: 1
                to: 0
                duration: settingsManager.reducedMotion ? 0 : 620
                easing.type: Easing.InOutCubic
            }
        }
    }

    property real flight: 1
    // The Library's covers fade out over most of the flight (slowed after
    // the first try felt too fast, user 2027-01-01), gone before the cover
    // settles; the text follows the cover.
    readonly property real revealBackdrop: Math.max(0, Math.min(1, flight * 1.25))
    readonly property real revealText: {
        const k = Math.max(0, Math.min(1, (flight - 0.35) / 0.65))
        return 1 - Math.pow(1 - k, 3)
    }
    // Whether a Library cover was found to fly from (or back to).
    property bool coverInFlight: false
    property var flightFrom: ({ x: 0, y: 0, width: 0, height: 0 })
    // What had focus in the Library as this page opened: its cover is the
    // one that flies (in Shelves and List, the card rather than the big
    // preview cover of the same game).
    property var libraryFocusItem: null
    onAboutToShow: libraryFocusItem = window.activeFocusItem

    function isDescendant(item, ancestor) {
        for (let p = item; p; p = p.parent)
            if (p === ancestor)
                return true
        return false
    }
    // The Library's GameArtwork showing this game's cover: one inside the
    // focused card if there is one, otherwise the largest on screen.
    function findLibraryCover() {
        const game = window.selectedGame
        const path = game && game.artworkPath ? String(game.artworkPath) : ""
        if (path.length === 0)
            return null
        let best = null
        let bestScore = -1
        const stack = [window.contentItem]
        while (stack.length > 0) {
            const item = stack.pop()
            if (!item || !item.visible || item.opacity <= 0)
                continue
            if (item.edgeRim !== undefined && item.frameMode !== undefined
                    && String(item.source) === path && item.width > 0 && item.height > 0) {
                const a = item.mapToItem(null, 0, 0)
                const b = item.mapToItem(null, item.width, item.height)
                const onScreen = b.x > 0 && b.y > 0 && a.x < window.width && a.y < window.height
                if (onScreen) {
                    const area = (b.x - a.x) * (b.y - a.y)
                    const focused = !!libraryFocusItem && isDescendant(item, libraryFocusItem)
                    const score = area + (focused ? 1e9 : 0)
                    if (score > bestScore) {
                        bestScore = score
                        best = { x: a.x, y: a.y, width: b.x - a.x, height: b.y - a.y }
                    }
                }
                continue
            }
            const kids = item.children
            for (let i = 0; i < kids.length; ++i)
                stack.push(kids[i])
        }
        return best
    }
    function prepareFlight(opening) {
        // After LB / RB the card that opened the page shows another game, so
        // its cover no longer matches and the search falls back to the
        // largest cover of the game now shown.
        const rect = settingsManager.reducedMotion ? null : findLibraryCover()
        if (rect)
            flightFrom = rect
        coverInFlight = !!rect
    }
    onClosed: {
        coverInFlight = false
        flight = 1
        window.clearCancelledDownloads()
    }

    property var supportedProjects: window.selectedGame
        ? projectCatalog.projectsForGame(
              window.selectedGame.metadataTitle || window.selectedGame.title,
              window.selectedGame.platform)
        : []
    property string selectedProjectId: ""
    property bool resettingProjectSelection: false
    property var selectedProject: {
        for (let i = 0; i < supportedProjects.length; ++i) {
            if (supportedProjects[i].id === selectedProjectId)
                return supportedProjects[i]
        }
        return supportedProjects.length > 0 ? supportedProjects[0] : null
    }
    property var installedProject: selectedProject
        ? window.installedLauncher(selectedProject.id) : null
    // Several launchers: the game's default one (Main.qml), and another
    // installed launcher while looking at one that isn't.
    function defaultProjectId() {
        const project = window.defaultLauncherProject(supportedProjects)
        return project ? project.id : ""
    }
    // The build tools line for launchers that compile the game first.
    readonly property string toolchainText: window.toolchainStatus(selectedProject)
    readonly property var defaultProject: {
        window.installedLauncherProjectIds
        window.launcherChosenTimes
        return supportedProjects.length > 1 ? window.defaultLauncherProject(supportedProjects) : null
    }
    readonly property var otherInstalledProject: {
        if (!selectedProject || installedProject !== null)
            return null
        for (let i = 0; i < supportedProjects.length; ++i) {
            const project = supportedProjects[i]
            if (project.id !== selectedProject.id && window.installedLauncherProjectIds[project.id] === true)
                return project
        }
        return null
    }
    // The line under Play: whether Play will just work (LaunchPreparer).
    property var launchState: {
        window.launchStatusRevision
        settingsManager.launchSettingsRevision
        if (selectedProject && installedProject === null && otherInstalledProject !== null)
            return ({ state: "other_installed", tone: "ok",
                      title: otherInstalledProject.name + " stays installed",
                      detail: "Keep both and switch here whenever you like. Each launcher keeps its own saves and settings; nothing is copied between them." })
        if (!selectedProject || installedProject === null || !visible)
            return ({})
        return gameLaunchManager.launchReadiness(selectedProject.id,
            window.selectedGame ? window.selectedGame.path : "")
    }
    readonly property string launchTone: launchState.tone || ""
    // For a launcher that uses a BIOS: whether the player's own is in their
    // GBA folder (looked at again whenever the library changes).
    property var biosState: {
        window.libraryRevision
        return selectedProject && visible ? gameLaunchManager.biosStatus(selectedProject.id) : ({})
    }
    readonly property bool showsBios: !!biosState.needed

    function folderOf(path) {
        const slash = path.lastIndexOf("/")
        return slash > 0 ? path.substring(0, slash) : path
    }
    function shortPath(path) {
        return platformManager.displayPath(path || "")
    }
    function copyText(text) {
        clipboardHelper.text = text
        clipboardHelper.selectAll()
        clipboardHelper.copy()
    }

    TextEdit {
        id: clipboardHelper
        visible: false
    }
    property bool installPromptVisible: false
    property bool switchAnimating: false
    property real gameBackgroundOpacity: 1.0
    // The page sits on the Library's own background, so the theme carries
    // into Details: option A, chosen over B (a faint screenshot hint in the
    // top right) after trying both (user, 2026-12-31). Screenshots appear only
    // in their row.
    readonly property bool gameHintVisible: false
    property bool backgroundFadePending: false
    property int switchDirection: 1
    property int switchTargetIndex: -1
    property var switchTargetGame: null

    function switchToAdjacentGame(direction) {
        if (!visible || switchAnimating || !window.selectedGame)
            return

        const games = window.libraryGames
        let currentIndex = -1
        for (let i = 0; i < games.length; ++i) {
            if (Number(games[i].id) === Number(window.selectedGame.id)) {
                currentIndex = i
                break
            }
        }

        if (currentIndex < 0)
            return

        const nextIndex = currentIndex + (direction < 0 ? -1 : 1)
        if (nextIndex < 0 || nextIndex >= games.length)
            return

        const game = games[nextIndex]
        switchTargetIndex = nextIndex
        switchTargetGame = {
            id: game.id,
            title: game.title,
            platform: game.platform,
            path: game.path,
            artworkPath: game.artworkPath,
            screenshots: game.screenshots,
            metadataTitle: game.metadataTitle,
            metadataOverview: game.metadataOverview,
            metadataReleaseDate: game.metadataReleaseDate,
            metadataRating: game.metadataRating
        }
        switchDirection = direction < 0 ? -1 : 1
        switchAnimating = true
        // The same swoosh as stepping through the Library's systems.
        uiSounds.play("cycle")
        beginAdjacentGameSwitch()
    }

    property int screenshotIndex: 0
    property int previousScreenshotIndex: -1
    property bool screenshotLayerA: true
    property var releaseState: selectedProject
        ? (window.releaseStates[selectedProject.id]
            || ({ loading: false, error: "", release: null, assets: [] }))
        : ({ loading: false, error: "", release: null, assets: [] })
    property var releaseInfo: releaseState && releaseState.release
        ? releaseState.release : null
    property string releaseTag: releaseState && releaseState.release
        && releaseState.release.tagName
        ? String(releaseState.release.tagName) : "Not available"
    // Linux or Windows: what Install, updates and the version line go by.
    readonly property string launcherBuild: {
        window.launcherRevision
        settingsManager.launchSettingsRevision
        wineSupport.available
        window.chosenBuilds
        return window.launcherBuild(selectedProject)
    }
    readonly property bool windowsLauncher: launcherBuild.indexOf("windows-") === 0
    property var compatibleAssets: releaseInfo && selectedProject
        ? projectCatalog.compatibleAssets(selectedProject.id, releaseInfo.assets || [], launcherBuild) : []
    property var selectedAsset: compatibleAssets.length > 0
        ? compatibleAssets[0] : null
    // The installed version ("" for installs from before versions were
    // recorded) and whether the checked release is newer.
    readonly property string installedVersion: installedProject !== null ? (installedProject.version || "") : ""
    readonly property bool updateAvailable: installedProject !== null && !!releaseInfo
        && compatibleAssets.length > 0 && String(releaseInfo.tagName || "") !== installedVersion
    property var downloadState: selectedProject && selectedAsset
        ? (window.downloadStates[selectedProject.id + "|" + selectedAsset.name]
            || ({ loading: false, installing: false, error: "",
                  bytesReceived: 0, bytesTotal: selectedAsset.size }))
        : ({ loading: false, installing: false, error: "",
             bytesReceived: 0, bytesTotal: 0 })

    // Show a chosen screenshot as the background (cross-fade, like the
    // slideshow) and restart the slideshow timer from it.
    function selectScreenshot(index) {
        const shots = window.selectedGame && window.selectedGame.screenshots
            ? window.selectedGame.screenshots : []
        if (index < 0 || index >= shots.length || index === screenshotIndex)
            return
        previousScreenshotIndex = screenshotIndex
        screenshotIndex = index
        screenshotLayerA = !screenshotLayerA
        detailsScreenshotTimer.restart()
    }

    function revealSwitchedBackground() {
        if (!backgroundFadePending)
            return
        backgroundFadePending = false
        detailsBackgroundFade.restart()
    }

    NumberAnimation {
        id: detailsBackgroundFade
        target: gameDetailsPopup
        property: "gameBackgroundOpacity"
        to: 1.0
        duration: settingsManager.reducedMotion ? 0 : 900
        easing.type: Easing.OutCubic
    }

    function beginAdjacentGameSwitch() {
        detailsContentFrame.grabToImage(function(result) {
            gameBackgroundOpacity = 0.0
            backgroundFadePending = true
            detailsOutgoingSnapshot.source = result.url
            detailsOutgoingSnapshot.x = 0
            detailsOutgoingSnapshot.opacity = 1
            detailsOutgoingSnapshot.visible = true

            window.selectedGame = gameDetailsPopup.switchTargetGame
            gameGrid.currentIndex = gameDetailsPopup.switchTargetIndex
            if (settingsManager.libraryView === "list")
                gameList.positionViewAtIndex(gameGrid.currentIndex, ListView.Contain)
            else if (settingsManager.libraryView === "carousel")
                consoleView.positionViewAtIndex(gameGrid.currentIndex, ListView.Contain)
            else if (settingsManager.libraryView === "shelves")
                shelvesView.positionAtIndex(gameGrid.currentIndex)
            else if (window.sectionedLibraryGrid)
                sectionedGrid.positionAtIndex(gameGrid.currentIndex)
            else
                gameGrid.positionViewAtIndex(gameGrid.currentIndex, GridView.Contain)

            gameDetailsPopup.screenshotIndex = 0
            gameDetailsPopup.previousScreenshotIndex = -1
            gameDetailsPopup.screenshotLayerA = true
            gameDetailsPopup.installPromptVisible = false
            gameDetailsPopup.resettingProjectSelection = true
            gameDetailsPopup.selectedProjectId = gameDetailsPopup.defaultProjectId()
            gameDetailsPopup.resettingProjectSelection = false

            detailsContentFrame.x =
                gameDetailsPopup.switchDirection * gameDetailsPopup.switchTravel
            detailsContentFrame.opacity = 0
            detailsContentFrame.enabled = false
            detailsGameSwitchAnimation.start()

        })
    }

    // Switching games: the old page slides a short way out and fades while
    // the new one glides in from the same side, so the two overlap as a
    // cross-fade instead of two full-width pages chasing each other.
    readonly property real switchTravel: Math.round(window.width * 0.16)

    ParallelAnimation {
        id: detailsGameSwitchAnimation

        NumberAnimation {
            target: detailsOutgoingSnapshot
            property: "x"
            to: -gameDetailsPopup.switchDirection * gameDetailsPopup.switchTravel
            duration: settingsManager.reducedMotion ? 0 : 300
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: detailsOutgoingSnapshot
            property: "opacity"
            from: 1
            to: 0
            duration: settingsManager.reducedMotion ? 0 : 240
            easing.type: Easing.OutQuad
        }

        SequentialAnimation {
            PauseAnimation { duration: settingsManager.reducedMotion ? 0 : 60 }
            ParallelAnimation {
                NumberAnimation {
                    target: detailsContentFrame
                    property: "x"
                    to: 0
                    duration: settingsManager.reducedMotion ? 0 : 380
                    easing.type: Easing.OutQuint
                }
                NumberAnimation {
                    target: detailsContentFrame
                    property: "opacity"
                    from: 0
                    to: 1
                    duration: settingsManager.reducedMotion ? 0 : 300
                    easing.type: Easing.OutCubic
                }
            }
        }

        onFinished: {
            detailsOutgoingSnapshot.visible = false
            detailsOutgoingSnapshot.source = ""
            detailsOutgoingSnapshot.x = 0
            detailsOutgoingSnapshot.opacity = 1
            detailsContentFrame.opacity = 1
            detailsContentFrame.enabled = true
            gameDetailsPopup.switchAnimating = false
            detailsContentFrame.focusPrimaryAction()
        }
    }

    onOpened: {
        // Flatpak may have been installed since: Install appears without a restart.
        window.flatpakFound = launcherDownloadManager.flatpakAvailable()
        resettingProjectSelection = true
        selectedProjectId = defaultProjectId()
        resettingProjectSelection = false
        Qt.callLater(detailsContentFrame.focusPrimaryAction)
        screenshotIndex = 0
        previousScreenshotIndex = -1
        screenshotLayerA = true
        installPromptVisible = false
        if (selectedProject)
            window.loadCachedProjectRelease(selectedProject)
    }

    onSelectedProjectIdChanged: {
        installPromptVisible = false
        if (opened && !resettingProjectSelection && selectedProject)
            window.loadCachedProjectRelease(selectedProject)
    }

    background: Rectangle {
        // Keep the library page fully covered while background screenshots
        // crossfade or wait for the next image to finish loading; faded with
        // the page's background while the cover flies.
        opacity: gameDetailsPopup.revealBackdrop
        color: Qt.rgba(theme.windowBackground.r,
                       theme.windowBackground.g,
                       theme.windowBackground.b, 1.0)
    }

    contentItem: Item {
        id: detailsContentFrame
        width: window.width
        height: window.height
        clip: true

        Image {
            id: detailsOutgoingSnapshot
            z: 100
            width: window.width
            height: window.height
            visible: false
            asynchronous: false
            fillMode: Image.Stretch
            cache: false
        }

        Keys.onPressed: function(event) {
            if (!event.isAutoRepeat)
                window.activeInputDevice = "keyboard"
        }

        // The cover on its way between its Library card and the page.
        GameArtwork {
            id: detailsFlyingCover
            z: 50
            visible: gameDetailsPopup.coverInFlight
            readonly property var from: gameDetailsPopup.flightFrom
            readonly property real f: gameDetailsPopup.flight
            x: from.x + (detailsHero.x + detailsCover.x - from.x) * f
            y: from.y + (detailsHero.y + detailsCover.y - from.y) * f
            width: from.width + (detailsCover.width - from.width) * f
            height: from.height + (detailsCover.height - from.height) * f
            // Kept loaded (it shares the cached image with the page's cover),
            // so the first frames of the flight aren't blank.
            source: window.selectedGame ? window.selectedGame.artworkPath : ""
            platform: window.selectedGame ? window.selectedGame.platform : ""
            themeTokens: theme
            reducedMotion: true
            frameMode: "platform"
            decodeWidth: 1024
            frameInset: 0
            showViewportBackground: false
            edgeRim: true
        }

        HoverHandler {
            acceptedDevices: PointerDevice.Mouse
            onPointChanged: window.notePointer(point.scenePosition)
        }

        // Input hints, styled like the Library hint bar. A reads "Play" or
        // "Install" when that button has focus.
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14
            // The same size as the Library's (mockup Hint-Bar-Floating).
            width: Math.min(parent.width - 48, detailsHintRow.implicitWidth + 44)
            height: window.hintBarHeight
            radius: height / 2
            color: Qt.rgba(theme.sidebarBackground.r, theme.sidebarBackground.g,
                           theme.sidebarBackground.b, 0.90)
            border.color: theme.divider
            z: 20
            opacity: gameDetailsPopup.revealBackdrop

            Row {
                id: detailsHintRow
                anchors.centerIn: parent
                spacing: 20

                ControllerBadge {
                    visible: controllerManager.connected && window.activeInputDevice === "controller"
                    kind: window.controllerDrawing
                    iconHeight: 20
                    fontSize: window.hintFontSize
                    anchors.verticalCenter: parent.verticalCenter
                }

                Repeater {
                    model: window.inputHintItems().map(function(item) {
                        if (item.label !== "Select")
                            return item
                        const label = detailsPlayButton.activeFocus ? "Play"
                            : detailsInstallButton.activeFocus ? "Install" : item.label
                        return Object.assign({}, item, { label: label })
                    })
                    delegate: Row {
                        required property var modelData
                        spacing: 8
                        anchors.verticalCenter: parent ? parent.verticalCenter : undefined

                        Image {
                            visible: modelData.icon !== ""
                            source: modelData.icon
                            width: 17
                            height: 17
                            fillMode: Image.PreserveAspectFit
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        InputKeyChip {
                            visible: modelData.key !== ""
                            key: modelData.key
                            token: modelData.token || ""
                            keyColor: modelData.color
                            round: modelData.round
                            size: window.hintChipSize
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Label {
                            text: modelData.label
                            color: theme.textPrimary
                            font.pixelSize: window.hintFontSize
                            font.weight: Font.DemiBold
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
            }
        }

        Button {
            id: detailsBackButton
            Accessible.name: "Back to Library"
            z: 10
            opacity: gameDetailsPopup.revealText
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.leftMargin: 28
            anchors.topMargin: 24
            width: detailsBackContent.implicitWidth
            height: 28
            padding: 0
            focusPolicy: Qt.StrongFocus
            background: Item { }
            contentItem: RowLayout {
                id: detailsBackContent
                spacing: 8

                Image {
                    source: "qrc:/icons/back.svg"
                    sourceSize: Qt.size(18, 18)
                    Layout.preferredWidth: 18
                    Layout.preferredHeight: 18
                    fillMode: Image.PreserveAspectFit
                    // The icon is white; tinted to the text colour for Light.
                    layer.enabled: theme.light
                    layer.effect: MultiEffect { colorization: 1.0; colorizationColor: theme.textPrimary }
                }

                Label {
                    text: "Back to Library"
                    color: theme.textPrimary
                    font.pixelSize: 12 * theme.fontScale
                    font.bold: true
                    font.underline: detailsBackButton.hovered
                    verticalAlignment: Text.AlignVCenter
                }
            }
            onClicked: gameDetailsPopup.close()
        }

        // The Library's background (mockup Details-Background-B): the same
        // gradient, pattern, wallpaper or moving scene. The Library's own
        // moving scene pauses while Details is open, so only one runs.
        Item {
            anchors.fill: parent
            opacity: gameDetailsPopup.revealBackdrop
            RetroBackground {
                anchors.fill: parent
                pattern: "gradient"
                accent: theme.accent
                topColor: theme.backgroundTop
                midColor: Qt.lighter(theme.windowBackground, 1.12)
                bottomColor: theme.backgroundBottom
            }
            RetroBackground {
                anchors.fill: parent
                visible: settingsManager.libraryBackgroundType === "static"
                    && libraryVisualSettings.stillPattern !== "gradient"
                pattern: visible ? window.stillPattern(libraryVisualSettings.stillPattern).value : "gradient"
                accent: theme.accent
                topColor: theme.backgroundTop
                bottomColor: theme.backgroundBottom
            }
            WallpaperBackground {
                anchors.fill: parent
                visible: settingsManager.libraryBackgroundType === "custom"
                    && settingsManager.customLibraryBackground.length > 0
                source: visible && gameDetailsPopup.visible ? settingsManager.customLibraryBackground : ""
                fitMode: libraryVisualSettings.wallpaperFit
                dimPercent: libraryVisualSettings.wallpaperDim
                dimColor: theme.windowBackground
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.055) }
                    GradientStop { position: 0.42; color: "transparent" }
                    GradientStop { position: 1.0; color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.035) }
                }
            }
            WaveBackground {
                anchors.fill: parent
                visible: settingsManager.libraryBackgroundType === "animated"
                scene: window.movingSceneValue
                waveColor: window.waveColorValue
                topColor: theme.backgroundTop
                bottomColor: theme.backgroundBottom
                speed: window.waveSpeed
                quality: window.waveRenderScale
                fps: window.waveFps
                running: gameDetailsPopup.visible && !settingsManager.reducedMotion
                    && !controllerManager.gameSessionActive
                    && window.active && window.visibility !== Window.Minimized
            }
        }

        // Light in the game's cover colour around its cover (mockup
        // Cover-Tinted-Glow, user 2027-01-02); the accent when Cover colours is
        // off or the cover has no clear colour.
        CoverTintGlow {
            anchors.fill: parent
            opacity: gameDetailsPopup.revealBackdrop
            tint: window.coverTintFor(window.selectedGame)
            centerX: detailsHero.x + detailsCover.x + detailsCover.width / 2
            centerY: detailsHero.y + detailsCover.y + detailsCover.height / 2
            radius: Math.max(width, height) * 0.55
        }

        Item {
            id: detailsScreenshotLayers
            anchors.fill: parent
            // Option B's screenshot hint, kept off: the user chose A.
            visible: gameDetailsPopup.gameHintVisible

        Timer {
            id: detailsScreenshotTimer
            interval: 9000
            repeat: true
            running: !!(gameDetailsPopup.gameHintVisible && gameDetailsPopup.visible && window.active
                && !settingsManager.reducedMotion && window.selectedGame
                && window.selectedGame.screenshots
                && window.selectedGame.screenshots.length > 1)
            onTriggered: {
                const count = window.selectedGame.screenshots.length
                gameDetailsPopup.previousScreenshotIndex = gameDetailsPopup.screenshotIndex
                gameDetailsPopup.screenshotIndex = (gameDetailsPopup.screenshotIndex + 1) % count
                gameDetailsPopup.screenshotLayerA = !gameDetailsPopup.screenshotLayerA
            }
        }

        Image {
            anchors.fill: parent
            visible: !!(window.selectedGame && window.selectedGame.screenshots
                && window.selectedGame.screenshots.length > 0)
            source: visible ? (gameDetailsPopup.screenshotLayerA
                ? window.selectedGame.screenshots[gameDetailsPopup.screenshotIndex]
                : (gameDetailsPopup.previousScreenshotIndex >= 0
                    ? window.selectedGame.screenshots[gameDetailsPopup.previousScreenshotIndex]
                    : window.selectedGame.screenshots[gameDetailsPopup.screenshotIndex])) : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            onStatusChanged: {
                if (status === Image.Error)
                    console.warn("[Details Screenshots] Image failed:", source)
                else if (status === Image.Ready) {
                    if (gameDetailsPopup.screenshotLayerA)
                        gameDetailsPopup.revealSwitchedBackground()
                }
            }
            opacity: visible && gameDetailsPopup.screenshotLayerA
                && status === Image.Ready ? gameDetailsPopup.gameBackgroundOpacity : 0
            Behavior on opacity {
                enabled: !settingsManager.reducedMotion
                NumberAnimation { duration: 1500; easing.type: Easing.InOutCubic }
            }
        }
        Image {
            anchors.fill: parent
            visible: !!(window.selectedGame && window.selectedGame.screenshots
                && window.selectedGame.screenshots.length > 0)
            source: visible ? (gameDetailsPopup.screenshotLayerA
                ? (gameDetailsPopup.previousScreenshotIndex >= 0
                    ? window.selectedGame.screenshots[gameDetailsPopup.previousScreenshotIndex]
                    : window.selectedGame.screenshots[gameDetailsPopup.screenshotIndex])
                : window.selectedGame.screenshots[gameDetailsPopup.screenshotIndex]) : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            onStatusChanged: {
                if (status === Image.Error)
                    console.warn("[Details Screenshots] Image failed:", source)
                else if (status === Image.Ready) {
                    if (!gameDetailsPopup.screenshotLayerA)
                        gameDetailsPopup.revealSwitchedBackground()
                }
            }
            opacity: visible && !gameDetailsPopup.screenshotLayerA
                && status === Image.Ready ? gameDetailsPopup.gameBackgroundOpacity : 0
            Behavior on opacity {
                enabled: !settingsManager.reducedMotion
                NumberAnimation { duration: 1500; easing.type: Easing.InOutCubic }
            }
        }
        }

        // Option B without screenshots, and the old cover backdrop, are no
        // longer shown: the Library background is enough on its own.
        Image {
            id: detailsBackdropImage
            anchors.fill: parent
            visible: false
            source: ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            opacity: status === Image.Ready
                ? 0.62 * gameDetailsPopup.gameBackgroundOpacity : 0
            onStatusChanged: {
                if (status === Image.Ready && visible)
                    gameDetailsPopup.revealSwitchedBackground()
            }
            Behavior on opacity {
                enabled: !settingsManager.reducedMotion
                NumberAnimation { duration: 900; easing.type: Easing.OutCubic }
            }
        }

        MultiEffect {
            anchors.fill: detailsBackdropImage
            source: detailsBackdropImage
            visible: detailsBackdropImage.visible
            blurEnabled: true
            blur: 0.86
            autoPaddingEnabled: false
        }

        // Nothing to show behind the page (no screenshot, no cover): a soft
        // glow in the theme's accent, so the page never sits on a flat colour.
        Item {
            anchors.fill: parent
            visible: false
            Rectangle {
                id: detailsGlowSource
                width: parent.width * 0.7
                height: width
                radius: width / 2
                x: parent.width * 0.48
                y: -height * 0.42
                color: theme.accent
                opacity: 0.28
                visible: false
            }
            MultiEffect {
                anchors.fill: detailsGlowSource
                source: detailsGlowSource
                opacity: detailsGlowSource.opacity
                blurEnabled: true
                blur: 1.0
                blurMax: 64
                autoPaddingEnabled: true
            }
        }

        // Darkest on the left, where the title, About and screenshots are, so
        // they stay readable over a bright screenshot; lighter to the right,
        // where the Recompilation card has its own background.
        Rectangle {
            anchors.fill: parent
            opacity: gameDetailsPopup.revealBackdrop
            gradient: Gradient {
                orientation: Gradient.Horizontal
                // Lighter than over full screenshots: the Library background
                // is already dark, so this only steadies the text side.
                GradientStop {
                    position: 0.0
                    color: Qt.rgba(theme.windowBackground.r,
                                   theme.windowBackground.g,
                                   theme.windowBackground.b, 0.42)
                }
                GradientStop {
                    position: 0.5
                    color: Qt.rgba(theme.windowBackground.r,
                                   theme.windowBackground.g,
                                   theme.windowBackground.b, 0.18)
                }
                GradientStop {
                    position: 1.0
                    color: "transparent"
                }
            }
        }

        // ------------------------------------------------------------------
        // Layout (redesign pass 2): cover at its platform shape beside the
        // title and the primary launcher action, then About / Screenshots
        // and a Recompilation card. All actions call the same window helpers
        // and popup state as before.
        // ------------------------------------------------------------------
        readonly property real pageMargin: Math.max(32, Math.min(88, width * 0.045))
        // Spare height when everything fits; the hero moves down by part of
        // it so the page is centered (slightly high) instead of top-heavy.
        readonly property real verticalSlack: Math.max(0,
            (height - 76 - 70) - (detailsHero.height + 32 + gameInfoScroll.contentHeight))
        readonly property var gamePosition: {
            const games = window.libraryGames
            if (!window.selectedGame)
                return { index: -1, count: games.length }
            for (let i = 0; i < games.length; ++i) {
                if (Number(games[i].id) === Number(window.selectedGame.id))
                    return { index: i, count: games.length }
            }
            return { index: -1, count: games.length }
        }

        // LB / RB position, top right.
        Row {
            z: 10
            opacity: gameDetailsPopup.revealText
            anchors.right: parent.right
            anchors.rightMargin: 28
            anchors.top: parent.top
            anchors.topMargin: 26
            spacing: 10
            visible: detailsContentFrame.gamePosition.index >= 0
            Label {
                visible: window.activeInputDevice === "controller" && controllerManager.connected
                text: window.platformCycleButtonLabels()[0]
                color: theme.textMuted
                font.pixelSize: 10 * theme.fontScale
                font.bold: true
                leftPadding: 6; rightPadding: 6; topPadding: 2; bottomPadding: 2
                background: Rectangle { radius: 4; color: "transparent"; border.color: theme.divider }
            }
            Label {
                text: (detailsContentFrame.gamePosition.index + 1) + " of " + detailsContentFrame.gamePosition.count
                color: theme.textSecondary
                font.pixelSize: 12 * theme.fontScale
            }
            Label {
                visible: window.activeInputDevice === "controller" && controllerManager.connected
                text: window.platformCycleButtonLabels()[1]
                color: theme.textMuted
                font.pixelSize: 10 * theme.fontScale
                font.bold: true
                leftPadding: 6; rightPadding: 6; topPadding: 2; bottomPadding: 2
                background: Rectangle { radius: 4; color: "transparent"; border.color: theme.divider }
            }
        }

        // Hero: cover, chips, title, metadata line, primary action.
        Item {
            id: detailsHero
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: detailsContentFrame.pageMargin
            anchors.rightMargin: detailsContentFrame.pageMargin
            anchors.topMargin: 76 + Math.round(detailsContentFrame.verticalSlack * 0.42)
            readonly property real coverHeight: Math.round(Math.max(220, Math.min(360, detailsContentFrame.height * 0.36)))
            // No metadata matched this game yet.
            readonly property bool noGameInfo: !!window.selectedGame
                && (!window.selectedGame.metadataTitle || window.selectedGame.metadataTitle.length === 0)
            readonly property string gameFileName: window.selectedGame && window.selectedGame.path
                ? String(window.selectedGame.path).split("/").pop() : ""
            // A multi-disc game's discs, from the library (kept current by rescans).
            readonly property var libraryEntry: window.selectedGame
                ? (window.allLibraryGames.find(entry => Number(entry.id) === Number(window.selectedGame.id)) || null)
                : null
            readonly property int discTotal: libraryEntry ? Number(libraryEntry.discTotal || 0) : 0
            readonly property var missingDiscs: libraryEntry
                ? (libraryEntry.missingDiscs || []).concat(
                      (libraryEntry.discs || []).filter(disc => !disc.found).map(disc => disc.number))
                      .sort((a, b) => a - b)
                : []
            readonly property string discText: discTotal > 1 ? discTotal + " discs" : ""
            readonly property var incompleteDiscs: libraryEntry ? (libraryEntry.incompleteDiscs || []) : []
            // A disc that is there but not whole: its .bin or its .cue is gone.
            readonly property string incompleteDiscText: incompleteDiscs.map(disc => {
                const name = disc.number > 0 ? "Disc " + disc.number : "This game"
                const parts = disc.missing || []
                if (parts.length === 1 && parts[0] === ".cue")
                    return name + " is missing its .cue file. Put it back beside its .bin file."
                return name + " is missing " + (parts.length === 1 ? "its track file " : "its track files ")
                    + parts.join(", ") + ". Put " + (parts.length === 1 ? "it" : "them") + " back beside its .cue file."
            }).join(" ")
            readonly property string missingDiscText: {
                if (missingDiscs.length === 0)
                    return incompleteDiscText
                const names = missingDiscs.map(number => "Disc " + number)
                const list = names.length === 1 ? names[0]
                    : names.slice(0, -1).join(", ") + " and " + names[names.length - 1]
                return list + (names.length === 1 ? " is" : " are")
                    + " missing. Put " + (names.length === 1 ? "it" : "them") + " in your "
                    + (window.selectedGame ? window.selectedGame.platform : "") + " folder, named like the other discs."
                    + (incompleteDiscText.length > 0 ? " " + incompleteDiscText : "")
            }
            height: coverHeight

            GameArtwork {
                id: detailsCover
                anchors.left: parent.left
                anchors.top: parent.top
                height: detailsHero.coverHeight
                width: Math.round(height * LibraryGridLayout.frameRatioForPlatform(
                    window.selectedGame ? window.selectedGame.platform : ""))
                source: window.selectedGame ? window.selectedGame.artworkPath : ""
                platform: window.selectedGame ? window.selectedGame.platform : ""
                themeTokens: theme
                reducedMotion: settingsManager.reducedMotion
                frameMode: "platform"
                decodeWidth: 1024
                frameInset: 0
                showViewportBackground: false
                edgeRim: true
                // Hidden while its flying copy is on the way; with no Library
                // cover to fly from, it fades in with the text.
                opacity: gameDetailsPopup.coverInFlight ? 0 : gameDetailsPopup.revealText
            }

            ColumnLayout {
                opacity: gameDetailsPopup.revealText
                anchors.left: detailsCover.right
                anchors.leftMargin: 36
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                spacing: 10

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle {
                        height: 26
                        width: detailsPlatformChipLabel.implicitWidth + 24
                        radius: 13
                        color: Qt.rgba(theme.textPrimary.r, theme.textPrimary.g, theme.textPrimary.b, 0.14)
                        Label {
                            id: detailsPlatformChipLabel
                            anchors.centerIn: parent
                            text: window.selectedGame
                                ? window.platformDisplayName(window.selectedGame.platform).toUpperCase() : ""
                            color: theme.textPrimary
                            font.pixelSize: 11 * theme.fontScale
                            font.bold: true
                            font.letterSpacing: 0.6
                        }
                    }
                    Rectangle {
                        visible: detailsHero.noGameInfo
                        height: 26
                        width: detailsNoInfoChipLabel.implicitWidth + 24
                        radius: 13
                        color: Qt.rgba(theme.warningSurface.r, theme.warningSurface.g, theme.warningSurface.b, 0.7)
                        Label {
                            id: detailsNoInfoChipLabel
                            anchors.centerIn: parent
                            text: "NO GAME INFO"
                            color: theme.warningText
                            font.pixelSize: 11 * theme.fontScale
                            font.bold: true
                            font.letterSpacing: 0.6
                        }
                    }
                    Rectangle {
                        visible: gameDetailsPopup.selectedProject !== null
                        height: 26
                        width: detailsProjectChipLabel.implicitWidth + 24
                        radius: 13
                        color: gameDetailsPopup.installedProject !== null
                            ? Qt.rgba(theme.success.r, theme.success.g, theme.success.b, 0.16)
                            : Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                        Label {
                            id: detailsProjectChipLabel
                            anchors.centerIn: parent
                            text: !gameDetailsPopup.selectedProject ? ""
                                : gameDetailsPopup.selectedProject.name
                                    + (gameDetailsPopup.installedProject !== null ? " · Installed"
                                        : (gameDetailsPopup.downloadState.loading || gameDetailsPopup.downloadState.installing)
                                            ? " · Installing" : " · Available")
                            color: gameDetailsPopup.installedProject !== null ? theme.success : theme.accentHover
                            font.pixelSize: 11 * theme.fontScale
                            font.bold: true
                        }
                    }
                    Rectangle {
                        visible: gameDetailsPopup.selectedProject !== null
                            && gameDetailsPopup.selectedProject.developmentStatus !== undefined
                            && gameDetailsPopup.selectedProject.developmentStatus !== "playable"
                        height: 26
                        width: detailsDevStatusLabel.implicitWidth + 24
                        radius: 13
                        color: gameDetailsPopup.selectedProject
                            && gameDetailsPopup.selectedProject.developmentStatus === "beta"
                            ? theme.warningSurface : theme.neutralStatusSurface
                        Label {
                            id: detailsDevStatusLabel
                            anchors.centerIn: parent
                            text: gameDetailsPopup.selectedProject
                                ? String(gameDetailsPopup.selectedProject.developmentStatus).replace("_", " ").toUpperCase() : ""
                            color: theme.warningText
                            font.pixelSize: 11 * theme.fontScale
                            font.bold: true
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: window.selectedGame
                        ? (window.selectedGame.metadataTitle || window.selectedGame.title) : ""
                    color: theme.textPrimary
                    font.pixelSize: 46 * theme.fontScale
                    font.bold: true
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                Label {
                    Layout.fillWidth: true
                    readonly property string year: window.selectedGame && window.selectedGame.metadataReleaseDate
                        ? String(window.selectedGame.metadataReleaseDate).substring(0, 4) : ""
                    readonly property string rating: window.selectedGame
                        ? window.formatGameRating(window.selectedGame.metadataRating) : ""
                    text: [year, rating, detailsHero.discText].filter(part => part.length > 0).join("  ·  ")
                        || (detailsHero.noGameInfo && detailsHero.gameFileName.length > 0
                            ? "From your library  ·  " + detailsHero.gameFileName : "")
                    visible: text.length > 0
                    color: theme.textSecondary
                    font.pixelSize: 15 * theme.fontScale
                }
                Label {
                    Layout.fillWidth: true
                    visible: detailsHero.missingDiscText.length > 0
                    text: detailsHero.missingDiscText
                    color: theme.warning
                    font.pixelSize: 14 * theme.fontScale
                    wrapMode: Text.Wrap
                }

                // Primary action, following the launcher lifecycle.
                RowLayout {
                    id: detailsActions
                    Layout.topMargin: 8
                    spacing: 10
                    readonly property bool hasProject: gameDetailsPopup.selectedProject !== null
                    readonly property bool installed: gameDetailsPopup.installedProject !== null
                    readonly property bool busy: !!gameDetailsPopup.downloadState.loading
                        || !!gameDetailsPopup.downloadState.installing
                    readonly property bool running: hasProject
                        && !!window.runningLaunchers[gameDetailsPopup.selectedProject.id]
                    readonly property bool canInstall: hasProject && !installed && !busy
                        && !gameDetailsPopup.releaseState.loading
                        && gameDetailsPopup.compatibleAssets.length > 0
                        && !window.needsWindowsSwitch(gameDetailsPopup.selectedProject)
                        && !window.needsFlatpak(gameDetailsPopup.selectedProject)
                    readonly property bool canFind: hasProject && !installed && !busy
                        && !window.needsWindowsSwitch(gameDetailsPopup.selectedProject)
                        && !window.needsFlatpak(gameDetailsPopup.selectedProject)
                        && !gameDetailsPopup.releaseState.loading
                        && !gameDetailsPopup.releaseInfo
                        && gameDetailsPopup.releaseState.error.length === 0

                    // The other buttons of the row: the same pill as Play, in the
                    // quiet fill; "accented" (an update to install) takes the accent.
                    component DetailsPillButton: Button {
                        id: pill
                        property bool accented: false
                        palette.buttonText: accented && enabled ? theme.accentText : theme.textPrimary
                        icon.color: accented && enabled ? theme.accentText : theme.textPrimary
                        implicitHeight: 52
                        leftPadding: 24
                        rightPadding: 24
                        background: Rectangle {
                            radius: height / 2
                            color: !pill.enabled ? Qt.rgba(theme.controlBackground.r, theme.controlBackground.g,
                                                           theme.controlBackground.b, 0.55)
                                : pill.accented ? theme.accent
                                : pill.hovered ? theme.controlHover : theme.controlBackground
                            border.width: pill.activeFocus ? 3 : 0
                            border.color: theme.textPrimary
                        }
                    }

                    // Installed: Play.
                    Button {
                        id: detailsPlayButton
// Dark text and icon on the accent, as on every accent fill: white was
                        // hard to read on light accents like Emerald Pulse (user, 2026-12-31).
                        palette.buttonText: enabled ? theme.accentText : theme.textPrimary
                        icon.color: enabled ? theme.accentText : theme.textPrimary
                        visible: detailsActions.installed
                        // A Windows launcher needs the Wine switch on and Wine installed.
                        // Its build tools still installing: wait for them.
                        readonly property bool waitingForTools: window.toolchainBusy(gameDetailsPopup.selectedProject)
                        enabled: !detailsActions.running && !detailsActions.busy && !waitingForTools
                            && gameDetailsPopup.launchState.state !== "wine_off"
                            && gameDetailsPopup.launchState.state !== "wine_missing"
                        text: detailsActions.running ? "Running…"
                            : waitingForTools ? "Waiting for build tools…" : "Play"
                        icon.source: "qrc:/icons/play.svg"
                        icon.width: 18
                        icon.height: 18
                        implicitHeight: 52
                        leftPadding: waitingForTools ? 24 : padding
                        rightPadding: waitingForTools ? 24 : padding
                        Layout.preferredWidth: waitingForTools ? Math.max(150, implicitWidth) : 150
                        background: Rectangle {
                            radius: height / 2
                            color: detailsPlayButton.enabled ? theme.accent : theme.controlBackground
                            border.width: detailsPlayButton.activeFocus ? 3 : 0
                            border.color: theme.textPrimary
                        }
                        onClicked: window.launchSupportedGame(gameDetailsPopup.selectedProject.id, window.selectedGame)
                    }
                    // Not installed, release found: Install (asks to confirm below).
                    Button {
                        id: detailsInstallButton
// Dark text and icon on the accent, as on every accent fill: white was
                        // hard to read on light accents like Emerald Pulse (user, 2026-12-31).
                        palette.buttonText: theme.accentText
                        icon.color: theme.accentText
                        visible: detailsActions.canInstall && !gameDetailsPopup.installPromptVisible
                        // "&&": a single "&" in a button marks a keyboard shortcut and isn't shown.
                        text: "Install " + (gameDetailsPopup.selectedProject ? gameDetailsPopup.selectedProject.name.replace(/&/g, "&&") : "")
                            + (gameDetailsPopup.windowsLauncher ? " (Windows)" : "")
                        icon.source: "qrc:/icons/install.svg"
                        icon.width: 18
                        icon.height: 18
                        implicitHeight: 52
                        leftPadding: 24
                        rightPadding: 24
                        background: Rectangle {
                            radius: height / 2
                            color: theme.accent
                            border.width: detailsInstallButton.activeFocus ? 3 : 0
                            border.color: theme.textPrimary
                        }
                        onClicked: {
                            gameDetailsPopup.installPromptVisible = true
                            // Yes takes focus, so the choice is visible straight away.
                            Qt.callLater(function() { detailsInstallYesButton.forceActiveFocus() })
                        }
                    }
                    // Install confirmation; a launcher that builds the game
                    // on its first start says so (user, 2026-12-22).
                    Label {
                        visible: gameDetailsPopup.installPromptVisible && !detailsActions.installed
                        readonly property bool builds: !!gameDetailsPopup.selectedProject
                                                       && gameDetailsPopup.selectedProject.buildsOnFirstStart === true
                        Layout.maximumWidth: builds ? 560 * theme.fontScale : -1
                        wrapMode: Text.Wrap
                        textFormat: Text.StyledText
                        // The question in bold, the build note in normal weight.
                        text: "<b>" + (gameDetailsPopup.selectedProject
                            ? (gameDetailsPopup.selectedProject.developmentStatus === "beta"
                                ? "Install this BETA launcher?"
                                : gameDetailsPopup.selectedProject.developmentStatus === "alpha"
                                    ? "Install this ALPHA launcher?"
                                    : "Install this launcher?")
                            : "Install launcher?") + "</b>"
                            + (builds ? " It builds the game on first start, which takes a while and may consume a lot of CPU." : "")
                        color: theme.textPrimary
                        font.pixelSize: 15 * theme.fontScale
                    }
                    PromptChoiceButton {
                        id: detailsInstallYesButton
                        visible: gameDetailsPopup.installPromptVisible && !detailsActions.installed
                        primary: true
                        text: "Yes"
                        glyph: "✓"
                        onClicked: {
                            gameDetailsPopup.installPromptVisible = false
                            // Checks for the newest release first, then installs it.
                            window.installNewestRelease(gameDetailsPopup.selectedProject)
                        }
                    }
                    PromptChoiceButton {
                        visible: gameDetailsPopup.installPromptVisible && !detailsActions.installed
                        text: "No"
                        glyph: "✕"
                        onClicked: {
                            gameDetailsPopup.installPromptVisible = false
                            Qt.callLater(function() { detailsInstallButton.forceActiveFocus() })
                        }
                    }
                    // Windows-only project with Windows launchers not available:
                    // go to the switch in Settings › Library.
                    Button {
                        id: detailsWineSettingsButton
                        visible: window.needsWindowsSwitch(gameDetailsPopup.selectedProject)
                        text: "Library settings"
                        implicitHeight: 52
                        leftPadding: 24
                        rightPadding: 24
                        background: Rectangle {
                            radius: height / 2
                            color: theme.accent
                            border.width: detailsWineSettingsButton.activeFocus ? 3 : 0
                            border.color: theme.textPrimary
                        }
                        onClicked: {
                            gameDetailsPopup.close()
                            currentPage = "Settings"
                            settingsPage.section = "Library"
                            Qt.callLater(function() { libraryNavigationButton.forceActiveFocus() })
                        }
                    }
                    // Not installed, release not checked yet: look it up.
                    Button {
                        id: detailsFindButton
                        visible: detailsActions.canFind
                        enabled: !window.pendingReleaseRequestsForProject(
                            gameDetailsPopup.selectedProject ? gameDetailsPopup.selectedProject.id : "")
                        text: "Find compatible launcher"
                        implicitHeight: 52
                        leftPadding: 24
                        rightPadding: 24
                        background: Rectangle {
                            radius: height / 2
                            color: theme.accent
                            border.width: detailsFindButton.activeFocus ? 3 : 0
                            border.color: theme.textPrimary
                        }
                        onClicked: window.checkProjectRelease(gameDetailsPopup.selectedProject)
                    }
                    // Checking for a release while not installed.
                    DetailsPillButton {
                        visible: detailsActions.hasProject && !detailsActions.installed && !detailsActions.busy
                            && gameDetailsPopup.releaseState.loading
                        enabled: false
                        text: "Checking for releases…"
                    }
                    // Downloading / installing progress.
                    //
                    // QML's clip cuts to a square, not to rounded corners, so each
                    // fill is a clipped window onto a pill the size of the track:
                    // what shows is always inside the track's rounded shape.
                    Rectangle {
                        id: progressTrack
                        visible: detailsActions.busy
                        Layout.preferredWidth: 320
                        Layout.preferredHeight: 52
                        radius: height / 2
                        color: theme.controlBackground
                        Accessible.role: Accessible.ProgressBar
                        Accessible.name: detailsProgressLabel.text
                        readonly property real progress: gameDetailsPopup.downloadState.installing ? 1
                            : gameDetailsPopup.downloadState.bytesTotal > 0
                                ? Math.max(0, Math.min(1, (gameDetailsPopup.downloadState.bytesReceived || 0)
                                    / gameDetailsPopup.downloadState.bytesTotal)) : 0
                        readonly property bool installing: !!gameDetailsPopup.downloadState.installing
                        // Flatpak reports no progress RecompStation can read, so
                        // while it installs a segment moves along instead.
                        readonly property bool flatpakInstalling: installing
                            && window.flatpakLauncher(gameDetailsPopup.selectedProject)
                        readonly property bool animate: visible && !settingsManager.reducedMotion
                        readonly property color fillColor: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.6)

                        // Filled part: grows smoothly as the download goes on.
                        Item {
                            id: progressFill
                            visible: !progressTrack.flatpakInstalling
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: progressTrack.width * progressTrack.progress
                            clip: true
                            Behavior on width {
                                enabled: progressTrack.animate
                                SmoothedAnimation { velocity: -1; duration: 450; easing.type: Easing.OutCubic }
                            }
                            Rectangle {
                                width: progressTrack.width
                                height: progressTrack.height
                                radius: progressTrack.radius
                                color: progressTrack.fillColor
                            }
                        }

                        // A soft light passes over the fill while it installs,
                        // so it's clear the work is still going on. It stays in
                        // the straight middle of the track and fades in and out,
                        // so it never reaches the rounded ends.
                        Rectangle {
                            id: installSheen
                            visible: progressTrack.installing && !progressTrack.flatpakInstalling
                                && progressTrack.animate
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: progressTrack.width * 0.35
                            x: progressTrack.radius
                            opacity: 0
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: "transparent" }
                                GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.2) }
                                GradientStop { position: 1.0; color: "transparent" }
                            }
                            ParallelAnimation {
                                running: installSheen.visible
                                loops: Animation.Infinite
                                NumberAnimation {
                                    target: installSheen; property: "x"
                                    from: progressTrack.radius
                                    to: progressTrack.width - progressTrack.radius - installSheen.width
                                    duration: 1600; easing.type: Easing.InOutSine
                                }
                                SequentialAnimation {
                                    NumberAnimation {
                                        target: installSheen; property: "opacity"
                                        from: 0; to: 1; duration: 600; easing.type: Easing.OutSine
                                    }
                                    PauseAnimation { duration: 400 }
                                    NumberAnimation {
                                        target: installSheen; property: "opacity"
                                        from: 1; to: 0; duration: 600; easing.type: Easing.InSine
                                    }
                                }
                            }
                        }

                        // Flatpak: a segment glides from one end to the other.
                        Item {
                            id: flatpakInstallSegment
                            visible: progressTrack.flatpakInstalling
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: progressTrack.width * 0.35
                            x: (progressTrack.width - width) / 2
                            clip: true
                            Rectangle {
                                x: -flatpakInstallSegment.x
                                width: progressTrack.width
                                height: progressTrack.height
                                radius: progressTrack.radius
                                color: progressTrack.fillColor
                            }
                            NumberAnimation on x {
                                running: flatpakInstallSegment.visible && progressTrack.animate
                                loops: Animation.Infinite
                                from: -flatpakInstallSegment.width
                                to: progressTrack.width
                                duration: 1600
                                easing.type: Easing.InOutSine
                            }
                        }

                        Label {
                            id: detailsProgressLabel
                            anchors.centerIn: parent
                            text: progressTrack.flatpakInstalling ? "Installing with Flatpak…"
                                : progressTrack.installing
                                ? "Installing…"
                                : "Downloading…  " + Math.floor(progressTrack.progress * 100) + "%"
                            color: theme.textPrimary
                            font.pixelSize: 14 * theme.fontScale
                            font.bold: true
                        }
                    }
                    // While downloading (not once unpacking starts): stop it.
                    DetailsPillButton {
                        id: detailsCancelDownloadButton
                        visible: !!gameDetailsPopup.downloadState.loading && !gameDetailsPopup.downloadState.installing
                        text: "\u2715  Cancel"
                        Layout.minimumWidth: 110
                        Accessible.name: "Cancel the download"
                        onVisibleChanged: {
                            if (visible && gameDetailsPopup.visible)
                                Qt.callLater(function() { detailsCancelDownloadButton.forceActiveFocus() })
                        }
                        onClicked: {
                            window.cancelAssetDownload(gameDetailsPopup.selectedProject, gameDetailsPopup.selectedAsset)
                            Qt.callLater(detailsContentFrame.focusPrimaryAction)
                        }
                    }
                    // Release check failed: retry.
                    DetailsPillButton {
                        visible: detailsActions.hasProject && gameDetailsPopup.releaseState.error.length > 0
                            && !detailsActions.installed
                        text: "Retry"
                        Layout.minimumWidth: 110
                        onClicked: window.checkProjectRelease(gameDetailsPopup.selectedProject)
                    }
                    // Installed: check for a newer release, or update to it. An
                    // update swaps versions safely and keeps saves; not while running.
                    DetailsPillButton {
                        visible: detailsActions.installed && !detailsActions.busy
                        enabled: !gameDetailsPopup.releaseState.loading && !detailsActions.running
                            && !(gameDetailsPopup.selectedProject
                                 && window.pendingReleaseRequestsForProject(gameDetailsPopup.selectedProject.id))
                        text: gameDetailsPopup.releaseState.loading ? "Checking…"
                            : gameDetailsPopup.updateAvailable ? "Update to " + gameDetailsPopup.releaseTag
                            : "Check for updates"
                        accented: gameDetailsPopup.updateAvailable
                        onClicked: {
                            if (gameDetailsPopup.updateAvailable && gameDetailsPopup.selectedAsset)
                                window.startAssetDownload(gameDetailsPopup.selectedProject, gameDetailsPopup.selectedAsset,
                                    { releaseTag: String(gameDetailsPopup.releaseInfo.tagName || ""), replace: true })
                            else
                                window.checkProjectRelease(gameDetailsPopup.selectedProject)
                        }
                    }
                    Button {
                        id: detailsMoreButton
                        visible: detailsActions.installed
                        text: "⋯"
                        Accessible.name: "More actions"
                        implicitHeight: 52
                        implicitWidth: 52
                        background: Rectangle {
                            radius: height / 2
                            color: detailsMoreMenu.visible
                                ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.3)
                                : detailsMoreButton.hovered ? theme.controlHover : theme.controlBackground
                            // The same focus ring as the rest of the row; the accent
                            // while its menu is open.
                            border.width: detailsMoreButton.activeFocus ? 3 : detailsMoreMenu.visible ? 2 : 0
                            border.color: detailsMoreButton.activeFocus ? theme.textPrimary : theme.accent
                        }
                        onClicked: detailsMoreMenu.visible ? detailsMoreMenu.close() : detailsMoreMenu.open()

                        // ⋯ opens a small menu under the button. D-pad moves inside
                        // it, A picks, B or Esc closes it; Uninstall still asks.
                        Popup {
                            id: detailsMoreMenu
                            y: detailsMoreButton.height + 8
                            width: 270
                            padding: 7
                            modal: true
                            dim: false
                            focus: true
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                            readonly property var installation: gameDetailsPopup.installedProject
                            readonly property string logPath: gameDetailsPopup.selectedProject
                                ? platformManager.dataDirectory + "/logs/launchers/"
                                    + gameDetailsPopup.selectedProject.id + ".log" : ""
                            onOpened: {
                                uiSounds.play("menu")
                                Qt.callLater(function() { detailsShowFolderItem.forceActiveFocus() })
                            }
                            onClosed: {
                                if (gameDetailsPopup.visible && detailsMoreButton.visible)
                                    detailsMoreButton.forceActiveFocus()
                            }
                            background: Rectangle {
                                radius: 14
                                color: theme.windowBackground
                                border.color: theme.divider
                            }

                            component MoreMenuItem: Button {
                                id: menuItem
                                property bool danger: false
                                property string note: ""
                                property string iconSource: ""
                                Layout.fillWidth: true
                                implicitHeight: 42
                                leftPadding: 14
                                rightPadding: 14
                                activeFocusOnTab: true
                                focusPolicy: Qt.StrongFocus
                                contentItem: RowLayout {
                                    spacing: 10
                                    Image {
                                        visible: menuItem.iconSource.length > 0
                                        source: menuItem.iconSource
                                        sourceSize: Qt.size(16, 16)
                                        Layout.preferredWidth: 16
                                        Layout.preferredHeight: 16
                                        opacity: 0.85
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: menuItem.text
                                        color: menuItem.danger ? theme.error : theme.textPrimary
                                        font.pixelSize: 14.5 * theme.fontScale
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        visible: menuItem.note.length > 0
                                        text: menuItem.note
                                        color: theme.textMuted
                                        font.pixelSize: 12 * theme.fontScale
                                    }
                                }
                                background: Rectangle {
                                    radius: 9
                                    color: menuItem.activeFocus
                                        ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.22)
                                        : menuItem.hovered ? theme.controlHover : "transparent"
                                    border.width: menuItem.activeFocus ? 2 : 0
                                    border.color: theme.accent
                                }
                            }

                            contentItem: ColumnLayout {
                                spacing: 2
                                MoreMenuItem {
                                    id: detailsShowFolderItem
                                    text: "Show install folder"
                                    iconSource: "qrc:/icons/folder.svg"
                                    enabled: !!detailsMoreMenu.installation && !!detailsMoreMenu.installation.directory
                                    onClicked: {
                                        detailsMoreMenu.close()
                                        Qt.openUrlExternally(window.fileUrl(detailsMoreMenu.installation.directory))
                                    }
                                }
                                MoreMenuItem {
                                    text: "Open launcher log"
                                    iconSource: "qrc:/icons/log.svg"
                                    // Before the first start there is no log yet:
                                    // open the folder the logs go to instead.
                                    onClicked: {
                                        detailsMoreMenu.close()
                                        const path = detailsMoreMenu.logPath
                                        Qt.openUrlExternally(window.fileUrl((platformManager.pathExists(path)
                                            ? path : platformManager.dataDirectory + "/logs")))
                                    }
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 8
                                    Layout.rightMargin: 8
                                    Layout.topMargin: 4
                                    Layout.bottomMargin: 4
                                    implicitHeight: 1
                                    color: theme.divider
                                }
                                MoreMenuItem {
                                    text: gameDetailsPopup.supportedProjects.length > 1 && gameDetailsPopup.selectedProject
                                        ? "Uninstall " + gameDetailsPopup.selectedProject.name + "…" : "Uninstall…"
                                    iconSource: "qrc:/icons/uninstall.svg"
                                    danger: true
                                    note: "asks first"
                                    onClicked: {
                                        detailsMoreMenu.close()
                                        window.pendingUninstallProjectId = gameDetailsPopup.selectedProject.id
                                        window.openUninstallDialog([gameDetailsPopup.selectedProject.id], false)
                                    }
                                }
                            }
                        }
                    }
                    // No game info: look it up again, or open the metadata settings.
                    // The main action when the game has no launcher to install.
                    Button {
                        id: detailsFindInfoButton
                        readonly property bool primary: !detailsActions.hasProject
                        visible: detailsHero.noGameInfo
                        enabled: (metadataManager.configured
                            || (settingsManager.launchBoxEnabled && launchBoxCatalogManager.catalogAvailable))
                            && !metadataMatcher.busy
                        text: metadataMatcher.busy ? "Looking…" : "Find game info"
                        implicitHeight: primary ? 52 : 46
                        leftPadding: 22
                        rightPadding: 22
                        contentItem: Label {
                            text: detailsFindInfoButton.text
                            color: detailsFindInfoButton.primary && detailsFindInfoButton.enabled
                                ? theme.windowBackground : theme.textPrimary
                            font.pixelSize: 15 * theme.fontScale
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: height / 2
                            color: detailsFindInfoButton.primary && detailsFindInfoButton.enabled
                                ? theme.textPrimary
                                : detailsFindInfoButton.hovered ? theme.controlHover : theme.controlBackground
                            border.width: detailsFindInfoButton.activeFocus ? 3 : 0
                            border.color: theme.accent
                        }
                        onClicked: {
                            console.info("[UI] Find game info requested for game ID:", window.selectedGame.id)
                            metadataMatcher.scrapeGame(window.selectedGame.id)
                        }
                    }
                    Button {
                        id: detailsMetadataSettingsButton
                        visible: detailsHero.noGameInfo
                        text: "Metadata settings"
                        implicitHeight: 46
                        leftPadding: 22
                        rightPadding: 22
                        contentItem: Label {
                            text: detailsMetadataSettingsButton.text
                            color: theme.textPrimary
                            font.pixelSize: 15 * theme.fontScale
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: height / 2
                            color: detailsMetadataSettingsButton.hovered ? theme.controlHover : theme.controlBackground
                            border.width: detailsMetadataSettingsButton.activeFocus ? 3 : 0
                            border.color: theme.accent
                        }
                        onClicked: {
                            gameDetailsPopup.close()
                            currentPage = "Settings"
                            settingsPage.section = "Metadata"
                            Qt.callLater(function() {
                                metadataNavigationButton.forceActiveFocus()
                            })
                        }
                    }
                    Connections {
                        target: gameDetailsPopup
                        function onSelectedProjectChanged() { detailsMoreMenu.close() }
                        function onClosed() { detailsMoreMenu.close() }
                    }
                }

                // Will Play just work? One line, and what to do if not.
                RowLayout {
                    id: detailsLaunchStatus
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    spacing: 12
                    visible: (gameDetailsPopup.installedProject !== null
                              || gameDetailsPopup.launchState.state === "other_installed")
                        && (gameDetailsPopup.launchState.state || "").length > 0
                        && !(gameDetailsPopup.selectedProject
                             && window.launchErrors[gameDetailsPopup.selectedProject.id])
                    readonly property string stateName: gameDetailsPopup.launchState.state || ""
                    readonly property color toneColor: gameDetailsPopup.launchTone === "ok" ? theme.success
                        : gameDetailsPopup.launchTone === "warn" ? theme.warning : theme.accent

                    Rectangle {
                        Layout.alignment: Qt.AlignTop
                        Layout.topMargin: 5
                        width: 18; height: 18; radius: 9
                        color: Qt.rgba(detailsLaunchStatus.toneColor.r, detailsLaunchStatus.toneColor.g,
                                       detailsLaunchStatus.toneColor.b, 0.22)
                        Rectangle {
                            anchors.centerIn: parent
                            width: 10; height: 10; radius: 5
                            color: detailsLaunchStatus.toneColor
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            text: gameDetailsPopup.launchState.title || ""
                            color: theme.textPrimary
                            font.pixelSize: 14 * theme.fontScale
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                        Label {
                            Layout.fillWidth: true
                            text: gameDetailsPopup.launchState.detail || ""
                            color: theme.textMuted
                            font.pixelSize: 12.5 * theme.fontScale
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        RowLayout {
                            Layout.topMargin: 6
                            spacing: 8
                            visible: detailsShowFileButton.visible || detailsAddCopyButton.visible
                            Button {
                                id: detailsShowFileButton
                                visible: detailsLaunchStatus.stateName === "manual" || detailsLaunchStatus.stateName === "disabled"
                                text: "Show file"
                                implicitHeight: 38
                                onClicked: Qt.openUrlExternally(window.fileUrl(gameDetailsPopup.folderOf(gameDetailsPopup.launchState.gameFile || "")))
                            }
                            Button {
                                visible: detailsShowFileButton.visible
                                text: "Copy path"
                                implicitHeight: 38
                                onClicked: gameDetailsPopup.copyText(gameDetailsPopup.launchState.gameFile || "")
                            }
                            Button {
                                id: detailsAddCopyButton
                                visible: detailsLaunchStatus.stateName === "wrong_version"
                                    || detailsLaunchStatus.stateName === "wrong_game"
                                    || detailsLaunchStatus.stateName === "wrong_file"
                                    || detailsLaunchStatus.stateName === "no_game"
                                text: "Add another copy"
                                implicitHeight: 38
                                onClicked: window.openAddGames([])
                            }
                        }
                    }
                }

                // One line of context or the latest error.
                Label {
                    Layout.fillWidth: true
                    readonly property string launchError: gameDetailsPopup.selectedProject
                        ? (window.launchErrors[gameDetailsPopup.selectedProject.id] || "") : ""
                    readonly property string downloadError: gameDetailsPopup.downloadState.error || ""
                    readonly property string releaseError: gameDetailsPopup.releaseState.error || ""
                    readonly property string errorText: launchError || downloadError || releaseError
                    text: errorText.length > 0 ? errorText
                        : !gameDetailsPopup.selectedProject ? ""
                        // Said by the "No Windows launcher yet" notice instead.
                        : window.noLauncherForThisSystem(gameDetailsPopup.selectedProject) ? ""
                        : gameDetailsPopup.installedProject !== null
                            ? (gameDetailsPopup.updateAvailable
                                ? "Update available: " + gameDetailsPopup.releaseTag
                                    + (gameDetailsPopup.installedVersion.length > 0
                                        ? " (you have " + gameDetailsPopup.installedVersion + ")" : "")
                                    + ". Your saves are kept."
                                : gameDetailsPopup.releaseInfo && !detailsLaunchStatus.visible
                                    ? (gameDetailsPopup.compatibleAssets.length === 0
                                        ? projectCatalog.explainNoCompatibleAsset(gameDetailsPopup.selectedProject.id,
                                                                                  gameDetailsPopup.releaseInfo.assets || [],
                                                                                  gameDetailsPopup.launcherBuild)
                                        : "Up to date: " + gameDetailsPopup.releaseTag)
                                : "")
                        : gameDetailsPopup.releaseInfo && gameDetailsPopup.compatibleAssets.length === 0
                            ? projectCatalog.explainNoCompatibleAsset(gameDetailsPopup.selectedProject.id,
                                                                      gameDetailsPopup.releaseInfo.assets || [],
                                                                      gameDetailsPopup.launcherBuild)
                        // The version and build are in the Recompilation card.
                        : ""
                    visible: text.length > 0
                    color: errorText.length > 0 ? theme.error : theme.textMuted
                    font.pixelSize: 12 * theme.fontScale
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }
        }

        // About, screenshots and the recompilation card.
        ScrollView {
            id: gameInfoScroll
            opacity: gameDetailsPopup.revealText
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: detailsHero.bottom
            anchors.bottom: parent.bottom
            anchors.leftMargin: detailsContentFrame.pageMargin
            anchors.rightMargin: detailsContentFrame.pageMargin
            anchors.topMargin: 32
            // Ends 8 px above the hint bar (14 + its height from the bottom).
            anchors.bottomMargin: 14 + window.hintBarHeight + 8
            clip: true
            contentWidth: availableWidth
            ScrollBar.vertical.policy: ScrollBar.AsNeeded
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            GridLayout {
                width: gameInfoScroll.availableWidth
                columns: width > 1100 ? 2 : 1
                columnSpacing: 32
                rowSpacing: 24

                // About and the screenshots sit on a panel styled like the
                // Recompilation card beside it, so text never lies straight on a
                // busy background (mockup Details-Readability-B, user 2027-01-01).
                Rectangle {
                    id: detailsAboutPanel
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    Layout.horizontalStretchFactor: 5
                    Layout.alignment: Qt.AlignTop
                    radius: theme.radiusLarge
                    color: Qt.rgba(theme.sidebarBackground.r, theme.sidebarBackground.g, theme.sidebarBackground.b, 0.88)
                    border.color: Qt.rgba(theme.divider.r, theme.divider.g, theme.divider.b, 0.7)
                    implicitHeight: aboutContent.implicitHeight + 46

                    ColumnLayout {
                        id: aboutContent
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 20
                        spacing: 10

                        Label {
                            visible: !detailsHero.noGameInfo
                            text: "ABOUT"
                            color: theme.textMuted
                            font.pixelSize: 11 * theme.fontScale
                            font.bold: true
                            font.letterSpacing: 0.8
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: !!window.selectedGame && !!window.selectedGame.metadataTitle
                                && window.selectedGame.metadataTitle.length > 0
                            text: window.selectedGame ? window.selectedGame.metadataOverview : ""
                            color: theme.textSecondary
                            font.pixelSize: 15 * theme.fontScale
                            wrapMode: Text.Wrap
                            lineHeight: 1.22
                            lineHeightMode: Text.ProportionalHeight
                        }
                        // No metadata: what happened and how to fix it. The actions
                        // (Find game info, Metadata settings) sit in the hero.
                        Rectangle {
                            Layout.fillWidth: true
                            visible: detailsHero.noGameInfo
                            radius: theme.radiusLarge
                            color: Qt.rgba(theme.sidebarBackground.r, theme.sidebarBackground.g, theme.sidebarBackground.b, 0.88)
                            border.color: Qt.rgba(theme.divider.r, theme.divider.g, theme.divider.b, 0.7)
                            implicitHeight: metadataEmptyContent.implicitHeight + 40
                            ColumnLayout {
                                id: metadataEmptyContent
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 20
                                spacing: 10
                                Label {
                                    text: "ABOUT"
                                    color: theme.textMuted
                                    font.pixelSize: 11 * theme.fontScale
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 14
                                    Rectangle {
                                        Layout.alignment: Qt.AlignTop
                                        implicitWidth: 34
                                        implicitHeight: 34
                                        radius: 17
                                        color: Qt.rgba(theme.warningSurface.r, theme.warningSurface.g, theme.warningSurface.b, 0.7)
                                        Label {
                                            anchors.centerIn: parent
                                            text: "?"
                                            color: theme.warningText
                                            font.pixelSize: 16 * theme.fontScale
                                            font.bold: true
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Label {
                                            Layout.fillWidth: true
                                            text: metadataMatcher.busy ? "Looking for game info…" : "No game info found yet"
                                            color: theme.textPrimary
                                            font.pixelSize: 16 * theme.fontScale
                                            font.bold: true
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: "Neither LaunchBox nor TheGamesDB had a clear match for "
                                                + (detailsHero.gameFileName || "this game")
                                                + ", so nothing was applied rather than the wrong cover. Naming the file after the game's title usually fixes it; then choose Find game info."
                                            color: theme.textSecondary
                                            font.pixelSize: 14 * theme.fontScale
                                            wrapMode: Text.Wrap
                                            lineHeight: 1.2
                                            lineHeightMode: Text.ProportionalHeight
                                        }
                                    }
                                }
                            }
                        }

                        Label {
                            Layout.topMargin: 12
                            text: "SCREENSHOTS"
                            color: theme.textMuted
                            font.pixelSize: 11 * theme.fontScale
                            font.bold: true
                            font.letterSpacing: 0.8
                        }
                        Flow {
                            id: detailsScreenshotStrip
                            Layout.fillWidth: true
                            spacing: 10
                            readonly property var shots: window.selectedGame && window.selectedGame.screenshots
                                ? window.selectedGame.screenshots.slice(0, 3) : []
                            // At most 30% of the window's height wide (250–380), so the
                            // panel's margins don't push the row off a short screen
                            // (about 14% smaller at 1046 px tall, as on the mockup).
                            readonly property real thumbWidth: Math.floor(Math.min(
                                380, Math.max(250, detailsContentFrame.height * 0.30), (width - 20) / 3))
                            Repeater {
                                model: detailsScreenshotStrip.shots
                                // A / click opens the screenshot full screen, as in List
                                // view (user, 2026-12-31); Left / Right page through all
                                // of the game's screenshots there.
                                delegate: Button {
                                    id: detailsShotButton
                                    required property string modelData
                                    required property int index
                                    activeFocusOnTab: true
                                    focusPolicy: Qt.StrongFocus
                                    width: detailsScreenshotStrip.thumbWidth
                                    // The frame plus room for its focus ring (5) and lift (3).
                                    height: Math.round((width - 10) * 9 / 16) + 13
                                    padding: 0
                                    Accessible.name: "View screenshot " + (index + 1) + " full screen"
                                    contentItem: Item {}
                                    // The frame (mockups Details-Screenshot-Frame-Polish and
                                    // -Colour, user 2026-12-31): a 6 px brushed-silver mat with a
                                    // fine outline, the screenshot's corners rounded to
                                    // follow it, a light shadow, and on focus an accent ring
                                    // with a small gap, a soft accent glow and a 3 px lift. The ring and the lift
                                    // stay inside the button, so the page's edge never clips them.
                                    background: FramedScreenshot {
                                        source: detailsShotButton.modelData
                                        focused: detailsShotButton.activeFocus
                                        hovered: detailsShotButton.hovered
                                    }
                                    hoverEnabled: true
                                    onClicked: screenshotViewer.show(window.selectedGame.screenshots, index, detailsShotButton)
                                }
                            }
                            // No screenshots: three empty frames and a short note.
                            Repeater {
                                model: detailsScreenshotStrip.shots.length === 0 ? 3 : 0
                                delegate: Rectangle {
                                    width: Math.min(250, detailsScreenshotStrip.thumbWidth)
                                    height: Math.round(width * 9 / 16)
                                    radius: theme.radiusSmall
                                    color: Qt.rgba(theme.sidebarBackground.r, theme.sidebarBackground.g, theme.sidebarBackground.b, 0.45)
                                    border.color: Qt.rgba(theme.divider.r, theme.divider.g, theme.divider.b, 0.8)
                                    border.width: 1
                                }
                            }
                            Label {
                                visible: detailsScreenshotStrip.shots.length === 0
                                width: Math.min(300, detailsScreenshotStrip.width)
                                // Shown only beside the empty frames, so it always takes their
                                // height (its own text height fed back into the row's width).
                                height: Math.round(Math.min(250, detailsScreenshotStrip.thumbWidth) * 9 / 16)
                                verticalAlignment: Text.AlignVCenter
                                text: detailsHero.noGameInfo
                                    ? "Screenshots appear here once the game's info is found."
                                    : "No screenshots yet. Run Refresh All Metadata in Settings to fetch them."
                                color: theme.textMuted
                                font.pixelSize: 13 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }

                // Recompilation card.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    Layout.horizontalStretchFactor: 4
                    Layout.alignment: Qt.AlignTop
                    radius: theme.radiusLarge
                    color: Qt.rgba(theme.sidebarBackground.r, theme.sidebarBackground.g, theme.sidebarBackground.b, 0.88)
                    border.color: Qt.rgba(theme.divider.r, theme.divider.g, theme.divider.b, 0.7)
                    implicitHeight: supportContent.implicitHeight + 40

                    ColumnLayout {
                        id: supportContent
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 20
                        spacing: 10

                        RowLayout {
                            spacing: 8
                            Label {
                                text: "RECOMPILATION"
                                color: theme.textMuted
                                font.pixelSize: 11 * theme.fontScale
                                font.bold: true
                                font.letterSpacing: 0.8
                            }
                            Label {
                                visible: gameDetailsPopup.supportedProjects.length > 1
                                text: gameDetailsPopup.supportedProjects.length + " launchers for this game"
                                color: theme.textMuted
                                font.pixelSize: 11 * theme.fontScale
                            }
                        }
                        // Games with several launchers (projects): one tile each. The
                        // installed one chosen most recently is the Default (Main.qml).
                        GridLayout {
                            Layout.fillWidth: true
                            visible: gameDetailsPopup.supportedProjects.length > 1
                            columns: Math.max(1, Math.min(gameDetailsPopup.supportedProjects.length, 2))
                            columnSpacing: 10
                            rowSpacing: 10
                            Repeater {
                                model: gameDetailsPopup.supportedProjects
                                delegate: Button {
                                    id: projectTile
                                    required property var modelData
                                    readonly property bool selected: gameDetailsPopup.selectedProject !== null
                                        && gameDetailsPopup.selectedProject.id === modelData.id
                                    readonly property bool installed: window.installedLauncherProjectIds[modelData.id] === true
                                    readonly property bool isDefault: gameDetailsPopup.defaultProject !== null
                                        && gameDetailsPopup.defaultProject.id === modelData.id && installed
                                    readonly property var installInfo: installed ? window.installedLauncher(modelData.id) : null
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Accessible.name: modelData.name + (installed ? ", installed" : ", not installed")
                                        + (isDefault ? ", default" : "")
                                    padding: 12
                                    background: Rectangle {
                                        radius: 10
                                        color: projectTile.selected ? theme.controlBackground
                                            : theme.light ? Qt.rgba(0, 0, 0, 0.04) : Qt.rgba(1, 1, 1, 0.04)
                                        border.width: projectTile.activeFocus ? 3 : 1
                                        border.color: projectTile.selected || projectTile.activeFocus ? theme.accent : theme.divider
                                    }
                                    contentItem: ColumnLayout {
                                        spacing: 3
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8
                                            Label {
                                                Layout.fillWidth: true
                                                text: projectTile.modelData.name
                                                color: theme.textPrimary
                                                font.pixelSize: 14 * theme.fontScale
                                                font.bold: true
                                                elide: Text.ElideRight
                                            }
                                            Label {
                                                visible: projectTile.isDefault
                                                text: "DEFAULT"
                                                color: theme.accentText
                                                font.pixelSize: 10 * theme.fontScale
                                                font.bold: true
                                                font.letterSpacing: 0.5
                                                leftPadding: 6
                                                rightPadding: 6
                                                topPadding: 2
                                                bottomPadding: 2
                                                background: Rectangle { radius: 5; color: theme.accent }
                                            }
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: projectTile.modelData.repositoryOwner + "/" + projectTile.modelData.repositoryName
                                            color: theme.textMuted
                                            font.pixelSize: 11.5 * theme.fontScale
                                            elide: Text.ElideRight
                                        }
                                        RowLayout {
                                            Layout.topMargin: 4
                                            spacing: 6
                                            Rectangle {
                                                width: 8; height: 8; radius: 4
                                                color: projectTile.installed ? theme.success : theme.textMuted
                                            }
                                            Label {
                                                text: projectTile.installed
                                                    ? "Installed" + (projectTile.installInfo && projectTile.installInfo.version
                                                        ? " · " + projectTile.installInfo.version : "")
                                                    : "Not installed"
                                                color: theme.textSecondary
                                                font.pixelSize: 11.5 * theme.fontScale
                                            }
                                        }
                                    }
                                    onClicked: {
                                        gameDetailsPopup.selectedProjectId = modelData.id
                                        window.markLauncherChosen(modelData.id)
                                    }
                                }
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: gameDetailsPopup.supportedProjects.length < 2
                            text: gameDetailsPopup.selectedProject
                                ? gameDetailsPopup.selectedProject.name
                                : "No project for this game yet"
                            color: theme.textPrimary
                            font.pixelSize: (gameDetailsPopup.selectedProject ? 19 : 16) * theme.fontScale
                            font.bold: true
                            wrapMode: Text.Wrap
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: gameDetailsPopup.selectedProject === null
                            text: "No recompilation project in the catalog supports this game. When one is added, Install appears here."
                            color: theme.textSecondary
                            font.pixelSize: 14 * theme.fontScale
                            wrapMode: Text.Wrap
                            lineHeight: 1.2
                            lineHeightMode: Text.ProportionalHeight
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: gameDetailsPopup.selectedProject !== null
                                && gameDetailsPopup.supportedProjects.length < 2
                            text: gameDetailsPopup.selectedProject
                                ? gameDetailsPopup.selectedProject.repositoryOwner + "/"
                                    + gameDetailsPopup.selectedProject.repositoryName : ""
                            color: theme.textMuted
                            font.pixelSize: 12 * theme.fontScale
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: gameDetailsPopup.selectedProject !== null
                                && (gameDetailsPopup.selectedProject.developmentStatus === "beta"
                                    || gameDetailsPopup.selectedProject.developmentStatus === "alpha")
                            text: gameDetailsPopup.selectedProject
                                && gameDetailsPopup.selectedProject.developmentStatus === "beta"
                                ? "This project is in beta. Features may be incomplete and you may encounter bugs."
                                : "This project is in alpha. Expect incomplete features and potential instability."
                            color: theme.warningText
                            font.pixelSize: 12 * theme.fontScale
                            wrapMode: Text.Wrap
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            visible: gameDetailsPopup.selectedProject !== null
                            columns: 2
                            columnSpacing: 18
                            rowSpacing: 8

                            Label { text: "Status"; color: theme.textMuted; font.pixelSize: 13 * theme.fontScale }
                            Label {
                                Layout.fillWidth: true
                                text: gameDetailsPopup.installedProject !== null ? "Installed"
                                    : (gameDetailsPopup.downloadState.loading || gameDetailsPopup.downloadState.installing) ? "Installing"
                                    : window.noLauncherForThisSystem(gameDetailsPopup.selectedProject) ? "Not available for Windows"
                                    : window.needsFlatpak(gameDetailsPopup.selectedProject) ? "Needs Flatpak"
                                    : gameDetailsPopup.releaseState.loading ? "Checking for releases…"
                                    : "Not installed"
                                color: gameDetailsPopup.installedProject !== null ? theme.success : theme.accentHover
                                font.pixelSize: 13 * theme.fontScale
                                font.bold: true
                                wrapMode: Text.Wrap
                            }
                            // One version line: what is installed (and any newer
                            // release), or the latest release when not installed.
                            Label { text: "Version"; color: theme.textMuted; font.pixelSize: 13 * theme.fontScale }
                            Label {
                                Layout.fillWidth: true
                                text: gameDetailsPopup.installedProject !== null
                                    ? (gameDetailsPopup.installedVersion.length > 0 ? gameDetailsPopup.installedVersion : "Unknown")
                                      + (gameDetailsPopup.updateAvailable ? "  ·  " + gameDetailsPopup.releaseTag + " available" : "")
                                    : gameDetailsPopup.releaseInfo ? gameDetailsPopup.releaseTag + " (latest)  ·  "
                                        + projectCatalog.buildLabel(gameDetailsPopup.launcherBuild)
                                    : "Not checked yet"
                                color: gameDetailsPopup.updateAvailable ? theme.accentHover : theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                            // A Flatpak-only launcher (with Flatpak there to install it).
                            Label {
                                visible: window.flatpakLauncher(gameDetailsPopup.selectedProject)
                                    && !window.needsFlatpak(gameDetailsPopup.selectedProject)
                                text: "Package"
                                color: theme.textMuted
                                font.pixelSize: 13 * theme.fontScale
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: window.flatpakLauncher(gameDetailsPopup.selectedProject)
                                    && !window.needsFlatpak(gameDetailsPopup.selectedProject)
                                text: "Flatpak, installed for you only"
                                color: theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                            // A launcher that uses the player's own BIOS (GBA or PS1): found or not.
                            Label {
                                visible: gameDetailsPopup.showsBios
                                text: "BIOS"
                                color: theme.textMuted
                                font.pixelSize: 13 * theme.fontScale
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: gameDetailsPopup.showsBios
                                readonly property var bios: gameDetailsPopup.biosState
                                text: bios.found
                                    ? "Your " + bios.name + " is found (" + bios.file + ")"
                                    : (bios.required ? "This game needs a " + bios.name + ". " : "A " + bios.name + " is optional for this game. ")
                                      + "Put your own in your " + bios.system + " folder (" + bios.folder + ")."
                                color: bios.found || !bios.required ? theme.textSecondary : theme.warning
                                font.pixelSize: 13 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                            // A launcher that plays more than one system: all of them.
                            Label {
                                visible: !!(gameDetailsPopup.selectedProject
                                    && (gameDetailsPopup.selectedProject.alsoPlatforms || []).length > 0)
                                text: "Systems"
                                color: theme.textMuted
                                font.pixelSize: 13 * theme.fontScale
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: !!(gameDetailsPopup.selectedProject
                                    && (gameDetailsPopup.selectedProject.alsoPlatforms || []).length > 0)
                                text: window.projectSystemsText(gameDetailsPopup.selectedProject)
                                color: theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                            Label {
                                visible: !!(gameDetailsPopup.selectedProject && gameDetailsPopup.selectedProject.romFile)
                                text: "Requires"
                                color: theme.textMuted
                                font.pixelSize: 13 * theme.fontScale
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: !!(gameDetailsPopup.selectedProject && gameDetailsPopup.selectedProject.romFile)
                                text: gameDetailsPopup.selectedProject ? (gameDetailsPopup.selectedProject.romFile || "") : ""
                                color: theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                            // Launchers that build the game first: their build tools.
                            Label {
                                visible: gameDetailsPopup.toolchainText.length > 0
                                text: "Build tools"
                                color: theme.textMuted
                                font.pixelSize: 13 * theme.fontScale
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: gameDetailsPopup.toolchainText.length > 0
                                text: gameDetailsPopup.toolchainText
                                color: gameDetailsPopup.toolchainText.indexOf("Couldn't") === 0
                                    ? theme.warning : theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                            // Linux or Windows (through Wine): only when there is a choice.
                            Label {
                                visible: detailsLauncherChoice.visible
                                Layout.alignment: Qt.AlignTop
                                Layout.topMargin: 8
                                text: "Build"
                                color: theme.textMuted
                                font.pixelSize: 13 * theme.fontScale
                            }
                            ColumnLayout {
                                id: detailsLauncherChoice
                                visible: window.launcherChoiceVisible(gameDetailsPopup.selectedProject)
                                Layout.fillWidth: true
                                spacing: 4
                                ValueCycler {
                                    id: detailsLauncherCycler
                                    preferredWidth: 280
                                    enabled: !detailsActions.busy && !detailsActions.running
                                    options: [
                                        { label: "Linux · recommended", value: projectCatalog.currentBuild },
                                        { label: "Windows · through Wine", value: window.windowsBuildKey }
                                    ]
                                    value: gameDetailsPopup.launcherBuild
                                    onPicked: (value) => window.chooseLauncherBuild(gameDetailsPopup.selectedProject, value)
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: gameDetailsPopup.windowsLauncher
                                        ? (detailsActions.installed ? "Runs through Wine. Switching back to Linux asks first."
                                                                    : "Runs through Wine. Opens to its own menu, where you pick the game.")
                                        : "Made for your system. A Windows launcher is also available."
                                    color: theme.textMuted
                                    font.pixelSize: 11.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                        // The Windows version: a project that only has Linux launchers.
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 6
                            visible: window.noLauncherForThisSystem(gameDetailsPopup.selectedProject)
                            radius: 10
                            color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.08)
                            border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.3)
                            implicitHeight: detailsNoWindowsText.implicitHeight + 22
                            Label {
                                id: detailsNoWindowsText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: 12
                                wrapMode: Text.Wrap
                                textFormat: Text.StyledText
                                color: theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                text: "<b>No Windows launcher yet</b><br>This project only publishes launchers for Linux so far. When it adds a Windows one, Install appears here."
                            }
                        }
                        // A Windows launcher that builds the game with Windows
                        // tools: it may not work through Wine (Install stays).
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 6
                            visible: window.mayNotWorkThroughWine(gameDetailsPopup.selectedProject)
                            radius: 10
                            color: Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, 0.08)
                            border.color: Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, 0.3)
                            implicitHeight: detailsNeedsWindowsText.implicitHeight + 22
                            Label {
                                id: detailsNeedsWindowsText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: 12
                                wrapMode: Text.Wrap
                                textFormat: Text.StyledText
                                color: theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                text: "<b>May not work through Wine</b><br>This launcher builds the game with Windows tools the first time, and those often fail through Wine. You can still install it and try; it works on a Windows PC."
                            }
                        }
                        // A Flatpak-only launcher, not installed yet: how it installs
                        // (and, while it does, why it can take a while).
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 6
                            visible: window.flatpakLauncher(gameDetailsPopup.selectedProject)
                                && gameDetailsPopup.installedProject === null
                                && !window.needsFlatpak(gameDetailsPopup.selectedProject)
                            radius: 10
                            color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.08)
                            border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.3)
                            implicitHeight: detailsFlatpakText.implicitHeight + 22
                            Label {
                                id: detailsFlatpakText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: 12
                                wrapMode: Text.Wrap
                                textFormat: Text.StyledText
                                color: theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                text: gameDetailsPopup.downloadState.installing
                                    ? "<b>Installing with Flatpak</b><br>The first time, this also downloads the runtime it needs (about 300 MB), so it can take a few minutes."
                                    : "<b>Installs with Flatpak</b><br>This launcher is only made as a Flatpak. It's installed for you alone: no administrator password, nothing outside your home folder. The first Flatpak launcher also downloads the runtime it needs (about 300 MB), once."
                            }
                        }
                        // A Flatpak-only launcher while Flatpak isn't installed.
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 6
                            visible: window.needsFlatpak(gameDetailsPopup.selectedProject)
                            radius: 10
                            color: Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, 0.08)
                            border.color: Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, 0.3)
                            implicitHeight: detailsNeedsFlatpakText.implicitHeight + 22
                            Label {
                                id: detailsNeedsFlatpakText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: 12
                                wrapMode: Text.Wrap
                                textFormat: Text.StyledText
                                color: theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                text: "<b>Needs Flatpak</b><br>This launcher is only made as a Flatpak, and Flatpak isn't installed on this computer. Install Flatpak once with your system's software manager (flatpak.org/setup has the steps for each Linux), then come back here to install the launcher. RecompStation never installs Flatpak itself."
                            }
                        }
                        // A Windows-only project while Windows launchers aren't available.
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 6
                            visible: window.needsWindowsSwitch(gameDetailsPopup.selectedProject)
                            radius: 10
                            color: Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, 0.08)
                            border.color: Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, 0.3)
                            implicitHeight: detailsWindowsOnlyText.implicitHeight + 22
                            Label {
                                id: detailsWindowsOnlyText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: 12
                                wrapMode: Text.Wrap
                                textFormat: Text.StyledText
                                color: theme.textSecondary
                                font.pixelSize: 13 * theme.fontScale
                                text: "<b>Only made for Windows</b><br>" + (wineSupport.available
                                    ? "This project has no Linux launcher. Turn on <b>Windows launchers through Wine</b> in Settings › Library to install it."
                                    : "This project has no Linux launcher. It needs Wine, which isn't installed.")
                            }
                        }

                        // How Play starts this game: which file, window mode, saves.
                        ColumnLayout {
                            id: detailsLaunchSection
                            Layout.fillWidth: true
                            Layout.topMargin: 10
                            spacing: 8
                            visible: gameDetailsPopup.installedProject !== null
                                && (gameDetailsPopup.launchState.state || "").length > 0
                            readonly property string method: gameDetailsPopup.launchState.method || ""
                            // Windows launchers (through Wine, or on Windows) pick the file themselves.
                            readonly property bool picksOwnFile: method === "wine" || method === "windows"

                            Label {
                                text: "LAUNCH"
                                color: theme.textMuted
                                font.pixelSize: 11 * theme.fontScale
                                font.bold: true
                                font.letterSpacing: 0.8
                            }
                            GridLayout {
                                Layout.fillWidth: true
                                columns: 3
                                columnSpacing: 14
                                rowSpacing: 8

                                Label { text: "Game file"; color: theme.textMuted; font.pixelSize: 13 * theme.fontScale }
                                Label {
                                    Layout.fillWidth: true
                                    text: {
                                        const path = window.selectedGame ? (window.selectedGame.path || "") : ""
                                        return path.length > 0 ? path.substring(path.lastIndexOf("/") + 1) : "None"
                                    }
                                    color: theme.textSecondary
                                    font.pixelSize: 13 * theme.fontScale
                                    elide: Text.ElideMiddle
                                }
                                Item { implicitWidth: 1; implicitHeight: 1; visible: !detailsLaunchSection.picksOwnFile }
                                // Windows launchers pick the file themselves.
                                RowLayout {
                                    visible: detailsLaunchSection.picksOwnFile
                                        && (gameDetailsPopup.launchState.gameFile || "").length > 0
                                    spacing: 6
                                    Button {
                                        text: "Show file"
                                        implicitHeight: 34
                                        onClicked: Qt.openUrlExternally(window.fileUrl(gameDetailsPopup.folderOf(gameDetailsPopup.launchState.gameFile || "")))
                                    }
                                    Button {
                                        text: "Copy path"
                                        implicitHeight: 34
                                        onClicked: gameDetailsPopup.copyText(gameDetailsPopup.launchState.gameFile || "")
                                    }
                                }
                                Item {
                                    implicitWidth: 1; implicitHeight: 1
                                    visible: detailsLaunchSection.picksOwnFile
                                        && (gameDetailsPopup.launchState.gameFile || "").length === 0
                                }

                                // Windows launchers save inside Wine's folders.
                                Label {
                                    visible: detailsLaunchSection.method === "wine"
                                    text: "Saves"
                                    color: theme.textMuted
                                    font.pixelSize: 13 * theme.fontScale
                                }
                                Label {
                                    visible: detailsLaunchSection.method === "wine"
                                    Layout.fillWidth: true
                                    text: platformManager.pathExists(gameDetailsPopup.launchState.wineDrive || "")
                                        ? "Kept in Wine's folders"
                                        : "Kept in Wine's folders, created the first time the launcher starts"
                                    color: theme.textSecondary
                                    font.pixelSize: 13 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Button {
                                    visible: detailsLaunchSection.method === "wine"
                                    enabled: platformManager.pathExists(gameDetailsPopup.launchState.wineDrive || "")
                                    text: "Open Wine's C: drive"
                                    implicitHeight: 34
                                    onClicked: Qt.openUrlExternally(window.fileUrl(gameDetailsPopup.launchState.wineDrive))
                                }

                                Label {
                                    visible: detailsLaunchSection.method === "n64recomp"
                                    text: "Window"
                                    color: theme.textMuted
                                    font.pixelSize: 13 * theme.fontScale
                                }
                                ValueCycler {
                                    id: detailsWindowModeCycler
                                    visible: detailsLaunchSection.method === "n64recomp"
                                    Layout.columnSpan: 2
                                    preferredWidth: 270
                                    options: [
                                        { label: settingsManager.startGamesFullscreen ? "Default (fullscreen)" : "Default", value: "default" },
                                        { label: "Fullscreen", value: "fullscreen" },
                                        { label: "Windowed", value: "windowed" }
                                    ]
                                    value: {
                                        settingsManager.launchSettingsRevision
                                        return gameDetailsPopup.selectedProject
                                            ? settingsManager.launchWindowMode(gameDetailsPopup.selectedProject.id) : "default"
                                    }
                                    onPicked: (value) => settingsManager.setLaunchWindowMode(gameDetailsPopup.selectedProject.id, value)
                                }

                                Label {
                                    visible: (gameDetailsPopup.launchState.savesFolder || "").length > 0
                                    text: "Saves"
                                    color: theme.textMuted
                                    font.pixelSize: 13 * theme.fontScale
                                }
                                Label {
                                    visible: (gameDetailsPopup.launchState.savesFolder || "").length > 0
                                    Layout.fillWidth: true
                                    text: gameDetailsPopup.shortPath(gameDetailsPopup.launchState.savesFolder)
                                    color: theme.textSecondary
                                    font.pixelSize: 13 * theme.fontScale
                                    elide: Text.ElideMiddle
                                }
                                Button {
                                    visible: (gameDetailsPopup.launchState.savesFolder || "").length > 0
                                    text: "Open folder"
                                    implicitHeight: 34
                                    onClicked: {
                                        const saves = gameDetailsPopup.launchState.savesFolder
                                        // Before the first start the saves folder may not exist yet.
                                        Qt.openUrlExternally(window.fileUrl((platformManager.pathExists(saves)
                                            ? saves : gameDetailsPopup.launchState.dataFolder)))
                                    }
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: detailsLaunchSection.picksOwnFile
                                text: "Window and display settings are made in the launcher itself."
                                color: theme.textMuted
                                font.pixelSize: 11.5 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: detailsLaunchSection.method === "n64recomp"
                                text: "Applied each time the game starts, from its second start on. \"Default\" follows Settings › Library."
                                color: theme.textMuted
                                font.pixelSize: 11.5 * theme.fontScale
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
            }
        }

        // Focus the most useful action when the page opens or switches games,
        // so A plays or installs straight away; Back otherwise.
        function focusPrimaryAction() {
            const candidates = [detailsPlayButton, detailsInstallButton, detailsCancelDownloadButton, detailsFindButton,
                                detailsFindInfoButton, detailsMetadataSettingsButton]
            for (let i = 0; i < candidates.length; ++i) {
                if (candidates[i].visible && candidates[i].enabled) {
                    candidates[i].forceActiveFocus()
                    return
                }
            }
            detailsBackButton.forceActiveFocus()
        }
    }
}

