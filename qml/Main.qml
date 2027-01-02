import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.Dialogs
import QtCore
import "ArtworkLayout.js" as ArtworkLayout
import "LibraryGridLayout.js" as LibraryGridLayout

ApplicationWindow {
    id: window
    width: 1280
    height: 800
    minimumWidth: 850
    minimumHeight: 550
    // Set the initial native window state before the Wayland surface is mapped.
    // This avoids showing a windowed frame and switching to fullscreen afterward.
    // Restore the user's saved window state before the native surface is shown.
    // Fullscreen remains the first-run default, but windowed/maximized choices
    // survive a restart instead of being overwritten by a hard-coded startup mode.
    visibility: settingsManager.displayMode === "maximized" ? Window.Maximized
        : settingsManager.displayMode === "windowed" ? Window.Windowed
        : Window.FullScreen
    visible: true
    title: "RecompStation"

    // Explicitly terminate the Qt event loop when the desktop window's close
    // button is used. This ensures scripts/run.sh returns to the shell prompt.
    onClosing: function(close) {
        console.debug("[Application] Main window close requested; quitting.")
        close.accepted = true
        Qt.quit()
    }

    property string activeInputDevice: controllerManager.connected ? "controller" : "keyboard"
    property bool systemMenuVisible: false
    property bool systemMenuClosing: false
    property Item systemMenuReturnFocus: null
    property bool quitConfirmationVisible: false
    // Tracks the ComboBox whose popup is currently owned by controller input.
    property var controllerOpenComboBox: null

    // Games with several launchers: when each launcher was last chosen
    // (project id → milliseconds since 1970, as JSON).
    Settings {
        id: launcherChoiceSettings
        category: "Launchers"
        property string chosenAt: "{}"
    }

    // The Library's system filter, kept between starts (the player's choice).
    Settings {
        id: libraryFilterSettings
        category: "LibraryFilter"
        property string platform: "All Platforms"
        // Sort inside each system's group: az, za, newest, oldest, or
        // installed (only games with a launcher installed, A-Z). One at a time.
        property string sort: "az"
        // Retired: Installed only was a switch for a while; read once.
        property bool installedOnly: false
    }

    Settings {
        id: libraryVisualSettings
        category: "LibraryVisuals"
        // Retired SVG wave palette; read once to carry the choice over.
        property string wavePalette: "migrated"
        // Shader waves: a preset id from window.waveColorPresets or "custom".
        property string waveColor: "theme"
        property int waveCustomHue: 220
        property string waveMotion: "normal"
        property string waveQuality: "auto"
        // Custom wallpaper: "fill" (crop to cover) or "fit" (whole image
        // over a blurred copy), and how much to darken it (percent).
        property string wallpaperFit: "fill"
        property int wallpaperDim: 15
        // Still background: "gradient" or a retro pattern from
        // window.stillPatterns (drawn by RetroBackground.qml). The default,
        // as first-time setup's own background.
        property string stillPattern: "gradient"
        // Moving background: a scene from window.movingScenes, drawn live
        // by WaveBackground.qml.
        property string movingScene: "waves"
        Component.onCompleted: {
        syncLibraryOrder()
            if (wavePalette !== "migrated") {
                waveColor = wavePalette === "violet" ? "violet"
                    : wavePalette === "emerald" ? "aurora" : "ocean"
                wavePalette = "migrated"
            }
        }
    }

    // The floating hint bar and the clear space under it (mockup
    // Hint-Bar-Floating, option C, user 2027-01-02): larger buttons (30 px
    // chips, 13.5 px words), and the scrolling views fade out over their last
    // libraryFade pixels, just above the bar, instead of running behind it.
    readonly property int hintChipSize: 30
    readonly property real hintFontSize: 13.5 * theme.fontScale
    readonly property int hintBarHeight: 56
    readonly property int libraryFade: 56
    // Contain brings the selected card just inside the view's bottom edge,
    // which is where the fade is: scroll on until it sits above it.
    function keepAboveFade(view) {
        const item = view.currentItem
        if (!item)
            return
        const bottom = item.mapToItem(view, 0, item.height).y
        const limit = view.height - window.libraryFade
        if (bottom <= limit)
            return
        const maxY = view.originY + view.contentHeight + view.bottomMargin - view.height
        view.contentY = Math.min(maxY, view.contentY + bottom - limit)
    }
    // The selected game's cover colour, for the light behind it (mockup
    // Cover-Tinted-Glow, user 2027-01-02); the accent when Cover colours is
    // off or the cover has no clear colour.
    function coverTintFor(game) {
        if (!settingsManager.coverColors || !game || !game.artworkPath)
            return theme.accent
        const colour = artworkManager.coverColor(String(game.artworkPath))
        return colour.length > 0 ? colour : theme.accent
    }
    function inputHintItems() {
        if (activeInputDevice === "controller" && controllerManager.connected) {
            // Symbols come from the connected controller's layout and from
            // its mapping profile, so a remapped button shows correctly.
            const selectToken = window.actionInput("select", "a")
            const backToken = window.actionInput("back", "b")
            const detailsToken = window.actionInput("details", "x")
            const searchToken = window.actionInput("search", "y")
            const selectButton = window.inputGlyph(selectToken)
            const backButton = window.inputGlyph(backToken)
            const detailsButton = window.inputGlyph(detailsToken)
            const switchButtons = window.inputGlyph(window.actionInput("previousSection", "leftshoulder"))
                + " / " + window.inputGlyph(window.actionInput("nextSection", "rightshoulder"))
            const selectColor = window.inputGlyphColor(selectToken)
            const backColor = window.inputGlyphColor(backToken)
            const detailsColor = window.inputGlyphColor(detailsToken)
            const searchButton = window.inputGlyph(searchToken)
            const searchColor = window.inputGlyphColor(searchToken)
            // On-screen keyboard: A types, X deletes, Y is a space, LB / RB
            // move the cursor, B or R2 / RT (and Menu) are Done.
            if (onScreenKeyboard.shown) {
                const doneToken = window.actionInput("keyboardDone", "righttrigger")
                return [
                    { icon: "qrc:/icons/dpad.svg", key: "", label: "Move", color: "#B8C7D9", round: false },
                    { icon: "", key: selectButton, token: selectToken, label: "Type", color: selectColor,
                      round: window.isFaceButton(selectToken) },
                    { icon: "", key: detailsButton, token: detailsToken, label: "Delete", color: detailsColor,
                      round: window.isFaceButton(detailsToken) },
                    { icon: "", key: searchButton, token: searchToken, label: "Space", color: searchColor,
                      round: window.isFaceButton(searchToken) },
                    { icon: "", key: switchButtons, label: "Move cursor", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                    { icon: "", key: backButton + " / " + window.inputGlyph(doneToken), token: "",
                      label: "Done", color: theme.light ? "#5b6578" : "#A9B7CA", round: false }
                ]
            }
            // Folder browser: A opens, B goes back, Y uses the folder shown.
            if (libraryFolderDialog.visible && !newLibraryFolderDialog.visible) {
                return [
                    { icon: "qrc:/icons/dpad.svg", key: "", label: "Move", color: "#B8C7D9", round: false },
                    { icon: "", key: selectButton, token: selectToken, label: "Open", color: selectColor,
                      round: window.isFaceButton(selectToken) },
                    { icon: "", key: backButton, token: backToken, label: libraryFolderDialog.history.length > 0 ? "Back" : "Close",
                      color: backColor, round: window.isFaceButton(backToken) },
                    { icon: "", key: detailsButton, token: detailsToken, label: "Use this folder", color: detailsColor,
                      round: window.isFaceButton(detailsToken) }
                ]
            }
            const libraryActive = currentPage === "Library" && !gameDetailsPopup.visible
            const carouselPlays = libraryActive
                && (settingsManager.libraryView === "carousel" || settingsManager.libraryView === "list")
                && window.libraryGameInstalled((window.libraryGames || [])[Math.max(0, gameGrid.currentIndex)])
            const carouselOpensDetails = libraryActive && !carouselPlays
                && (settingsManager.libraryView === "carousel" || settingsManager.libraryView === "list")
            const items = [
                // A filled d-pad in a round chip, like the other buttons (mockup Controller-Icons).
                { icon: "", key: "✚", token: "dpad", label: "Navigate", color: theme.light ? "#5b6578" : "#B8C7D9", round: true },
                // List and Carousel: A plays an installed game, else opens Details.
                { icon: "", key: selectButton, token: selectToken,
                  label: carouselPlays ? "Play" : carouselOpensDetails ? "Details" : "Select", color: selectColor,
                  round: window.isFaceButton(selectToken) },
                { icon: "", key: backButton, token: backToken, label: "Back", color: backColor,
                  round: window.isFaceButton(backToken) },
                { icon: "", key: switchButtons,
                  label: gameDetailsPopup.visible ? "Switch game"
                      : currentPage === "Library" ? "Platform" : "Section",
                  color: theme.light ? "#5b6578" : "#A9B7CA", round: false }
            ]
            // Details on its own button only when A does something else: a game
            // that A already opens Details for showed "Details" twice (user, 2026-12-31).
            if (libraryActive && !carouselOpensDetails)
                items.splice(2, 0, { icon: "", key: detailsButton, token: detailsToken, label: "Details", color: detailsColor,
                                     round: window.isFaceButton(detailsToken) })
            if (libraryActive)
                items.splice(carouselOpensDetails ? 2 : 3, 0,
                             { icon: "", key: searchButton, token: searchToken, label: "Search", color: searchColor,
                               round: window.isFaceButton(searchToken) })
            // Start / ≡ opens the Menu: the header's Menu button left with the
            // toolbar (user, 2026-12-31). A click on it opens the Menu too.
            const menuToken = window.actionInput("menu", "start")
            items.splice(items.length - 1, 0,
                         { icon: "", key: window.inputGlyph(menuToken), token: menuToken, label: "Menu",
                           color: window.inputGlyphColor(menuToken), round: window.isFaceButton(menuToken),
                           action: "menu" })
            // View / Select shows or hides the toolbar (user, 2026-12-31).
            if (window.toolbarAvailable || window.toolbarHasFocus) {
                const toolbarToken = window.actionInput("toolbar", "back")
                items.splice(items.length - 1, 0,
                             { icon: "", key: window.inputGlyph(toolbarToken), token: toolbarToken,
                               label: window.toolbarShown ? "Hide toolbar" : "Toolbar",
                               color: window.inputGlyphColor(toolbarToken), round: window.isFaceButton(toolbarToken),
                               action: "toolbar" })
            }
            return items
        }
        if (libraryFolderDialog.visible && !newLibraryFolderDialog.visible && activeInputDevice !== "mouse") {
            return [
                { icon: "", key: "← ↑ ↓ →", label: "Move", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "Enter", label: "Open", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "Backspace", label: "Back", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "Esc", label: "Close", color: theme.light ? "#5b6578" : "#A9B7CA", round: false }
            ]
        }
        if (activeInputDevice === "mouse") {
            return [
                { icon: "qrc:/icons/mouse.svg", key: "", label: "Select", color: "#B8C7D9", round: false },
                { icon: "", key: "↕", label: "Navigate", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "Esc", label: "Menu", color: theme.light ? "#5b6578" : "#A9B7CA", round: false, action: "menu" }
            ]
        }
        if (currentPage === "Library" && !gameDetailsPopup.visible) {
            const enterOpensDetails = (settingsManager.libraryView === "carousel"
                || settingsManager.libraryView === "list")
                && !window.libraryGameInstalled((window.libraryGames || [])[Math.max(0, gameGrid.currentIndex)])
            const keyItems = [
                { icon: "", key: "← ↑ ↓ →", label: "Navigate", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "Enter", label: (settingsManager.libraryView === "carousel"
                    || settingsManager.libraryView === "list")
                    ? (enterOpensDetails ? "Details" : "Play")
                    : "Select",
                  color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "I", label: "Details", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "/", label: "Search", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "Q / E", label: "Platform", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
                { icon: "", key: "Tab", label: window.toolbarShown ? "Hide toolbar" : "Toolbar",
                  color: theme.light ? "#5b6578" : "#A9B7CA", round: false, action: "toolbar" },
                { icon: "", key: "Esc", label: "Menu", color: theme.light ? "#5b6578" : "#A9B7CA", round: false, action: "menu" }
            ]
            return enterOpensDetails ? keyItems.filter(item => item.key !== "I") : keyItems
        }
        const keyboardItems = [
            { icon: "", key: "← ↑ ↓ →", label: "Navigate", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
            { icon: "", key: "Enter", label: "Select", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
            { icon: "", key: "Backspace", label: "Back", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
            { icon: "", key: "Esc", label: "Menu", color: theme.light ? "#5b6578" : "#A9B7CA", round: false, action: "menu" }
        ]
        if (currentPage === "Settings" && !gameDetailsPopup.visible) {
            keyboardItems.splice(3, 0, { icon: "", key: "Q / E", label: "Section", color: theme.light ? "#5b6578" : "#A9B7CA", round: false })
            if (window.toolbarAvailable || window.toolbarHasFocus)
                keyboardItems.splice(4, 0, { icon: "", key: "Tab", label: window.toolbarShown ? "Hide toolbar" : "Toolbar",
                                             color: theme.light ? "#5b6578" : "#A9B7CA", round: false, action: "toolbar" })
        }
        return keyboardItems
    }

    function collectFocusableItems(item, output, visited) {
        if (!item || item.visible === false || item.enabled === false)
            return
        if (visited.indexOf(item) >= 0)
            return
        visited.push(item)
        if (item.activeFocusOnTab && item.width > 0 && item.height > 0)
            output.push(item)
        const children = item.children || []
        for (let i = 0; i < children.length; ++i)
            collectFocusableItems(children[i], output, visited)
        if (item.contentItem && item.contentItem !== item)
            collectFocusableItems(item.contentItem, output, visited)
        if (item.popup && item.popup.visible && item.popup.contentItem)
            collectFocusableItems(item.popup.contentItem, output, visited)
    }

    // sameRow: left/right only to a control on the same visual row (Settings:
    // nothing there means back to the section list, not a diagonal jump).
    function moveDirectionalFocus(container, direction, sameRow) {
        const candidates = []
        collectFocusableItems(container, candidates, [])
        const focusedItem = window.activeFocusItem
        let current = focusedItem
        // Controls such as ComboBox and TextField may give active focus to an
        // internal content item. Resolve that item back to its focusable control.
        while (current && candidates.indexOf(current) < 0)
            current = current.parent
        if (!current) {
            if (candidates.length > 0)
                candidates[0].forceActiveFocus()
            return candidates.length > 0
        }

        const origin = current.mapToItem(container, current.width / 2, current.height / 2)
        let best = null
        let bestScore = Number.POSITIVE_INFINITY
        for (let i = 0; i < candidates.length; ++i) {
            const candidate = candidates[i]
            if (candidate === current)
                continue
            const point = candidate.mapToItem(container,
                candidate.width / 2, candidate.height / 2)
            const dx = point.x - origin.x
            const dy = point.y - origin.y
            const primary = direction === "right" ? dx
                : direction === "left" ? -dx
                : direction === "down" ? dy : -dy
            if (primary <= 4)
                continue
            const cross = direction === "left" || direction === "right"
                ? Math.abs(dy) : Math.abs(dx)
            if (sameRow && (direction === "left" || direction === "right")
                    && cross > Math.max(current.height, candidate.height) * 0.6)
                continue
            // Vertical navigation should always move to the nearest
            // visual row first, then choose the control closest to the
            // current horizontal position within that row. A strong primary
            // axis weight prevents long labels or wide controls from pulling
            // focus diagonally past the immediately adjacent row.
            const score = direction === "up" || direction === "down"
                ? primary * 1000 + cross
                : primary + cross * 2.2
            if (score < bestScore) {
                bestScore = score
                best = candidate
            }
        }

        if (!best)
            return false
        best.forceActiveFocus()
        return true
    }

    function isDescendantOf(item, ancestor) {
        let current = item
        while (current) {
            if (current === ancestor)
                return true
            current = current.parent
        }
        return false
    }

    function focusedActionItem(item) {
        let current = item
        while (current) {
            if (typeof current.click === "function" || current.popup)
                return current
            current = current.parent
        }
        return null
    }

    // After the controller or keyboard moves focus in Settings: scroll the
    // page just enough to show the focused control (long lists, such as the
    // installed launchers, run past the bottom).
    function revealSettingsFocus() {
        const scrollView = settingsPage.section === "Appearance" ? appearanceContent
            : settingsPage.section === "Display" ? displayContent
            : settingsPage.section === "Background" ? backgroundContent
            : settingsPage.section === "Library" ? libraryContent
            : settingsPage.section === "Application" ? applicationContent
            : settingsPage.section === "Metadata" ? metadataContent
            : settingsPage.section === "Controller" ? controllerContent : null
        const item = window.activeFocusItem
        if (!scrollView || !scrollView.visible || !scrollView.contentItem || !item)
            return
        const flickable = scrollView.contentItem
        if (!flickable.contentItem || !window.isDescendantOf(item, flickable.contentItem))
            return
        const top = item.mapToItem(flickable.contentItem, 0, 0).y
        const bottom = top + item.height
        const margin = 16
        const maxY = Math.max(0, flickable.contentHeight - flickable.height)
        if (top - margin < flickable.contentY)
            flickable.contentY = Math.max(0, top - margin)
        else if (bottom + margin > flickable.contentY + flickable.height)
            flickable.contentY = Math.min(maxY, bottom + margin - flickable.height)
    }

    function scrollSettingsContent(direction, amount) {
        const scrollView = settingsPage.section === "Appearance" ? appearanceContent
            : settingsPage.section === "Display" ? displayContent
            : settingsPage.section === "Background" ? backgroundContent
            : settingsPage.section === "Library" ? libraryContent
            : settingsPage.section === "Application" ? applicationContent
            : settingsPage.section === "Metadata" ? metadataContent
            : settingsPage.section === "Controller" ? controllerContent : null
        if (!scrollView || !scrollView.visible || !scrollView.contentItem)
            return false
        const flickable = scrollView.contentItem
        const maxY = Math.max(0, flickable.contentHeight - flickable.height)
        if (maxY <= 0)
            return false
        const delta = amount || 84
        flickable.contentY = Math.max(0, Math.min(maxY,
            flickable.contentY + (direction === "down" ? delta : -delta)))
        return true
    }

    // The system (pause) menu only uses Move, Select and Resume.
    function systemMenuHintItems() {
        if (activeInputDevice === "controller" && controllerManager.connected) {
            const selectToken = window.actionInput("select", "a")
            const backToken = window.actionInput("back", "b")
            return [
                { icon: "qrc:/icons/dpad.svg", key: "", label: "Move", color: "#B8C7D9", round: false },
                { icon: "", key: window.inputGlyph(selectToken), token: selectToken, label: "Select",
                  color: window.inputGlyphColor(selectToken), round: window.isFaceButton(selectToken) },
                { icon: "", key: window.inputGlyph(backToken), token: backToken, label: "Resume",
                  color: window.inputGlyphColor(backToken), round: window.isFaceButton(backToken) }
            ]
        }
        if (activeInputDevice === "mouse")
            return [
                { icon: "qrc:/icons/mouse.svg", key: "", label: "Select", color: "#B8C7D9", round: false },
                { icon: "", key: "Esc", label: "Resume", color: theme.light ? "#5b6578" : "#A9B7CA", round: false }
            ]
        return [
            { icon: "", key: "↑ ↓", label: "Move", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
            { icon: "", key: "Enter", label: "Select", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
            { icon: "", key: "Backspace", label: "Back", color: theme.light ? "#5b6578" : "#A9B7CA", round: false },
            { icon: "", key: "Esc", label: "Resume", color: theme.light ? "#5b6578" : "#A9B7CA", round: false }
        ]
    }

    // The mouse counts as the input in use only when it really moves (more
    // than a couple of pixels), not when the page scrolls or slides under a
    // cursor that sits still (regression pass 0.2.1).
    property real lastPointerX: -1
    property real lastPointerY: -1
    property double lastPointerMoveMs: 0
    function notePointer(scenePoint) {
        const moved = lastPointerX < 0
            || Math.abs(scenePoint.x - lastPointerX) > 2 || Math.abs(scenePoint.y - lastPointerY) > 2
        lastPointerX = scenePoint.x
        lastPointerY = scenePoint.y
        if (moved) {
            lastPointerMoveMs = Date.now()
            activeInputDevice = "mouse"
        }
        return moved || Date.now() - lastPointerMoveMs < 250
    }

    function navigationHintSummary() {
        return inputHintItems().map(function(item) {
            return (item.key ? item.key + " " : "") + item.label
        }).join("     ")
    }

    function settingsNavigationButtonForSection(section) {
        switch (section) {
        case "Display": return displayNavigationButton
        case "Background": return backgroundNavigationButton
        case "Library": return libraryNavigationButton
        case "Metadata": return metadataNavigationButton
        case "Controller": return controllerNavigationButton
        case "Application": return applicationNavigationButton
        default: return appearanceNavigationButton
        }
    }

    function activeControllerComboBox() {
        const tracked = window.controllerOpenComboBox
        if (tracked && tracked.popup && tracked.popup.visible)
            return tracked

        const focused = window.focusedActionItem(window.activeFocusItem)
        if (focused && focused.popup && focused.popup.visible
                && typeof focused.incrementCurrentIndex === "function"
                && typeof focused.decrementCurrentIndex === "function")
            return focused
        return null
    }

    function finishControllerComboBoxSelection(combo, commitSelection) {
        if (!combo || !combo.popup)
            return false

        const selectedIndex = combo.highlightedIndex >= 0
            ? combo.highlightedIndex : combo.currentIndex
        combo.popup.close()
        window.controllerOpenComboBox = null

        if (commitSelection && selectedIndex >= 0 && selectedIndex < combo.count) {
            combo.currentIndex = selectedIndex
            // Emitting activated preserves each ComboBox's existing onActivated
            // behavior, including settings persistence and display-mode changes.
            combo.activated(selectedIndex)
        }

        Qt.callLater(function() { combo.forceActiveFocus() })
        return true
    }

    function libraryKeyboardShortcutsAllowed() {
        return window.visible && currentPage === "Library"
            && !systemMenuVisible && !gameDetailsPopup.visible
            && !uninstallDialog.visible && !launcherSwitchDialog.visible && !librarySetupDialog.visible
            && window.keyboardDirectionalNavigationAllowed()
    }

    // Q/E switch Settings sections, except while typing in a text field.
    function settingsKeyboardShortcutsAllowed() {
        const focused = window.activeFocusItem
        const typing = focused && (focused instanceof TextInput || focused instanceof TextEdit)
        return window.visible && currentPage === "Settings"
            && !systemMenuVisible && !typing
            && !uninstallDialog.visible && !launcherSwitchDialog.visible
            && !controllerManager.mappingCaptureActive
            && window.keyboardDirectionalNavigationAllowed()
    }

    function keyboardDirectionalNavigationAllowed() {
        if (!window.visible)
            return false
        // Let an open ComboBox handle keyboard input natively. Application-level
        // directional shortcuts must not steal arrows or Enter from its popup.
        if (window.activeControllerComboBox())
            return false
        // Modal dialogs own directional keys while open. In particular, the
        // application-level Settings shortcuts must not steal arrows from the
        // Library Folder Picker's own ListView navigation.
        if (libraryFolderDialog.visible || newLibraryFolderDialog.visible
                || libraryBackgroundFileDialog.visible)
            return false
        const focused = window.activeFocusItem
        if (focused && focused.popup && focused.popup.visible)
            return false
        // Preserve normal caret movement while editing text fields.
        if (focused && !focused.readOnly
                && (focused instanceof TextInput || focused instanceof TextArea))
            return false
        return true
    }

    // What directional input can change: focus, the selected game, a list's
    // highlighted entry, a value being stepped, the screenshot shown or the
    // Game Details scroll position. Compared before and after a move.
    function navigationState() {
        const focusItem = window.activeFocusItem
        const combo = window.activeControllerComboBox()
        const stepper = window.focusedValueStepper(focusItem)
        return [
            focusItem,
            gameGrid.currentIndex,
            consoleView.currentIndex,
            combo ? combo.highlightedIndex : -2,
            focusItem && focusItem.currentIndex !== undefined ? focusItem.currentIndex : -2,
            stepper ? stepper.value : null,
            screenshotViewer.visible ? screenshotViewer.index : -1,
            gameDetailsPopup.visible ? gameDetailsPopup.infoScroll.ScrollBar.vertical.position : -1
        ]
    }

    // Directional input from the controller or keyboard, with its sound:
    // Move when something changed, nothing when it could not move.
    function controllerNavigate(direction) {
        const before = window.navigationState()
        window.navigateFocus(direction)
        const after = window.navigationState()
        let changed = false
        for (let i = 0; i < before.length; ++i) {
            if (before[i] !== after[i]) {
                changed = true
                break
            }
        }
        if (changed)
            uiSounds.play("move")
    }

    function navigateFocus(direction) {
        const openCombo = window.activeControllerComboBox()
        if (openCombo) {
            // Qt's ComboBox methods automatically target highlightedIndex while
            // its popup is open, without changing the committed currentIndex.
            if (direction === "up")
                openCombo.decrementCurrentIndex()
            else if (direction === "down")
                openCombo.incrementCurrentIndex()
            // Consume all directions while the popup is open so focus cannot
            // escape to controls behind it.
            return
        }

        if (systemMenuVisible) {
            window.moveDirectionalFocus(systemMenuPanel, direction)
            return
        }

        if (screenshotViewer.visible) {
            if (direction === "left")
                screenshotViewer.step(-1)
            else if (direction === "right")
                screenshotViewer.step(1)
            return
        }

        const modalRoot = window.activeModalRoot()
        if (modalRoot) {
            const stepper = window.focusedValueStepper(window.activeFocusItem)
            if (stepper && (direction === "right" || (direction === "left" && stepper.canStepBack))) {
                stepper.stepValue(direction === "left" ? -1 : 1)
                return
            }
            if (!window.isDescendantOf(window.activeFocusItem, modalRoot)) {
                const candidates = []
                window.collectFocusableItems(modalRoot, candidates, [])
                if (candidates.length > 0)
                    candidates[0].forceActiveFocus()
                return
            }
            // The uninstall dialog: left / right only along a row (Keep the
            // launcher ↔ Uninstall), never up into the choices (user,
            // 2026-12-22).
            window.moveDirectionalFocus(modalRoot, direction, modalRoot === uninstallDialog.contentItem)
            return
        }

        if (currentPage === "Settings" && window.activeFocusItem
                && window.activeFocusItem.popup
                && window.activeFocusItem.popup.visible) {
            const combo = window.activeFocusItem
            if (direction === "up")
                combo.currentIndex = Math.max(0, combo.currentIndex - 1)
            else if (direction === "down")
                combo.currentIndex = Math.min(combo.count - 1, combo.currentIndex + 1)
            return
        }

        if (gameDetailsPopup.visible && gameDetailsPopup.moreMenu.visible) {
            window.moveDirectionalFocus(gameDetailsPopup.moreMenu.contentItem, direction)
            return
        }
        if (gameDetailsPopup.visible) {
            // A focused ◀ value ▶ row (the build switch, the window mode)
            // changes its value with left/right, as in Settings; at its
            // first value, left moves on (regression pass 0.2.1).
            const detailsStepper = window.focusedValueStepper(window.activeFocusItem)
            if (detailsStepper && (direction === "right"
                    || (direction === "left" && detailsStepper.canStepBack))) {
                detailsStepper.stepValue(direction === "left" ? -1 : 1)
                return
            }
            if (window.moveDirectionalFocus(gameDetailsPopup.contentFrame, direction))
                return
            if (direction === "up" || direction === "down") {
                // Stop where the end of the page meets the bottom of the
                // view (1 - size), not at 1: past that the description and
                // screenshots scrolled off the top (user, 2027-01-01).
                const bar = gameDetailsPopup.infoScroll.ScrollBar.vertical
                const maxPosition = Math.max(0, 1 - bar.size)
                bar.position = Math.max(0, Math.min(maxPosition,
                    bar.position + (direction === "down" ? 0.12 : -0.12)))
            }
            return
        }

        if (currentPage === "Library" && window.isDescendantOf(
                    window.activeFocusItem, libraryFilterPanel)) {
            if (direction === "left" || direction === "right") {
                // Past the toolbar's last control: on to the Menu button.
                if (!window.moveDirectionalFocus(libraryFilterPanel, direction) && direction === "right") {
                    const pageButtons = []
                    window.collectFocusableItems(headerPageButtons, pageButtons, [])
                    if (pageButtons.length > 0)
                        pageButtons[0].forceActiveFocus()
                }
            } else if (direction === "down") {
                window.focusLibraryContent()
            }
            return
        }

        // The header's buttons (update chip, Menu): reached with the
        // controller by moving right past the toolbar.
        if (currentPage === "Library" && window.isDescendantOf(
                    window.activeFocusItem, headerPageButtons)) {
            if (direction === "left" || direction === "right") {
                if (!window.moveDirectionalFocus(headerPageButtons, direction) && direction === "left") {
                    const toolbarItems = []
                    window.collectFocusableItems(libraryFilterPanel, toolbarItems, [])
                    if (toolbarItems.length > 0)
                        toolbarItems[toolbarItems.length - 1].forceActiveFocus()
                }
            } else if (direction === "down") {
                window.focusLibraryContent()
            }
            return
        }

        if (currentPage === "Library" && gameGrid.count > 0) {
            let next = gameGrid.currentIndex < 0 ? 0 : gameGrid.currentIndex
            if (settingsManager.libraryView === "shelves") {
                const focusToolbar = function() {
                    window.focusToolbar()
                }
                // Spotlight actions: left/right between buttons, up to the
                // toolbar, down to the shelves.
                if (window.isDescendantOf(window.activeFocusItem, shelvesSpotlight)) {
                    if (direction === "left" || direction === "right")
                        window.moveDirectionalFocus(spotlightActions, direction)
                    else if (direction === "up")
                        focusToolbar()
                    else if (direction === "down")
                        shelvesView.focusShelves()
                    return
                }
                const moved = LibraryGridLayout.moveShelfIndex(
                    shelvesView.sections, next, direction, shelvesView.shelfMemory)
                if (moved === LibraryGridLayout.toSpotlight) {
                    shelvesView.focusSpotlight()
                    return
                }
                if (moved < 0)
                    return
                gameGrid.currentIndex = moved
                shelvesView.positionAtIndex(moved)
                shelvesFlick.forceActiveFocus()
                return
            }
            if (settingsManager.libraryView === "list") {
                // Preview screenshots: left/right between them, left from the
                // first or up/down returns to the list.
                if (window.isDescendantOf(window.activeFocusItem, listPreviewShots)) {
                    if (direction === "left" || direction === "right") {
                        if (!window.moveDirectionalFocus(listPreviewShots, direction) && direction === "left")
                            gameList.forceActiveFocus()
                    } else {
                        gameList.forceActiveFocus()
                    }
                    return
                }
                if (direction === "right") {
                    const shots = []
                    window.collectFocusableItems(listPreviewShots, shots, [])
                    if (shots.length > 0)
                        shots[0].forceActiveFocus()
                    return
                }
                if (direction === "up" && next === 0) {
                    window.focusToolbar()
                    return
                }
                if (direction === "up") next--
                else if (direction === "down") next++
                next = Math.max(0, Math.min(gameGrid.count - 1, next))
                gameGrid.currentIndex = next
                gameList.positionViewAtIndex(next, ListView.Contain)
                window.keepAboveFade(gameList)
                gameList.forceActiveFocus()
                return
            }
            if (settingsManager.libraryView === "carousel") {
                if (direction === "up") {
                    window.focusToolbar()
                    return
                }
                if (direction !== "left" && direction !== "right")
                    return
                next += direction === "left" ? -1 : 1
                next = Math.max(0, Math.min(gameGrid.count - 1, next))
                gameGrid.currentIndex = next
                consoleView.currentIndex = next
                consoleView.forceActiveFocus()
                return
            }
            if (window.sectionedLibraryGrid) {
                const moved = LibraryGridLayout.moveIndex(
                    sectionedGrid.layout.sections, sectionedGrid.columns, next, direction)
                if (moved === LibraryGridLayout.leaveToToolbar) {
                    window.focusToolbar()
                    return
                }
                if (moved < 0 || moved === gameGrid.currentIndex)
                    return
                gameGrid.currentIndex = moved
                sectionedGrid.positionAtIndex(moved)
                sectionedGrid.forceActiveFocus()
                return
            }
            const columns = Math.max(1, gameGrid.visibleColumns)
            const row = Math.floor(next / columns)
            if (direction === "up" && row === 0) {
                window.focusToolbar()
                return
            }
            const column = next % columns
            const rowCount = Math.ceil(gameGrid.count / columns)
            let targetRow = row
            let targetColumn = column

            // Horizontal movement stays within the current row. Do not let
            // left/right wrap to the previous or next row at its edges.
            if (direction === "left" && column > 0)
                targetColumn--
            else if (direction === "right"
                     && column < columns - 1 && next + 1 < gameGrid.count)
                targetColumn++
            else if (direction === "up" && row > 0)
                targetRow--
            else if (direction === "down" && row + 1 < rowCount)
                targetRow++
            else
                return

            // The final row may be incomplete. Preserve the nearest valid
            // column when moving vertically into or out of that row.
            const targetRowStart = targetRow * columns
            const targetRowLength = Math.min(columns, gameGrid.count - targetRowStart)
            targetColumn = Math.min(targetColumn, Math.max(0, targetRowLength - 1))
            next = targetRowStart + targetColumn

            if (next === gameGrid.currentIndex)
                return

            gameGrid.currentIndex = next
            gameGrid.positionViewAtIndex(next, GridView.Contain)
            window.keepAboveFade(gameGrid)
            gameGrid.forceActiveFocus()
        } else if (currentPage === "Settings") {
            const sections = window.settingsSections
            const focused = window.activeFocusItem
            const inNavigation = window.isDescendantOf(focused, settingsNavigationPanel)
            const inContent = window.isDescendantOf(focused, settingsContentCard)

            // The header's update chip: reached by moving up from the first
            // section while an update downloads; down returns to the section list.
            if (window.isDescendantOf(focused, headerPageButtons)) {
                if (direction === "left" || direction === "right")
                    window.moveDirectionalFocus(headerPageButtons, direction)
                else if (direction === "down")
                    window.settingsNavigationButtonForSection(settingsPage.section).forceActiveFocus()
                return
            }

            // The category rail and the active settings page are separate
            // focus zones. Up/down changes categories only while the rail
            // owns focus; left returns from page controls to the rail.
            if (inNavigation) {
                let index = sections.indexOf(settingsPage.section)
                if (direction === "up" && index <= 0) {
                    if (window.toolbarAvailable)
                        window.focusToolbar()
                    return
                }
                if (direction === "up" || direction === "down") {
                    index = Math.max(0, Math.min(sections.length - 1,
                        index + (direction === "up" ? -1 : 1)))
                    settingsPage.section = sections[index]
                    Qt.callLater(function() {
                        window.settingsNavigationButtonForSection(settingsPage.section).forceActiveFocus()
                    })
                } else if (direction === "right") {
                    const candidates = []
                    window.collectFocusableItems(settingsContentCard, candidates, [])
                    if (candidates.length > 0)
                        candidates[0].forceActiveFocus()
                }
                return
            }

            if (inContent) {
                // Left/right change the value of a focused ◀ value ▶ row. At
                // the first value, left falls through to the category rail.
                const stepper = window.focusedValueStepper(focused)
                if (stepper && (direction === "right"
                        || (direction === "left" && stepper.canStepBack))) {
                    stepper.stepValue(direction === "left" ? -1 : 1)
                    return
                }
                if (direction === "left") {
                    // Left moves to a control on the same row first (the
                    // left column of the theme and background tiles, a
                    // button beside another); from the leftmost one it
                    // returns to the category rail (regression pass 0.2.1).
                    if (window.moveDirectionalFocus(settingsContentCard, direction, true)) {
                        window.revealSettingsFocus()
                        return
                    }
                    window.settingsNavigationButtonForSection(settingsPage.section).forceActiveFocus()
                    return
                }
                const moved = window.moveDirectionalFocus(settingsContentCard, direction, direction === "right")
                if (moved)
                    window.revealSettingsFocus()
                else if (direction === "up" || direction === "down")
                    window.scrollSettingsContent(direction, 96)
                return
            }

            window.settingsNavigationButtonForSection(settingsPage.section).forceActiveFocus()
        }
    }

    function controllerSelect(inputDevice) {
        activeInputDevice = inputDevice || "controller"
        if (systemMenuVisible) {
            const focused = window.focusedActionItem(window.activeFocusItem)
            if (focused && typeof focused.click === "function")
                focused.click()
            return
        }
        const openCombo = window.activeControllerComboBox()
        if (openCombo) {
            window.finishControllerComboBoxSelection(openCombo, true)
            return
        }

        if (window.activeModalRoot()) {
            const stepper = window.focusedValueStepper(window.activeFocusItem)
            if (stepper) {
                stepper.stepValue(1)
                return
            }
            const focused = window.focusedActionItem(window.activeFocusItem)
            if (focused && typeof focused.click === "function")
                focused.click()
            return
        }

        const focusedAction = window.focusedActionItem(window.activeFocusItem)
        if (focusedAction && focusedAction.popup
                && typeof focusedAction.incrementCurrentIndex === "function"
                && typeof focusedAction.decrementCurrentIndex === "function") {
            window.controllerOpenComboBox = focusedAction
            focusedAction.forceActiveFocus()
            focusedAction.popup.open()
            return
        }

        // The viewer can be open over Game Details; A does nothing there.
        if (screenshotViewer.visible)
            return
        if (gameDetailsPopup.visible) {
            const stepper = window.focusedValueStepper(window.activeFocusItem)
            if (stepper) {
                stepper.stepValue(1)
                return
            }
            const focused = window.focusedActionItem(window.activeFocusItem)
            if (focused && typeof focused.click === "function")
                focused.click()
            return
        }
        // A on the search field (reached through the toolbar) brings up
        // the on-screen keyboard.
        if (currentPage === "Library" && window.isDescendantOf(window.activeFocusItem, librarySearchField)) {
            window.openOnScreenKeyboard()
            return
        }
        // Toolbar buttons (platform pills, search, view, size) handle Select
        // themselves instead of opening the current game.
        if (currentPage === "Library"
                && (window.isDescendantOf(window.activeFocusItem, libraryFilterPanel)
                    || window.isDescendantOf(window.activeFocusItem, headerPageButtons))) {
            const toolbarAction = window.focusedActionItem(window.activeFocusItem)
            if (toolbarAction && typeof toolbarAction.click === "function")
                toolbarAction.click()
            return
        }
        if (screenshotViewer.visible)
            return
        // List preview screenshots open the full-screen viewer.
        if (currentPage === "Library"
                && window.isDescendantOf(window.activeFocusItem, listPreview)) {
            const previewAction = window.focusedActionItem(window.activeFocusItem)
            if (previewAction && typeof previewAction.click === "function")
                previewAction.click()
            return
        }
        // Spotlight buttons (Play, Details) in the Shelves view.
        if (currentPage === "Library"
                && window.isDescendantOf(window.activeFocusItem, shelvesSpotlight)) {
            const spotlightAction = window.focusedActionItem(window.activeFocusItem)
            if (spotlightAction && typeof spotlightAction.click === "function")
                spotlightAction.click()
            return
        }
        if (currentPage === "Library" && gameGrid.count > 0) {
            const index = gameGrid.currentIndex < 0 ? 0 : gameGrid.currentIndex
            if (settingsManager.libraryView === "shelves") {
                window.openLibraryGameDetails(window.libraryGames[index])
                return
            }
            if (settingsManager.libraryView === "list") {
                window.libraryPrimaryAction(index)
            } else if (settingsManager.libraryView === "carousel") {
                window.libraryPrimaryAction(index)
            } else if (window.sectionedLibraryGrid) {
                window.openLibraryGameDetails(window.libraryGames[index])
            } else {
                const tile = gameGrid.itemAtIndex(index)
                if (tile && tile.openDetails)
                    tile.openDetails()
            }
        } else if (currentPage === "Settings") {
            const stepper = window.focusedValueStepper(window.activeFocusItem)
            if (stepper) {
                stepper.stepValue(1)
                return
            }
            const focused = window.focusedActionItem(window.activeFocusItem)
            if (focused && focused.popup) {
                if (focused.popup.visible) {
                    focused.popup.close()
                } else {
                    focused.popup.open()
                }
            } else if (focused && typeof focused.click === "function") {
                focused.click()
            } else {
                moveDirectionalFocus(settingsPage, "down")
            }
        }
    }

    function closeSystemMenu(silent) {
        if (!systemMenuVisible)
            return
        systemMenuSilentClose = silent === true
        systemMenuClosing = true
        systemMenuVisible = false
        // Back to the button that had focus before (in Game Details, the
        // same game and button), unless the menu sent the player elsewhere.
        const target = systemMenuReturnFocus
        systemMenuReturnFocus = null
        if (!silent && target && target.visible)
            Qt.callLater(function() {
                if (!window.systemMenuVisible && target.visible)
                    target.forceActiveFocus()
            })
    }
    // Opens the system menu over whatever is showing, Game Details included.
    // The Menu opens over the main screens only. A window that is still
    // open (Add games, the folder browser, first-time setup, a question)
    // is finished or closed first, so choosing Library or Settings never
    // leaves it open behind (user's report, 2026-12-30).
    readonly property bool systemMenuCanOpen: !uninstallDialog.visible && !launcherSwitchDialog.visible
        && !importGamesPopup.visible && !libraryFolderDialog.visible && !librarySetupDialog.visible
        && !libraryBackgroundFileDialog.visible && !firstRunSetup.visible
    // quitOnly: Ctrl+Q asks "Quit RecompStation?" from anywhere; that
    // question offers only Yes or Cancel, so it may open over a window.
    function openSystemMenu(quitOnly) {
        if (!systemMenuCanOpen && quitOnly !== true)
            return
        const focused = window.activeFocusItem
        systemMenuReturnFocus = focused && !window.isDescendantOf(focused, systemMenuOverlay)
            ? focused : null
        systemMenuClosing = false
        quitConfirmationVisible = false
        systemMenuVisible = true
        Qt.callLater(function() { resumeMenuButton.forceActiveFocus() })
    }

    function controllerBack(inputDevice) {
        activeInputDevice = inputDevice || "controller"
        // Back has somewhere to go unless the Library is already showing
        // with nothing open over it.
        if (quitConfirmationVisible || updateDialog.visible || uninstallDialog.visible || launcherSwitchDialog.visible
                || newGamesOverlay.visible
                || window.activeControllerComboBox() || systemPicker.visible || viewPicker.visible
                || newLibraryFolderDialog.visible || libraryFolderDialog.visible
                || importGamesPopup.visible || firstRunSetup.visible || systemMenuVisible
                || screenshotViewer.visible || gameDetailsPopup.visible || currentPage !== "Library"
                || window.isDescendantOf(window.activeFocusItem, listPreviewShots))
            uiSounds.play("back")
        if (quitConfirmationVisible) {
            quitConfirmationVisible = false
            return
        }
        if (updateDialog.visible) {
            updateDialog.back()
            return
        }
        if (uninstallDialog.visible) {
            uninstallDialog.back()
            return
        }
        if (newGamesOverlay.visible) {
            newGamesOverlay.back()
            return
        }
        if (launcherSwitchDialog.visible) {
            launcherSwitchDialog.back()
            return
        }
        const openCombo = window.activeControllerComboBox()
        if (openCombo) {
            window.finishControllerComboBoxSelection(openCombo, false)
            return
        }
        if (systemPicker.visible) {
            systemPicker.close()
            return
        }
        if (viewPicker.visible) {
            viewPicker.close()
            return
        }
        // Folder browser: B closes New folder, else goes back a folder, and
        // closes the browser from the folder it opened in.
        if (newLibraryFolderDialog.visible) {
            newLibraryFolderDialog.reject()
            return
        }
        if (libraryFolderDialog.visible) {
            if (!libraryFolderDialog.goBack())
                libraryFolderDialog.reject()
            return
        }
        if (importGamesPopup.visible && !libraryFolderDialog.visible && !uninstallDialog.visible && !launcherSwitchDialog.visible) {
            importGamesPopup.close()
            return
        }
        if (firstRunSetup.visible && !libraryFolderDialog.visible) {
            firstRunSetup.goBack()
            return
        }
        if (systemMenuVisible) {
            closeSystemMenu()
            return
        }
        if (screenshotViewer.visible) {
            screenshotViewer.close()
            return
        }
        if (window.toolbarHasFocus && !gameDetailsPopup.visible) {
            // B in the toolbar: it slides away and the page has focus again.
            uiSounds.play("back")
            window.focusPageContent()
            return
        }
        if (gameDetailsPopup.visible && gameDetailsPopup.moreMenu.visible)
            gameDetailsPopup.moreMenu.close()
        else if (gameDetailsPopup.visible)
            gameDetailsPopup.close()
        else if (currentPage === "Library"
                 && window.isDescendantOf(window.activeFocusItem, listPreviewShots))
            gameList.forceActiveFocus()
        else if (currentPage === "Settings" && window.launcherListOpen && !window.bulkUninstalling
                 && window.isDescendantOf(window.activeFocusItem, launcherListPanel)) {
            // Back inside the open launcher list closes it.
            window.launcherListOpen = false
            window.launcherSelection = ({})
            launcherListToggle.forceActiveFocus()
            Qt.callLater(window.revealSettingsFocus)
        }
        else if (currentPage !== "Library")
            navigateToPage("Library")
    }
    color: theme.windowBackground
    background: Rectangle {
        gradient: Gradient {
            GradientStop { position: 0.0; color: theme.backgroundTop }
            GradientStop { position: 1.0; color: theme.backgroundBottom }
        }
    }

    // Opening the system menu plays the pause sound; closing it, Back.
    // Choosing Settings there closes it silently (user, 2026-11-25).
    property bool systemMenuSilentClose: false
    onSystemMenuVisibleChanged: {
        if (systemMenuVisible)
            uiSounds.play("pause")
        else if (!systemMenuSilentClose)
            uiSounds.play("back")
        systemMenuSilentClose = false
    }

    onCurrentPageChanged: {
        if (currentPage === "Settings" && settingsPage.section === "Library")
            wineSupport.refresh()
        if (controllerManager.mappingCaptureActive && currentPage !== "Settings")
            controllerManager.cancelMappingCapture()
        if (currentPage === "Settings")
            Qt.callLater(function() { window.settingsNavigationButtonForSection(settingsPage.section).forceActiveFocus() })
    }


    property string preFullscreenMode: settingsManager.restoreDisplayMode
    property bool pendingPreferredSizeApplication: false

    function applyDisplayMode(mode) {
        // Apply the preferred geometry before changing the window state.
        if (window.visibility === Window.Windowed)
            window.applyPreferredPresentationSize()

        if (mode === "fullscreen") {
            window.showFullScreen()
        } else if (mode === "maximized") {
            window.showMaximized()
        } else {
            window.showNormal()
            window.applyPreferredPresentationSize()
        }
    }

    function toggleFullscreen() {
        if (window.visibility === Window.FullScreen) {
            const restoreMode = window.preFullscreenMode
            settingsManager.setRestoreDisplayMode(restoreMode)
            settingsManager.setDisplayMode(restoreMode)
            window.applyDisplayMode(restoreMode)
        } else {
            window.preFullscreenMode = window.visibility === Window.Maximized
                ? "maximized" : "windowed"
            settingsManager.setRestoreDisplayMode(preFullscreenMode)
            settingsManager.setDisplayMode("fullscreen")
            window.applyDisplayMode("fullscreen")
        }
    }

    onVisibilityChanged: function(visibility) {
        if (visibility === Window.FullScreen) {
            // Preserve the last non-fullscreen preference when fullscreen is
            // entered by the compositor or another window-manager action.
            if (settingsManager.displayMode !== "fullscreen") {
                preFullscreenMode = settingsManager.displayMode === "maximized"
                    ? "maximized" : "windowed"
                settingsManager.setRestoreDisplayMode(preFullscreenMode)
                settingsManager.setDisplayMode("fullscreen")
            }
        } else if (visibility === Window.Maximized) {
            preFullscreenMode = "maximized"
            if (settingsManager.displayMode !== "maximized")
                settingsManager.setDisplayMode("maximized")
        } else if (visibility === Window.Windowed) {
            preFullscreenMode = "windowed"
            if (settingsManager.displayMode !== "windowed")
                settingsManager.setDisplayMode("windowed")
            if (window.pendingPreferredSizeApplication) {
                window.pendingPreferredSizeApplication = false
                Qt.callLater(function() { window.applyPreferredPresentationSize() })
            }
        }
    }

    Shortcut {
        sequence: "F11"
        context: Qt.ApplicationShortcut
        onActivated: window.toggleFullscreen()
    }

    Shortcut {
        sequence: "PageDown"
        context: Qt.ApplicationShortcut
        enabled: window.visible && currentPage === "Settings"
            && !systemMenuVisible && !uninstallDialog.visible && !launcherSwitchDialog.visible
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.scrollSettingsContent("down", Math.max(120, settingsContentCard.height * 0.72))
        }
    }
    Shortcut {
        sequence: "PageUp"
        context: Qt.ApplicationShortcut
        enabled: window.visible && currentPage === "Settings"
            && !systemMenuVisible && !uninstallDialog.visible && !launcherSwitchDialog.visible
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.scrollSettingsContent("up", Math.max(120, settingsContentCard.height * 0.72))
        }
    }
    // Library keyboard shortcuts, matching the controller: Q/E cycle platform
    // filters (LB/RB), "/" or Ctrl+F opens search. They are
    // disabled while a text field or open popup owns the keyboard.
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: window.settingsKeyboardShortcutsAllowed()
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.cycleSettingsSection(-1)
        }
    }
    Shortcut {
        sequence: "E"
        context: Qt.ApplicationShortcut
        enabled: window.settingsKeyboardShortcutsAllowed()
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.cycleSettingsSection(1)
        }
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: window.libraryKeyboardShortcutsAllowed()
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.cycleLibraryPlatform(-1)
        }
    }
    Shortcut {
        sequence: "E"
        context: Qt.ApplicationShortcut
        enabled: window.libraryKeyboardShortcutsAllowed()
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.cycleLibraryPlatform(1)
        }
    }
    Shortcut {
        sequence: "I"
        context: Qt.ApplicationShortcut
        enabled: window.libraryKeyboardShortcutsAllowed()
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.openSelectedGameDetails()
        }
    }
    Shortcut {
        sequences: ["/", "Ctrl+F"]
        context: Qt.ApplicationShortcut
        enabled: window.libraryKeyboardShortcutsAllowed()
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.openLibrarySearch()
        }
    }

    // Keyboard, controller-first (user, 2026-12-30): Backspace is Back (B)
    // and Escape is Menu (≡) on the main screens: Library, Settings, Game
    // details. Other windows (Add games, folders, questions) keep their own
    // keys. A text field keeps both keys for itself.
    readonly property bool mainScreenKeysEnabled: window.visible
        && !uninstallDialog.visible && !launcherSwitchDialog.visible
        && !libraryFolderDialog.visible && !librarySetupDialog.visible
        && !libraryBackgroundFileDialog.visible && !importGamesPopup.visible
        && !firstRunSetup.visible && !screenshotViewer.visible
        && !(gameDetailsPopup.visible && gameDetailsPopup.moreMenu.visible)
        && !(window.activeFocusItem instanceof TextInput)
        && !(window.activeFocusItem instanceof TextEdit)
        && !(window.activeFocusItem && window.activeFocusItem.popup
            && window.activeFocusItem.popup.visible)
    Shortcut {
        sequence: "Backspace"
        context: Qt.ApplicationShortcut
        enabled: window.mainScreenKeysEnabled
        onActivated: window.controllerBack("keyboard")
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        enabled: window.mainScreenKeysEnabled
        onActivated: {
            window.activeInputDevice = "keyboard"
            if (window.systemMenuVisible) {
                window.closeSystemMenu()
                window.quitConfirmationVisible = false
            } else {
                window.openSystemMenu()
            }
        }
    }

    // Ctrl+Q opens the in-app quit confirmation, so keyboard users can exit
    // without relying on the terminal or the window manager close button.
    Shortcut {
        sequence: "Ctrl+Q"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (!window.systemMenuVisible)
                window.openSystemMenu(true)
            window.quitConfirmationVisible = true
            Qt.callLater(function() { cancelQuitButton.forceActiveFocus() })
        }
    }

    function applyPreferredPresentationSize() {
        if (window.visibility !== Window.Windowed) {
            // Restore a normal window first. Wait for the window manager to
            // report the Windowed state before applying the requested geometry.
            window.pendingPreferredSizeApplication = true
            window.showNormal()
            return
        }

        const size = settingsManager.preferredPresentationSize
        if (size === "system")
            return

        const dimensions = size.split("x")
        if (dimensions.length !== 2)
            return

        const requestedWidth = Number(dimensions[0])
        const requestedHeight = Number(dimensions[1])
        if (!Number.isFinite(requestedWidth) || !Number.isFinite(requestedHeight))
            return

        // Stay within the current screen's logical dimensions. The compositor
        // remains responsible for placement and all monitor-wide mode changes.
        const safeWidth = Math.max(640, Math.floor(Screen.desktopAvailableWidth * 0.9))
        const safeHeight = Math.max(480, Math.floor(Screen.desktopAvailableHeight * 0.9))

        // Use one scale factor for both dimensions so every preset keeps its
        // intended aspect ratio when it must be reduced to fit the desktop.
        const scale = Math.min(
            1,
            safeWidth / requestedWidth,
            safeHeight / requestedHeight
        )
        window.width = Math.round(requestedWidth * scale)
        window.height = Math.round(requestedHeight * scale)
        // On X11 the window keeps its top-left corner when it grows, so it
        // could spill off the screen: centre it. Wayland places windows itself.
        if (Qt.platform.pluginName === "xcb") {
            window.x = Screen.virtualX + Math.max(0, Math.round((Screen.width - window.width) / 2))
            window.y = Screen.virtualY + Math.max(0, Math.round((Screen.height - window.height) / 2))
        }
    }

    property string currentPage: "Library"
    property string pendingNavigationPage: ""
    property bool navigationTransitionRunning: false
    property string pendingThemeName: settingsManager.themeName
    // First-time setup step (0–3), or -1 when not shown.
    property int firstRunStep: -1
    // Add games: copy (default) or move.
    property bool importMoves: false
    function openLibraryFolderBrowser() {
        libraryFolderDialog.purpose = "library"
        libraryFolderDialog.open()
    }
    function openSourceFolderBrowser() {
        libraryFolderDialog.purpose = "source"
        libraryFolderDialog.open()
    }
    function openAddGames(sources) {
        if (window.firstRunStep >= 0) {
            for (const source of sources || [])
                gameImporter.addSource(source)
            window.firstRunStep = 1
            return
        }
        if (!gameImporter.importing) {
            if (sources && sources.length > 0)
                gameImporter.setSources(sources)
            else if (importGamesPopup.closedAfterImport)
                gameImporter.clear()
        }
        importGamesPopup.closedAfterImport = false
        importGamesPopup.open()
    }
    function finishFirstRun() {
        window.firstRunStep = -1
        settingsManager.completeUpdatePreferencePrompt(false)
        window.currentPage = "Library"
        libraryScanner.scanAllAsync()
    }
    // The open full-window overlay that controller navigation stays inside.
    // "No new games found." / "1 new game found." / "4 new games found."
    function newGamesMessage(count) {
        return count === 0 ? "No new games found."
            : count === 1 ? "1 new game found." : count + " new games found."
    }
    function activeModalRoot() {
        if (updateDialog.visible)
            return updateDialog.contentItem
        if (newLibraryFolderDialog.visible)
            return newLibraryFolderDialog.contentItem
        if (libraryFolderDialog.visible)
            return libraryFolderDialog.contentItem
        if (uninstallDialog.visible)
            return uninstallDialog.contentItem
        if (newGamesOverlay.visible)
            return newGamesOverlay.contentItem
        if (launcherSwitchDialog.visible)
            return launcherSwitchDialog.contentItem
        if (systemPicker.visible)
            return systemPicker.contentItem
        if (viewPicker.visible)
            return viewPicker.contentItem
        if (importGamesPopup.visible)
            return importGamesPopup.contentItem
        if (firstRunSetup.visible)
            return firstRunSetup.navigationRoot
        return null
    }
    // After a restart from Settings (for example to apply a new interface
    // scale), reopen Settings at the section the user was on.
    Component.onCompleted: {
        if (!platformManager.libraryConfigured) {
            // New installs keep the Gradient, the same background as
            // first-time setup (2026-12-18; CRT glow was the default from
            // 2026-11-27).
            window.firstRunStep = 0
        }
        if (startupSettingsSection.length > 0
                && window.settingsSections.indexOf(startupSettingsSection) >= 0) {
            window.currentPage = "Settings"
            settingsPage.section = startupSettingsSection
            Qt.callLater(function() {
                window.settingsNavigationButtonForSection(startupSettingsSection).forceActiveFocus()
            })
        }
    }
    // Theme shown in the Appearance preview pane (follows the focused tile).
    property string previewThemeId: settingsManager.themeName
    readonly property var settingsSections: ["Appearance", "Display", "Background", "Library", "Metadata", "Controller", "Application"]
    // Settings pages stop growing past this width; the rest of a wide screen
    // goes to the preview pane.
    readonly property real settingsContentMaxWidth: 880
    readonly property bool interfaceScaleRestartPending: !interfaceScaleInfo.external
        && window.interfaceScalePercentFor(settingsManager.interfaceScale) !== interfaceScaleInfo.applied

    function rendererLabel(renderer) {
        const names = { "auto": "Automatic", "opengl": "OpenGL", "vulkan": "Vulkan",
                        "direct3d11": "Direct3D 11", "direct3d12": "Direct3D 12" }
        return names[renderer] || renderer
    }
    function graphicsApiName(api) {
        switch (api) {
        case GraphicsInfo.OpenGL: return "OpenGL"
        case GraphicsInfo.Vulkan: return "Vulkan"
        case GraphicsInfo.Direct3D11: return "Direct3D 11"
        case GraphicsInfo.Direct3D12: return "Direct3D 12"
        case GraphicsInfo.Software: return "the software renderer (no GPU)"
        default: return "your GPU"
        }
    }
    function interfaceScalePercentFor(setting) {
        return setting === "auto" ? interfaceScaleInfo.auto : parseInt(setting)
    }
    function interfaceScaleLabel(setting) {
        return setting === "auto" ? "Auto · " + interfaceScaleInfo.auto + "%" : setting + "%"
    }
    function themeTitle(themeId) {
        for (let i = 0; i < theme.presets.length; ++i) {
            if (theme.presets[i].id === themeId)
                return theme.presets[i].title
        }
        return themeId
    }
    function cycleSettingsSection(step) {
        const sections = window.settingsSections
        const index = Math.max(0, sections.indexOf(settingsPage.section))
        settingsPage.section = sections[(index + step + sections.length) % sections.length]
        uiSounds.play("cycle")
        Qt.callLater(function() {
            window.settingsNavigationButtonForSection(settingsPage.section).forceActiveFocus()
        })
    }
    // One-line summary under each category in the Settings rail.
    function settingsSectionSummary(section) {
        switch (section) {
        case "Appearance":
            return (settingsManager.themeMode === "light" ? "Light · " : "")
                + window.themeTitle(settingsManager.themeName) + " · "
                + settingsManager.fontSize.charAt(0).toUpperCase() + settingsManager.fontSize.slice(1) + " text"
        case "Display": {
            const mode = settingsManager.displayMode
            return mode.charAt(0).toUpperCase() + mode.slice(1) + " · "
                + (interfaceScaleInfo.external ? "Scale from environment"
                    : window.interfaceScaleLabel(settingsManager.interfaceScale))
        }
        case "Background": {
            const type = settingsManager.libraryBackgroundType
            if (type === "animated")
                return window.movingScene(libraryVisualSettings.movingScene).label + " · " + window.wavePreset(libraryVisualSettings.waveColor).label
            if (type === "custom")
                return settingsManager.customLibraryBackground.length > 0 ? "Image" : "Image · none chosen"
            return "Still · " + window.stillPattern(libraryVisualSettings.stillPattern).label
        }
        case "Library": {
            if (!platformManager.libraryConfigured)
                return "No library folder"
            const parts = platformManager.libraryDirectory.split("/")
            return parts[parts.length - 1] || platformManager.libraryDirectory
        }
        case "Metadata": {
            const providers = []
            if (settingsManager.theGamesDbEnabled) providers.push("TheGamesDB")
            if (settingsManager.launchBoxEnabled) providers.push("LaunchBox")
            return providers.length > 0 ? providers.join(" + ") : "No providers enabled"
        }
        case "Controller":
            return controllerManager.connected ? controllerManager.controllerName : "No controller connected"
        case "Application":
            return "Version " + Qt.application.version
                + (appUpdater.state === "ready" ? " · Restart to update"
                   : appUpdater.updateAvailable ? " · Update available"
                   : appUpdater.state === "upToDate" ? " · Up to date" : "")
        }
        return ""
    }
    // The Still background's choices: the theme gradient and two retro
    // patterns (approved 2026-11-27, design option B). Pixel starfield was
    // taken out the same day: a twinkling version will be an animated
    // background instead. Dithered sunset was taken out on 2026-12-31, as
    // backgrounds now follow the accent; a saved "sunset" shows the gradient.
    readonly property var stillPatterns: [
        { label: "Gradient", value: "gradient" },
        { label: "CRT glow", value: "crt" },
        { label: "Circuit board", value: "circuit" },
        // A checkered floor to a glowing horizon replaced the overworld map
        // (user, 2027-01-02; board Still-Checkerboard, option B); a saved
        // "map" shows it. Then two scenes from game screens, original art,
        // following the accent (user, 2027-01-01; board Still-Game-Screens).
        { label: "Checkered floor", value: "checker" },
        { label: "Attract mode", value: "attract" },
        { label: "High scores", value: "scores" }
    ]
    // The Moving background's scenes (approved 2026-11-27): at most four,
    // like Still. All take the Color, Motion and Quality settings.
    readonly property var movingScenes: [
        { label: "Waves", value: "waves",
          colorHint: "The color of the ribbons.", motionHint: "Calm drifts slowly; Lively moves faster." },
        { label: "Floating lights", value: "lights",
          colorHint: "The color of the lights and the glow beneath them.", motionHint: "How quickly the lights rise and shimmer." },
        // Falling petals and Sand dunes replaced Twinkling stars and Color
        // flow (user, 2026-12-31; Rising embers was tried and was too close to
        // Floating lights); a saved "stars", "flow" or "embers" shows Waves.
        { label: "Falling petals", value: "petals",
          colorHint: "The color of the petals.", motionHint: "How quickly the petals fall and tumble." },
        { label: "Sand dunes", value: "dunes",
          colorHint: "The color of the sand; nearer dunes are fuller.",
          motionHint: "How quickly the dunes drift and the sand blows." }
    ]
    function movingScene(value) {
        for (let i = 0; i < movingScenes.length; ++i) {
            if (movingScenes[i].value === value)
                return movingScenes[i]
        }
        return movingScenes[0]
    }
    readonly property var movingSceneValue: movingScene(libraryVisualSettings.movingScene).value
    function stillPattern(value) {
        if (value === "map")
            value = "checker"
        for (let i = 0; i < stillPatterns.length; ++i) {
            if (stillPatterns[i].value === value)
                return stillPatterns[i]
        }
        return stillPatterns[0]
    }
    readonly property var waveColorPresets: [
        // Match accent comes first and is the default (user, 2026-12-30).
        { label: "Match accent", value: "theme", color: theme.accent },
        { label: "Ocean", value: "ocean", color: "#3d8bff" },
        { label: "Violet", value: "violet", color: "#8a6bff" },
        { label: "Aurora", value: "aurora", color: "#2fd4a8" },
        { label: "Sunset", value: "sunset", color: "#ff7a59" },
        { label: "Rose", value: "rose", color: "#ff5c9a" },
        { label: "Ice", value: "ice", color: "#bcd7ff" },
        { label: "Custom", value: "custom", color: Qt.hsva(libraryVisualSettings.waveCustomHue / 360, 0.72, 1.0, 1.0) }
    ]
    readonly property var waveHueOptions: [
        { label: "Red", value: 0 }, { label: "Orange", value: 25 }, { label: "Amber", value: 42 },
        { label: "Yellow", value: 55 }, { label: "Lime", value: 85 }, { label: "Green", value: 130 },
        { label: "Teal", value: 165 }, { label: "Cyan", value: 185 }, { label: "Sky", value: 200 },
        { label: "Blue", value: 220 }, { label: "Indigo", value: 245 }, { label: "Purple", value: 270 },
        { label: "Magenta", value: 300 }, { label: "Pink", value: 330 }
    ]
    function wavePreset(value) {
        for (let i = 0; i < waveColorPresets.length; ++i) {
            if (waveColorPresets[i].value === value)
                return waveColorPresets[i]
        }
        return waveColorPresets[0]
    }
    readonly property color waveColorValue: wavePreset(libraryVisualSettings.waveColor).color
    readonly property real waveSpeed: libraryVisualSettings.waveMotion === "calm" ? 0.6
        : libraryVisualSettings.waveMotion === "lively" ? 1.7 : 1.0
    // Auto: Low when the CPU draws OpenGL (common in VMs), otherwise full
    // quality up to 2560 × 1440 physical pixels and Balanced above.
    readonly property string waveQualityResolved: libraryVisualSettings.waveQuality !== "auto"
        ? libraryVisualSettings.waveQuality
        : softwareGraphics ? "low"
        : (Screen.width * Screen.height * Screen.devicePixelRatio * Screen.devicePixelRatio > 3686400
            ? "balanced" : "high")
    readonly property real waveRenderScale: waveQualityResolved === "low" ? 0.5
        : waveQualityResolved === "balanced" ? 0.75 : 1.0
    readonly property int waveFps: waveQualityResolved === "low" ? 30 : 60
    // ---- Controller symbols -------------------------------------------------
    // The connected controller's layout decides every button symbol shown in
    // the app: hint bar, Settings mappings and the button test. Tokens are
    // positional (SDL): "a" is the bottom face button on every layout.
    readonly property string controllerLayout: controllerManager.connected
        && ["xbox", "playstation", "nintendo"].indexOf(controllerManager.controllerType) >= 0
        ? controllerManager.controllerType : "generic"
    // The connected controller's picture and badge: its layout, or a finer
    // kind within it (a Joy-Con pair draws as two halves).
    readonly property string controllerDrawing: controllerManager.connected
        && controllerManager.controllerModel === "joycon-pair" ? "joycon-pair" : controllerLayout
    function inputGlyph(token) {
        const layout = window.controllerLayout
        const face = {
            xbox: { a: "A", b: "B", x: "X", y: "Y" },
            playstation: { a: "✕", b: "○", x: "□", y: "△" },
            nintendo: { a: "B", b: "A", x: "Y", y: "X" },
            generic: { a: "A", b: "B", x: "X", y: "Y" }
        }[layout]
        if (face[token])
            return face[token]
        const named = {
            xbox: { leftshoulder: "LB", rightshoulder: "RB", lefttrigger: "LT", righttrigger: "RT",
                    back: "View", start: "Menu", guide: "Guide" },
            playstation: { leftshoulder: "L1", rightshoulder: "R1", lefttrigger: "L2", righttrigger: "R2",
                           back: "Create", start: "Options", guide: "Home" },
            nintendo: { leftshoulder: "L", rightshoulder: "R", lefttrigger: "ZL", righttrigger: "ZR",
                        back: "−", start: "+", guide: "Home" },
            generic: { leftshoulder: "LB", rightshoulder: "RB", lefttrigger: "LT", righttrigger: "RT",
                       back: "Select", start: "Start", guide: "Guide" }
        }[layout]
        if (named[token])
            return named[token]
        const stickClick = layout === "playstation" ? ["L3", "R3"] : ["Left stick click", "Right stick click"]
        const arrows = { up: "↑", down: "↓", left: "←", right: "→" }
        if (token === "leftstick-click" || token === "leftstick") return stickClick[0]
        if (token === "rightstick-click" || token === "rightstick") return stickClick[1]
        const parts = token.split("-")
        if (parts.length === 2 && arrows[parts[1]]) {
            const source = parts[0] === "dpad" ? "D-pad" : parts[0] === "leftstick" ? "Left stick" : "Right stick"
            return source + " " + arrows[parts[1]]
        }
        return token
    }
    // Face buttons use each layout's customary colors; everything else is neutral.
    // An input's symbol as rich text, colored like the controller's own
    // face buttons, for sentences such as "Let go of ✕ first".
    // What a screen reader hears in the Library: the selected game and its
    // system, updated as the selection moves.
    readonly property string focusedGameAnnouncement: {
        const games = window.libraryGames || []
        const game = games[gameGrid.currentIndex]
        if (!game)
            return "Library, no games"
        return (game.metadataTitle || game.title) + ", " + window.platformDisplayName(game.platform)
    }

    function inputGlyphMarkup(token) {
        const glyph = window.inputGlyph(token).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
        return window.isFaceButton(token)
            ? "<font color=\"" + window.inputGlyphColor(token) + "\"><b>" + glyph + "</b></font>"
            : "<b>" + glyph + "</b>"
    }

    // Button mapping actions, in the order Settings › Controller lists them.
    readonly property var mappingActions: [
        { key: "navigateUp", label: "Navigate up" },
        { key: "navigateDown", label: "Navigate down" },
        { key: "navigateLeft", label: "Navigate left" },
        { key: "navigateRight", label: "Navigate right" },
        { key: "select", label: "Select / confirm" },
        { key: "back", label: "Back" },
        { key: "menu", label: "Open menu" },
        { key: "previousSection", label: "Previous section" },
        { key: "nextSection", label: "Next section" },
        { key: "details", label: "Game details" },
        { key: "search", label: "Search" },
        { key: "keyboardDone", label: "Done (on-screen keyboard)" },
        { key: "toolbar", label: "Show the toolbar" }
    ]
    // The note under a row after a capture: { action, input, kind } where
    // kind is "added" or "timeout"; cleared after a few seconds.
    property var mappingFlash: ({ action: "", input: "", kind: "" })
    property real mappingCaptureRemainingMs: 0
    property real mappingCaptureStartedAt: 0
    property string mappingLastCaptureAction: ""

    // The label of another action that already uses this input, or "".
    function mappingConflict(action, input) {
        if (!input)
            return ""
        const revision = controllerManager.profileRevision
        const profile = settingsManager.controllerProfile(controllerManager.controllerGuid)
        for (const entry of window.mappingActions) {
            if (entry.key !== action && (profile[entry.key] || []).indexOf(input) >= 0)
                return entry.label
        }
        return ""
    }
    function showMappingFlash(action, input, kind) {
        window.mappingFlash = { action: action, input: input, kind: kind }
        mappingFlashTimer.restart()
    }
    function focusMappingRow(action) {
        for (let i = 0; i < window.mappingActions.length; ++i) {
            if (window.mappingActions[i].key === action) {
                const row = mappingRows.itemAt(i)
                if (row && row.focusAdd)
                    Qt.callLater(row.focusAdd)
                return
            }
        }
    }
    Timer {
        id: mappingFlashTimer
        interval: 4500
        onTriggered: window.mappingFlash = { action: "", input: "", kind: "" }
    }
    Timer {
        id: mappingCountdownTimer
        interval: 100
        repeat: true
        running: controllerManager.mappingCaptureActive
        onTriggered: window.mappingCaptureRemainingMs = Math.max(0,
            controllerManager.mappingCaptureTimeoutMs - (Date.now() - window.mappingCaptureStartedAt))
    }
    Connections {
        target: controllerManager
        function onMappingCaptureStateChanged() {
            if (controllerManager.mappingCaptureActive
                    && window.mappingLastCaptureAction !== controllerManager.mappingCaptureAction) {
                // A capture just started.
                window.mappingLastCaptureAction = controllerManager.mappingCaptureAction
                window.mappingCaptureStartedAt = Date.now()
                window.mappingCaptureRemainingMs = controllerManager.mappingCaptureTimeoutMs
                window.mappingFlash = { action: "", input: "", kind: "" }
            } else if (!controllerManager.mappingCaptureActive && window.mappingLastCaptureAction.length > 0) {
                // It ended (saved, cancelled or timed out): focus goes back to its row.
                const action = window.mappingLastCaptureAction
                window.mappingLastCaptureAction = ""
                if (currentPage === "Settings")
                    window.focusMappingRow(action)
            }
        }
        function onMappingCaptured(action, input) {
            window.showMappingFlash(action, input, "added")
        }
        function onMappingCaptureTimedOut(action) {
            window.showMappingFlash(action, "", "timeout")
        }
    }

    function inputGlyphColor(token) {
        const colors = {
            xbox: { a: "#48C78E", b: "#E58B78", x: "#55A9F4", y: "#E8C27F" },
            playstation: { a: "#55A9F4", b: "#F06B8B", x: "#E28BD1", y: "#48C78E" },
            nintendo: { a: "#E58B78", b: "#48A8E8", x: "#48C78E", y: "#E8C27F" },
            generic: { a: "#48C78E", b: "#E58B78", x: "#55A9F4", y: "#E8C27F" }
        }[window.controllerLayout]
        const color = colors[token] || "#A9B7CA"
        // The button colours are made for dark hint bars; Light deepens them
        // so they keep their contrast on white.
        return theme.light ? Qt.darker(color, 1.7) : color
    }
    function isFaceButton(token) { return ["a", "b", "x", "y"].indexOf(token) >= 0 }
    // The first input bound to an action in the connected controller's profile.
    function actionInput(action, fallback) {
        const revision = controllerManager.profileRevision
        if (!controllerManager.connected)
            return fallback
        const profile = settingsManager.controllerProfile(controllerManager.controllerGuid)
        const bindings = profile[action] || []
        return bindings.length > 0 ? bindings[0] : fallback
    }
    function layoutDescription() {
        switch (window.controllerLayout) {
        case "playstation": return "Face buttons ✕ ○ □ △ · shoulder buttons L1 / R1"
        case "nintendo": return "Face buttons B A Y X · shoulder buttons L / R"
        case "xbox": return "Face buttons A B X Y · shoulder buttons LB / RB"
        }
        return "Face buttons A B X Y · shoulder buttons LB / RB"
    }

    // A ValueCycler (or anything with stepValue) at or above the focused item.
    function focusedValueStepper(item) {
        let current = item
        while (current) {
            if (typeof current.stepValue === "function")
                return current
            current = current.parent
        }
        return null
    }
    // "Installed" was once a system filter of its own; it's Installed only now.
    property string selectedPlatform: (libraryFilterSettings.platform === "Installed"
        ? "All Platforms" : libraryFilterSettings.platform) || "All Platforms"
    property string librarySort: libraryFilterSettings.platform === "Installed" || libraryFilterSettings.installedOnly
        ? "installed"
        : ["az", "za", "newest", "oldest", "installed"].indexOf(libraryFilterSettings.sort) >= 0
        ? libraryFilterSettings.sort : "az"
    readonly property bool libraryInstalledOnly: librarySort === "installed"
    function setLibrarySort(order) {
        if (window.librarySort === order)
            return
        uiSounds.play("switch")
        window.librarySort = order
        libraryFilterSettings.sort = order
        libraryFilterSettings.installedOnly = false
        if (libraryFilterSettings.platform === "Installed")
            libraryFilterSettings.platform = window.selectedPlatform
        window.resetLibraryPosition()
    }
    property string librarySearchText: ""
    property var selectedGame: null
    property int libraryRevision: 0
    // Library changes (artwork saved, a game matched, a scan finished) come
    // in bursts; each rebuild re-reads every game and remakes every card, so
    // a burst becomes one rebuild a moment later.
    function requestLibraryRefresh() {
        // Behind the new-games overlay, everything waits for one rebuild at
        // the end (each one remakes every card, which made the Library stall).
        if (window.libraryRefreshHeld) {
            window.libraryRefreshPending = true
            return
        }
        libraryRefreshTimer.restart()
    }
    // Held from the start until the intro screen has built the Library, so a
    // startup scan finishing early doesn't rebuild it while the logo plays
    // (that made the logo stutter, user 2027-01-01).
    property bool libraryRefreshHeld: true
    property bool libraryRefreshPending: false
    function releaseLibraryRefresh() {
        if (!window.libraryRefreshHeld)
            return
        window.libraryRefreshHeld = false
        if (window.libraryRefreshPending) {
            window.libraryRefreshPending = false
            libraryRefreshTimer.stop()
            window.reloadLibrary()
        }
    }

    // ---- New games found in the games folder --------------------------------
    // "" while nothing is being imported; "adding" while the scan adds them;
    // "info" while their covers and game info are looked up.
    property string newGamesImportPhase: ""
    // A No this session: don't ask again until more games turn up.
    property int declinedNewGameTotal: 0
    function onNewGamesDetected(counts, total) {
        if (window.newGamesImportPhase !== "" || newGamesOverlay.visible || firstRunSetup.visible)
            return
        // Games copied by Add games are added when it finishes, without asking.
        if (gameImporter.importing || importGamesPopup.visible)
            return
        const policy = settingsManager.newGamesPolicy
        // How many per system, for the question and the import's first step.
        const systems = []
        for (const platform of platformManager.platforms()) {
            if (counts[platform])
                systems.push({ name: window.platformDisplayName(platform), count: counts[platform] })
        }
        newGamesOverlay.systems = systems
        if (policy === "manual") {
            window.scanMessage = (total === 1 ? "1 new game found" : total + " new games found")
                + ". Press Scan now in Settings \u203A Library to add them."
            return
        }
        if (policy === "auto") {
            window.startNewGamesImport("wait", total)
            return
        }
        if (total <= window.declinedNewGameTotal)
            return
        newGamesOverlay.total = total
        newGamesOverlay.rememberChoice = false
        newGamesOverlay.mode = "ask"
        newGamesOverlay.open()
    }
    function startNewGamesImport(mode, total) {
        newGamesOverlay.mode = mode
        newGamesOverlay.total = total
        newGamesOverlay.phase = "adding"
        newGamesOverlay.progress = ""
        newGamesOverlay.scanFraction = 0
        window.newGamesImportPhase = "adding"
        window.libraryRefreshHeld = true
        if (!newGamesOverlay.visible)
            newGamesOverlay.open()
        if (!libraryScanner.scanAllAsync())
            newGamesRetryTimer.start()
    }
    // A scan was already running (Scan now, say): import once it's done.
    Timer {
        id: newGamesRetryTimer
        interval: 500
        repeat: true
        onTriggered: {
            if (window.newGamesImportPhase !== "adding") {
                stop()
                return
            }
            if (libraryScanner.scanAllAsync())
                stop()
        }
    }
    // Done: "N new games added" for a moment, then the overlay closes by
    // itself; the Library refreshes behind it now.
    function finishNewGamesImport() {
        window.newGamesImportPhase = ""
        newGamesRetryTimer.stop()
        if (newGamesOverlay.visible && newGamesOverlay.importing) {
            newGamesOverlay.phase = "done"
            newGamesDoneTimer.restart()
        } else if (newGamesOverlay.visible) {
            newGamesOverlay.close()
        }
        window.releaseLibraryRefresh()
    }
    Timer {
        id: newGamesDoneTimer
        interval: 1500
        onTriggered: {
            if (newGamesOverlay.visible && newGamesOverlay.phase === "done")
                newGamesOverlay.close()
        }
    }
    // Info lookups can end without a "finished" (no source set up), so the
    // matcher going idle ends the overlay too.
    function checkNewGamesInfoDone() {
        if (window.newGamesImportPhase === "info" && !metadataMatcher.busy)
            window.finishNewGamesImport()
    }
    Timer {
        id: libraryRefreshTimer
        interval: 400
        onTriggered: window.reloadLibrary()
    }
    // Which catalog projects support a game, kept per title and system: the
    // catalog doesn't change while RecompStation runs, and every card asks.
    property var gameProjectsCache: ({})
    function gameProjects(title, platform) {
        const key = (platform || "") + "\n" + (title || "")
        let projects = window.gameProjectsCache[key]
        if (projects === undefined) {
            projects = projectCatalog.projectsForGame(title, platform)
            window.gameProjectsCache[key] = projects
        }
        return projects
    }
    // Triggers the card reveal on first library load, Grid View entry, and Library re-entry.
    property int gridRevealToken: 0
    property bool initialGridRevealPending: true

    Connections {
        target: settingsManager
        function onLibraryViewChanged() {
            if (settingsManager.libraryView === "grid") {
                window.gridRevealToken += 1
                window.initialGridRevealPending = false
            }
        }
    }
    property int launcherRevision: 0
    property string pendingUninstallProjectId: ""
    property int launchBoxProgressPercent: 0
    property string theGamesDbKeyMessage: ""
    property bool resetSettingsArmed: false

    function formatBytes(bytes) {
        if (!bytes || bytes <= 0)
            return "0 MB"
        if (bytes >= 1024 * 1024 * 1024)
            return (bytes / (1024 * 1024 * 1024)).toFixed(1) + " GB"
        if (bytes < 1024 * 1024)
            return Math.max(1, Math.round(bytes / 1024)) + " KB"
        return Math.round(bytes / (1024 * 1024)) + " MB"
    }
    function formatShortDate(isoText) {
        const date = new Date(isoText)
        return isNaN(date.getTime()) ? isoText : date.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }
    property string launchBoxStatusMessage: launchBoxCatalogManager.catalogAvailable ? "LaunchBox catalog is ready." : ""
    property bool universalRefreshPending: false
    // LaunchBox catalog update: "", "downloading", "extracting", "indexing",
    // "ready", "failed" or "cancelled" (see LaunchBoxProgress.qml).
    property string launchBoxStage: ""
    property real launchBoxReceivedBytes: 0
    property real launchBoxTotalBytes: 0
    Connections {
        target: launchBoxCatalogManager
        function onDownloadProgress(received, total) {
            window.launchBoxStage = "downloading"
            window.launchBoxReceivedBytes = received
            window.launchBoxTotalBytes = total > 0 ? total : 0
        }
        function onUpdateProgress(stage, percent) {
            launchBoxStatusMessage = stage
            launchBoxProgressPercent = percent
            if (stage.indexOf("Downloading") === 0) {
                if (window.launchBoxStage !== "downloading") {
                    window.launchBoxStage = "downloading"
                    window.launchBoxReceivedBytes = 0
                    window.launchBoxTotalBytes = 0
                }
            } else if (stage.indexOf("Extracting") === 0) {
                window.launchBoxStage = "extracting"
            } else if (stage.indexOf("ready") >= 0) {
                window.launchBoxStage = "ready"
            } else {
                window.launchBoxStage = "indexing"
            }
        }
        function onUpdateCompleted(platforms, files, games) {
            launchBoxProgressPercent = 100
            window.launchBoxStage = "ready"
            launchBoxStatusMessage = "Catalog updated. Games without a match are being checked against it now."
        }
        function onUpdateFailed(message) {
            window.launchBoxStage = "failed"
            launchBoxStatusMessage = "Update failed: " + message
        }
        function onUpdateCancelled() {
            window.launchBoxStage = "cancelled"
            launchBoxStatusMessage = "Update cancelled. The previous catalog is still in use."
        }
    }
    property string artworkMessage: ""
    property string scanMessage: "Your library updates automatically when supported game files are added."
    property var pendingReleaseRequests: ({})
    // Launchers and build tools waiting for their release check, to download
    // as soon as the newest release is known.
    property var pendingInstallsAfterCheck: ({})
    property var releaseStates: ({})
    property var pendingDownloadRequests: ({})
    property var pendingInstallRequests: ({})
    property var downloadStates: ({})
    property var launchErrors: ({})
    property var runningLaunchers: ({})

    Theme {
        id: theme
    }

    Binding {
        target: controllerManager
        property: "navigationAccelerationEnabled"
        // Keep held left-stick and D-pad navigation consistent across all
        // Library layouts (Shelves came later and had been left out, user
        // 2026-12-07). Other pages retain the default repeat cadence.
        value: currentPage === "Library"
            && ["list", "grid", "carousel", "shelves"].indexOf(settingsManager.libraryView) >= 0
    }


    // Smoothly scroll the active Library viewport with the right stick.
    // The selected game index is deliberately left untouched.
    Timer {
        id: libraryRightStickScrollTimer
        interval: 16
        repeat: true
        property real inputAmount: 0
        property real velocity: 0
        onTriggered: {
            if (window.currentPage !== "Library" || window.systemMenuVisible
                    || gameDetailsPopup.visible
                    || (settingsManager.libraryView !== "grid"
                        && settingsManager.libraryView !== "list"
                        && settingsManager.libraryView !== "shelves")) {
                stop()
                inputAmount = 0
                velocity = 0
                return
            }

            const view = settingsManager.libraryView === "list" ? gameList
                : settingsManager.libraryView === "shelves" ? shelvesFlick
                : window.sectionedLibraryGrid ? sectionedGrid : gameGrid
            const maxY = Math.max(0, view.contentHeight - view.height)
            const targetVelocity = inputAmount * 9.0
            if (Math.abs(inputAmount) > 0.02)
                velocity += (targetVelocity - velocity) * 0.32
            else
                velocity *= 0.88

            if (Math.abs(velocity) < 0.12 && Math.abs(inputAmount) <= 0.02) {
                velocity = 0
                stop()
                return
            }

            view.contentY = Math.max(0, Math.min(maxY, view.contentY + velocity))
            if ((view.contentY <= 0 && velocity < 0)
                    || (view.contentY >= maxY && velocity > 0)) {
                velocity = 0
                if (Math.abs(inputAmount) <= 0.02)
                    stop()
            }
        }
    }

    Connections {
        target: controllerManager

        function onConnectedChanged() {
            if (controllerManager.connected) {
                window.activeInputDevice = "controller"
                console.debug("[Input] Controller available:", controllerManager.controllerName)
            } else {
                window.activeInputDevice = "keyboard"
                console.debug("[Input] No controller connected; using keyboard hints")
            }
        }
        function onNavigationRequested(direction) {
            window.lastInputAt = Date.now()
            window.activeInputDevice = "controller"
            if (onScreenKeyboard.shown) {
                onScreenKeyboard.navigate(direction)
                return
            }
            window.controllerNavigate(direction)
        }
        function onSelectRequested() {
            if (onScreenKeyboard.shown) {
                window.activeInputDevice = "controller"
                onScreenKeyboard.press()
                return
            }
            window.controllerSelect()
        }
        function onBackRequested() {
            // B closes the on-screen keyboard and keeps the search.
            if (onScreenKeyboard.shown) {
                window.activeInputDevice = "controller"
                window.closeOnScreenKeyboard(true)
                return
            }
            window.controllerBack()
        }
        // View / Select: the toolbar drops in or slides away.
        function onToolbarRequested() {
            window.activeInputDevice = "controller"
            if (onScreenKeyboard.shown)
                return
            window.toggleToolbar()
        }
        // R2 / RT: Done on the on-screen keyboard; nothing elsewhere.
        function onKeyboardDoneRequested() {
            if (!onScreenKeyboard.shown)
                return
            window.activeInputDevice = "controller"
            window.closeOnScreenKeyboard(true)
        }
        // Y: Search on the Library; a space on the on-screen keyboard.
        function onSearchRequested() {
            window.activeInputDevice = "controller"
            if (onScreenKeyboard.shown) {
                onScreenKeyboard.insert(" ")
                return
            }
            window.openOnScreenKeyboard()
        }
        function onMenuRequested() {
            window.activeInputDevice = "controller"
            // Menu is Done on the on-screen keyboard.
            if (onScreenKeyboard.shown) {
                window.closeOnScreenKeyboard(true)
                return
            }
            // A question or another window on screen is finished first.
            if (!window.systemMenuVisible && !window.systemMenuCanOpen)
                return
            if (window.systemMenuVisible) {
                window.closeSystemMenu()
                window.quitConfirmationVisible = false
            } else {
                window.openSystemMenu()
            }
        }
        // LB / RB: switch games inside Game Details, cycle platform filters on
        // the Library page, and switch sections in Settings.
        function onPreviousSectionRequested() {
            window.activeInputDevice = "controller"
            if (onScreenKeyboard.shown) {
                onScreenKeyboard.moveCursor(-1)
                return
            }
            if (window.systemMenuVisible || uninstallDialog.visible || launcherSwitchDialog.visible)
                return
            // LB / RB page the screenshot viewer, not the game behind it.
            if (screenshotViewer.visible) {
                screenshotViewer.step(-1)
                return
            }
            if (gameDetailsPopup.visible)
                gameDetailsPopup.switchToAdjacentGame(-1)
            else if (currentPage === "Library" && !window.systemMenuVisible)
                window.cycleLibraryPlatform(-1)
            else if (currentPage === "Settings" && !window.systemMenuVisible
                     && !controllerManager.mappingCaptureActive)
                window.cycleSettingsSection(-1)
        }
        function onNextSectionRequested() {
            window.activeInputDevice = "controller"
            if (onScreenKeyboard.shown) {
                onScreenKeyboard.moveCursor(1)
                return
            }
            if (window.systemMenuVisible || uninstallDialog.visible || launcherSwitchDialog.visible)
                return
            // LB / RB page the screenshot viewer, not the game behind it.
            if (screenshotViewer.visible) {
                screenshotViewer.step(1)
                return
            }
            if (gameDetailsPopup.visible)
                gameDetailsPopup.switchToAdjacentGame(1)
            else if (currentPage === "Library" && !window.systemMenuVisible)
                window.cycleLibraryPlatform(1)
            else if (currentPage === "Settings" && !window.systemMenuVisible
                     && !controllerManager.mappingCaptureActive)
                window.cycleSettingsSection(1)
        }
        function onDetailsRequested() {
            window.activeInputDevice = "controller"
            // X deletes on the on-screen keyboard.
            if (onScreenKeyboard.shown) {
                onScreenKeyboard.deleteBack()
                return
            }
            if (screenshotViewer.visible)
                return
            // Details (X) in the folder browser: use the folder being shown.
            if (libraryFolderDialog.visible && !newLibraryFolderDialog.visible) {
                libraryFolderDialog.useCurrentFolder()
                return
            }
            if (currentPage === "Library" && !gameDetailsPopup.visible
                    && !window.systemMenuVisible)
                window.openSelectedGameDetails()
        }
        function onRightStickScrollRequested(amount) {
            if (!controllerManager.navigationActive) {
                libraryRightStickScrollTimer.inputAmount = 0
                return
            }

            if (window.currentPage === "Library" && !window.systemMenuVisible
                    && !gameDetailsPopup.visible
                    && (settingsManager.libraryView === "grid"
                        || settingsManager.libraryView === "list"
                        || settingsManager.libraryView === "shelves")) {
                window.activeInputDevice = "controller"
                libraryRightStickScrollTimer.inputAmount = amount
                if (Math.abs(amount) > 0.02)
                    libraryRightStickScrollTimer.start()
                return
            }

            if (window.currentPage !== "Settings"
                    || window.systemMenuVisible || gameDetailsPopup.visible)
                return

            const scrollView = settingsPage.section === "Appearance" ? appearanceContent
                : settingsPage.section === "Display" ? displayContent
                : settingsPage.section === "Background" ? backgroundContent
                : settingsPage.section === "Library" ? libraryContent
                : settingsPage.section === "Application" ? applicationContent
                : settingsPage.section === "Metadata" ? metadataContent
                : settingsPage.section === "Controller" ? controllerContent : null

            if (!scrollView || !scrollView.visible || !scrollView.contentItem)
                return

            const flickable = scrollView.contentItem
            const maxY = Math.max(0, flickable.contentHeight - flickable.height)
            if (maxY <= 0)
                return

            window.activeInputDevice = "controller"
            // Keep the existing Settings scrolling behavior unchanged.
            flickable.contentY = Math.max(0, Math.min(maxY,
                flickable.contentY + amount * 14))
        }
    }

    // Window-scoped shortcuts keep library navigation working even when
    // the pointer is over a card or no QML item currently owns keyboard focus.
    // Application-scoped shortcuts are intentional here: the library is
    // composed of nested visual items and card MouseAreas, none of which
    // should be required to own keyboard focus for navigation to work.
    Shortcut {
        sequence: "Left"
        context: Qt.ApplicationShortcut
        // List view too: its rows ignore left/right, but the top bar, the
        // system picker and the preview screenshots need them (regression
        // pass 0.2.1).
        enabled: window.keyboardDirectionalNavigationAllowed()
            && (systemMenuVisible || currentPage === "Settings" || gameDetailsPopup.visible
                || currentPage === "Library")
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.controllerNavigate("left")
        }
    }
    Shortcut {
        sequence: "Right"
        context: Qt.ApplicationShortcut
        // List view too: its rows ignore left/right, but the top bar, the
        // system picker and the preview screenshots need them (regression
        // pass 0.2.1).
        enabled: window.keyboardDirectionalNavigationAllowed()
            && (systemMenuVisible || currentPage === "Settings" || gameDetailsPopup.visible
                || currentPage === "Library")
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.controllerNavigate("right")
        }
    }
    Shortcut {
        sequence: "Up"
        context: Qt.ApplicationShortcut
        enabled: window.keyboardDirectionalNavigationAllowed()
            && (systemMenuVisible || currentPage === "Settings"
                || gameDetailsPopup.visible || currentPage === "Library")
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.controllerNavigate("up")
        }
    }
    Shortcut {
        sequence: "Down"
        context: Qt.ApplicationShortcut
        enabled: window.keyboardDirectionalNavigationAllowed()
            && (systemMenuVisible || currentPage === "Settings"
                || gameDetailsPopup.visible || currentPage === "Library")
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.controllerNavigate("down")
        }
    }
    Shortcut {
        sequence: "Return"
        context: Qt.ApplicationShortcut
        enabled: window.visible
            && (currentPage === "Library" || currentPage === "Settings" || systemMenuVisible)
            // The system menu and its quit question too (regression pass 0.2.1).
            && (!gameDetailsPopup.visible || !gameDetailsPopup.moreMenu.visible)
            && !uninstallDialog.visible && !launcherSwitchDialog.visible && !librarySetupDialog.visible
            && window.keyboardDirectionalNavigationAllowed()
        onActivated: window.controllerSelect("keyboard")
    }
    Shortcut {
        sequence: "Enter"
        context: Qt.ApplicationShortcut
        enabled: window.visible
            && (currentPage === "Library" || currentPage === "Settings" || systemMenuVisible)
            // The system menu and its quit question too (regression pass 0.2.1).
            && (!gameDetailsPopup.visible || !gameDetailsPopup.moreMenu.visible)
            && !uninstallDialog.visible && !launcherSwitchDialog.visible && !librarySetupDialog.visible
            && window.keyboardDirectionalNavigationAllowed()
        onActivated: window.controllerSelect("keyboard")
    }

    Connections {
        target: settingsManager
        function onThemeNameChanged() {
            pendingThemeName = settingsManager.themeName
            console.debug("[Settings QML] Applied theme changed:", settingsManager.themeName)
        }
    }

    function navigateToPage(pageName) {
        if (pageName === currentPage || navigationTransitionRunning)
            return

        pendingNavigationPage = pageName
        pageTransitionSnapshot.opacity = 1
        navigationTransitionRunning = true
        pageTransitionSnapshot.scheduleUpdate()
        pageNavigationAnimation.start()
    }

    SequentialAnimation {
        id: pageNavigationAnimation
        PauseAnimation { duration: 40 }
        ScriptAction {
            script: {
                const previousPage = window.currentPage
                window.currentPage = window.pendingNavigationPage
                // Re-entering the Library from Settings is a fresh page
                // entrance, so replay the Grid card reveal after the page
                // switch has made the library visible.
                if (previousPage === "Settings" && window.currentPage === "Library"
                        && settingsManager.libraryView === "grid") {
                    window.gridRevealToken += 1
                }
            }
        }
        NumberAnimation {
            target: pageTransitionSnapshot
            property: "opacity"
            from: 1
            to: 0
            duration: 420
            easing.type: Easing.OutCubic
        }
        ScriptAction {
            script: {
                pageTransitionSnapshot.opacity = 1
                window.navigationTransitionRunning = false
            }
        }
    }

    // All Platforms in Grid view uses the sectioned grid: one section per
    // platform, each with its own row height. Platform filters keep the
    // single GridView. gameGrid.currentIndex stays the shared selection.
    readonly property bool sectionedLibraryGrid:
        settingsManager.libraryView === "grid" && window.showsEverySystem
    // "All systems" and "Installed only" show games of every system, grouped
    // under system headers.
    readonly property bool showsEverySystem: selectedPlatform === "All Platforms"

    // The games the Library shows (system filter and search applied), in
    // order. Every view reads its cards' data from here by index.
    // Every game in the library, read once per Library change; the counts,
    // the shown games and the orphaned launchers all come from it.
    // Read after the first frame (startLibraryLoad), behind the intro screen,
    // so the window shows the intro instead of freezing on empty views.
    property var allLibraryGames: []
    property string allLibraryGamesText: ""
    // Reads the library again. Most requests change nothing anyone sees (a
    // scan that found the same files, a lookup that found no match), and a
    // new list remakes every card, which stutters: the list only changes when
    // the games read back differ. libraryRevision still goes up each time,
    // for what checks files beside the games (a BIOS in the GBA folder).
    function reloadLibrary() {
        const started = Date.now()
        window.libraryRevision++
        const games = databaseManager.games("")
        const text = JSON.stringify(games)
        if (window.allLibraryGamesText === "")
            window.allLibraryGamesText = JSON.stringify(window.allLibraryGames)
        if (text === window.allLibraryGamesText) {
            console.info("[Library] Read again, unchanged, in " + (Date.now() - started) + " ms")
            return
        }
        window.allLibraryGamesText = text
        window.allLibraryGames = games
        // A rebuild remakes every card; its time shows any pause it caused.
        console.info("[Library] Rebuilt with " + games.length + " games in " + (Date.now() - started) + " ms")
    }
    // ---- Startup: the intro screen while the Library loads ----------------
    // (mockup Intro-Screen, option A, user 2027-01-01). One step at a time,
    // each with time to read it: the logo builds itself first (nothing heavy
    // runs meanwhile, so it never stalls half-way), then "Loading your
    // library" while the games are read, then "Loading your N games" while
    // the Library is built from them (the part that keeps the app busy), then
    // "Getting the covers ready" until the covers on screen have loaded. The
    // first try loaded the games straight away, so the logo froze mid-way and
    // the text went by unread (user, 2027-01-01).
    property double startupStartedAt: Date.now()
    property double coversStageStartedAt: 0
    property var pendingStartupGames: null
    property bool startupLoadBegun: false
    // The logo starts right after the window's first frame (it waited
    // 250 ms, which with the first pixel's own 80 ms felt slow to start,
    // user 2027-01-01).
    function beginStartupLoad() {
        if (window.startupLoadBegun)
            return
        window.startupLoadBegun = true
        startupShowTimer.start()
    }
    Timer {
        id: startupShowTimer
        interval: 16
        onTriggered: {
            window.startupStartedAt = Date.now()
            introScreen.started = true
            startupLogoTimer.interval = Math.max(1, introScreen.buildDuration)
            startupLogoTimer.start()
        }
    }
    Connections {
        target: window
        enabled: !window.startupLoadBegun
        function onFrameSwapped() { window.beginStartupLoad() }
    }
    // In case no frame is reported (a hidden or minimized start).
    Timer {
        interval: 1500
        running: !window.startupLoadBegun
        onTriggered: window.beginStartupLoad()
    }
    // 1. The logo has built itself and been seen whole: "Loading your library".
    Timer {
        id: startupLogoTimer
        onTriggered: {
            window.logIntroStep("logo built")
            introScreen.stage = "library"
            introScreen.progress = 0.15
            introScreen.statusShown = true
            startupReadTimer.start()
        }
    }
    // 2. Read the games; "Loading your N games" goes on screen before the
    // Library is built from them.
    Timer {
        id: startupReadTimer
        interval: 1200
        onTriggered: {
            const games = databaseManager.games("")
            window.logIntroStep("games read (" + games.length + ")")
            window.pendingStartupGames = games
            introScreen.gameCount = games.length
            introScreen.stage = "games"
            introScreen.progress = 0.35
            startupApplyTimer.start()
        }
    }
    // 3. Build the Library from them; then "Getting the covers ready".
    Timer {
        id: startupApplyTimer
        interval: 1000
        onTriggered: {
            const games = window.pendingStartupGames || []
            window.pendingStartupGames = null
            // A scan may already have read the library in the meantime.
            if (window.allLibraryGames.length === 0 && games.length > 0) {
                window.allLibraryGamesText = JSON.stringify(games)
                window.allLibraryGames = games
            }
            window.logIntroStep("Library built")
            introScreen.progress = 0.6
            // Anything that asked for a refresh meanwhile reads the library
            // again now (it rebuilds only if the games differ).
            window.releaseLibraryRefresh()
            startupCoversTimer.start()
        }
    }
    // The text changes after the Library is built, so "Loading your N games"
    // stays up through the busy part.
    Timer {
        id: startupCoversTimer
        interval: 50
        onTriggered: {
            introScreen.stage = "covers"
            window.coversStageStartedAt = Date.now()
            startupCoverPoll.start()
        }
    }
    // The startup scan for new games and the update check, held until the
    // intro has faded (main.cpp skips them when a library is set up).
    // The check for new games stutters the Library while it runs (it saves
    // what it found system by system, a frame or two each; user,
    // 2027-01-01), so it waits until you pause: 2.5 s with no input, checked
    // from 3 s after the intro, and at the latest 30 s after it.
    property double lastInputAt: 0
    // Focus moving counts as input (see onActiveFocusItemChanged below).
    // Moving through the games (the shared selection) counts as input too.
    Connections {
        target: gameGrid
        function onCurrentIndexChanged() { window.lastInputAt = Date.now() }
    }
    property double startupTasksDueBy: 0
    Timer {
        id: startupTasksTimer
        interval: 3000
        onTriggered: {
            if (!platformManager.libraryConfigured)
                return
            if (window.startupTasksDueBy === 0)
                window.startupTasksDueBy = Date.now() + 27000
            const idle = Date.now() - window.lastInputAt
            if (idle < 2500 && Date.now() < window.startupTasksDueBy) {
                interval = 2500 - idle + 50
                restart()
                return
            }
            console.info("[Startup] checking for new games and updates, idle for " + idle + " ms")
            if (settingsManager.scanOnStartup)
                libraryScanner.checkForNewGamesAsync()
            appUpdater.checkAtStartup()
        }
    }
    Timer {
        id: introHiddenLog
        interval: 560
        onTriggered: window.logIntroStep("gone, Library ready")
    }
    // Each step's time since the logo started, in the log, to find anything
    // that still holds the intro up.
    function logIntroStep(step) {
        console.info("[Intro] " + step + " at " + (Date.now() - window.startupStartedAt) + " ms")
    }

    // The covers on screen: how many there are and how many have settled.
    function visibleCoverProgress() {
        let total = 0
        let settled = 0
        const stack = [window.contentItem]
        while (stack.length > 0) {
            const item = stack.pop()
            if (!item || !item.visible || item.opacity <= 0)
                continue
            if (item.settled !== undefined && item.frameMode !== undefined) {
                if (String(item.source).length > 0 && item.width > 0 && item.height > 0) {
                    const a = item.mapToItem(null, 0, 0)
                    if (a.x < window.width && a.y < window.height
                            && a.x + item.width > 0 && a.y + item.height > 0) {
                        total++
                        if (item.settled)
                            settled++
                    }
                }
                continue
            }
            const kids = item.children
            for (let i = 0; i < kids.length; ++i)
                stack.push(kids[i])
        }
        return { total: total, settled: settled }
    }
    Timer {
        id: startupCoverPoll
        interval: 120
        repeat: true
        onTriggered: {
            const covers = window.visibleCoverProgress()
            const fraction = covers.total > 0 ? covers.settled / covers.total : 1
            introScreen.progress = 0.6 + 0.4 * fraction
            // At least 0.8 s on "Getting the covers ready", so it can be read;
            // at most 8 s of waiting for covers.
            const waited = Date.now() - window.coversStageStartedAt
            if ((fraction >= 1 && waited >= 800) || waited >= 8000) {
                stop()
                window.logIntroStep("fading into the Library")
                introScreen.finish()
                // The views were made before the games came in, so nothing
                // in them had focus: the Library wouldn't take the d-pad or
                // the keys until something else gave it focus (user,
                // 2027-01-01). It gets focus as the intro fades.
                window.focusPageContent()
                startupTasksTimer.start()
                introHiddenLog.start()
            }
        }
    }

    readonly property var libraryGames: {
        let games = selectedPlatform === "All Platforms"
            ? window.allLibraryGames
            : window.allLibraryGames.filter(game => game.platform === selectedPlatform)
        // Installed only: a game with any of its launchers installed, A-Z.
        if (window.libraryInstalledOnly)
            games = games.filter(game => window.gameHasInstalledLauncher(game))
        const query = window.librarySearchText
        if (LibraryGridLayout.searchKey(query).length > 0)
            // Match the ROM file name and the metadata title shown on Grid
            // cards, ignoring case, accents and punctuation.
            games = games.filter(game => LibraryGridLayout.matchesSearch(query,
                [game.title, game.metadataTitle || ""]))
        return LibraryGridLayout.sortGames(games, window.libraryInstalledOnly ? "az" : window.librarySort)
    }
    // The views' models: { id, platform } per game. Replaced only when the
    // games themselves change (added, removed, reordered, filtered), not when
    // a game's cover or details do, because replacing a model remakes every
    // card, which is what made the Library stutter while covers came in.
    property var libraryOrder: []
    property string libraryOrderKey: ""
    function syncLibraryOrder() {
        const games = window.libraryGames
        const key = games.map(game => game.id + "\t" + game.platform).join("\n")
        if (key === window.libraryOrderKey)
            return
        window.libraryOrderKey = key
        window.libraryOrder = games.map(game => ({ id: game.id, platform: game.platform }))
    }
    onLibraryGamesChanged: syncLibraryOrder()

    // Game Details shows a copy of its game; bring in a new cover, screenshots
    // or details when the Library has them (Find game info, downloads).
    onAllLibraryGamesChanged: {
        const shown = window.selectedGame
        if (!shown)
            return
        const game = window.allLibraryGames.find(entry => Number(entry.id) === Number(shown.id))
        if (!game)
            return
        const fields = ["title", "platform", "path", "artworkPath", "metadataTitle",
                        "metadataOverview", "metadataReleaseDate", "metadataRating"]
        const changed = fields.some(field => (shown[field] || "") !== (game[field] || ""))
            || JSON.stringify(shown.screenshots || []) !== JSON.stringify(game.screenshots || [])
        if (!changed)
            return
        window.selectedGame = {
            id: game.id, title: game.title, platform: game.platform, path: game.path,
            artworkPath: game.artworkPath, screenshots: game.screenshots,
            metadataTitle: game.metadataTitle, metadataOverview: game.metadataOverview,
            metadataReleaseDate: game.metadataReleaseDate, metadataRating: game.metadataRating
        }
    }

    // Game counts per platform for the toolbar pills, from one library query.
    readonly property var libraryPlatformCounts: {
        const counts = { "All Platforms": 0 }
        for (const game of window.allLibraryGames) {
            counts["All Platforms"]++
            counts[game.platform] = (counts[game.platform] || 0) + 1
        }
        return counts
    }

    // Installed launchers whose game is no longer in the library. They have no
    // Game Details page to uninstall them from, so Settings > Application
    // lists them.
    readonly property var orphanedLaunchers: {
        const used = {}
        for (const game of window.allLibraryGames) {
            const projects = window.gameProjects(
                game.metadataTitle ? game.metadataTitle : game.title, game.platform)
            for (const project of projects)
                used[project.id] = true
        }
        // Build tools are in use while a launcher that needs them is installed.
        for (const launcher of window.installedLaunchersList) {
            const toolchain = window.toolchainId(projectCatalog.project(launcher.projectId))
            if (toolchain)
                used[toolchain] = true
        }
        return window.installedLaunchersList.filter(function(launcher) {
            return used[launcher.projectId] !== true
        })
    }

    // Display names for the internal platform identifiers.
    function platformDisplayName(platform) {
        const names = { "GB": "Game Boy", "GBC": "Game Boy Color", "GBA": "Game Boy Advance",
                        "DS": "Nintendo DS", "3DS": "Nintendo 3DS",
                        "SNES": "Super Nintendo", "N64": "Nintendo 64", "GameCube": "GameCube",
                        "Wii": "Wii", "Wii U": "Wii U", "PS1": "PlayStation", "PS2": "PlayStation 2",
                        "Xbox": "Xbox", "Xbox 360": "Xbox 360" }
        return names[platform] || platform
    }

    // Every system a project plays: its own first, then any others its
    // launcher also plays ("GameCube, Wii").
    function projectSystemsText(project) {
        if (!project || !project.platform)
            return ""
        return [project.platform].concat(project.alsoPlatforms || [])
            .map(platform => window.platformDisplayName(platform)).join(", ")
    }

    // A path as people see it: ~/… on Linux, C:\… on Windows.
    function compactHomePath(path) {
        return platformManager.displayPath(path || "")
    }

    // Short label for the system picker.
    function systemLabel(platform) {
        return platform === "All Platforms" ? "All systems" : platform
    }
    // How many games a picker entry shows.
    // (With Installed only on: how many of them have a launcher installed.)
    function systemFilterCount(platform) {
        if (!window.libraryInstalledOnly)
            return window.libraryPlatformCounts[platform] || 0
        return window.allLibraryGames.filter(game => (platform === "All Platforms" || game.platform === platform)
            && window.gameHasInstalledLauncher(game)).length
    }

    // Systems that have games: Nintendo, then Sony, then Microsoft, each in
    // release order, as the system picker lists them. These are what LB/RB
    // step through.
    readonly property var librarySystems: {
        const order = ["GB", "SNES", "N64", "GBC", "GBA", "GameCube", "DS", "Wii", "3DS", "Wii U",
                       "PS1", "PS2", "Xbox", "Xbox 360"]
        const rank = platform => {
            const index = order.indexOf(platform)
            return index < 0 ? order.length : index
        }
        return platformManager.platforms().filter(function(platform) {
            return (window.libraryPlatformCounts[platform] || 0) > 0
        }).sort((a, b) => rank(a) - rank(b))
    }

    // A filtered system whose last game was removed falls back to All.
    // (Not while the Library is still empty at startup, so a saved filter
    // survives until the games have loaded.)
    onLibrarySystemsChanged: {
        if (window.selectedPlatform !== "All Platforms"
                && window.librarySystems.length > 0
                && window.librarySystems.indexOf(window.selectedPlatform) < 0)
            window.selectLibraryPlatform("All Platforms", "none")
    }

    // Shoulder-button names for the controller in use, as [previous, next].
    function platformCycleButtonLabels() {
        return [window.inputGlyph(window.actionInput("previousSection", "leftshoulder")),
                window.inputGlyph(window.actionInput("nextSection", "rightshoulder"))]
    }

    // Select a Library platform filter and return to the top of the results.
    // sound: "switch" when picked in the system picker, "cycle" (the
    // swoosh alone) when stepping with the shoulder buttons or Q/E, "none"
    // when the app changes it by itself.
    function selectLibraryPlatform(platform, sound) {
        if (window.selectedPlatform === platform)
            return
        if (sound !== "none")
            uiSounds.play(sound || "switch")
        window.selectedPlatform = platform
        libraryFilterSettings.platform = platform
        window.resetLibraryPosition()
    }
    // Back to the first game, at the top of every view.
    function resetLibraryPosition() {
        gameGrid.currentIndex = 0
        Qt.callLater(function() {
            gameGrid.positionViewAtBeginning()
            sectionedGrid.contentY = 0
            gameList.positionViewAtBeginning()
        })
    }

    // Step through All Platforms and each system with games, wrapping at
    // either end. Sort and Installed only aren't part of it.
    function cycleLibraryPlatform(step) {
        const platforms = ["All Platforms"].concat(window.librarySystems)
        const index = Math.max(0, platforms.indexOf(window.selectedPlatform))
        const next = (index + step + platforms.length) % platforms.length
        window.selectLibraryPlatform(platforms[next], "cycle")
    }

    // Move focus from the toolbar (or search field) into the current
    // Library view: the spotlight in Shelves, otherwise the selected game.
    function focusLibraryContent() {
        if (gameGrid.count === 0)
            return
        gameGrid.currentIndex = Math.max(0, gameGrid.currentIndex)
        if (settingsManager.libraryView === "shelves") {
            shelvesView.focusSpotlight()
        } else if (settingsManager.libraryView === "list") {
            gameList.forceActiveFocus()
            gameList.positionViewAtIndex(gameGrid.currentIndex, ListView.Contain)
            window.keepAboveFade(gameList)
        } else if (settingsManager.libraryView === "carousel") {
            consoleView.currentIndex = gameGrid.currentIndex
            consoleView.forceActiveFocus()
        } else if (window.sectionedLibraryGrid) {
            sectionedGrid.forceActiveFocus()
            sectionedGrid.positionAtIndex(gameGrid.currentIndex)
        } else {
            gameGrid.forceActiveFocus()
            gameGrid.positionViewAtIndex(gameGrid.currentIndex, GridView.Contain)
            window.keepAboveFade(gameGrid)
        }
    }

    // Ratings arrive either as an age rating ("T - Teen") or as a numeric
    // community score ("4.7578..."). Show numbers as a short star score.
    function formatGameRating(value) {
        const text = value === undefined || value === null ? "" : String(value).trim()
        if (text.length === 0)
            return ""
        const number = Number(text)
        if (!isNaN(number) && isFinite(number))
            return number > 0 ? "★ " + number.toFixed(1) : ""
        return text
    }

    // A local path as a file URL: "/home/…" on Linux, "C:/…" on Windows.
    function fileUrl(path) {
        const value = String(path || "").replace(/\\/g, "/")
        return value.startsWith("/") ? "file://" + value : "file:///" + value
    }

    // Supported recompilation project for a Library model entry, or null.
    function libraryGameProject(game) {
        if (!game)
            return null
        return window.defaultLauncherProject(window.gameProjects(
            game.metadataTitle ? game.metadataTitle : game.title, game.platform))
    }

    // A game's default launcher, when several projects support it: the
    // installed one chosen most recently in Game Details (else the first
    // installed); with none installed, the one last looked at, else the
    // catalog's first. Library Play starts it and Game Details opens on it.
    readonly property var launcherChosenTimes: {
        try {
            const times = JSON.parse(launcherChoiceSettings.chosenAt)
            return times && typeof times === "object" ? times : ({})
        } catch (error) {
            return ({})
        }
    }
    function defaultLauncherProject(projects) {
        if (!projects || projects.length === 0)
            return null
        const times = window.launcherChosenTimes
        const pick = (installedOnly) => {
            let best = null
            let bestTime = -1
            for (let i = 0; i < projects.length; ++i) {
                const project = projects[i]
                if (installedOnly && window.installedLauncherProjectIds[project.id] !== true)
                    continue
                const time = Number(times[project.id]) || 0
                if (time > bestTime) {
                    best = project
                    bestTime = time
                }
            }
            return best
        }
        return pick(true) || pick(false) || projects[0]
    }
    function markLauncherChosen(projectId) {
        if (!projectId)
            return
        let times = Object.assign({}, window.launcherChosenTimes)
        times[projectId] = Date.now()
        launcherChoiceSettings.chosenAt = JSON.stringify(times)
    }
    function projectName(projectId) {
        const project = projectCatalog.project(projectId)
        return project && project.name ? project.name : projectId
    }
    // Any launcher for the game installed (a game can have two): what the
    // Library's "Installed only" filter keeps.
    function gameHasInstalledLauncher(game) {
        if (!game)
            return false
        const installed = window.installedLauncherProjectIds
        return window.gameProjects(game.metadataTitle ? game.metadataTitle : game.title, game.platform)
            .some(project => installed[project.id] === true)
    }
    // Games with an installed launcher, of every system: the count beside
    // "Installed only" in the system picker.
    readonly property int installedLibraryCount: {
        let count = 0
        for (const game of window.allLibraryGames) {
            if (window.gameHasInstalledLauncher(game))
                ++count
        }
        return count
    }

    function libraryGameInstalled(game) {
        const project = window.libraryGameProject(game)
        return project !== null && window.installedLauncherProjectIds[project.id] === true
    }

    // Carousel and List primary action (A / Enter, or clicking the selected
    // Carousel cover): play
    // when the game's recompilation is installed, otherwise open Game Details.
    function libraryPrimaryAction(index) {
        const games = window.libraryGames || []
        const game = games[Math.max(0, Math.min(games.length - 1, index))]
        if (!game)
            return
        const project = window.libraryGameProject(game)
        if (project !== null && window.installedLauncherProjectIds[project.id] === true) {
            if (!window.runningLaunchers[project.id])
                window.launchSupportedGame(project.id, game)
            return
        }
        window.openLibraryGameDetails(game)
    }

    // Y / I: open Game Details for the selected game in any Library view.
    function openSelectedGameDetails() {
        const games = window.libraryGames || []
        if (games.length === 0)
            return
        window.openLibraryGameDetails(games[Math.max(0, Math.min(games.length - 1, gameGrid.currentIndex))])
    }

    // Open and focus the Library search field.
    // Search with a controller: the field opens and the on-screen keyboard
    // types into it. Only on the Library with nothing open over it.
    function openOnScreenKeyboard() {
        if (currentPage !== "Library" || gameDetailsPopup.visible || systemMenuVisible
                || !systemMenuCanOpen)
            return
        window.openLibrarySearch()
        onScreenKeyboard.open()
    }
    // toResults: Done goes to the first result; otherwise the search is
    // left and the Library has focus again.
    function closeOnScreenKeyboard(toResults) {
        if (!onScreenKeyboard.shown)
            return
        onScreenKeyboard.shown = false
        if (gameGrid.count > 0)
            window.focusLibraryContent()
        else if (!toResults)
            librarySearchButton.forceActiveFocus()
    }
    // Toolbar on demand (mockup Toolbar-On-Demand, user 2026-12-31): hidden
    // everywhere until asked for. It shows while it has focus (View / Select,
    // Tab, or Up from the top of the page put focus there), while the pointer
    // is at the top edge or over it, and while a search is active, so what
    // filters the Library stays in view. Focus leaving it hides it again.
    readonly property bool toolbarHasFocus: window.isDescendantOf(window.activeFocusItem, topNavigationBar)
    property bool toolbarPointerInside: false
    readonly property bool toolbarShown: !gameDetailsPopup.visible
        // The system picker opens from the toolbar as a popup of its own, so
        // its focus isn't inside the toolbar: it keeps the toolbar down too.
        && ((toolbarHasFocus && !onScreenKeyboard.shown) || systemPicker.visible || viewPicker.visible
            || toolbarPointerInside
            || (currentPage === "Library" && librarySearchField.text.length > 0))
    // Whether the toolbar has anything to offer here: the Library's controls,
    // or the update chip while an update downloads.
    readonly property bool toolbarAvailable: !gameDetailsPopup.visible
        && (currentPage === "Library" || (currentPage === "Settings" && headerUpdateChip.visible))
    // The page's own focus: the selected game, or the Settings section list.
    function focusPageContent() {
        if (currentPage === "Library") {
            if (gameGrid.count > 0)
                window.focusLibraryContent()
            else
                mainPageStack.forceActiveFocus()
        } else if (currentPage === "Settings") {
            const button = window.settingsNavigationButtonForSection(settingsPage.section)
            if (button)
                button.forceActiveFocus()
        }
    }
    // Into the toolbar: on the Library the system picker, the first control
    // on the left (it was the selected view tab, before the views became one
    // menu), else the toolbar's first button.
    function focusToolbar() {
        if (currentPage === "Library") {
            if (systemPickerButton.visible) {
                systemPickerButton.forceActiveFocus()
                return
            }
            const toolbarItems = []
            window.collectFocusableItems(libraryFilterPanel, toolbarItems, [])
            if (toolbarItems.length > 0) {
                toolbarItems[0].forceActiveFocus()
                return
            }
        }
        const pageButtons = []
        window.collectFocusableItems(headerPageButtons, pageButtons, [])
        if (pageButtons.length > 0)
            pageButtons[0].forceActiveFocus()
    }
    function toggleToolbar() {
        if (!window.toolbarAvailable && !window.toolbarHasFocus)
            return
        if (window.toolbarHasFocus)
            window.focusPageContent()
        else
            window.focusToolbar()
    }
    // A few seconds without input in the toolbar: it slides away (not while a
    // pointer is over it or a picker of its own is open).
    Timer {
        id: toolbarIdleTimer
        interval: 5000
        onTriggered: {
            if (window.toolbarHasFocus && !window.toolbarPointerInside && !systemPicker.visible && !viewPicker.visible
                    && !(window.activeFocusItem instanceof TextInput)
                    && !window.systemMenuVisible)
                window.focusPageContent()
        }
    }
    onActiveFocusItemChanged: {
        // Input, for the startup check for new games waiting until you pause.
        window.lastInputAt = Date.now()
        if (toolbarHasFocus || systemPicker.visible || viewPicker.visible)
            toolbarIdleTimer.restart()
        else
            toolbarIdleTimer.stop()
    }
    Shortcut {
        sequence: "Tab"
        context: Qt.ApplicationShortcut
        enabled: window.mainScreenKeysEnabled && !window.toolbarHasFocus && window.toolbarAvailable
        onActivated: {
            window.activeInputDevice = "keyboard"
            window.focusToolbar()
        }
    }

    function openLibrarySearch() {
        librarySearchControl.openRequested = true
        Qt.callLater(function() { librarySearchField.forceActiveFocus() })
    }

    // Open Game Details for an entry of the Library model (window.libraryGames).
    function openLibraryGameDetails(game) {
        if (!game)
            return
        window.selectedGame = {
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
        gameDetailsPopup.open()
    }

    // Project ids with a managed launcher installation. installedLaunchers()
    // reads the launcher directories from disk, so Library cards share this
    // single lookup instead of querying once per card.
    // Installed launchers, read from disk once per launcher change.
    readonly property var installedLaunchersList: {
        launcherRevision
        return launcherDownloadManager.installedLaunchers()
    }
    readonly property var installedLauncherProjectIds: {
        const ids = {}
        for (const entry of window.installedLaunchersList)
            ids[entry.projectId] = true
        return ids
    }

    // ---- Linux or Windows launcher ------------------------------------------
    // The player's pick on Game Details while nothing is installed yet.
    property var chosenBuilds: ({})
    readonly property string windowsBuildKey: "windows-x86_64"

    // Windows launchers can be offered: Linux, the switch on, Wine found.
    function windowsLaunchersAllowed() {
        return projectCatalog.currentSystem === "linux"
            && settingsManager.windowsLaunchersThroughWine && wineSupport.available
    }
    function projectHasBuild(project, build) {
        return !!project && projectCatalog.availableBuilds(project.id).indexOf(build) >= 0
    }
    // The build Game Details shows and installs: the installed one; else
    // the player's pick; else this system's own build when the project has
    // it (Linux always comes first); else Windows through Wine if allowed.
    function launcherBuild(project) {
        if (!project)
            return projectCatalog.currentBuild
        const installed = installedLauncher(project.id)
        if (installed)
            return installed.build && installed.build.length > 0 ? installed.build
                : (String(installed.executablePath || "").toLowerCase().endsWith(".exe")
                    ? windowsBuildKey : projectCatalog.currentBuild)
        const windowsOk = windowsLaunchersAllowed() && projectHasBuild(project, windowsBuildKey)
        const chosen = chosenBuilds[project.id]
        if (chosen === windowsBuildKey && windowsOk)
            return chosen
        if (projectHasBuild(project, projectCatalog.currentBuild))
            return projectCatalog.currentBuild
        return windowsOk ? windowsBuildKey : projectCatalog.currentBuild
    }
    // Game Details' Launcher row: both builds exist and Windows is allowed,
    // or a Windows launcher is installed.
    function launcherChoiceVisible(project) {
        if (!project || projectCatalog.currentSystem !== "linux")
            return false
        const both = projectHasBuild(project, projectCatalog.currentBuild) && projectHasBuild(project, windowsBuildKey)
        return both && (windowsLaunchersAllowed() || launcherBuild(project) === windowsBuildKey)
    }
    // The Windows version: a project with no Windows launcher (yet).
    function noLauncherForThisSystem(project) {
        return !!project && projectCatalog.currentSystem === "windows"
            && !projectHasBuild(project, projectCatalog.currentBuild)
            && !installedLauncher(project.id)
    }
    // A Windows-only project that can't be installed yet.
    function needsWindowsSwitch(project) {
        return !!project && projectCatalog.currentSystem === "linux"
            && !projectHasBuild(project, projectCatalog.currentBuild)
            && projectHasBuild(project, windowsBuildKey) && !windowsLaunchersAllowed()
            && !installedLauncher(project.id)
    }
    // A Windows launcher, about to be installed through Wine, that builds
    // the game with Windows tools ("needsWindows"), which often fail
    // through Wine: a warning, not a block (the player may still try).
    function mayNotWorkThroughWine(project) {
        return !!project && projectCatalog.currentSystem === "linux" && !!project.needsWindows
            && windowsLaunchersAllowed() && launcherBuild(project) === windowsBuildKey
            && !installedLauncher(project.id)
    }

    // A launcher published only as a Flatpak bundle (the build Game Details
    // offers, or the one installed).
    function flatpakLauncher(project) {
        if (!project)
            return false
        const installed = installedLauncher(project.id)
        if (installed)
            return !!installed.flatpakAppId
        const rules = projectCatalog.buildRules(project.id, launcherBuild(project))
        return !!rules && rules.packageFormat === "flatpak"
    }
    // Flatpak on the program path; checked again each time Game Details opens.
    property bool flatpakFound: launcherDownloadManager.flatpakAvailable()
    // A Flatpak-only launcher while Flatpak isn't installed: no Install.
    function needsFlatpak(project) {
        return flatpakLauncher(project) && !installedLauncher(project.id) && !window.flatpakFound
    }

    property var pendingSwitch: null
    // Picking the other build. Before anything is installed, Install just
    // follows the pick; with a launcher installed, a warning comes first.
    function chooseLauncherBuild(project, build) {
        if (!project || build === launcherBuild(project))
            return
        if (!installedLauncher(project.id)) {
            let chosen = Object.assign({}, chosenBuilds)
            chosen[project.id] = build
            chosenBuilds = chosen
            return
        }
        pendingSwitch = { project: project, build: build }
        launcherSwitchDialog.open()
    }
    function confirmLauncherSwitch() {
        const pending = pendingSwitch
        pendingSwitch = null
        if (!pending)
            return
        const project = pending.project
        if (!window.uninstallProjectLauncher(project.id))
            return
        let chosen = Object.assign({}, chosenBuilds)
        chosen[project.id] = pending.build
        chosenBuilds = chosen
        // Download the other build straight away, from the newest release.
        installNewestRelease(project)
    }

    // Whether uninstalling also removes a game the launcher built elsewhere.
    function buildsGameOutside(projectId) {
        const launch = projectId ? (projectCatalog.project(projectId).launch || {}) : {}
        return launch.beforeUninstall !== undefined
    }

    // Where the catalog says a launcher keeps its saves in its folder.
    function saveFilesOf(projectId) {
        return projectId ? (projectCatalog.project(projectId).saveFiles || []) : []
    }
    // Where it keeps its saves outside its folder, by build.
    function savesOutsideOf(projectId) {
        return projectId ? (projectCatalog.project(projectId).savesOutsideFolder || ({})) : ({})
    }
    // What uninstalling would do with each launcher's files, for the
    // uninstall dialog.
    function uninstallEntries(projectIds) {
        return projectIds.map(projectId => {
            const summary = launcherDownloadManager.uninstallSummary(projectId, window.saveFilesOf(projectId),
                                                                     window.savesOutsideOf(projectId))
            return {
                projectId: projectId,
                name: window.projectName(projectId),
                savesKnown: summary.savesKnown === true,
                savesElsewhere: String(summary.savesElsewhere || ""),
                copiesBytes: Number(summary.copiesBytes || 0),
                savesBytes: Number(summary.savesBytes || 0),
                otherBytes: Number(summary.otherBytes || 0),
                packagedBytes: Number(summary.packagedBytes || 0)
            }
        })
    }
    // fromSettings: the several-launcher flow of Settings › Application,
    // with its progress line, even for one.
    property bool uninstallFromSettings: false
    function openUninstallDialog(projectIds, fromSettings) {
        window.uninstallFromSettings = fromSettings === true
        uninstallDialog.entries = window.uninstallEntries(projectIds)
        uninstallDialog.open()
    }

    // Uninstall. keep: what of the files it made stays ("all", as switching
    // builds does; "saves"; "nothing"). Copies of the game are removed.
    function uninstallProjectLauncher(projectId, keep) {
        // A launcher that built the game outside its folder removes it
        // first (Wheel Wizard's Mario Kart Wii); the saves stay.
        gameLaunchManager.cleanUpBeforeUninstall(projectId)
        if (!launcherDownloadManager.uninstallLauncher(projectId, keep || "all", window.saveFilesOf(projectId),
                                                       window.savesOutsideOf(projectId)))
            return false
        let states = Object.assign({}, window.downloadStates)
        for (const key of Object.keys(states)) {
            if (key.startsWith(projectId + "|")) {
                states[key] = Object.assign({}, states[key], {
                    completed: false, installing: false, installed: false, error: "", filePath: ""
                })
            }
        }
        window.downloadStates = states
        window.launcherRevision++
        return true
    }

    // ---- Card sizes -------------------------------------------------------------
    // One fixed size per view, chosen by the user on a 2560 × 1080 screen
    // (2027-01-01; docs/UI_DESIGN.md, Card sizes): Grid 270 px wide, Shelves
    // 190 px tall, List rows 84 px, Carousel 250 px. They follow the window's
    // height (1080 is the reference; within 8% of it nothing changes, so a
    // maximised window on a 1080 screen keeps the chosen sizes) and Text size.
    readonly property real cardScale: {
        const ratio = height / 1080
        const byHeight = Math.abs(ratio - 1) < 0.08 ? 1 : Math.max(0.75, Math.min(2.0, ratio))
        return byHeight * theme.fontScale
    }


    // ---- Installed launchers list (Settings > Application) ------------------
    // Opened with Show; launchers ticked for uninstalling, by project id.
    property bool launcherListOpen: false
    property var launcherSelection: ({})
    // Every installed launcher, largest first: { projectId, name, systems,
    // bytes, withoutGame }.
    readonly property var launcherListEntries: {
        const sizes = storageUsage.usage.launcherSizes || ({})
        const orphaned = {}
        for (const entry of window.orphanedLaunchers)
            orphaned[entry.projectId] = true
        return window.installedLaunchersList.map(function(entry) {
            const project = projectCatalog.project(entry.projectId)
            return {
                projectId: entry.projectId,
                name: window.projectName(entry.projectId),
                systems: project && project.tool ? "Build tools"
                    : (project && project.platform ? window.projectSystemsText(project) : ""),
                bytes: Number(sizes[entry.projectId] || 0),
                withoutGame: orphaned[entry.projectId] === true
            }
        }).sort((a, b) => b.bytes - a.bytes || a.name.localeCompare(b.name))
    }
    readonly property var selectedLauncherEntries:
        window.launcherListEntries.filter(entry => window.launcherSelection[entry.projectId] === true)
    readonly property real selectedLauncherBytes:
        window.selectedLauncherEntries.reduce((sum, entry) => sum + entry.bytes, 0)
    function setLauncherSelected(projectId, selected) {
        const selection = Object.assign({}, window.launcherSelection)
        if (selected)
            selection[projectId] = true
        else
            delete selection[projectId]
        window.launcherSelection = selection
    }
    function selectLaunchers(which) {
        const selection = {}
        for (const entry of window.launcherListEntries) {
            if (which === "all" || (which === "withoutGame" && entry.withoutGame))
                selection[entry.projectId] = true
        }
        window.launcherSelection = selection
    }
    // "Banjo: Recompiled, Zelda64Recomp and Sapphire Recomp".
    function launcherNamesText(entries) {
        const names = entries.map(entry => entry.name)
        if (names.length <= 1)
            return names.join("")
        if (names.length > 4)
            return names.slice(0, 3).join(", ") + " and " + (names.length - 3) + " more"
        return names.slice(0, -1).join(", ") + " and " + names[names.length - 1]
    }

    // Uninstalling several, one per moment so the screen can show progress
    // between them (each removal runs on this thread).
    property var bulkUninstallQueue: []
    property int bulkUninstallTotal: 0
    property int bulkUninstallDone: 0
    property real bulkUninstallBytes: 0
    property string bulkUninstallCurrent: ""
    property string bulkUninstallMessage: ""
    property var bulkUninstallChoices: ({})
    readonly property bool bulkUninstalling: bulkUninstallQueue.length > 0
    function startBulkUninstall(choices, freed) {
        const entries = window.selectedLauncherEntries
        if (entries.length === 0 || window.bulkUninstalling)
            return
        window.bulkUninstallChoices = choices || {}
        window.bulkUninstallMessage = ""
        window.bulkUninstallTotal = entries.length
        window.bulkUninstallDone = 0
        window.bulkUninstallBytes = 0
        window.bulkUninstallCurrent = entries[0].name
        window.bulkUninstallQueue = entries.map(entry => ({
            projectId: entry.projectId, name: entry.name,
            bytes: freed && freed[entry.projectId] !== undefined ? freed[entry.projectId] : entry.bytes
        }))
        bulkUninstallTimer.start()
    }
    Timer {
        id: bulkUninstallTimer
        interval: 60
        repeat: true
        onTriggered: {
            const queue = window.bulkUninstallQueue.slice()
            if (queue.length === 0) {
                stop()
                return
            }
            const next = queue.shift()
            window.bulkUninstallCurrent = next.name
            if (window.uninstallProjectLauncher(next.projectId, window.bulkUninstallChoices[next.projectId] || "all")) {
                window.bulkUninstallDone++
                window.bulkUninstallBytes += next.bytes
            }
            window.setLauncherSelected(next.projectId, false)
            window.bulkUninstallQueue = queue
            if (queue.length === 0) {
                stop()
                const failed = window.bulkUninstallTotal - window.bulkUninstallDone
                window.bulkUninstallMessage = window.bulkUninstallDone
                    + (window.bulkUninstallDone === 1 ? " launcher uninstalled, " : " launchers uninstalled, ")
                    + window.formatBytes(window.bulkUninstallBytes) + " freed."
                    + (failed > 0 ? " " + failed + " couldn't be removed; close them if they're running and try again." : "")
                window.bulkUninstallCurrent = ""
                storageUsage.refresh()
            }
        }
    }

    function installedLauncher(projectId) {
        launcherRevision
        const entries = launcherDownloadManager.installedLaunchers()
        return entries.find(entry => entry.projectId === projectId) || null
    }

    // Bumped when a launcher starts or stops, so the line under Play
    // re-reads what the launcher already has.
    property int launchStatusRevision: 0

    // Projects that publish their own launch steps (recomplauncher.json):
    // fetched once after install, or here before the first Play.
    property var pendingManifestLaunches: ({})
    function fetchLaunchSteps(projectId) {
        const project = projectCatalog.project(projectId)
        if (!project || !project.launch || project.launch.method !== "recomplauncher")
            return false
        const installed = installedLauncher(projectId)
        const url = projectCatalog.launchManifestUrl(projectId, installed ? String(installed.version || "") : "")
        if (!url)
            return false
        launcherDownloadManager.fetchLaunchManifest(projectId, url)
        return true
    }

    function launchSupportedGame(projectId, game) {
        const project = projectCatalog.project(projectId)
        if (window.toolchainBusy(project)) {
            window.scanMessage = "Waiting for the build tools to finish installing."
            return
        }
        if (project && project.launch && project.launch.method === "recomplauncher"
                && !pendingManifestLaunches[projectId]
                && !gameLaunchManager.hasLaunchManifest(projectId) && fetchLaunchSteps(projectId)) {
            let pending = Object.assign({}, pendingManifestLaunches)
            pending[projectId] = game || {}
            pendingManifestLaunches = pending
            return
        }
        window.markLauncherChosen(projectId)
        let errors = Object.assign({}, launchErrors)
        delete errors[projectId]
        launchErrors = errors
        launchOverlay.artworkPath = game && game.artworkPath ? game.artworkPath : ""
        launchOverlay.platform = game && game.platform ? game.platform : ""
        uiSounds.play("launch")
        // A game on several discs: every disc, in order ("" where one is missing).
        // The game passed in may be a short copy without its discs; the
        // library's own entry has them (kept current by rescans).
        let discPaths = []
        const entry = game && game.discs ? game
            : (game ? (window.allLibraryGames.find(item => Number(item.id) === Number(game.id)) || null) : null)
        const discs = entry && entry.discs ? entry.discs : []
        const total = entry ? Number(entry.discTotal || 0) : 0
        for (let number = 1; number <= total; ++number) {
            const disc = discs.find(item => Number(item.number) === number)
            discPaths.push(disc && disc.found ? String(disc.path) : "")
        }
        gameLaunchManager.launchGame(projectId, game && game.path ? game.path : "", discPaths)
    }

    // Launchers that build the game first need RetroPorting's build tools
    // (about 800 MB, shared by every such launcher). Installing one installs
    // them too, in the same build (Windows tools for a Windows launcher).
    // The build tools a launcher uses: the catalog's, or on Linux, for a
    // Windows launcher running through Wine, their Windows copy ("<id>-windows",
    // installed beside the Linux one): a Windows launcher only finds .exe tools.
    function toolchainId(project) {
        const toolId = project && project.toolchain ? String(project.toolchain) : ""
        if (toolId.length === 0 || projectCatalog.currentSystem !== "linux"
                || launcherBuild(project) !== windowsBuildKey)
            return toolId
        const windowsTools = projectCatalog.project(toolId + "-windows")
        return windowsTools && windowsTools.id ? toolId + "-windows" : toolId
    }
    function ensureToolchain(project) {
        const toolId = toolchainId(project)
        if (toolId.length === 0 || installedLauncher(toolId))
            return
        const tool = projectCatalog.project(toolId)
        if (!tool || !tool.id)
            return
        const busy = Object.keys(downloadStates).some(function(key) {
            const state = downloadStates[key]
            return key.indexOf(toolId + "|") === 0 && (state.loading || state.installing)
        })
        if (busy || pendingInstallsAfterCheck[toolId])
            return
        const build = launcherBuild(project)
        let chosen = Object.assign({}, chosenBuilds)
        chosen[toolId] = build
        chosenBuilds = chosen
        installNewestRelease(tool)
    }

    // Installing always checks GitHub once for the newest release first, so
    // a release remembered from an earlier check (or an earlier install)
    // never installs an old version. The download starts when the check
    // answers (onReleaseDataLoaded); if it fails, Game details shows Retry.
    function installNewestRelease(project) {
        if (!project || !project.id)
            return
        let pending = Object.assign({}, pendingInstallsAfterCheck)
        pending[project.id] = true
        pendingInstallsAfterCheck = pending
        checkProjectRelease(project)
    }

    // Where a launcher's build tools are: "" when it needs none, else
    // installed, downloading (with progress), installing, waiting or failed.
    function toolchainStatus(project) {
        launcherRevision
        const toolId = toolchainId(project)
        if (toolId.length === 0)
            return ""
        if (installedLauncher(toolId))
            return "Installed"
        for (const key of Object.keys(downloadStates)) {
            if (key.indexOf(toolId + "|") !== 0)
                continue
            const state = downloadStates[key]
            if (state.loading) {
                const percent = state.bytesTotal > 0 ? Math.floor(100 * state.bytesReceived / state.bytesTotal) : 0
                return "Downloading… " + percent + "%"
            }
            if (state.installing)
                return "Installing…"
            if (state.error)
                return "Couldn't install: " + state.error
        }
        if (pendingInstallsAfterCheck[toolId])
            return "Checking for the latest version…"
        return toolId.endsWith("-windows")
            ? "Installed with the launcher: their Windows copy (about 800 MB), as a Windows launcher through Wine can't use the Linux tools"
            : "Installed with the launcher (about 800 MB, shared by launchers that build their game)"
    }

    // The launcher's build tools are still downloading or installing: Play
    // waits for them (started early, the launcher found no tools and failed).
    function toolchainBusy(project) {
        const status = toolchainStatus(project)
        return status.indexOf("Downloading") === 0 || status.indexOf("Installing") === 0
            || status.indexOf("Checking") === 0
    }

    // options: { releaseTag, replace } — replace updates an installed launcher.
    function startAssetDownload(project, asset, options) {
        if (project && project.toolchain)
            ensureToolchain(project)
        const key = project.id + "|" + asset.name
        const opts = options || {}
        let states = Object.assign({}, downloadStates)
        states[key] = { loading: true, completed: false, error: "", bytesReceived: 0, bytesTotal: asset.size, filePath: "",
                        releaseTag: opts.releaseTag || "", replace: opts.replace === true }
        downloadStates = states

        const requestId = launcherDownloadManager.downloadAsset(
            project.id, asset.name, asset.downloadUrl, asset.size, asset.sha256 || "")
        let pending = Object.assign({}, pendingDownloadRequests)
        pending[requestId] = key
        pendingDownloadRequests = pending
    }

    // Cancel on Game Details: stops a download still in progress. What was
    // downloaded is discarded; nothing is installed or changed.
    function cancelAssetDownload(project, asset) {
        if (!project || !asset)
            return
        const key = project.id + "|" + asset.name
        for (const requestId in pendingDownloadRequests) {
            if (pendingDownloadRequests[requestId] !== key)
                continue
            let states = Object.assign({}, downloadStates)
            states[key] = Object.assign({}, states[key] || {}, { cancelled: true })
            downloadStates = states
            launcherDownloadManager.cancelDownload(Number(requestId))
            return
        }
    }

    // The "Download cancelled" line goes once Game Details is left.
    function clearCancelledDownloads() {
        let states = null
        for (const key in downloadStates) {
            if (!downloadStates[key] || !downloadStates[key].cancelled || downloadStates[key].loading)
                continue
            states = states || Object.assign({}, downloadStates)
            delete states[key]
        }
        if (states)
            downloadStates = states
    }

    function startAssetInstall(projectId, assetName) {
        const key = projectId + "|" + assetName
        const project = projectCatalog.project(projectId)
        const build = window.launcherBuild(project)
        const rules = projectCatalog.buildRules(projectId, build)
        const flatpak = !!rules && rules.packageFormat === "flatpak"
        // Windows builds may leave the program out: the installer picks it.
        // Flatpak builds name their app instead (and, for a zip download,
        // the bundle inside it as executablePath).
        if (!rules || !rules.packageFormat
                || (flatpak ? !rules.flatpakAppId
                    : (!rules.executablePath && build.indexOf("windows-") !== 0))) {
            let states = Object.assign({}, downloadStates)
            states[key] = Object.assign({}, states[key] || {}, {
                installing: false,
                error: "This project has no package for " + projectCatalog.buildLabel(build) + " in the catalog."
            })
            downloadStates = states
            return
        }

        let states = Object.assign({}, downloadStates)
        states[key] = Object.assign({}, states[key] || {}, {
            installing: true,
            installed: false,
            error: ""
        })
        downloadStates = states

        const requestId = flatpak
            ? launcherDownloadManager.installFlatpakBundle(
                projectId, assetName, rules.flatpakAppId,
                states[key].releaseTag || "", states[key].replace === true, build,
                rules.executablePath || "")
            : launcherDownloadManager.installDownloadedAsset(
                projectId, assetName, rules.packageFormat, rules.executablePath || "",
                states[key].releaseTag || "", states[key].replace === true, build,
                rules.folderLinks || [])
        let pending = Object.assign({}, pendingInstallRequests)
        pending[requestId] = key
        pendingInstallRequests = pending
    }

    function finishInstallRequest(requestId) {
        let pending = Object.assign({}, pendingInstallRequests)
        delete pending[requestId]
        pendingInstallRequests = pending
    }

    function updateDownloadState(requestId, values) {
        const key = pendingDownloadRequests[requestId]
        if (!key)
            return
        let states = Object.assign({}, downloadStates)
        states[key] = Object.assign({}, states[key] || {}, values)
        downloadStates = states
    }

    function finishDownloadRequest(requestId) {
        let pending = Object.assign({}, pendingDownloadRequests)
        delete pending[requestId]
        pendingDownloadRequests = pending
    }

    function loadCachedProjectRelease(project) {
        if (!project)
            return
        const cached = githubManager.cachedLatestRelease(
            project.repositoryOwner, project.repositoryName)
        if (!cached || !cached.tagName)
            return
        let nextStates = Object.assign({}, releaseStates)
        nextStates[project.id] = {
            loading: false,
            error: "",
            release: cached,
            assets: projectCatalog.compatibleAssets(project.id, cached.assets || [], window.launcherBuild(project))
        }
        releaseStates = nextStates
    }

    function checkProjectRelease(project) {
        if (!project || pendingReleaseRequestsForProject(project.id))
            return
        let nextStates = Object.assign({}, releaseStates)
        const previous = nextStates[project.id] || {}
        nextStates[project.id] = {
            loading: true,
            error: "",
            release: previous.release || null,
            assets: previous.assets || []
        }
        releaseStates = nextStates
        // The build's file pattern lets a project that publishes each
        // system in its own release be found (Wario Land 4's Linux release).
        const rules = projectCatalog.buildRules(project.id, window.launcherBuild(project))
        const requestId = githubManager.fetchLatestRelease(
            project.repositoryOwner, project.repositoryName, project.includePrereleases === true,
            String((rules && rules.assetNameRegex) || ""))
        let pending = Object.assign({}, pendingReleaseRequests)
        pending[requestId] = project.id
        pendingReleaseRequests = pending
    }

    function pendingReleaseRequestsForProject(projectId) {
        return Object.keys(pendingReleaseRequests).some(
            requestId => pendingReleaseRequests[requestId] === projectId)
    }

    palette.window: theme.windowBackground
    palette.windowText: theme.textPrimary
    palette.button: theme.controlBackground
    palette.buttonText: theme.textPrimary
    palette.highlight: theme.accent
    // Text on the accent: dark in Dark, white in Light (as on every accent fill).
    palette.highlightedText: theme.accentText

    Connections {
        target: artworkManager
        function onArtworkSaved(gameId, localPath) {
            window.requestLibraryRefresh()
            window.artworkMessage = "Artwork saved to the local cache."
        }
        function onArtworkFailed(gameId, message) {
            window.artworkMessage = message
        }
    }

    Connections {
        target: githubManager
        function onReleaseDataLoaded(requestId, release) {
            const projectId = window.pendingReleaseRequests[requestId]
            if (!projectId)
                return
            let pending = Object.assign({}, window.pendingReleaseRequests)
            delete pending[requestId]
            window.pendingReleaseRequests = pending
            let states = Object.assign({}, window.releaseStates)
            states[projectId] = {
                loading: false,
                error: "",
                release: release,
                assets: projectCatalog.compatibleAssets(projectId, release.assets,
                                                        window.launcherBuild(projectCatalog.project(projectId)))
            }
            window.releaseStates = states
            if (window.pendingInstallsAfterCheck[projectId]) {
                let waiting = Object.assign({}, window.pendingInstallsAfterCheck)
                delete waiting[projectId]
                window.pendingInstallsAfterCheck = waiting
                const assets = states[projectId].assets
                if (assets.length > 0)
                    window.startAssetDownload(projectCatalog.project(projectId), assets[0],
                                              { releaseTag: String(release.tagName || "") })
            }
        }
        function onRequestFailed(requestId, message) {
            const projectId = window.pendingReleaseRequests[requestId]
            if (!projectId)
                return
            if (window.pendingInstallsAfterCheck[projectId]) {
                let waiting = Object.assign({}, window.pendingInstallsAfterCheck)
                delete waiting[projectId]
                window.pendingInstallsAfterCheck = waiting
            }
            let pending = Object.assign({}, window.pendingReleaseRequests)
            delete pending[requestId]
            window.pendingReleaseRequests = pending
            let states = Object.assign({}, window.releaseStates)
            const previous = states[projectId] || {}
            states[projectId] = {
                loading: false,
                error: message,
                release: previous.release || null,
                assets: previous.assets || []
            }
            window.releaseStates = states
        }
    }

    Connections {
        target: launcherDownloadManager
        function onDownloadProgress(requestId, bytesReceived, bytesTotal) {
            window.updateDownloadState(requestId, {
                loading: true,
                bytesReceived: bytesReceived,
                bytesTotal: bytesTotal
            })
        }
        function onDownloadCompleted(requestId, projectId, assetName, filePath) {
            window.updateDownloadState(requestId, {
                loading: false,
                completed: true,
                installing: true,
                installed: false,
                error: "",
                filePath: filePath,
                bytesReceived: window.downloadStates[projectId + "|" + assetName]
                    ? window.downloadStates[projectId + "|" + assetName].bytesTotal : 0
            })
            window.finishDownloadRequest(requestId)
            window.startAssetInstall(projectId, assetName)
        }
        function onLaunchManifestFetched(projectId, ok) {
            const game = window.pendingManifestLaunches[projectId]
            if (!game)
                return
            let pending = Object.assign({}, window.pendingManifestLaunches)
            pending[projectId] = { fetched: true }
            window.pendingManifestLaunches = pending
            // Without its steps, the launcher starts on its own.
            window.launchSupportedGame(projectId, game)
            pending = Object.assign({}, window.pendingManifestLaunches)
            delete pending[projectId]
            window.pendingManifestLaunches = pending
        }
        function onInstallationCompleted(requestId, projectId, executablePath) {
            window.fetchLaunchSteps(projectId)
            const key = window.pendingInstallRequests[requestId]
            if (!key)
                return
            let states = Object.assign({}, window.downloadStates)
            states[key] = Object.assign({}, states[key] || {}, {
                installing: false,
                installed: true,
                error: "",
                filePath: executablePath
            })
            window.downloadStates = states
            window.launcherRevision++
            window.finishInstallRequest(requestId)
        }
        function onInstallationFailed(requestId, message) {
            const key = window.pendingInstallRequests[requestId]
            if (!key)
                return
            let states = Object.assign({}, window.downloadStates)
            states[key] = Object.assign({}, states[key] || {}, {
                installing: false,
                installed: false,
                error: message
            })
            window.downloadStates = states
            window.finishInstallRequest(requestId)
        }
        function onDownloadFailed(requestId, message) {
            const key = window.pendingDownloadRequests[requestId]
            const cancelled = !!key && !!window.downloadStates[key] && !!window.downloadStates[key].cancelled
            window.updateDownloadState(requestId, {
                loading: false,
                completed: false,
                error: cancelled ? "Download cancelled. Nothing was installed." : message
            })
            window.finishDownloadRequest(requestId)
        }
    }

    Connections {
        target: gameLaunchManager
        function onLaunchPrepared(projectId, steps) {
            if (steps.length > 0)
                launchOverlay.show(projectId, steps)
        }
        function onLaunchStarted(projectId, processId) {
            window.launchStatusRevision++
            launchOverlay.started(projectId)
            let running = Object.assign({}, window.runningLaunchers)
            running[projectId] = true
            window.runningLaunchers = running
            controllerManager.gameSessionActive = Object.keys(running).length > 0
        }
        // A game file was checked in the background: refresh the line under Play.
        function onLaunchReadinessChanged() {
            window.launchStatusRevision++
        }
        function onLaunchFailed(projectId, message) {
            uiSounds.play("error")
            launchOverlay.hideFor(projectId)
            let running = Object.assign({}, window.runningLaunchers)
            delete running[projectId]
            window.runningLaunchers = running
            controllerManager.gameSessionActive = Object.keys(running).length > 0
            let errors = Object.assign({}, window.launchErrors)
            errors[projectId] = message
            window.launchErrors = errors
        }
        function onProcessFinished(projectId, exitCode, crashed) {
            window.launchStatusRevision++
            launchOverlay.hideFor(projectId)
            let running = Object.assign({}, window.runningLaunchers)
            delete running[projectId]
            window.runningLaunchers = running
            controllerManager.gameSessionActive = Object.keys(running).length > 0
            if (crashed) {
                let errors = Object.assign({}, window.launchErrors)
                errors[projectId] = "The game launcher exited unexpectedly."
                window.launchErrors = errors
            }
        }
    }

    Connections {
        target: libraryScanner
        function onScanStarted() {
            window.scanMessage = "Scanning your library…"
        }
        function onPlatformScanStarted(platform, platformIndex, platformCount) {
            window.scanMessage = "Scanning " + platform + " (" + platformIndex
                + " of " + platformCount + ")..."
            if (window.newGamesImportPhase === "adding" && newGamesOverlay.importing) {
                newGamesOverlay.progress = window.platformDisplayName(platform)
                    + " (" + platformIndex + " of " + platformCount + ")"
                newGamesOverlay.scanFraction = (platformIndex - 1) / Math.max(1, platformCount)
            }
        }
        function onNewGamesFound(countsByPlatform, total) {
            window.onNewGamesDetected(countsByPlatform, total)
        }
        function onPlatformScanCompleted(platform, gamesFound, unsupportedFiles) {
            window.scanMessage = "Scanned " + platform + "."
        }
        function onScanCompleted(gamesFound) {
            window.requestLibraryRefresh()
            const importing = window.newGamesImportPhase === "adding"
            if (importing) {
                window.newGamesImportPhase = settingsManager.automaticMetadataMatchingEnabled ? "info" : ""
                newGamesOverlay.phase = "info"
                newGamesOverlay.progress = ""
                if (window.newGamesImportPhase === "")
                    window.finishNewGamesImport()
            }
            if (settingsManager.automaticMetadataMatchingEnabled) {
                window.scanMessage = libraryScanner.lastError.length > 0
                    ? libraryScanner.lastError + "\nLooking up game info…"
                    : window.newGamesMessage(gamesFound) + " Looking up game info…"
                // A problem with one platform folder must not block metadata for
                // games successfully discovered on other platforms.
                metadataMatcher.scrapeLibrary()
                if (importing)
                    Qt.callLater(window.checkNewGamesInfoDone)
            } else {
                window.scanMessage = libraryScanner.lastError.length > 0
                    ? libraryScanner.lastError
                    : window.newGamesMessage(gamesFound)
            }
        }
    }

    Connections {
        target: screenshotManager
        function onRefreshFinished(downloaded, skipped, withoutScreenshots, failed) {
            window.requestLibraryRefresh()
            window.scanMessage = downloaded > 0
                ? "Screenshots: " + downloaded + " downloaded." + (failed > 0 ? " " + failed + " couldn't be downloaded." : "")
                : "Screenshots are up to date."
        }
    }

    // LaunchBox covers and screenshots are saved after matching has ended
    // (Find game info included), so the Library looks again when they are.
    Connections {
        target: launchBoxArtworkManager
        function onRefreshFinished(downloaded, skipped, failed) {
            if (downloaded > 0)
                window.requestLibraryRefresh()
        }
    }

    Connections {
        target: metadataMatcher
        function onStatusChanged() {
            window.scanMessage = metadataMatcher.status
            window.requestLibraryRefresh()
            if (window.newGamesImportPhase === "info")
                newGamesOverlay.progress = metadataMatcher.status
        }
        function onBusyChanged() {
            window.checkNewGamesInfoDone()
        }
        function onScrapeFinished(matched, unresolved) {
            window.requestLibraryRefresh()
            if (window.newGamesImportPhase === "info")
                window.finishNewGamesImport()
            window.scanMessage = matched + unresolved === 0 ? "Every game has been looked up."
                : "Game info found for " + matched + (matched === 1 ? " game" : " games")
                  + (unresolved > 0 ? "; " + unresolved + " without a match." : ".")
            // TheGamesDB screenshots are a separate provider-specific pass.
            // LaunchBox artwork is refreshed independently by LaunchBoxArtworkManager.
            const recheckAll = window.universalRefreshPending
            const shouldRefreshScreenshots = metadataManager.configured
                && (recheckAll
                    || (settingsManager.automaticArtworkDownloadsEnabled && matched > 0))
            if (window.universalRefreshPending)
                window.universalRefreshPending = false
            if (shouldRefreshScreenshots)
                screenshotManager.refreshLibraryScreenshots(recheckAll)
        }
    }

    Dialog {
        id: libraryFolderDialog
        // "library": choose the library folder. "source": add a folder to
        // look for games in (Add games).
        property string purpose: "library"
        title: ""
        modal: true
        anchors.centerIn: parent
        width: Math.min(parent.width - 36, 1160)
        height: Math.min(parent.height - 36, 720)
        standardButtons: Dialog.NoButton
        padding: 24

        // The folder being shown is the one Use this folder picks: one click
        // (or A) opens a folder, Back returns to the previous one.
        property string currentFolderPath: ""
        property var history: []
        property var directoryEntries: []
        property var places: []
        property string browserMessage: ""
        property string newFolderParentPath: ""
        readonly property string currentFolderName: {
            const path = currentFolderPath
            if (path === platformManager.homeDirectory())
                return "Home"
            const name = path.split("/").filter(part => part.length > 0).pop()
            return name || (/^[A-Za-z]:/.test(path) ? path.substring(0, 2) : "/")
        }
        // The path as clickable parts, from Home when inside it.
        readonly property var crumbs: {
            const path = currentFolderPath
            const home = platformManager.homeDirectory()
            const parts = []
            let base = ""
            let rest = path
            const drive = /^[A-Za-z]:/.test(path) ? path.substring(0, 2) : ""
            if (path === home || path.startsWith(home + "/")) {
                parts.push({ name: "Home", path: home })
                base = home
                rest = path.substring(home.length)
            } else if (drive.length > 0) {
                // Windows: starts at the drive ("D:").
                parts.push({ name: drive, path: drive + "/" })
                base = drive
                rest = path.substring(2)
            } else {
                parts.push({ name: "/", path: "/" })
            }
            for (const name of rest.split("/").filter(part => part.length > 0)) {
                base = base + "/" + name
                parts.push({ name: name, path: base })
            }
            return parts
        }

        background: Rectangle {
            color: theme.windowBackground
            radius: 18
            border.color: theme.divider
        }

        function refreshDirectory() {
            directoryEntries = platformManager.libraryDirectories(currentFolderPath)
            browserMessage = ""
            folderScroll.contentY = 0
        }

        function navigateTo(path, remember) {
            if (!path || path === currentFolderPath)
                return
            if (remember !== false && currentFolderPath.length > 0)
                history = history.concat([currentFolderPath])
            currentFolderPath = path
            refreshDirectory()
        }

        function goBack() {
            if (history.length === 0)
                return false
            const previous = history[history.length - 1]
            history = history.slice(0, history.length - 1)
            navigateTo(previous, false)
            return true
        }

        function focusFirstFolder() {
            Qt.callLater(function() {
                if (folderRepeater.count > 0 && folderRepeater.itemAt(0))
                    folderRepeater.itemAt(0).forceActiveFocus()
                else
                    useFolderButton.forceActiveFocus()
            })
        }

        function openNewFolderDialog() {
            newFolderParentPath = currentFolderPath
            newLibraryFolderName.text = ""
            newLibraryFolderDialog.open()
            newLibraryFolderName.forceActiveFocus()
        }

        function useCurrentFolder() {
            if (currentFolderPath.length === 0)
                return
            if (purpose === "source") {
                gameImporter.addSource(currentFolderPath)
                accept()
                return
            }
            if (platformManager.setLibraryDirectoryPath(currentFolderPath)) {
                window.scanMessage = "Library folder saved. Scanning platform folders..."
                accept()
                librarySetupDialog.close()
                libraryScanner.scanAllAsync()
            } else {
                browserMessage = "Could not use that folder. Check that it exists and is writable."
            }
        }

        onOpened: {
            history = []
            places = platformManager.browserPlaces()
            currentFolderPath = ""
            const startPath = purpose === "library" && platformManager.libraryConfigured
                ? platformManager.libraryDirectory : platformManager.homeDirectory()
            navigateTo(startPath, false)
            focusFirstFolder()
        }

        contentItem: ColumnLayout {
            id: folderBrowserContent
            spacing: 14

            // Keyboard: arrows move between controls, Enter picks, Backspace
            // or Alt+Left goes back a folder. Buttons take Space themselves.
            Keys.onPressed: function(event) {
                const direction = event.key === Qt.Key_Left ? "left"
                    : event.key === Qt.Key_Right ? "right"
                    : event.key === Qt.Key_Up ? "up"
                    : event.key === Qt.Key_Down ? "down" : ""
                if ((event.key === Qt.Key_Backspace)
                        || (event.key === Qt.Key_Left && (event.modifiers & Qt.AltModifier))) {
                    libraryFolderDialog.goBack()
                    event.accepted = true
                } else if (direction.length > 0) {
                    window.activeInputDevice = "keyboard"
                    window.moveDirectionalFocus(folderBrowserContent, direction)
                    event.accepted = true
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    const focused = window.focusedActionItem(window.activeFocusItem)
                    if (focused && typeof focused.click === "function")
                        focused.click()
                    event.accepted = true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Label {
                    Layout.fillWidth: true
                    text: libraryFolderDialog.purpose === "source"
                        ? "Choose a folder that has games in it" : "Choose your RecompStation game library"
                    color: theme.textPrimary
                    font.pixelSize: 22 * theme.fontScale
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    text: libraryFolderDialog.purpose === "source"
                        ? "Open a folder with one click, then choose Use this folder. Its subfolders are searched too; nothing is moved until you choose Add."
                        : "Open a folder with one click, then choose Use this folder. RecompStation keeps one folder per system inside it."
                    color: theme.textSecondary
                    wrapMode: Text.Wrap
                }
            }

            // Back, the clickable path, New folder.
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Button {
                    id: folderBackButton
                    text: "‹  Back"
                    enabled: libraryFolderDialog.history.length > 0
                    activeFocusOnTab: true
                    focusPolicy: Qt.StrongFocus
                    implicitHeight: 40
                    leftPadding: 16
                    rightPadding: 18
                    Accessible.name: "Back to the previous folder"
                    contentItem: Label {
                        text: folderBackButton.text
                        color: theme.textPrimary
                        opacity: folderBackButton.enabled ? 1 : 0.4
                        font.bold: true
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: height / 2
                        color: folderBackButton.hovered && folderBackButton.enabled ? theme.controlHover : "transparent"
                        border.width: folderBackButton.activeFocus ? 2 : 1
                        border.color: folderBackButton.activeFocus ? theme.accent : theme.divider
                    }
                    onClicked: libraryFolderDialog.goBack()
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: 10
                    color: theme.surface
                    clip: true
                    Flickable {
                        id: crumbFlick
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 6
                        contentWidth: crumbRow.implicitWidth
                        contentHeight: height
                        flickableDirection: Flickable.HorizontalFlick
                        boundsBehavior: Flickable.StopAtBounds
                        // Keep the end of a long path, the current folder, in view.
                        onContentWidthChanged: contentX = Math.max(0, contentWidth - width)
                        Row {
                            id: crumbRow
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Repeater {
                                model: libraryFolderDialog.crumbs
                                delegate: Row {
                                    required property var modelData
                                    required property int index
                                    spacing: 2
                                    Label {
                                        visible: index > 0
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "›"
                                        color: theme.textMuted
                                    }
                                    Button {
                                        id: crumbButton
                                        readonly property bool last: index === libraryFolderDialog.crumbs.length - 1
                                        text: modelData.name
                                        activeFocusOnTab: true
                                        focusPolicy: Qt.StrongFocus
                                        implicitHeight: 30
                                        leftPadding: 9
                                        rightPadding: 9
                                        Accessible.name: "Go to " + modelData.name
                                        contentItem: Label {
                                            text: crumbButton.text
                                            color: crumbButton.last ? theme.textPrimary : theme.textSecondary
                                            font.bold: crumbButton.last
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        background: Rectangle {
                                            radius: 7
                                            color: crumbButton.last
                                                ? Qt.rgba(theme.textPrimary.r, theme.textPrimary.g, theme.textPrimary.b, 0.1)
                                                : crumbButton.hovered ? theme.controlHover : "transparent"
                                            border.width: crumbButton.activeFocus ? 2 : 0
                                            border.color: theme.accent
                                        }
                                        onClicked: libraryFolderDialog.navigateTo(modelData.path)
                                    }
                                }
                            }
                        }
                    }
                }

                Button {
                    id: newFolderButton
                    text: "+  New folder"
                    activeFocusOnTab: true
                    focusPolicy: Qt.StrongFocus
                    implicitHeight: 40
                    leftPadding: 18
                    rightPadding: 18
                    contentItem: Label {
                        text: newFolderButton.text
                        color: theme.textPrimary
                        font.bold: true
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: height / 2
                        color: newFolderButton.hovered ? theme.controlHover : theme.controlBackground
                        border.width: newFolderButton.activeFocus ? 2 : 0
                        border.color: theme.accent
                    }
                    onClicked: libraryFolderDialog.openNewFolderDialog()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                // Places: usual folders, the library, mounted drives.
                Rectangle {
                    Layout.preferredWidth: 230
                    Layout.fillHeight: true
                    radius: 12
                    color: theme.sidebarBackground
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 2
                        Label {
                            Layout.leftMargin: 8
                            Layout.topMargin: 4
                            Layout.bottomMargin: 4
                            text: "PLACES"
                            color: theme.textMuted
                            font.pixelSize: 10.5 * theme.fontScale
                            font.bold: true
                            font.letterSpacing: 1.3
                        }
                        Repeater {
                            model: libraryFolderDialog.places
                            delegate: Button {
                                id: placeButton
                                required property var modelData
                                readonly property bool here: libraryFolderDialog.currentFolderPath === modelData.path
                                Layout.fillWidth: true
                                text: modelData.name
                                activeFocusOnTab: true
                                focusPolicy: Qt.StrongFocus
                                implicitHeight: 38
                                leftPadding: 12
                                rightPadding: 10
                                Accessible.name: "Go to " + modelData.name
                                contentItem: RowLayout {
                                    spacing: 10
                                    Label {
                                        Layout.preferredWidth: 16
                                        horizontalAlignment: Text.AlignHCenter
                                        text: ({ home: "⌂", downloads: "↓", documents: "▤", library: "◆", drive: "⛁" })[placeButton.modelData.kind] || "▸"
                                        color: theme.textSecondary
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: placeButton.text
                                        color: placeButton.here ? theme.textPrimary : theme.textSecondary
                                        font.bold: placeButton.here
                                        elide: Text.ElideRight
                                    }
                                }
                                background: Rectangle {
                                    radius: 9
                                    color: placeButton.here
                                        ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.2)
                                        : placeButton.hovered ? theme.controlHover : "transparent"
                                    border.width: placeButton.activeFocus ? 2 : 0
                                    border.color: theme.accent
                                }
                                onClicked: libraryFolderDialog.navigateTo(modelData.path)
                            }
                        }
                        Item { Layout.fillHeight: true }
                    }
                }

                // The folders inside the one being shown. One click opens.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 12
                    color: theme.sidebarBackground
                    clip: true

                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.RightButton
                        onClicked: {
                            libraryFolderDialog.newFolderParentPath = libraryFolderDialog.currentFolderPath
                            emptyFolderContextMenu.popup()
                        }
                    }

                    Flickable {
                        id: folderScroll
                        anchors.fill: parent
                        anchors.margins: 8
                        contentHeight: folderColumn.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        Column {
                            id: folderColumn
                            width: folderScroll.width
                            spacing: 3
                            Repeater {
                                id: folderRepeater
                                model: libraryFolderDialog.directoryEntries
                                delegate: Button {
                                    id: folderButton
                                    required property var modelData
                                    width: folderColumn.width
                                    height: 44
                                    text: modelData.name
                                    activeFocusOnTab: true
                                    focusPolicy: Qt.StrongFocus
                                    leftPadding: 14
                                    rightPadding: 14
                                    Accessible.name: "Open folder " + modelData.name
                                    // Keep the focused folder in view while moving with the D-pad.
                                    onActiveFocusChanged: {
                                        if (!activeFocus)
                                            return
                                        if (y < folderScroll.contentY)
                                            folderScroll.contentY = y
                                        else if (y + height > folderScroll.contentY + folderScroll.height)
                                            folderScroll.contentY = y + height - folderScroll.height
                                    }
                                    contentItem: RowLayout {
                                        spacing: 12
                                        Image {
                                            source: "qrc:/icons/folder.svg"
                                            sourceSize: Qt.size(18, 18)
                                            Layout.preferredWidth: 18
                                            Layout.preferredHeight: 18
                                            opacity: 0.85
                                            // The icon is white; tinted to the text colour for Light.
                                            layer.enabled: theme.light
                                            layer.effect: MultiEffect { colorization: 1.0; colorizationColor: theme.textPrimary }
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: folderButton.text
                                            color: theme.textPrimary
                                            elide: Text.ElideRight
                                        }
                                        Label {
                                            text: "›"
                                            color: theme.textMuted
                                            font.pixelSize: 18
                                        }
                                    }
                                    background: Rectangle {
                                        radius: 9
                                        color: folderButton.activeFocus
                                            ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.2)
                                            : folderButton.hovered ? theme.controlHover : "transparent"
                                        border.width: folderButton.activeFocus ? 2 : 0
                                        border.color: theme.accent
                                    }
                                    onClicked: {
                                        // Opening the folder replaces this button, so keep
                                        // the dialog at hand for the second call.
                                        const dialog = libraryFolderDialog
                                        dialog.navigateTo(modelData.path)
                                        dialog.focusFirstFolder()
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        acceptedButtons: Qt.RightButton
                                        onClicked: {
                                            libraryFolderDialog.newFolderParentPath = folderButton.modelData.path
                                            folderContextMenu.folderPath = folderButton.modelData.path
                                            folderContextMenu.popup()
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 60
                        spacing: 4
                        visible: libraryFolderDialog.directoryEntries.length === 0
                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: "No folders inside “" + libraryFolderDialog.currentFolderName + "”"
                            color: theme.textSecondary
                            font.bold: true
                            wrapMode: Text.Wrap
                        }
                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: "Use this folder, or make one with New folder."
                            color: theme.textMuted
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Label {
                    Layout.fillWidth: true
                    text: libraryFolderDialog.browserMessage.length > 0
                        ? libraryFolderDialog.browserMessage
                        : "Looking in " + window.compactHomePath(libraryFolderDialog.currentFolderPath)
                    color: libraryFolderDialog.browserMessage.length > 0 ? theme.warningText : theme.textMuted
                    font.pixelSize: 13 * theme.fontScale
                    elide: Text.ElideMiddle
                }
                Button {
                    id: folderCancelButton
                    text: "Cancel"
                    activeFocusOnTab: true
                    focusPolicy: Qt.StrongFocus
                    implicitHeight: 42
                    leftPadding: 20
                    rightPadding: 20
                    contentItem: Label {
                        text: folderCancelButton.text
                        color: theme.textPrimary
                        font.bold: true
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: height / 2
                        color: folderCancelButton.hovered ? theme.controlHover : "transparent"
                        border.width: folderCancelButton.activeFocus ? 2 : 1
                        border.color: folderCancelButton.activeFocus ? theme.accent : theme.divider
                    }
                    onClicked: libraryFolderDialog.reject()
                }
                Button {
                    id: useFolderButton
                    text: "Use “" + libraryFolderDialog.currentFolderName + "”"
                    activeFocusOnTab: true
                    focusPolicy: Qt.StrongFocus
                    enabled: libraryFolderDialog.currentFolderPath.length > 0
                    implicitHeight: 42
                    leftPadding: 22
                    rightPadding: 22
                    Layout.maximumWidth: 360
                    contentItem: Label {
                        text: useFolderButton.text
                        color: theme.windowBackground
                        font.bold: true
                        elide: Text.ElideMiddle
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: height / 2
                        color: theme.textPrimary
                        border.width: useFolderButton.activeFocus ? 3 : 0
                        border.color: theme.accent
                    }
                    onClicked: libraryFolderDialog.useCurrentFolder()
                }
            }
        }

        Menu {
            id: folderContextMenu
            property string folderPath: ""
            MenuItem {
                text: "Open"
                onTriggered: libraryFolderDialog.navigateTo(folderContextMenu.folderPath)
            }
            MenuItem {
                text: "Create New Folder"
                onTriggered: {
                    libraryFolderDialog.newFolderParentPath = libraryFolderDialog.currentFolderPath
                    newLibraryFolderName.text = ""
                    newLibraryFolderDialog.open()
                    newLibraryFolderName.forceActiveFocus()
                }
            }
        }

        Menu {
            id: emptyFolderContextMenu
            MenuItem {
                text: "Create New Folder"
                onTriggered: {
                    libraryFolderDialog.newFolderParentPath = libraryFolderDialog.currentFolderPath
                    newLibraryFolderName.text = ""
                    newLibraryFolderDialog.open()
                    newLibraryFolderName.forceActiveFocus()
                }
            }
        }
    }

    Dialog {
        id: newLibraryFolderDialog
        title: "Create New Folder"
        modal: true
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 420)
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: newLibraryFolderName.forceActiveFocus()
        onAccepted: {
            if (platformManager.createLibraryFolder(
                    libraryFolderDialog.newFolderParentPath,
                    newLibraryFolderName.text)) {
                // Open the new folder, so Use this folder picks it.
                libraryFolderDialog.navigateTo(
                    libraryFolderDialog.newFolderParentPath + "/" + newLibraryFolderName.text.trim())
                libraryFolderDialog.focusFirstFolder()
            } else {
                libraryFolderDialog.browserMessage =
                    "Could not create that folder. Check the name, permissions, and whether it already exists."
            }
        }
        ColumnLayout {
            width: parent.width
            Label {
                Layout.fillWidth: true
                text: "Enter a name for the new folder."
                color: theme.textSecondary
            }
            TextField {
                id: newLibraryFolderName
                Layout.fillWidth: true
                placeholderText: "Folder name"
                selectByMouse: true
            }
        }
    }

    function finishUpdatePreferencePrompt(enabled) {
        settingsManager.completeUpdatePreferencePrompt(enabled)
        updatePreferenceDialog.close()
    }

    Dialog {
        id: updatePreferenceDialog
        title: ""
        modal: true
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, 540)
        padding: 26
        closePolicy: Popup.CloseOnEscape
        // Retired: update checks are not built yet. Kept for when they are.
        visible: false
        standardButtons: Dialog.NoButton
        onRejected: window.finishUpdatePreferencePrompt(false)

        background: Rectangle {
            color: theme.elevatedSurface
            radius: theme.radiusLarge
            border.width: 1
            border.color: theme.divider
        }

        enter: Transition {
            ParallelAnimation {
                NumberAnimation {
                    property: "opacity"
                    from: 0
                    to: 1
                    duration: settingsManager.reducedMotion ? 0 : 220
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    property: "scale"
                    from: 0.97
                    to: 1
                    duration: settingsManager.reducedMotion ? 0 : 260
                    easing.type: Easing.OutCubic
                }
            }
        }
        exit: Transition {
            NumberAnimation {
                property: "opacity"
                from: 1
                to: 0
                duration: settingsManager.reducedMotion ? 0 : 160
                easing.type: Easing.InCubic
            }
        }

        contentItem: ColumnLayout {
            spacing: 18
            RowLayout {
                Layout.fillWidth: true
                spacing: 14
                Rectangle {
                    Layout.preferredWidth: 54
                    Layout.preferredHeight: 54
                    radius: 16
                    color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                    border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.38)
                    Label {
                        anchors.centerIn: parent
                        text: "↻"
                        color: theme.accent
                        font.pixelSize: 30
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Label {
                        Layout.fillWidth: true
                        text: "Application Updates"
                        color: theme.textPrimary
                        font.pixelSize: 21 * theme.fontScale
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "A preference you can change at any time"
                        color: theme.textSecondary
                        font.pixelSize: 12 * theme.fontScale
                        wrapMode: Text.Wrap
                    }
                }
                ToolButton {
                    text: "✕"
                    Accessible.name: "Close update preferences"
                    onClicked: window.finishUpdatePreferencePrompt(false)
                }
            }
            Label {
                Layout.fillWidth: true
                text: "Would you like RecompStation to automatically check for application updates?"
                color: theme.textPrimary
                font.pixelSize: 14 * theme.fontScale
                wrapMode: Text.Wrap
            }
            Rectangle {
                Layout.fillWidth: true
                radius: theme.radiusCard
                color: theme.sidebarBackground
                border.color: theme.divider
                implicitHeight: updateInfoColumn.implicitHeight + 26
                ColumnLayout {
                    id: updateInfoColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 13
                    spacing: 6
                    Label {
                        text: "You're always in control"
                        color: theme.textPrimary
                        font.pixelSize: 12 * theme.fontScale
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "You can change this preference later in Settings. RecompStation will never automatically download or install an application update."
                        color: theme.textMuted
                        font.pixelSize: 11 * theme.fontScale
                        wrapMode: Text.Wrap
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Item { Layout.fillWidth: true }
                Button {
                    id: updatePreferenceNoButton
                    text: "No, thanks"
                    activeFocusOnTab: true
                    focusPolicy: Qt.StrongFocus
                    onClicked: window.finishUpdatePreferencePrompt(false)
                }
                Button {
                    text: "Yes, check automatically"
                    highlighted: true
                    activeFocusOnTab: true
                    focusPolicy: Qt.StrongFocus
                    onClicked: window.finishUpdatePreferencePrompt(true)
                }
            }
        }
        onOpened: Qt.callLater(function() { updatePreferenceNoButton.forceActiveFocus() })
    }

    Dialog {
        id: librarySetupDialog
        title: ""
        modal: false
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, 560)
        padding: 26
        closePolicy: platformManager.libraryConfigured ? Popup.CloseOnEscape : Popup.NoAutoClose
        // Replaced by the full-window FirstRunSetup.
        visible: false
        standardButtons: Dialog.NoButton

        background: Rectangle {
            color: theme.elevatedSurface
            radius: theme.radiusLarge
            border.width: 1
            border.color: theme.divider
        }

        enter: Transition {
            ParallelAnimation {
                NumberAnimation {
                    property: "opacity"
                    from: 0
                    to: 1
                    duration: settingsManager.reducedMotion ? 0 : 220
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    property: "scale"
                    from: 0.97
                    to: 1
                    duration: settingsManager.reducedMotion ? 0 : 260
                    easing.type: Easing.OutCubic
                }
            }
        }
        exit: Transition {
            NumberAnimation {
                property: "opacity"
                from: 1
                to: 0
                duration: settingsManager.reducedMotion ? 0 : 160
                easing.type: Easing.InCubic
            }
        }

        contentItem: ColumnLayout {
            spacing: 18

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Rectangle {
                    Layout.preferredWidth: 54
                    Layout.preferredHeight: 54
                    radius: 16
                    color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                    border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.38)
                    Label {
                        anchors.centerIn: parent
                        text: "▣"
                        color: theme.accent
                        font.pixelSize: 28
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Label {
                        Layout.fillWidth: true
                        text: "Welcome to RecompStation"
                        color: theme.textPrimary
                        font.pixelSize: 21 * theme.fontScale
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "Let's set up your game library"
                        color: theme.accent
                        font.pixelSize: 12 * theme.fontScale
                        font.weight: Font.Medium
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: "Choose the main folder where you keep your game files. RecompStation will organize supported systems into their own folders."
                color: theme.textSecondary
                font.pixelSize: 13 * theme.fontScale
                wrapMode: Text.Wrap
                lineHeight: 1.2
            }

            Rectangle {
                Layout.fillWidth: true
                radius: theme.radiusCard
                color: theme.sidebarBackground
                border.color: theme.divider
                implicitHeight: setupInfoColumn.implicitHeight + 26

                ColumnLayout {
                    id: setupInfoColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 13
                    spacing: 9

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 9
                        Label {
                            text: "✓"
                            color: theme.success
                            font.pixelSize: 15
                            font.weight: Font.Bold
                        }
                        Label {
                            Layout.fillWidth: true
                            text: "Your existing game files stay where they are."
                            color: theme.textPrimary
                            font.pixelSize: 12 * theme.fontScale
                            wrapMode: Text.Wrap
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 9
                        Label {
                            text: "✓"
                            color: theme.success
                            font.pixelSize: 15
                            font.weight: Font.Bold
                        }
                        Label {
                            Layout.fillWidth: true
                            text: "Platform folders are created automatically."
                            color: theme.textPrimary
                            font.pixelSize: 12 * theme.fontScale
                            wrapMode: Text.Wrap
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 9
                        Label {
                            text: "✓"
                            color: theme.success
                            font.pixelSize: 15
                            font.weight: Font.Bold
                        }
                        Label {
                            Layout.fillWidth: true
                            text: "You can change this location later in Settings."
                            color: theme.textPrimary
                            font.pixelSize: 12 * theme.fontScale
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Item { Layout.fillWidth: true }
                Button {
                    text: "Choose Library Folder"
                    highlighted: true
                    font.pixelSize: 13 * theme.fontScale
                    padding: 13
                    onClicked: window.openLibraryFolderBrowser()
                    background: Rectangle {
                        radius: 9
                        color: parent.down ? theme.accentPressed
                            : parent.hovered ? theme.accentHover : theme.accent
                    }
                    contentItem: Label {
                        text: parent.text
                        color: theme.accentText
                        font: parent.font
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }

    NewGamesOverlay {
        id: newGamesOverlay
        onAnswered: function(importNow, remember) {
            if (remember)
                settingsManager.setNewGamesPolicy(importNow ? "auto" : "manual")
            if (importNow) {
                window.startNewGamesImport("importing", newGamesOverlay.total)
            } else {
                window.declinedNewGameTotal = newGamesOverlay.total
                newGamesOverlay.close()
                window.scanMessage = remember
                    ? "New games now wait until you press Scan now in Settings \u203A Library."
                    : "New games were left out for now. Press Scan now in Settings \u203A Library to add them."
            }
        }
        // Hide: the import keeps going; the Library refreshes now, then as usual.
        onHideRequested: {
            newGamesOverlay.close()
            window.releaseLibraryRefresh()
        }
    }

    // Uninstalling from game details (one launcher) or from Settings ›
    // Application (several): each asks what to keep of the files it made.
    UninstallDialog {
        id: uninstallDialog
        onAccepted: function(choices) {
            if (window.uninstallFromSettings) {
                const freed = {}
                for (const entry of uninstallDialog.entries)
                    freed[entry.projectId] = uninstallDialog.freedBytes(entry, choices[entry.projectId])
                window.startBulkUninstall(choices, freed)
            } else {
                const projectId = Object.keys(choices)[0]
                if (projectId)
                    window.uninstallProjectLauncher(projectId, choices[projectId])
            }
        }
        // Back on the game page, focus lands on its main button (Install
        // after an uninstall, Play if it was kept).
        onClosed: {
            if (gameDetailsPopup.visible)
                Qt.callLater(gameDetailsPopup.contentFrame.focusPrimaryAction)
        }
    }

    // The Windows version started under Wine on Linux: once per start, point
    // to the Linux version, which runs natively.
    Dialog {
        id: underWineDialog
        title: "Running under Wine"
        modal: true
        anchors.centerIn: parent
        width: 460
        standardButtons: Dialog.Ok | Dialog.Close
        Label {
            width: 400
            wrapMode: Text.Wrap
            text: "This is the Windows version of RecompStation, running under Wine. On Linux, the Linux version is the better fit: it runs natively, installs Linux launchers, and can still use Windows launchers through Wine when you choose."
            color: theme.textPrimary
        }
        onAboutToShow: {
            standardButton(Dialog.Ok).text = "Get the Linux version"
            standardButton(Dialog.Close).text = "Continue here"
        }
        onAccepted: Qt.openUrlExternally("https://github.com/MetalSJ13/RecompStation/releases/latest")
        Component.onCompleted: if (runningUnderWine) Qt.callLater(open)
    }

    // Switching an installed game between its Linux and Windows launcher.
    // Saves are never copied between the two; each launcher's stay where
    // they are, so switching back finds them again.
    ConfirmDialog {
        id: launcherSwitchDialog
        readonly property bool toWindows: !!window.pendingSwitch && window.pendingSwitch.build === window.windowsBuildKey
        title: toWindows ? "Switch to the Windows launcher?" : "Switch to the Linux launcher?"
        message: toWindows
            ? "Your saves from the Linux launcher won't carry over to the Windows one. They stay where they are, and switching back to Linux finds them again.\n\nThe Linux launcher will be uninstalled and the Windows launcher downloaded, to run through Wine " + wineSupport.version + "."
            : "Your saves from the Windows launcher stay in Wine's folders and won't carry over to the Linux one. Switching back to Windows finds them again.\n\nThe Windows launcher will be uninstalled and the Linux launcher downloaded."
        confirmText: toWindows ? "Switch to Windows" : "Switch to Linux"
        // Keeping things as they are is the safe default.
        cancelText: toWindows ? "Keep Linux" : "Keep Windows"
        onAccepted: window.confirmLauncherSwitch()
        onRejected: window.pendingSwitch = null
    }

    GameDetailsPage {
        id: gameDetailsPopup
        // Played by the page itself, so every way of opening or closing it
        // sounds the same (some views open it directly). On starting to
        // close, not after the animation, so Back from B or Esc plays once.
        onAboutToShow: uiSounds.play("select")
        onAboutToHide: uiSounds.play("back")
    }

    LaunchOverlay {
        id: launchOverlay
    }

    // Covers the window while the Library loads (see the startup section above);
    // above every dialog, as nothing else should show before it. Not shown
    // before first-time setup, which has its own screens.
    IntroScreen {
        id: introScreen
        parent: Overlay.overlay
        themeTokens: theme
        reducedMotion: settingsManager.reducedMotion
        Component.onCompleted: {
            if (!platformManager.libraryConfigured)
                opacity = 0
        }
    }

    // ---- Adding games -------------------------------------------------------
    FirstRunSetup {
        id: firstRunSetup
    }

    // RecompStation's own updates (appUpdater).
    UpdateDialog {
        id: updateDialog
    }
    // A new version is offered once it can be shown without getting in the
    // way: not during first-time setup, a game, a menu or another dialog.
    Timer {
        interval: 1500
        repeat: true
        running: appUpdater.promptPending && !updateDialog.visible
        onTriggered: {
            if (introScreen.visible || firstRunSetup.visible || window.systemMenuVisible || gameDetailsPopup.visible
                    || window.activeModalRoot() !== null || uninstallDialog.visible || launcherSwitchDialog.visible
                    || Object.keys(window.runningLaunchers).length > 0 || !window.active)
                return
            updateDialog.open()
        }
    }
    // A short note after an update choice ("Skipped 0.2.0 · Undo").
    Rectangle {
        id: updateNotice
        property string message: ""
        property bool canUndo: false
        z: 90
        visible: opacity > 0
        opacity: 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 84
        width: noticeRow.implicitWidth + 36
        height: 46
        radius: 12
        color: theme.elevatedSurface
        border.color: theme.divider
        Behavior on opacity {
            enabled: !settingsManager.reducedMotion
            NumberAnimation { duration: 160 }
        }
        RowLayout {
            id: noticeRow
            anchors.centerIn: parent
            spacing: 18
            Label {
                text: updateNotice.message
                color: theme.textPrimary
                font.pixelSize: 13 * theme.fontScale
            }
            Button {
                visible: updateNotice.canUndo
                flat: true
                text: "Undo"
                onClicked: {
                    appUpdater.undoSkip()
                    updateNotice.opacity = 0
                }
                contentItem: Label {
                    text: parent.text
                    color: theme.accentHover
                    font.pixelSize: 13 * theme.fontScale
                    font.weight: Font.DemiBold
                }
                background: Item {}
            }
        }
        Timer {
            id: updateNoticeTimer
            interval: 6000
            onTriggered: updateNotice.opacity = 0
        }
        Connections {
            target: appUpdater
            function onNotice(message, canUndo) {
                updateNotice.message = message
                updateNotice.canUndo = canUndo
                updateNotice.opacity = 1
                updateNoticeTimer.restart()
            }
        }
    }

    Connections {
        target: platformManager
        function onLibraryDirectoryChanged() {
            if (window.firstRunStep === 0 && platformManager.libraryConfigured)
                window.firstRunStep = 1
        }
    }

    Popup {
        id: importGamesPopup
        property bool closedAfterImport: false
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 1240)
        height: Math.min(parent.height - 80, 820)
        modal: true
        closePolicy: gameImporter.importing ? Popup.NoAutoClose : Popup.CloseOnEscape
        padding: 26
        onOpened: Qt.callLater(function() { importGamesPanel.focusFirst() })
        // New games that arrived some other way while Add games was open
        // weren't offered then (see onNewGamesDetected): look once more.
        onClosed: {
            if (window.newGamesImportPhase === "" && !firstRunSetup.visible)
                libraryScanner.checkForNewGamesAsync()
        }
        background: Rectangle {
            radius: 18
            color: theme.windowBackground
            border.color: theme.divider
        }
        contentItem: ColumnLayout {
            spacing: 6
            Label {
                text: "Add games"
                color: theme.textPrimary
                font.pixelSize: 26 * theme.fontScale
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                Layout.bottomMargin: 10
                text: "RecompStation finds games in these folders, works out each one's system and " + (window.importMoves ? "moves" : "copies")
                    + " them into " + platformManager.displayPath(platformManager.libraryDirectory)
                    + ". Files already in your library are never overwritten."
                color: theme.textSecondary
                font.pixelSize: 13.5 * theme.fontScale
                wrapMode: Text.Wrap
            }
            ImportGamesPanel {
                id: importGamesPanel
                Layout.fillWidth: true
                Layout.fillHeight: true
                secondaryText: "Close"
                onSecondaryRequested: importGamesPopup.close()
            }
        }
    }

    Connections {
        target: gameImporter
        function onImportFinished(imported, skipped, failed) {
            importGamesPopup.closedAfterImport = true
            window.scanMessage = gameImporter.status
            // The copied games are added at once, behind the "Adding games"
            // spinner (the Library rebuilds once, at the end), and Add games
            // closes by itself. With nothing copied it stays open to explain.
            if (imported > 0 && !firstRunSetup.visible) {
                importGamesPopup.close()
                window.startNewGamesImport("wait", imported)
            }
        }
    }

    // Full-screen screenshot viewer (List preview and Game Details).
    ScreenshotViewer {
        id: screenshotViewer
        themeTokens: theme
        reducedMotion: settingsManager.reducedMotion
    }

    Item {
        id: mainNavigationRow
        anchors.fill: parent

        Keys.onPressed: function(event) {
            if (!event.isAutoRepeat)
                window.activeInputDevice = "keyboard"
        }

        HoverHandler {
            acceptedDevices: PointerDevice.Mouse
            onPointChanged: window.notePointer(point.scenePosition)
        }

        Rectangle {
            id: mainContentPanel
            anchors.fill: parent
            color: theme.windowBackground

            // Drop game files or folders anywhere to add them (Add games).
            DropArea {
                id: gameDropArea
                anchors.fill: parent
                z: 1000
                enabled: platformManager.libraryConfigured && !gameImporter.importing
                onEntered: (drag) => {
                    if (drag.hasUrls)
                        drag.accept(Qt.CopyAction)
                    else
                        drag.accepted = false
                }
                onDropped: (drop) => {
                    if (!drop.hasUrls)
                        return
                    const paths = drop.urls.map(function(url) { return url.toString() })
                    drop.accept(Qt.CopyAction)
                    window.openAddGames(paths)
                }
                Rectangle {
                    anchors.fill: parent
                    visible: gameDropArea.containsDrag
                    color: Qt.rgba(theme.windowBackground.r, theme.windowBackground.g, theme.windowBackground.b, 0.78)
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 40
                        radius: 24
                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.08)
                        border.width: 3
                        border.color: theme.accent
                        Column {
                            anchors.centerIn: parent
                            spacing: 12
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "⤓"
                                color: theme.accent
                                font.pixelSize: 56
                            }
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "Drop to add to your library"
                                color: theme.textPrimary
                                font.pixelSize: 30 * theme.fontScale
                                font.bold: true
                            }
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "You'll see what was found, and each game's system, before anything is copied."
                                color: theme.textSecondary
                                font.pixelSize: 15 * theme.fontScale
                            }
                        }
                    }
                }
            }

            // A stable, understated theme backdrop keeps the library visually
            // consistent while games are browsed. Selected artwork belongs to
            // the dedicated details experience, not the collection background.
            // Drawn dithered by the shader, so it fades without bands.
            RetroBackground {
                anchors.fill: parent
                visible: currentPage === "Library"
                pattern: "gradient"
                accent: theme.accent
                topColor: theme.backgroundTop
                midColor: Qt.lighter(theme.windowBackground, 1.12)
                bottomColor: theme.backgroundBottom
            }

            // Still background with a retro pattern: drawn once at the
            // window's size and kept (RetroBackground.qml).
            RetroBackground {
                anchors.fill: parent
                visible: currentPage === "Library"
                    && settingsManager.libraryBackgroundType === "static"
                    && libraryVisualSettings.stillPattern !== "gradient"
                pattern: visible ? window.stillPattern(libraryVisualSettings.stillPattern).value : "gradient"
                accent: theme.accent
                topColor: theme.backgroundTop
                bottomColor: theme.backgroundBottom
            }

            // Custom wallpaper, loaded at the window's size (Fill crops to
            // cover; Fit shows the whole image over a blurred copy) and dimmed
            // by the user's chosen amount.
            WallpaperBackground {
                anchors.fill: parent
                visible: currentPage === "Library"
                    && settingsManager.libraryBackgroundType === "custom"
                    && settingsManager.customLibraryBackground.length > 0
                source: visible ? settingsManager.customLibraryBackground : ""
                fitMode: libraryVisualSettings.wallpaperFit
                dimPercent: libraryVisualSettings.wallpaperDim
                dimColor: theme.windowBackground
            }

            Rectangle {
                anchors.fill: parent
                visible: currentPage === "Library"
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.055) }
                    GradientStop { position: 0.42; color: "transparent" }
                    GradientStop { position: 1.0; color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.035) }
                }
            }

            // Moving: drawn live by a GPU shader (WaveBackground.qml). The animation
            // pauses (keeping its current frame) under Reduced motion, while a game
            // is running, and when the window is inactive or minimized.
            WaveBackground {
                id: libraryWaveLayer
                anchors.fill: parent
                visible: currentPage === "Library"
                    && settingsManager.libraryBackgroundType === "animated"
                scene: window.movingSceneValue
                waveColor: window.waveColorValue
                topColor: theme.backgroundTop
                bottomColor: theme.backgroundBottom
                speed: window.waveSpeed
                quality: window.waveRenderScale
                fps: window.waveFps
                // Game Details draws its own copy; only one runs at a time.
                running: !settingsManager.reducedMotion && !controllerManager.gameSessionActive
                    && window.active && window.visibility !== Window.Minimized
                    && !gameDetailsPopup.visible
                    // Hidden under the intro screen: it waits, so the logo has
                    // the frames to itself.
                    && !introScreen.visible
            }

            StackLayout {
                id: mainPageStack
                anchors.fill: parent
                anchors.leftMargin: 30
                anchors.rightMargin: 30
                anchors.bottomMargin: 30
                // The toolbar pushes the page down while shown.
                anchors.topMargin: window.toolbarShown ? 98 : 22
                Behavior on anchors.topMargin {
                    enabled: !settingsManager.reducedMotion
                    NumberAnimation { duration: 300; easing.type: Easing.OutCubic }
                }
                currentIndex: currentPage === "Settings" ? 1 : 0
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        // Tighten only the Grid heading-to-card gap as density decreases.
                        // List and Carousel retain their existing spacing.
                        spacing: settingsManager.libraryView === "grid" ? 2 : 18

                        // The hero carousel shows the selected game instead of the
                        // collection heading.
                        RowLayout {
                            visible: settingsManager.libraryView !== "carousel"
                            Layout.fillWidth: true
                            spacing: 16

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                RowLayout {
                                    spacing: 12
                                    Layout.alignment: Qt.AlignLeft
                                    Label {
                                        text: selectedPlatform === "All Platforms" ? "Your Collection"
                                            : selectedPlatform
                                        font.pixelSize: 32 * theme.fontScale
                                        font.bold: true
                                        color: theme.textPrimary
                                    }
                                    Rectangle {
                                        Layout.alignment: Qt.AlignVCenter
                                        radius: 10
                                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.12)
                                        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.28)
                                        border.width: 1
                                        implicitWidth: collectionCountLabel.implicitWidth + 18
                                        implicitHeight: collectionCountLabel.implicitHeight + 8
                                        Label {
                                            id: collectionCountLabel
                                            anchors.centerIn: parent
                                            text: gameGrid.count + (gameGrid.count === 1 ? " GAME" : " GAMES")
                                            color: theme.accentHover
                                            font.pixelSize: 10 * theme.fontScale
                                            font.bold: true
                                        }
                                    }
                                }
                            }

                
                        }

                        Item {
                            id: libraryViewViewport
                            Layout.fillWidth: true
                            Layout.fillHeight: gameGrid.count > 0
                            Layout.preferredHeight: gameGrid.count > 0 ? 760 : 0

                            // One system's Grid sits on a panel too.
                            Rectangle {
                                id: gameGridPanel
                                x: gameGrid.x + gameGrid.leftMargin - 14
                                y: gameGrid.y + 2
                                width: gameGrid.visibleColumns * gameGrid.cellWidth - 14 + 28
                                height: gameGrid.height - 2
                                visible: gameGrid.visible && gameGrid.count > 0
                                opacity: gameGrid.opacity
                                radius: theme.radiusLarge
                                color: Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.88)
                                border.width: 1
                                border.color: theme.coverRim
                            }

                            GridView {
                            id: gameGrid
                            // Fades out over its last libraryFade pixels, above the
                            // hint bar (shaders/bottomfade.frag).
                            layer.enabled: visible && height > 0
                            layer.samples: windowSamplesAtStart
                            layer.effect: ShaderEffect {
                                property real fadeFraction: window.libraryFade / Math.max(1, height)
                                fragmentShader: "qrc:/shaders/bottomfade.frag.qsb"
                            }
                            // Screen readers: say which game is selected as it changes.
                            Accessible.role: Accessible.List
                            Accessible.name: window.focusedGameAnnouncement
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            // End the grid above the floating input-hint bar so it
                            // never covers the last visible row.
                            anchors.bottomMargin: hintBarClearance
                            // Above the hint bar, with an 8 px gap: the bar's top is
                            // 14 + its height above the window's bottom, and this
                            // container ends 30 px above it.
                            readonly property real hintBarClearance: 14 + window.hintBarHeight + 8 - 30
                            anchors.horizontalCenter: parent.horizontalCenter
                            // Constrain the GridView itself to the intended column
                            // block. Margins alone do not limit GridView's layout width.
                            width: Math.min(parent.width, visibleColumns * gridCellWidth + edgeInset)
                            onCountChanged: {
                                if (count > 0 && window.initialGridRevealPending
                                        && settingsManager.libraryView === "grid") {
                                    startupGridRevealTimer.start()
                                }
                            }
                            // Wait until the first delegates have been created and
                            // the active display mode has produced a usable viewport.
                            // Windowed, maximized, and fullscreen modes all use the
                            // same entrance reveal; none should block startup.
                            Timer {
                                id: startupGridRevealTimer
                                interval: 250
                                repeat: false
                                onTriggered: {
                                    // The intro screen's fade is the entrance: cards
                                    // coming in bottom row first after it left the
                                    // selected (top-left) card hidden for about a
                                    // second, which felt like a freeze (user, 2027-01-01).
                                    if (introScreen.visible) {
                                        window.initialGridRevealPending = false
                                        return
                                    }
                                    if (settingsManager.libraryView !== "grid" || !window.visible)
                                        return
                                    if (gameGrid.width <= 0 || gameGrid.height <= 0) {
                                        restart()
                                        return
                                    }
                                    window.gridRevealToken += 1
                                    window.initialGridRevealPending = false
                                }
                            }
                            // Hidden while the sectioned All Platforms grid is shown;
                            // it still owns the model and the shared selection.
                            visible: (settingsManager.libraryView === "grid"
                                      && !window.sectionedLibraryGrid) || opacity > 0
                            opacity: settingsManager.libraryView === "grid"
                                && !window.sectionedLibraryGrid ? 1 : 0
                            Behavior on opacity {
                                enabled: !settingsManager.reducedMotion
                                NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                            }
                            clip: true
                            // Keep drag gestures disabled; mouse-wheel scrolling is
                            // handled separately so pointer navigation does not interfere
                            // with keyboard/controller focus movement.
                            interactive: false
                            WheelHandler {
                                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                                onWheel: function(event) {
                                    if (settingsManager.libraryView !== "grid"
                                            || gameGrid.contentHeight <= gameGrid.height) {
                                        event.accepted = true
                                        return
                                    }

                                    // Use precise trackpad deltas when available. Standard
                                    // mouse wheels report 120 units per notch, so translate
                                    // those into a comfortable fraction of one grid row.
                                    const delta = event.pixelDelta.y !== 0
                                        ? event.pixelDelta.y
                                        : (event.angleDelta.y / 120)
                                            * gameGrid.cellHeight * 0.85
                                    const maxContentY = Math.max(
                                        0, gameGrid.contentHeight - gameGrid.height)
                                    gameGrid.contentY = Math.max(0, Math.min(
                                        maxContentY, gameGrid.contentY - delta))
                                    event.accepted = true
                                }
                            }
                            // Keep scaled cards and their focus glow inside the viewport,
                            // including the first and last rows.
                            // Combined with the outer layout gap, this produces
                            // an 8 / 10 / 16 px heading-to-card gap by density.
                            // The focused card scales slightly and its focus ring sits
                            // outside the artwork, so leave room for both in the first
                            // and last rows.
                            topMargin: 16
                            // Plus the fade, so the last row can come up clear of it.
                            bottomMargin: 18 + window.libraryFade
                            // Keep card widths fixed for each density. Center the complete
                            // column block with equal outer margins; GridView keeps a
                            // partially filled final row aligned to the first column.
                            readonly property real targetCardWidth: Math.round(270 * window.cardScale)
                            readonly property real gridCellWidth: targetCardWidth + 14
                            // Room left of the first column for the selected card, which
                            // grows 3.5% and draws its focus ring 7 px outside the art
                            // (about 13 px at Spacious). It matches the 14 px every cell
                            // leaves on its right, so the block stays centered.
                            readonly property real edgeInset: 14
                            readonly property int responsiveColumns:
                                Math.max(1, Math.floor(Math.max(0, parent.width - 16 - edgeInset)
                                    / Math.max(1, gridCellWidth)))
                            // Keep 4K and ultrawide grids visually balanced instead of
                            // allowing the full width to become an excessive number of
                            // columns. Each card size has its own cap so smaller cards
                            // still add columns: Compact 10, Comfortable 8, Spacious 6.
                            // Smaller reference resolutions retain their natural count.
                            readonly property int wideScreenColumnCap: 8
                            readonly property int visibleColumns:
                                parent.width >= 3000
                                    ? Math.min(wideScreenColumnCap, responsiveColumns)
                                    : responsiveColumns
                            function logGridGeometry(reason) {
                                console.debug("[Grid Geometry]", reason,
                                    "cardScale:", window.cardScale,
                                    "viewport:", parent.width, "x", parent.height,
                                    "grid:", width, "x", height,
                                    "targetCardWidth:", targetCardWidth,
                                    "cellWidth:", cellWidth,
                                    "responsiveColumns:", responsiveColumns,
                                    "visibleColumns:", visibleColumns,
                                    "leftMargin:", leftMargin,
                                    "rightMargin:", rightMargin)
                            }
                            Component.onCompleted: Qt.callLater(function() {
                                gameGrid.logGridGeometry("completed")
                            })
                            Connections {
                                target: settingsManager
                                function onLibraryDensityChanged() {
                                    Qt.callLater(function() {
                                        gameGrid.logGridGeometry("density changed")
                                    })
                                }
                            }
                            leftMargin: edgeInset
                            rightMargin: 0
                            cellWidth: gridCellWidth
                            // Artwork-forward cards: the cover art is the card. The
                            // artwork area takes the frame shape of the selected
                            // platform (N64 7:5, PS1 1:1, disc cases 5:7). With All
                            // Platforms it uses the tallest shape (5:7), and each cover
                            // sits in its own platform frame on a shared bottom edge so
                            // the captions line up.
                            readonly property real gridFrameRatio: {
                                if (!window.showsEverySystem
                                        && ArtworkLayout.platformAspectRatio(selectedPlatform) > 0)
                                    return LibraryGridLayout.gridFrameRatio(selectedPlatform)
                                return 5 / 7
                            }
                            readonly property real gridArtworkHeight:
                                Math.round(targetCardWidth / gridFrameRatio)
                            // Two caption lines (title and status) plus spacing,
                            // scaled with the user's font size preference.
                            readonly property real gridCaptionHeight:
                                Math.ceil(12 + 38 * theme.fontScale)
                            readonly property real gridCardHeight:
                                gridArtworkHeight + gridCaptionHeight
                            cellHeight: gridCardHeight + 14
                            // Window-level shortcuts own directional movement so
                            // keyboard input cannot be processed twice by the view.
                            keyNavigationEnabled: false
                            // One entry per game, replaced only when games are added,
                            // removed or reordered; the cards read their data from
                            // window.libraryGames, so a new cover or match updates
                            // them in place instead of remaking every card.
                            model: window.libraryOrder
                            delegate: Item {
                                id: gameTile
                                required property int index
                                readonly property var game: window.libraryGames[index] || ({})
                                readonly property string title: game.title || ""
                                readonly property string platform: game.platform || ""
                                readonly property string path: game.path || ""
                                readonly property string artworkPath: game.artworkPath || ""
                                readonly property string metadataTitle: game.metadataTitle || ""
                                readonly property string metadataOverview: game.metadataOverview || ""
                                readonly property string metadataReleaseDate: game.metadataReleaseDate || ""
                                readonly property string metadataRating: game.metadataRating || ""
                                readonly property var screenshots: game.screenshots || []
                                readonly property int id: game.id || 0
                                property int gameId: id
                                // Begin the initial Grid presentation hidden so
                                // delegates cannot flash fully visible before the
                                // startup reveal token triggers their animation.
                                property real revealOpacity:
                                    window.initialGridRevealPending
                                        && settingsManager.libraryView === "grid" ? 0 : 1
                                property real revealScale:
                                    window.initialGridRevealPending
                                        && settingsManager.libraryView === "grid" ? 0.94 : 1
                                property real revealOffsetY:
                                    window.initialGridRevealPending
                                        && settingsManager.libraryView === "grid" ? 26 : 0
                                // Worked out when the reveal starts (from the card's
                                // laid-out position, as the column count changes with the
                                // window), not kept up to date while scrolling.
                                property int revealDelayMs: 0
                                function revealDelay() {
                                    const pitchY = Math.max(1, gameGrid.cellHeight)
                                    const row = Math.round((gameTile.y - gameGrid.topMargin) / pitchY)
                                    const column = Math.round((gameTile.x - gameGrid.leftMargin)
                                        / Math.max(1, gameGrid.cellWidth))
                                    const bottomRow = Math.floor(
                                        (gameGrid.contentY + gameGrid.height - gameGrid.topMargin) / pitchY)
                                    if (!isFinite(row) || !isFinite(column) || !isFinite(bottomRow))
                                        return 0
                                    const delay = Math.max(0, bottomRow - row) * 115
                                        + Math.max(0, column) * 38
                                    return isFinite(delay) ? Math.max(0, Math.round(delay)) : 0
                                }
                                // A delegate must never remain transparent if an animation
                                // is interrupted by a model/layout change during startup.
                                Timer {
                                    id: revealFailsafeTimer
                                    interval: Math.max(1200, gameTile.revealDelayMs + 900)
                                    repeat: false
                                    onTriggered: {
                                        if (gameTile.revealOpacity < 1) {
                                            gameTile.revealOpacity = 1
                                            gameTile.revealScale = 1
                                            gameTile.revealOffsetY = 0
                                            revealAnimation.stop()
                                        }
                                    }
                                }
                                // Grid cards are taller than List rows, so use a
                                // broader, eased fade to keep fast scrolling natural.
                                // Smoothstep avoids the linear, abrupt-looking opacity
                                // change while preserving full opacity in the center.
                                // An edge fades cards only when more of the grid lies past
                                // it (as in List view): at the very top or bottom the first
                                // or last row is solid, the fade growing over 240 px scrolled.
                                readonly property real scrolledFromTop: gameGrid.contentY
                                    - (gameGrid.originY - gameGrid.topMargin)
                                readonly property real scrollLeftToEnd: gameGrid.originY + gameGrid.contentHeight
                                    + gameGrid.bottomMargin - (gameGrid.contentY + gameGrid.height)
                                readonly property real scrollEdgeDistance: Math.min(
                                    gameTile.y + gameTile.height / 2 - gameGrid.contentY
                                        + Math.max(0, 240 - scrolledFromTop),
                                    gameGrid.contentY + gameGrid.height
                                        - (gameTile.y + gameTile.height / 2)
                                        + Math.max(0, 240 - scrollLeftToEnd))
                                readonly property real scrollEdgeProgress: settingsManager.reducedMotion
                                    ? 1
                                    : Math.max(0, Math.min(1, scrollEdgeDistance / 240))
                                readonly property real scrollEdgeEase:
                                    scrollEdgeProgress * scrollEdgeProgress
                                    * (3 - 2 * scrollEdgeProgress)
                                readonly property real scrollEdgeOpacity:
                                    settingsManager.reducedMotion ? 1
                                    : 0.18 + 0.82 * scrollEdgeEase
                                opacity: revealOpacity * scrollEdgeOpacity
                                transform: [
                                    Scale {
                                        origin.x: gameTile.width / 2
                                        origin.y: gameTile.height / 2
                                        xScale: gameTile.revealScale
                                        yScale: gameTile.revealScale
                                    },
                                    Translate {
                                        y: gameTile.revealOffsetY
                                    }
                                ]

                                Connections {
                                    target: window
                                    function onGridRevealTokenChanged() {
                                        if (settingsManager.libraryView !== "grid")
                                            return
                                        if (settingsManager.reducedMotion) {
                                            revealFailsafeTimer.stop()
                                            gameTile.revealOpacity = 1
                                            gameTile.revealScale = 1
                                            gameTile.revealOffsetY = 0
                                            return
                                        }
                                        gameTile.revealDelayMs = gameTile.revealDelay()
                                        gameTile.revealOpacity = 0
                                        gameTile.revealScale = 0.94
                                        gameTile.revealOffsetY = 26
                                        revealFailsafeTimer.restart()
                                        revealAnimation.restart()
                                    }
                                }

                                SequentialAnimation {
                                    id: revealAnimation
                                    PauseAnimation {
                                        // Reveal the bottom row first, then work upward.
                                        // Cards within each row follow from left to right.
                                        duration: gameTile.revealDelayMs
                                    }
                                    ParallelAnimation {
                                        NumberAnimation {
                                            target: gameTile
                                            property: "revealOpacity"
                                            to: 1
                                            duration: 460
                                            easing.type: Easing.OutCubic
                                        }
                                        NumberAnimation {
                                            target: gameTile
                                            property: "revealScale"
                                            to: 1
                                            duration: 520
                                            easing.type: Easing.OutCubic
                                        }
                                        NumberAnimation {
                                            target: gameTile
                                            property: "revealOffsetY"
                                            to: 0
                                            duration: 520
                                            easing.type: Easing.OutCubic
                                        }
                                    }
                                    onFinished: revealFailsafeTimer.stop()
                                }

                                Component.onCompleted: {
                                    if (window.initialGridRevealPending
                                            && settingsManager.libraryView === "grid")
                                        revealFailsafeTimer.start()
                                }

                                readonly property bool highlighted:
                                    tileMouse.containsMouse || gameTile.GridView.isCurrentItem
                                function openDetails() {
                                    window.selectedGame = {
                                        id: gameTile.gameId,
                                        title: gameTile.title,
                                        platform: gameTile.platform,
                                        path: gameTile.path,
                                        artworkPath: gameTile.artworkPath,
                                        screenshots: gameTile.screenshots,
                                        metadataTitle: gameTile.metadataTitle,
                                        metadataOverview: gameTile.metadataOverview,
                                        metadataReleaseDate: gameTile.metadataReleaseDate,
                                        metadataRating: gameTile.metadataRating
                                    }
                                    gameDetailsPopup.open()
                                }
                                width: gameGrid.cellWidth - 14
                                height: gameGrid.cellHeight - 14
                                focus: GridView.isCurrentItem
                                z: GridView.isCurrentItem ? 2 : 1
                                // The focused cover grows inside LibraryCoverCard; the
                                // card keeps its size so titles line up.

                                // This grid stays loaded behind the other views (it
                                // holds the shared selection), so its covers are built
                                // only while it shows.
                                Loader {
                                    anchors.fill: parent
                                    active: gameGrid.visible
                                    sourceComponent: LibraryCoverCard {
                                        title: gameTile.title
                                        platform: gameTile.platform
                                        artworkPath: gameTile.artworkPath
                                        metadataTitle: gameTile.metadataTitle
                                        artworkHeight: gameGrid.gridArtworkHeight
                                        focused: gameTile.GridView.isCurrentItem
                                        hovered: tileMouse.containsMouse
                                        reducedMotion: settingsManager.reducedMotion
                                        themeTokens: theme
                                        installedProjectIds: window.installedLauncherProjectIds
                                    }
                                }

                                MouseArea {
                                    id: tileMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onEntered: {
                                        if (!window.notePointer(mapToItem(null, mouseX, mouseY)))
                                            return
                                        gameGrid.currentIndex = gameTile.index
                                    }
                                    onClicked: {
                                        gameGrid.currentIndex = gameTile.index
                                        gameTile.openDetails()
                                    }
                                }

                                Keys.onReturnPressed: gameTile.openDetails()
                                Keys.onEnterPressed: gameTile.openDetails()
                            }
                            ScrollBar.vertical: ScrollBar {
                                policy: ScrollBar.AlwaysOff
                            }
                        }

                        // All Platforms Grid: one section per platform, each with a
                        // header and its own row height (N64 7:5, PS1 1:1, disc
                        // cases 5:7). Geometry and navigation come from
                        // LibraryGridLayout.js. Selection is gameGrid.currentIndex.
                        Flickable {
                            id: sectionedGrid
                            // Fades out over its last libraryFade pixels, above the
                            // hint bar (shaders/bottomfade.frag).
                            layer.enabled: visible && height > 0
                            layer.samples: windowSamplesAtStart
                            layer.effect: ShaderEffect {
                                property real fadeFraction: window.libraryFade / Math.max(1, height)
                                fragmentShader: "qrc:/shaders/bottomfade.frag.qsb"
                            }
                            // Screen readers: say which game is selected as it changes.
                            Accessible.role: Accessible.List
                            Accessible.name: window.focusedGameAnnouncement
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: gameGrid.hintBarClearance
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: gameGrid.width
                            visible: window.sectionedLibraryGrid || opacity > 0
                            opacity: window.sectionedLibraryGrid ? 1 : 0
                            Behavior on opacity {
                                enabled: !settingsManager.reducedMotion
                                NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                            }
                            clip: true
                            // Pointer drags are disabled as in the Grid; the mouse
                            // wheel is handled below.
                            interactive: false
                            contentWidth: width
                            contentHeight: layout.contentHeight
                            boundsBehavior: Flickable.StopAtBounds

                            readonly property int columns: Math.max(1, gameGrid.visibleColumns)
                            readonly property real cardWidth: gameGrid.targetCardWidth
                            readonly property real cellWidth: gameGrid.gridCellWidth
                            // Header text sits just above its covers (it was centered in
                            // a taller header, leaving a gap); more space goes above it.
                            readonly property real headerHeight: Math.ceil(36 * theme.fontScale)
                            readonly property var layout: LibraryGridLayout.layoutSections(
                                LibraryGridLayout.buildSections(window.libraryOrder), {
                                    columns: columns,
                                    cardWidth: cardWidth,
                                    gap: 14,
                                    captionHeight: gameGrid.gridCaptionHeight,
                                    headerHeight: headerHeight,
                                    // Room between the systems' panels.
                                    sectionSpacing: 54,
                                    topMargin: gameGrid.topMargin,
                                    bottomMargin: gameGrid.bottomMargin
                                })

                            function positionAtIndex(index) {
                                const rect = LibraryGridLayout.cardRect(
                                    layout.sections, columns, cellWidth, cardWidth,
                                    headerHeight, index)
                                contentY = LibraryGridLayout.contentYForCard(
                                    rect, contentY, height, contentHeight,
                                    gameGrid.topMargin, gameGrid.bottomMargin)
                            }

                            // Keep the scroll position valid when the library,
                            // search results, or card size change.
                            onLayoutChanged: contentY = Math.max(0, Math.min(
                                contentY, Math.max(0, contentHeight - height)))

                            Keys.onReturnPressed: window.openLibraryGameDetails(
                                window.libraryGames[Math.max(0, gameGrid.currentIndex)])
                            Keys.onEnterPressed: window.openLibraryGameDetails(
                                window.libraryGames[Math.max(0, gameGrid.currentIndex)])

                            WheelHandler {
                                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                                onWheel: function(event) {
                                    if (!window.sectionedLibraryGrid
                                            || sectionedGrid.contentHeight <= sectionedGrid.height) {
                                        event.accepted = true
                                        return
                                    }
                                    const delta = event.pixelDelta.y !== 0
                                        ? event.pixelDelta.y
                                        : (event.angleDelta.y / 120)
                                            * gameGrid.cellHeight * 0.85
                                    const maxContentY = Math.max(
                                        0, sectionedGrid.contentHeight - sectionedGrid.height)
                                    sectionedGrid.contentY = Math.max(0, Math.min(
                                        maxContentY, sectionedGrid.contentY - delta))
                                    event.accepted = true
                                }
                            }

                            Repeater {
                                // Cards exist only while this view shows. The model is
                                // the number of sections rather than the sections, so
                                // a new card size or column count moves the cards that
                                // are there instead of making every one again.
                                model: window.sectionedLibraryGrid ? sectionedGrid.layout.sections.length : 0
                                delegate: Item {
                                    id: gridSection
                                    required property int index
                                    readonly property var modelData: sectionedGrid.layout.sections[index]
                                        || ({ platform: "", count: 0, start: 0, top: 0, height: 0,
                                              rowPitch: 1, cardHeight: 0, artworkHeight: 0 })
                                    // Inset like the single-system grid, so the selected
                                    // card's ring isn't clipped and headers line up with cards.
                                    x: gameGrid.edgeInset
                                    y: modelData.top
                                    width: sectionedGrid.width - gameGrid.edgeInset
                                    height: modelData.height
                                    // Rows on screen or within a screen of it. These change
                                    // only when a row crosses that line, so scrolling doesn't
                                    // make every card in the library check itself again.
                                    readonly property real rowPitch: Math.max(1, modelData.rowPitch)
                                    readonly property int firstNearRow: Math.floor(
                                        (sectionedGrid.contentY - sectionedGrid.height
                                            - y - sectionedGrid.headerHeight - modelData.cardHeight)
                                        / rowPitch)
                                    readonly property int lastNearRow: Math.floor(
                                        (sectionedGrid.contentY + 2 * sectionedGrid.height
                                            - y - sectionedGrid.headerHeight)
                                        / rowPitch)

                                    // One nearly solid panel per system, with the cover rim as a fine outline
                                    // and a soft shadow, like the List preview (mockup Grid-Touch-Ups,
                                    // option C, user 2026-12-31): titles no longer sit on the moving scene.
                                    Rectangle {
                                        x: -14
                                        y: -14
                                        width: sectionedGrid.columns * sectionedGrid.cellWidth - 14 + 28
                                        height: gridSection.modelData.height + 14 + 18
                                        radius: theme.radiusLarge
                                        color: Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.88)
                                        border.width: 1
                                        border.color: theme.coverRim
                                    }

                                    Row {
                                        id: sectionHeader
                                        height: sectionedGrid.headerHeight
                                        spacing: 10
                                        Label {
                                            id: sectionHeaderTitle
                                            anchors.bottom: parent.bottom
                                            anchors.bottomMargin: 8
                                            text: window.platformDisplayName(gridSection.modelData.platform)
                                            color: theme.textPrimary
                                            font.pixelSize: 20 * theme.fontScale
                                            font.bold: true
                                        }
                                        Label {
                                            anchors.baseline: sectionHeaderTitle.baseline
                                            text: gridSection.modelData.count
                                                + (gridSection.modelData.count === 1 ? " game" : " games")
                                            color: theme.textMuted
                                            font.pixelSize: 13 * theme.fontScale
                                        }
                                    }

                                    Repeater {
                                        model: gridSection.modelData.count
                                        // An empty spot per game; the card itself is built
                                        // only while it's on screen or near it.
                                        delegate: Item {
                                            id: sectionCard
                                            required property int index
                                            readonly property int gameIndex:
                                                gridSection.modelData.start + index
                                            readonly property int row:
                                                Math.floor(index / sectionedGrid.columns)
                                            readonly property int column:
                                                index % sectionedGrid.columns
                                            readonly property bool isCurrent:
                                                gameGrid.currentIndex === gameIndex
                                            readonly property bool nearView: sectionedGrid.visible
                                                && row >= gridSection.firstNearRow
                                                && row <= gridSection.lastNearRow
                                            x: column * sectionedGrid.cellWidth
                                            y: sectionedGrid.headerHeight
                                                + row * gridSection.modelData.rowPitch
                                            width: sectionedGrid.cardWidth
                                            height: gridSection.modelData.cardHeight
                                            visible: nearView
                                            z: isCurrent ? 2 : 1
                                            // The focused cover grows inside LibraryCoverCard;
                                            // the card itself keeps its size so titles line up.

                                            Loader {
                                                anchors.fill: parent
                                                active: sectionCard.nearView
                                                sourceComponent: sectionCardContent
                                            }

                                            Component {
                                                id: sectionCardContent
                                                Item {
                                                    id: sectionCardBody
                                                    readonly property var game: window.libraryGames
                                                        ? window.libraryGames[sectionCard.gameIndex] : null
                                                    readonly property real contentTop: gridSection.y + sectionCard.y
                                                    // Same edge fade as the Grid: smoothstep on the
                                                    // card center's distance from the viewport edges.
                                                    // Edges fade only with more grid past them (as
                                                    // the single-system Grid and List view do).
                                                    readonly property real scrollEdgeDistance: Math.min(
                                                        contentTop + height / 2 - sectionedGrid.contentY
                                                            + Math.max(0, 240 - sectionedGrid.contentY),
                                                        sectionedGrid.contentY + sectionedGrid.height
                                                            - (contentTop + height / 2)
                                                            + Math.max(0, 240 - (sectionedGrid.contentHeight
                                                                - sectionedGrid.contentY - sectionedGrid.height)))
                                                    readonly property real scrollEdgeProgress:
                                                        settingsManager.reducedMotion ? 1
                                                        : Math.max(0, Math.min(1, scrollEdgeDistance / 240))
                                                    readonly property real scrollEdgeOpacity:
                                                        settingsManager.reducedMotion ? 1
                                                        : 0.18 + 0.82 * scrollEdgeProgress * scrollEdgeProgress
                                                            * (3 - 2 * scrollEdgeProgress)

                                                    // Startup / view-switch reveal, matching the Grid:
                                                    // bottom visible rows first, then upward, left to right.
                                                    property real revealOpacity:
                                                        window.initialGridRevealPending
                                                            && window.sectionedLibraryGrid ? 0 : 1
                                                    property real revealScale:
                                                        window.initialGridRevealPending
                                                            && window.sectionedLibraryGrid ? 0.94 : 1
                                                    property real revealOffsetY:
                                                        window.initialGridRevealPending
                                                            && window.sectionedLibraryGrid ? 26 : 0
                                                    // Worked out when the reveal starts, not kept up
                                                    // to date while scrolling.
                                                    property int revealDelayMs: 0
                                                    function revealDelay() {
                                                        const viewportBottom = sectionedGrid.contentY + sectionedGrid.height
                                                        const rowsFromBottom = Math.max(0, Math.floor(
                                                            (viewportBottom - contentTop - height)
                                                            / gridSection.rowPitch))
                                                        const delay = rowsFromBottom * 115 + sectionCard.column * 38
                                                        return isFinite(delay) ? Math.max(0, Math.round(delay)) : 0
                                                    }
                                                    opacity: revealOpacity * scrollEdgeOpacity
                                                    transform: Translate { y: sectionCardBody.revealOffsetY }

                                                    Timer {
                                                        id: sectionRevealFailsafe
                                                        interval: Math.max(1200, sectionCardBody.revealDelayMs + 900)
                                                        repeat: false
                                                        onTriggered: {
                                                            if (sectionCardBody.revealOpacity < 1) {
                                                                sectionRevealAnimation.stop()
                                                                sectionCardBody.revealOpacity = 1
                                                                sectionCardBody.revealScale = 1
                                                                sectionCardBody.revealOffsetY = 0
                                                            }
                                                        }
                                                    }
                                                    Connections {
                                                        target: window
                                                        function onGridRevealTokenChanged() {
                                                            if (!window.sectionedLibraryGrid)
                                                                return
                                                            if (settingsManager.reducedMotion) {
                                                                sectionRevealFailsafe.stop()
                                                                sectionCardBody.revealOpacity = 1
                                                                sectionCardBody.revealScale = 1
                                                                sectionCardBody.revealOffsetY = 0
                                                                return
                                                            }
                                                            sectionCardBody.revealDelayMs = sectionCardBody.revealDelay()
                                                            sectionCardBody.revealOpacity = 0
                                                            sectionCardBody.revealScale = 0.94
                                                            sectionCardBody.revealOffsetY = 26
                                                            sectionRevealFailsafe.restart()
                                                            sectionRevealAnimation.restart()
                                                        }
                                                    }
                                                    SequentialAnimation {
                                                        id: sectionRevealAnimation
                                                        PauseAnimation { duration: sectionCardBody.revealDelayMs }
                                                        ParallelAnimation {
                                                            NumberAnimation {
                                                                target: sectionCardBody; property: "revealOpacity"
                                                                to: 1; duration: 460; easing.type: Easing.OutCubic
                                                            }
                                                            NumberAnimation {
                                                                target: sectionCardBody; property: "revealScale"
                                                                to: 1; duration: 520; easing.type: Easing.OutCubic
                                                            }
                                                            NumberAnimation {
                                                                target: sectionCardBody; property: "revealOffsetY"
                                                                to: 0; duration: 520; easing.type: Easing.OutCubic
                                                            }
                                                        }
                                                        onFinished: sectionRevealFailsafe.stop()
                                                    }
                                                    Component.onCompleted: {
                                                        if (window.initialGridRevealPending
                                                                && window.sectionedLibraryGrid)
                                                            sectionRevealFailsafe.start()
                                                    }

                                                    LibraryCoverCard {
                                                        anchors.fill: parent
                                                        scale: sectionCardBody.revealScale
                                                        title: sectionCardBody.game ? sectionCardBody.game.title : ""
                                                        platform: sectionCardBody.game ? sectionCardBody.game.platform : ""
                                                        artworkPath: sectionCardBody.game
                                                            ? sectionCardBody.game.artworkPath || "" : ""
                                                        metadataTitle: sectionCardBody.game && sectionCardBody.game.metadataTitle
                                                            ? sectionCardBody.game.metadataTitle : ""
                                                        artworkHeight: gridSection.modelData.artworkHeight
                                                        focused: sectionCard.isCurrent
                                                        hovered: sectionCardMouse.containsMouse
                                                        reducedMotion: settingsManager.reducedMotion
                                                        themeTokens: theme
                                                        installedProjectIds: window.installedLauncherProjectIds
                                                    }

                                                    MouseArea {
                                                        id: sectionCardMouse
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                        onEntered: {
                                                            if (!window.notePointer(mapToItem(null, mouseX, mouseY)))
                                                                return
                                                            gameGrid.currentIndex = sectionCard.gameIndex
                                                        }
                                                        onClicked: {
                                                            gameGrid.currentIndex = sectionCard.gameIndex
                                                            window.openLibraryGameDetails(sectionCardBody.game)
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Shelves view: a spotlight panel for the selected game, then
                        // one horizontal shelf per platform. Cards share a height per
                        // card size; each width follows the platform's box shape.
                        // Selection is gameGrid.currentIndex; navigation comes from
                        // LibraryGridLayout.moveShelfIndex.
                        Item {
                            id: shelvesView
                            anchors.fill: parent
                            anchors.bottomMargin: gameGrid.hintBarClearance
                            visible: settingsManager.libraryView === "shelves" || opacity > 0
                            opacity: settingsManager.libraryView === "shelves" ? 1 : 0
                            Behavior on opacity {
                                enabled: !settingsManager.reducedMotion
                                NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                            }

                            readonly property var sections:
                                LibraryGridLayout.buildSections(window.libraryOrder)
                            // Last focused card per shelf: { platform: localIndex }.
                            property var shelfMemory: ({})
                            // Glides to a new card size, as the Carousel's cards do
                            // (each shelf is one row, so nothing jumps between rows).
                            property real cardHeight: Math.round(190 * window.cardScale)
                            Behavior on cardHeight {
                                enabled: !settingsManager.reducedMotion && settingsManager.libraryView === "shelves"
                                NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
                            }
                            readonly property real headerHeight: Math.ceil(34 * theme.fontScale)
                            // Room for the focus ring and the focused card's scale.
                            readonly property real cardPadding: 14
                            // "Installed" is a tick on the cover's corner now, so only a
                            // little room under the covers for the panel's edge.
                            readonly property real captionHeight: 2
                            readonly property real rowHeight:
                                headerHeight + cardHeight + cardPadding * 2 + captionHeight
                            // Room between the shelves' panels, so the scene shows between them.
                            readonly property real rowSpacing: 16
                            readonly property var currentGame: {
                                const games = window.libraryGames || []
                                if (games.length === 0)
                                    return null
                                return games[Math.max(0, Math.min(games.length - 1, gameGrid.currentIndex))]
                            }

                            Connections {
                                target: gameGrid
                                function onCurrentIndexChanged() {
                                    const s = LibraryGridLayout.sectionIndexOf(
                                        shelvesView.sections, gameGrid.currentIndex)
                                    if (s < 0)
                                        return
                                    const memory = Object.assign({}, shelvesView.shelfMemory)
                                    memory[shelvesView.sections[s].platform] =
                                        gameGrid.currentIndex - shelvesView.sections[s].start
                                    shelvesView.shelfMemory = memory
                                }
                            }
                            onSectionsChanged: shelfMemory = ({})

                            function focusShelves() {
                                gameGrid.currentIndex = Math.max(0, gameGrid.currentIndex)
                                shelvesFlick.forceActiveFocus()
                                positionAtIndex(gameGrid.currentIndex)
                            }
                            function focusSpotlight() {
                                const target = spotlightPlayButton.visible
                                    ? spotlightPlayButton : spotlightDetailsButton
                                target.forceActiveFocus()
                            }
                            function positionAtIndex(index) {
                                const s = LibraryGridLayout.sectionIndexOf(sections, index)
                                if (s < 0)
                                    return
                                // Whole shelves only: the view moves to a shelf's start, so
                                // none is left cut off under the spotlight (user, 2027-01-01).
                                const pitch = rowHeight + rowSpacing
                                shelvesFlick.contentY = LibraryGridLayout.snapToRowStart(
                                    LibraryGridLayout.contentYForRow(
                                        s * pitch, rowHeight,
                                        shelvesFlick.contentY, shelvesFlick.height,
                                        shelvesFlick.contentHeight),
                                    pitch, Math.max(0, shelvesFlick.contentHeight - shelvesFlick.height))
                                const row = shelfRepeater.itemAt(s)
                                if (row)
                                    row.showCover(index - sections[s].start)
                            }

                            // A soft shadow under the panel, so it sits above any background
                            // (mockup Preview-Panels-Framed, user 2026-12-31).
                            Rectangle {
                                id: shelvesSpotlightShadowSource
                                x: shelvesSpotlight.x
                                y: shelvesSpotlight.y
                                width: shelvesSpotlight.width
                                height: shelvesSpotlight.height
                                radius: shelvesSpotlight.radius
                                color: "black"
                                visible: false
                            }
                            MultiEffect {
                                source: shelvesSpotlightShadowSource
                                anchors.fill: shelvesSpotlightShadowSource
                                visible: shelvesSpotlight.visible
                                opacity: shelvesSpotlight.opacity
                                shadowEnabled: true
                                shadowColor: Qt.rgba(theme.coverShadow.r, theme.coverShadow.g,
                                                     theme.coverShadow.b, theme.coverShadow.a * 0.75)
                                shadowBlur: 1.0
                                blurMax: 40
                                shadowVerticalOffset: 14
                                autoPaddingEnabled: true
                            }

                            // Spotlight panel.
                            Rectangle {
                                id: shelvesSpotlight
                                anchors.top: parent.top
                                anchors.topMargin: 8
                                anchors.left: parent.left
                                anchors.right: parent.right
                                height: Math.round(Math.max(220, Math.min(300, shelvesView.height * 0.34)))
                                radius: theme.radiusLarge
                                color: theme.sidebarBackground
                                clip: true

                                readonly property var game: shelvesView.currentGame
                                // The game's default launcher, as the List preview and Play use.
                                readonly property var project: window.libraryGameProject(game)
                                readonly property bool installed: project !== null
                                    && window.installedLauncherProjectIds[project.id] === true
                                readonly property bool running: project !== null
                                    && window.runningLaunchers[project.id] === true

                                // The edge rim around the whole panel, with a faint highlight along its
                                // top (as on the Game Details cover), drawn over its contents.
                                Rectangle {
                                    anchors.fill: parent
                                    z: 50
                                    radius: parent.radius
                                    color: "transparent"
                                    border.width: 1
                                    border.color: theme.coverRim
                                }
                                Rectangle {
                                    z: 50
                                    x: parent.radius
                                    y: 1
                                    width: parent.width - parent.radius * 2
                                    height: 1
                                    color: theme.coverHighlight
                                    opacity: 0.6
                                }

                                // The banner's background layers, cut to its rounded corners
                                // (clip alone cuts to a square).
                                Item {
                                    id: spotlightBackground
                                    anchors.fill: parent
                                    layer.enabled: true
                                    layer.effect: MultiEffect {
                                        maskEnabled: true
                                        maskSource: spotlightMask
                                        maskThresholdMin: 0.5
                                        maskSpreadAtMin: 1.0
                                    }

                                    // Plain panel: the cover-coloured wash across the right was
                                    // dropped with the List-style layout (user, 2027-01-01).
                                    Rectangle {
                                        anchors.fill: parent
                                        color: theme.sidebarBackground
                                    }
                                    // Light in the cover's colour, behind the cover.
                                    CoverTintGlow {
                                        anchors.fill: parent
                                        tint: window.coverTintFor(shelvesSpotlight.game)
                                        centerX: spotlightCover.x + spotlightCover.width / 2
                                        centerY: height * 0.4
                                        radius: Math.max(width * 0.45, height * 1.2)
                                    }
                                }
                                Item {
                                    id: spotlightMask
                                    anchors.fill: parent
                                    visible: false
                                    layer.enabled: true
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: shelvesSpotlight.radius
                                        color: "black"
                                    }
                                }

                                // The selected game's cover at its true shape, beside its
                                // title and description (as on Game Details and the List
                                // preview).
                                GameArtwork {
                                    id: spotlightCover
                                    anchors.left: parent.left
                                    anchors.leftMargin: 30
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: parent.height - 56
                                    width: Math.round(height * LibraryGridLayout.gridFrameRatio(
                                        shelvesSpotlight.game ? shelvesSpotlight.game.platform : ""))
                                    source: shelvesSpotlight.game ? shelvesSpotlight.game.artworkPath : ""
                                    platform: shelvesSpotlight.game ? shelvesSpotlight.game.platform : ""
                                    themeTokens: theme
                                    reducedMotion: settingsManager.reducedMotion
                                    frameMode: "platform"
                                    frameInset: 0
                                    showViewportBackground: false
                                    // The edge rim, so white covers (3DS, DS) keep an edge on light
                                    // pages and dark ones on dark pages (user, 2026-12-31).
                                    edgeRim: true
                                }

                                // Reads across like the List preview (mockup Shelves-Touch-Ups,
                                // option C): cover, then badges, title and buttons, then the
                                // description filling the right. On a narrow panel the
                                // description stays in the column, as before.
                                readonly property bool wideLayout: width >= 1100
                                ColumnLayout {
                                    id: spotlightInfo
                                    anchors.left: spotlightCover.right
                                    anchors.leftMargin: 28
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: shelvesSpotlight.wideLayout ? implicitHeight : parent.height - 60
                                    width: shelvesSpotlight.wideLayout
                                        ? Math.min(440, Math.round(parent.width * 0.3))
                                        : Math.min(760, parent.width - spotlightCover.width - 120)
                                    spacing: 8

                                    Row {
                                        spacing: 8
                                        Rectangle {
                                            height: 24
                                            width: spotlightPlatformLabel.implicitWidth + 20
                                            radius: 12
                                            color: Qt.rgba(theme.textPrimary.r, theme.textPrimary.g, theme.textPrimary.b, 0.12)
                                            Label {
                                                id: spotlightPlatformLabel
                                                anchors.centerIn: parent
                                                text: shelvesSpotlight.game
                                                    ? window.platformDisplayName(shelvesSpotlight.game.platform).toUpperCase() : ""
                                                color: theme.textPrimary
                                                font.pixelSize: 11 * theme.fontScale
                                                font.bold: true
                                                font.letterSpacing: 0.6
                                            }
                                        }
                                        Rectangle {
                                            visible: shelvesSpotlight.project !== null
                                            height: 24
                                            width: spotlightStatusLabel.implicitWidth + 20
                                            radius: 12
                                            color: shelvesSpotlight.installed
                                                ? Qt.rgba(theme.success.r, theme.success.g, theme.success.b, 0.16)
                                                : Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                                            Label {
                                                id: spotlightStatusLabel
                                                anchors.centerIn: parent
                                                text: !shelvesSpotlight.project ? ""
                                                    : shelvesSpotlight.project.name
                                                        + (shelvesSpotlight.installed ? " · Installed" : " · Available")
                                                color: shelvesSpotlight.installed ? theme.success : theme.accentHover
                                                font.pixelSize: 11 * theme.fontScale
                                                font.bold: true
                                            }
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: !shelvesSpotlight.game ? ""
                                            : (shelvesSpotlight.game.metadataTitle || shelvesSpotlight.game.title)
                                        color: theme.textPrimary
                                        font.pixelSize: (shelvesSpotlight.wideLayout ? 34 : 38) * theme.fontScale
                                        font.bold: true
                                        wrapMode: Text.WordWrap
                                        elide: Text.ElideRight
                                        // Two lines beside the description; one in the narrow layout.
                                        maximumLineCount: shelvesSpotlight.wideLayout ? 2 : 1
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        readonly property string year: shelvesSpotlight.game
                                            && shelvesSpotlight.game.metadataReleaseDate
                                            ? String(shelvesSpotlight.game.metadataReleaseDate).substring(0, 4) : ""
                                        readonly property string rating: shelvesSpotlight.game
                                            ? window.formatGameRating(shelvesSpotlight.game.metadataRating) : ""
                                        visible: text.length > 0
                                        text: [year, rating].filter(part => part.length > 0).join("  ·  ")
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                    }
                                    Label {
                                        visible: !shelvesSpotlight.wideLayout
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        text: shelvesSpotlight.game && shelvesSpotlight.game.metadataOverview
                                            ? shelvesSpotlight.game.metadataOverview : ""
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                        lineHeight: 1.15
                                        wrapMode: Text.WordWrap
                                        elide: Text.ElideRight
                                        maximumLineCount: 3
                                        verticalAlignment: Text.AlignTop
                                    }

                                    RowLayout {
                                        id: spotlightActions
                                        spacing: 10
                                        Button {
                                            id: spotlightPlayButton
// Dark text and icon on the accent, as on every accent fill: white was
                                            // hard to read on light accents like Emerald Pulse (user, 2026-12-31).
                                            palette.buttonText: enabled ? theme.accentText : theme.textPrimary
                                            icon.color: enabled ? theme.accentText : theme.textPrimary
                                            visible: shelvesSpotlight.installed
                                            enabled: !shelvesSpotlight.running
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            highlighted: true
                                            text: shelvesSpotlight.running ? "Running…" : "Play"
                                            icon.source: "qrc:/icons/play.svg"
                                            icon.width: 16
                                            icon.height: 16
                                            implicitHeight: 44
                                            Layout.preferredWidth: 130
                                            background: Rectangle {
                                                radius: height / 2
                                                color: spotlightPlayButton.enabled ? theme.accent : theme.controlBackground
                                                border.width: spotlightPlayButton.activeFocus ? 3 : 0
                                                border.color: theme.textPrimary
                                            }
                                            onClicked: {
                                                if (shelvesSpotlight.project)
                                                    window.launchSupportedGame(shelvesSpotlight.project.id, shelvesSpotlight.game)
                                            }
                                        }
                                        Button {
                                            id: spotlightDetailsButton
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            text: "Details"
                                            implicitHeight: 44
                                            Layout.preferredWidth: 120
                                            // A launcher to install: Details is the next step and
                                            // takes the accent, as in the List preview.
                                            readonly property bool leads: !shelvesSpotlight.installed
                                                && shelvesSpotlight.project !== null
                                            background: Rectangle {
                                                radius: height / 2
                                                color: spotlightDetailsButton.leads
                                                    ? (spotlightDetailsButton.hovered ? theme.accentHover : theme.accent)
                                                    : spotlightDetailsButton.hovered ? theme.controlHover : theme.controlBackground
                                                border.width: spotlightDetailsButton.activeFocus ? 3 : 0
                                                border.color: theme.textPrimary
                                            }
                                            onClicked: window.openLibraryGameDetails(shelvesView.currentGame)
                                        }
                                    }
                                }

                                // The description beside the title on a wide panel, as many
                                // lines as fit.
                                Label {
                                    visible: shelvesSpotlight.wideLayout && text.length > 0
                                    x: spotlightInfo.x + spotlightInfo.width + 36
                                    width: parent.width - x - 32
                                    height: Math.min(implicitHeight, parent.height - 56)
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: shelvesSpotlight.game && shelvesSpotlight.game.metadataOverview
                                        ? shelvesSpotlight.game.metadataOverview : ""
                                    color: theme.textSecondary
                                    font.pixelSize: 15 * theme.fontScale
                                    lineHeight: 1.2
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: Math.max(2, Math.floor((parent.height - 56) / (font.pixelSize * 1.65)))
                                    elide: Text.ElideRight
                                }

                            }

                            Flickable {
                                id: shelvesFlick
                                // Fades out over its last libraryFade pixels, above the
                                // hint bar (shaders/bottomfade.frag).
                                layer.enabled: visible && height > 0
                                layer.samples: windowSamplesAtStart
                                layer.effect: ShaderEffect {
                                    property real fadeFraction: window.libraryFade / Math.max(1, height)
                                    fragmentShader: "qrc:/shaders/bottomfade.frag.qsb"
                                }
                                // Screen readers: say which game is selected as it changes.
                                Accessible.role: Accessible.List
                                Accessible.name: window.focusedGameAnnouncement
                                anchors.top: shelvesSpotlight.bottom
                                anchors.topMargin: 14
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                clip: true
                                interactive: false
                                contentWidth: width
                                contentHeight: shelvesColumn.height + window.libraryFade
                                boundsBehavior: Flickable.StopAtBounds

                                Keys.onReturnPressed: window.openLibraryGameDetails(shelvesView.currentGame)
                                Keys.onEnterPressed: window.openLibraryGameDetails(shelvesView.currentGame)

                                // One handler for the whole area: vertical wheel movement
                                // scrolls the shelves; horizontal movement (tilt wheel or
                                // trackpad) scrolls the shelf under the pointer.
                                WheelHandler {
                                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                                    onWheel: function(event) {
                                        const dx = event.pixelDelta.x !== 0 ? event.pixelDelta.x
                                            : (event.angleDelta.x / 120) * shelvesView.cardHeight
                                        const dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y
                                            : (event.angleDelta.y / 120) * shelvesView.rowHeight * 0.6
                                        if (Math.abs(dx) > Math.abs(dy)) {
                                            const rowIndex = Math.floor((event.y + shelvesFlick.contentY)
                                                / (shelvesView.rowHeight + shelvesView.rowSpacing))
                                            const row = shelfRepeater.itemAt(rowIndex)
                                            // One whole cover per step, so none is left cut off.
                                            if (row && Math.abs(dx) >= 1)
                                                row.moveBy(dx > 0 ? -1 : 1)
                                        } else {
                                            const maxY = Math.max(0, shelvesFlick.contentHeight - shelvesFlick.height)
                                            shelvesFlick.contentY = Math.max(0, Math.min(maxY, shelvesFlick.contentY - dy))
                                        }
                                        event.accepted = true
                                    }
                                }

                                Column {
                                    id: shelvesColumn
                                    width: shelvesFlick.width
                                    spacing: shelvesView.rowSpacing

                                    Repeater {
                                        id: shelfRepeater
                                        model: settingsManager.libraryView === "shelves" ? shelvesView.sections : []
                                        delegate: Item {
                                            id: shelfRow
                                            required property var modelData
                                            required property int index
                                            property alias shelfList: shelfList
                                            readonly property real cardRatio:
                                                LibraryGridLayout.gridFrameRatio(modelData.platform)
                                            // Only whole covers (mockup Shelves-Row-Arrows, option B, user
                                            // 2027-01-01): a gutter at each end holds an arrow; `fit` covers
                                            // show from `firstVisible`, and the shelf slides by whole covers.
                                            readonly property real gutter: 56
                                            readonly property real cardWidth: Math.round(shelvesView.cardHeight * cardRatio)
                                            // The room between the gutters, and how many whole covers fit
                                            // with the usual 16 px between them.
                                            readonly property real coverRoom: width - gutter * 2 - shelvesView.cardPadding * 2
                                            readonly property int fit: Math.max(1, Math.floor((coverRoom + 16) / (cardWidth + 16)))
                                            readonly property bool overflows: modelData.count > fit
                                            // A long shelf spreads its covers across the whole room, so wide
                                            // covers (N64, SNES) don't leave a gap before the right arrow.
                                            readonly property real coverSpacing: overflows && fit > 1
                                                ? (coverRoom - fit * cardWidth) / (fit - 1) : 16
                                            readonly property real pitch: cardWidth + coverSpacing
                                            property int firstVisible: 0
                                            readonly property int lastFirst: Math.max(0, modelData.count - fit)
                                            onFitChanged: firstVisible = Math.min(firstVisible, lastFirst)
                                            onFirstVisibleChanged: shelfList.placeView()
                                            onPitchChanged: shelfList.placeView()
                                            function showCover(local) {
                                                firstVisible = LibraryGridLayout.shelfFirstVisible(
                                                    local, firstVisible, fit, modelData.count)
                                            }
                                            function moveBy(step) {
                                                firstVisible = Math.max(0, Math.min(lastFirst, firstVisible + step))
                                            }
                                            readonly property int currentLocal: gameGrid.currentIndex - modelData.start
                                            readonly property bool holdsCurrent: currentLocal >= 0 && currentLocal < modelData.count
                                            width: shelvesColumn.width
                                            height: shelvesView.rowHeight
                                            // Shelves on screen or within a screen of it load
                                            // their covers; the others wait until scrolled to.
                                            readonly property bool nearView:
                                                y + height > shelvesFlick.contentY - shelvesFlick.height
                                                && y < shelvesFlick.contentY + 2 * shelvesFlick.height
                                            // A shelf cut off at the top or bottom of the view (under
                                            // the hint bar) fades by how much of its covers is hidden,
                                            // so a partial shelf reads as "more below" rather than as
                                            // covers clipped by mistake. Fully shown shelves are solid.
                                            readonly property real coversTop: y + shelvesView.headerHeight
                                            readonly property real coversShown: Math.max(0, Math.min(1,
                                                Math.min(shelvesFlick.contentY + shelvesFlick.height - coversTop,
                                                         coversTop + shelvesView.cardHeight - shelvesFlick.contentY)
                                                / Math.max(1, shelvesView.cardHeight)))
                                            opacity: 0.25 + 0.75 * coversShown * coversShown * (3 - 2 * coversShown)

                                            // Each shelf on one nearly solid panel with the cover rim as a
                                            // fine outline, as the Grid's systems (mockup Shelves-Touch-Ups,
                                            // option C, user 2027-01-01): titles no longer sit on the scene.
                                            Rectangle {
                                                anchors.fill: parent
                                                radius: theme.radiusLarge
                                                color: Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.88)
                                                border.width: 1
                                                border.color: theme.coverRim
                                            }

                                            Row {
                                                x: shelfList.x + shelvesView.cardPadding
                                                y: 4
                                                height: shelvesView.headerHeight
                                                spacing: 10
                                                Label {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: window.platformDisplayName(shelfRow.modelData.platform)
                                                    color: theme.textPrimary
                                                    font.pixelSize: 19 * theme.fontScale
                                                    font.bold: true
                                                }
                                                Label {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: shelfRow.modelData.count
                                                        + (shelfRow.modelData.count === 1 ? " game" : " games")
                                                    color: theme.textMuted
                                                    font.pixelSize: 13 * theme.fontScale
                                                }
                                            }

                                            // Where you are on a long shelf, e.g. "4 of 19".
                                            Label {
                                                visible: shelfRow.overflows && shelfRow.holdsCurrent
                                                anchors.right: parent.right
                                                anchors.rightMargin: 18
                                                y: 4
                                                height: shelvesView.headerHeight
                                                verticalAlignment: Text.AlignVCenter
                                                text: (shelfRow.currentLocal + 1) + " of " + shelfRow.modelData.count
                                                color: theme.textMuted
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                            }

                                            // The arrows: lit when more games lie that way, dim at
                                            // the start or end; a click slides a shelf-width along.
                                            Repeater {
                                                model: shelfRow.overflows ? [-1, 1] : []
                                                delegate: Rectangle {
                                                    id: shelfArrow
                                                    required property int modelData
                                                    readonly property bool more: modelData < 0
                                                        ? shelfRow.firstVisible > 0
                                                        : shelfRow.firstVisible < shelfRow.lastFirst
                                                    width: 40
                                                    height: 40
                                                    radius: 20
                                                    x: modelData < 0 ? (shelfRow.gutter - width) / 2
                                                        : shelfRow.width - (shelfRow.gutter + width) / 2
                                                    y: shelfList.y + shelvesView.cardPadding + (shelvesView.cardHeight - height) / 2
                                                    color: more ? Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.96)
                                                        : "transparent"
                                                    border.width: 1
                                                    border.color: theme.coverRim
                                                    opacity: more ? 1.0 : 0.45
                                                    Behavior on opacity {
                                                        enabled: !settingsManager.reducedMotion
                                                        NumberAnimation { duration: 160 }
                                                    }
                                                    Label {
                                                        anchors.centerIn: parent
                                                        anchors.verticalCenterOffset: -2
                                                        text: shelfArrow.modelData < 0 ? "‹" : "›"
                                                        color: shelfArrow.more ? theme.accent : theme.textMuted
                                                        font.pixelSize: 30
                                                        font.bold: true
                                                    }
                                                    MouseArea {
                                                        anchors.fill: parent
                                                        enabled: shelfArrow.more
                                                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                                        onClicked: shelfRow.moveBy(shelfArrow.modelData * shelfRow.fit)
                                                    }
                                                    Accessible.role: Accessible.Button
                                                    Accessible.name: shelfArrow.modelData < 0 ? "Earlier games" : "More games"
                                                }
                                            }

                                            ListView {
                                                id: shelfList
                                                anchors.top: parent.top
                                                anchors.topMargin: shelvesView.headerHeight
                                                x: shelfRow.gutter
                                                // Exactly `fit` whole covers wide, with room for the focus ring.
                                                width: shelfRow.fit * shelfRow.pitch - spacing + shelvesView.cardPadding * 2
                                                spacing: shelfRow.coverSpacing
                                                height: shelvesView.cardHeight + shelvesView.cardPadding * 2
                                                    + shelvesView.captionHeight
                                                // Slides by whole covers (set, not bound: a list view may
                                                // move its own contentX, which would break a binding).
                                                function placeView() {
                                                    contentX = shelfRow.firstVisible * shelfRow.pitch - leftMargin
                                                }
                                                Component.onCompleted: placeView()
                                                onWidthChanged: placeView()
                                                Behavior on contentX {
                                                    enabled: !settingsManager.reducedMotion
                                                    NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
                                                }
                                                orientation: ListView.Horizontal
                                                leftMargin: shelvesView.cardPadding
                                                rightMargin: shelvesView.cardPadding
                                                clip: true
                                                interactive: false
                                                keyNavigationEnabled: false
                                                boundsBehavior: Flickable.StopAtBounds
                                                model: shelfRow.modelData.count

                                                delegate: Item {
                                                    id: shelfCard
                                                    required property int index
                                                    readonly property int gameIndex: shelfRow.modelData.start + index
                                                    readonly property var game: window.libraryGames
                                                        ? window.libraryGames[gameIndex] : null
                                                    readonly property bool isCurrent: gameGrid.currentIndex === gameIndex
                                                    width: shelfRow.cardWidth
                                                    height: shelfList.height
                                                    z: isCurrent ? 2 : 1

                                                    GameArtwork {
                                                        id: shelfCardArt
                                                        anchors.top: parent.top
                                                        anchors.topMargin: shelvesView.cardPadding
                                                        anchors.horizontalCenter: parent.horizontalCenter
                                                        width: parent.width
                                                        height: shelvesView.cardHeight
                                                        // The focused cover grows from its bottom edge, so
                                                        // the line under it stays put.
                                                        transformOrigin: Item.Bottom
                                                        scale: shelfCard.isCurrent ? 1.05 : 1.0
                                                        Behavior on scale {
                                                            enabled: !settingsManager.reducedMotion
                                                            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                                                        }
                                                        source: shelfCard.game && shelfRow.nearView
                                                            ? shelfCard.game.artworkPath : ""
                                                        platform: shelfCard.game ? shelfCard.game.platform : ""
                                                        placeholderTitle: shelfCard.game ? (shelfCard.game.metadataTitle || shelfCard.game.title) : ""
                                                        highlighted: shelfCard.isCurrent || shelfCardMouse.containsMouse
                                                        focused: shelfCard.isCurrent
                                                        hovered: shelfCardMouse.containsMouse
                                                        reducedMotion: settingsManager.reducedMotion
                                                        themeTokens: theme
                                                        frameMode: "platform"
                                                        frameInset: 0
                                                        showViewportBackground: false
                                                        showFocusRing: true
                                                        // The edge rim and a soft shadow; the selected cover
                                                        // glows in the accent, as in Grid.
                                                        edgeRim: true
                                                        rimShadowOffset: 6
                                                        rimShadowBlurMax: 24
                                                        focusGlow: true
                                                    }
                                                    readonly property bool installed: window.libraryGameInstalled(shelfCard.game)
                                                    // Installed: a small green tick on the cover's top-right
                                                    // corner (it floated alone under the cover before).
                                                    Rectangle {
                                                        visible: shelfCard.installed
                                                        parent: shelfCardArt
                                                        z: 10
                                                        width: 22
                                                        height: 22
                                                        radius: 11
                                                        x: Math.round((shelfCardArt.width + shelfCardArt.frameSize.width) / 2) - width - 6
                                                        y: Math.round((shelfCardArt.height - shelfCardArt.frameSize.height) / 2) + 6
                                                        color: theme.success
                                                        border.width: 2
                                                        border.color: theme.surface
                                                        Accessible.name: "Installed"
                                                        Image {
                                                            anchors.centerIn: parent
                                                            width: 12
                                                            height: 12
                                                            source: "qrc:/icons/check.svg"
                                                            sourceSize: Qt.size(24, 24)
                                                            layer.enabled: true
                                                            layer.effect: MultiEffect {
                                                                colorization: 1.0
                                                                colorizationColor: "white"
                                                            }
                                                        }
                                                    }

                                                    MouseArea {
                                                        id: shelfCardMouse
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                        Accessible.name: shelfCard.game
                                                            ? (shelfCard.game.metadataTitle || shelfCard.game.title)
                                                                + (shelfCard.installed ? ", installed" : "") : ""
                                                        onEntered: {
                                                            if (!window.notePointer(mapToItem(null, mouseX, mouseY)))
                                                                return
                                                            gameGrid.currentIndex = shelfCard.gameIndex
                                                        }
                                                        onClicked: {
                                                            gameGrid.currentIndex = shelfCard.gameIndex
                                                            window.openLibraryGameDetails(shelfCard.game)
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        ListView {
                            id: gameList
                            // Fades out over its last libraryFade pixels, above the
                            // hint bar (shaders/bottomfade.frag).
                            layer.enabled: visible && height > 0
                            layer.samples: windowSamplesAtStart
                            layer.effect: ShaderEffect {
                                property real fadeFraction: window.libraryFade / Math.max(1, height)
                                fragmentShader: "qrc:/shaders/bottomfade.frag.qsb"
                            }
                            // Room to scroll the last row up clear of the fade.
                            bottomMargin: window.libraryFade
                            // Screen readers: say which game is selected as it changes.
                            Accessible.role: Accessible.List
                            Accessible.name: window.focusedGameAnnouncement
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: gameGrid.hintBarClearance
                            // Rows take the left part of the canvas; the preview pane
                            // (listPreview) uses the rest.
                            width: Math.min(parent.width,
                                Math.max(420, Math.min(parent.width * 0.45, 900)))
                            // All Platforms groups rows under platform headers, like the
                            // sectioned Grid. Headers are not focusable.
                            section.property: window.showsEverySystem ? "platform" : ""
                            section.criteria: ViewSection.FullString
                            section.delegate: Item {
                                required property string section
                                width: gameList.width - gameList.leftMargin - gameList.rightMargin
                                height: Math.ceil(42 * theme.fontScale)
                                Row {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 12
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 8
                                    spacing: 10
                                    Label {
                                        text: window.platformDisplayName(parent.parent.section)
                                        color: theme.textPrimary
                                        font.pixelSize: 17 * theme.fontScale
                                        font.bold: true
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Label {
                                        visible: window.librarySearchText.trim().length === 0
                                        readonly property int total:
                                            window.libraryPlatformCounts[parent.parent.section] || 0
                                        text: total + (total === 1 ? " game" : " games")
                                        color: theme.textMuted
                                        font.pixelSize: 12 * theme.fontScale
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                            }
                            visible: settingsManager.libraryView === "list" || opacity > 0
                            opacity: settingsManager.libraryView === "list" ? 1 : 0
                            Behavior on opacity {
                                enabled: !settingsManager.reducedMotion
                                NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                            }
                            clip: true
                            // Leave room for the selected row's scale animation so its
                            // artwork and card edges are not clipped at the viewport.
                            leftMargin: 18
                            rightMargin: 18
                            spacing: 9
                            model: settingsManager.libraryView === "list" ? window.libraryOrder : []
                            currentIndex: -1
                            Component.onCompleted: {
                                currentIndex = gameGrid.currentIndex >= 0
                                    ? gameGrid.currentIndex : (count > 0 ? 0 : -1)
                            }
                            onCurrentIndexChanged: {
                                // Only while the list shows: emptying its model when
                                // another view takes over must not clear the selection.
                                if (count > 0 && settingsManager.libraryView === "list"
                                        && currentIndex !== gameGrid.currentIndex)
                                    gameGrid.currentIndex = currentIndex
                            }
                            onCountChanged: {
                                if (count > 0 && currentIndex !== gameGrid.currentIndex)
                                    currentIndex = Math.min(Math.max(0, gameGrid.currentIndex), count - 1)
                            }
                            Connections {
                                target: gameGrid
                                function onCurrentIndexChanged() {
                                    if (gameList.count > 0 && gameList.currentIndex !== gameGrid.currentIndex)
                                        gameList.currentIndex = gameGrid.currentIndex
                                }
                            }
                            keyNavigationEnabled: false
                            delegate: Item {
                                id: listTile
                                required property int index
                                readonly property var game: window.libraryGames[index] || ({})
                                readonly property string title: game.title || ""
                                readonly property string platform: game.platform || ""
                                readonly property string path: game.path || ""
                                readonly property string artworkPath: game.artworkPath || ""
                                readonly property string metadataTitle: game.metadataTitle || ""
                                readonly property string metadataOverview: game.metadataOverview || ""
                                readonly property string metadataReleaseDate: game.metadataReleaseDate || ""
                                readonly property string metadataRating: game.metadataRating || ""
                                readonly property var screenshots: game.screenshots || []
                                readonly property int id: game.id || 0
                                width: gameList.width - gameList.leftMargin - gameList.rightMargin
                                readonly property int rowHeight: Math.round(thumbHeight + 28)
                                height: rowHeight
                                // Use a shorter eased fade than Grid View because List
                                // rows are much shorter, while keeping the same minimum
                                // edge visibility and Reduced Motion behavior.
                                // An edge fades rows only when more of the list lies past
                                // it: at the very top (or bottom) the first (or last) row
                                // is fully shown, and the fade grows over the first 120 px
                                // scrolled.
                                readonly property real scrolledFromTop: gameList.contentY
                                    - (gameList.originY - gameList.topMargin)
                                readonly property real scrollLeftToEnd: gameList.originY + gameList.contentHeight
                                    + gameList.bottomMargin - (gameList.contentY + gameList.height)
                                readonly property real scrollEdgeDistance: Math.min(
                                    listTile.y + listTile.height / 2 - gameList.contentY
                                        + Math.max(0, 120 - scrolledFromTop),
                                    gameList.contentY + gameList.height
                                        - (listTile.y + listTile.height / 2)
                                        + Math.max(0, 120 - scrollLeftToEnd))
                                readonly property real scrollEdgeProgress: settingsManager.reducedMotion
                                    ? 1
                                    : Math.max(0, Math.min(1, scrollEdgeDistance / 120))
                                readonly property real scrollEdgeEase:
                                    scrollEdgeProgress * scrollEdgeProgress
                                    * (3 - 2 * scrollEdgeProgress)
                                readonly property real scrollEdgeOpacity:
                                    settingsManager.reducedMotion ? 1
                                    : 0.18 + 0.82 * scrollEdgeEase
                                opacity: scrollEdgeOpacity
                                focus: ListView.isCurrentItem
                                z: highlighted ? 2 : 1
                                scale: ListView.isCurrentItem ? 1.02 : 1.0
                                transformOrigin: Item.Center
                                Behavior on scale {
                                    enabled: !settingsManager.reducedMotion
                                    NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                                }
                                readonly property bool highlighted:
                                    ListView.isCurrentItem || listTileMouse.containsMouse
                                function openDetails() {
                                    window.selectedGame = { id: listTile.id, title: listTile.title,
                                        platform: listTile.platform, path: listTile.path,
                                        artworkPath: listTile.artworkPath, screenshots: listTile.screenshots,
                                        metadataTitle: listTile.metadataTitle,
                                        metadataOverview: listTile.metadataOverview,
                                        metadataReleaseDate: listTile.metadataReleaseDate,
                                        metadataRating: listTile.metadataRating }
                                    gameDetailsPopup.open()
                                }
                                Keys.onReturnPressed: window.libraryPrimaryAction(listTile.index)
                                Keys.onEnterPressed: window.libraryPrimaryAction(listTile.index)
                                // Rows glide to a new size, as the Carousel's cards do.
                                property real thumbHeight: Math.round(84 * window.cardScale)
                                Behavior on thumbHeight {
                                    enabled: !settingsManager.reducedMotion
                                    NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
                                }
                                // Wide enough for a 7:5 N64 cover, so every title starts
                                // at the same x whatever the cover shape.
                                readonly property real thumbColumnWidth: Math.round(thumbHeight * 1.4)
                                readonly property var project: window.libraryGameProject({
                                    title: listTile.title, metadataTitle: listTile.metadataTitle,
                                    platform: listTile.platform })
                                readonly property bool installed: project !== null
                                    && window.installedLauncherProjectIds[project.id] === true
                                Rectangle {
                                    anchors.fill: parent
                                    radius: theme.radiusCard
                                    // Nearly solid, with the preview panel's fine rim, so both
                                    // sides of List view match (mockup List-Rows-Fill, option B,
                                    // user 2026-12-31); they were 42% and looked unfinished.
                                    color: listTile.highlighted
                                        ? theme.elevatedSurface
                                        : Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.88)
                                    border.width: listTile.ListView.isCurrentItem ? 2 : 1
                                    border.color: listTile.ListView.isCurrentItem ? theme.accent : theme.coverRim
                                    Behavior on color {
                                        enabled: !settingsManager.reducedMotion
                                        ColorAnimation { duration: 170; easing.type: Easing.OutCubic }
                                    }
                                }
                                GameArtwork {
                                    id: listThumbnail
                                    anchors.left: parent.left
                                    anchors.leftMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: listTile.thumbColumnWidth
                                    height: listTile.thumbHeight
                                    source: listTile.artworkPath
                                    platform: listTile.platform
                                    themeTokens: theme
                                    reducedMotion: settingsManager.reducedMotion
                                    frameMode: "platform"
                                    frameInset: 0
                                    showViewportBackground: false
                                }
                                Column {
                                    anchors.left: listThumbnail.right
                                    anchors.leftMargin: 16
                                    anchors.right: parent.right
                                    anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 4
                                    Label {
                                        width: parent.width
                                        text: listTile.metadataTitle.length > 0 ? listTile.metadataTitle : listTile.title
                                        color: theme.textPrimary
                                        font.pixelSize: 16 * theme.fontScale
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        width: parent.width
                                        text: window.platformDisplayName(listTile.platform)
                                            + (listTile.metadataReleaseDate.length >= 4
                                                ? "  ·  " + listTile.metadataReleaseDate.substring(0, 4) : "")
                                        color: theme.textMuted
                                        font.pixelSize: 12 * theme.fontScale
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        width: parent.width
                                        visible: listTile.project !== null
                                        text: listTile.installed ? "Installed" : "Launcher available"
                                        color: listTile.installed ? theme.success : theme.accentHover
                                        font.pixelSize: 12 * theme.fontScale
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                }
                                MouseArea {
                                    id: listTileMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onEntered: {
                                        if (!window.notePointer(mapToItem(null, mouseX, mouseY)))
                                            return
                                        gameList.currentIndex = listTile.index
                                    }
                                    onClicked: {
                                        gameGrid.currentIndex = listTile.index
                                        listTile.openDetails()
                                    }
                                }
                            }
                            ScrollBar.vertical: ScrollBar {
                                policy: ScrollBar.AlwaysOff
                            }
                        }

                        // A soft shadow under the panel, so it sits above any background
                        // (mockup Preview-Panels-Framed, user 2026-12-31).
                        Rectangle {
                            id: listPreviewShadowSource
                            x: listPreview.x
                            y: listPreview.y
                            width: listPreview.width
                            height: listPreview.height
                            radius: listPreview.radius
                            color: "black"
                            visible: false
                        }
                        MultiEffect {
                            source: listPreviewShadowSource
                            anchors.fill: listPreviewShadowSource
                            visible: listPreview.visible
                            opacity: listPreview.opacity
                            shadowEnabled: true
                            shadowColor: Qt.rgba(theme.coverShadow.r, theme.coverShadow.g,
                                                 theme.coverShadow.b, theme.coverShadow.a * 0.75)
                            shadowBlur: 1.0
                            blurMax: 40
                            shadowVerticalOffset: 14
                            autoPaddingEnabled: true
                        }

                        // List preview pane: follows the selected game. Cover at its true
                        // shape, chips, title, year and rating, Play and Details on the
                        // left; the current screenshot on the right; the overview and up
                        // to three screenshot thumbnails below.
                        Rectangle {
                            id: listPreview
                            anchors.left: gameList.right
                            anchors.leftMargin: 24
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.topMargin: 6
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: gameGrid.hintBarClearance
                            readonly property bool active: settingsManager.libraryView === "list"
                                && gameGrid.count > 0 && width > 360
                            visible: active || opacity > 0
                            opacity: active ? 1 : 0
                            Behavior on opacity {
                                enabled: !settingsManager.reducedMotion
                                NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                            }
                            radius: theme.radiusLarge
                            color: theme.sidebarBackground
                            clip: true

                            // Light in the selected cover's colour, from the cover's corner;
                            // inset by the corner radius so it stays inside the rounded
                            // corners (clip cuts to a square).
                            CoverTintGlow {
                                anchors.fill: parent
                                anchors.margins: listPreview.radius / 2
                                tint: window.coverTintFor(listPreview.game)
                                centerX: width * 0.16
                                centerY: height * 0.22
                                radius: Math.max(width, height) * 0.6
                            }

                            // The edge rim around the whole panel, with a faint highlight along its
                            // top (as on the Game Details cover), drawn over its contents.
                            Rectangle {
                                anchors.fill: parent
                                z: 50
                                radius: parent.radius
                                color: "transparent"
                                border.width: 1
                                border.color: theme.coverRim
                            }
                            Rectangle {
                                z: 50
                                x: parent.radius
                                y: 1
                                width: parent.width - parent.radius * 2
                                height: 1
                                color: theme.coverHighlight
                                opacity: 0.6
                            }

                            readonly property var game: {
                                const games = window.libraryGames || []
                                return games.length > 0
                                    ? games[Math.max(0, Math.min(games.length - 1, gameGrid.currentIndex))] : null
                            }
                            readonly property var shots: game && game.screenshots ? game.screenshots : []
                            readonly property bool hasScreenshot: shots.length > 0
                            readonly property var project: window.libraryGameProject(game)
                            readonly property bool installed: window.libraryGameInstalled(game)
                            readonly property bool running: project !== null
                                && window.runningLaunchers[project.id] === true
                            readonly property real coverHeight: Math.round(Math.max(140, Math.min(300, height * 0.36)))
                            // Room for the description beside the title.
                            readonly property bool wideLayout: width >= 1100
                            // Text grows with the panel (up to 30% on a wide one), on top
                            // of Text size: it looked small in a big panel (user, 2026-12-31).
                            readonly property real textScale: theme.fontScale * Math.max(1, Math.min(1.3, width / 1250))
                            // One line of the overview, in pixels.
                            readonly property real overviewLine: 14 * textScale * 1.65
                            // The least the top row takes (the screenshot row is sized from it).
                            readonly property real topRowMinimum: wideLayout ? coverHeight
                                : coverHeight + 22 + 4 * overviewLine
                            // Wide panel: the space above the screenshot row. The cover, the
                            // title and the overview (as many lines as fit, so it rarely ends in
                            // "…") are centred in it together (user, 2026-12-31).
                            readonly property real topSpace: (listPreviewShots.visible ? listPreviewShots.y - 30 : height - 24) - 24
                            readonly property real topBlockHeight: Math.max(listPreviewCover.height, listPreviewInfo.height,
                                listPreviewOverview.visible ? listPreviewOverview.height : 0)
                            readonly property real topBlockY: 24 + Math.max(0, Math.round((topSpace - topBlockHeight) / 2))

                            // Layout (mockup List-Preview-No-Hero, option G, user 2026-12-31):
                            // no big screenshot. The top row reads across: the cover, then the
                            // badges, title and buttons, then the description; the three
                            // screenshots below get the whole width. On a narrow panel the
                            // description goes under the cover. A big screenshot was tried
                            // twice (in front of the cover, then beside it) and looked out of
                            // place.
                            GameArtwork {
                                id: listPreviewCover
                                x: 28
                                y: listPreview.wideLayout
                                    ? listPreview.topBlockY + Math.round((listPreview.topBlockHeight - height) / 2) : 24
                                height: listPreview.coverHeight
                                width: Math.round(height * LibraryGridLayout.gridFrameRatio(
                                    listPreview.game ? listPreview.game.platform : ""))
                                source: listPreview.game ? listPreview.game.artworkPath : ""
                                platform: listPreview.game ? listPreview.game.platform : ""
                                themeTokens: theme
                                reducedMotion: settingsManager.reducedMotion
                                frameMode: "platform"
                                frameInset: 0
                                showViewportBackground: false
                                // The edge rim, so white covers (3DS, DS) keep an edge on light
                                // pages and dark ones on dark pages (user, 2026-12-31).
                                edgeRim: true
                            }

                            Column {
                                id: listPreviewInfo
                                anchors.left: listPreviewCover.right
                                anchors.leftMargin: 28
                                // Centred on the cover, never above its top.
                                anchors.top: listPreviewCover.top
                                anchors.topMargin: Math.max(0, Math.round((listPreviewCover.height - height) / 2))
                                // Beside the description on a wide panel; to the right edge
                                // when the description goes below.
                                width: listPreview.wideLayout
                                    ? Math.min(440, Math.round(listPreview.width * 0.3))
                                    : listPreview.width - x - 28
                                spacing: 8
                                Row {
                                    spacing: 8
                                    Rectangle {
                                        height: Math.round(24 * listPreview.textScale / theme.fontScale)
                                        width: listPreviewPlatformLabel.implicitWidth + 20
                                        radius: height / 2
                                        color: Qt.rgba(theme.textPrimary.r, theme.textPrimary.g, theme.textPrimary.b, 0.14)
                                        Label {
                                            id: listPreviewPlatformLabel
                                            anchors.centerIn: parent
                                            text: listPreview.game
                                                ? window.platformDisplayName(listPreview.game.platform).toUpperCase() : ""
                                            color: theme.textPrimary
                                            font.pixelSize: 11 * listPreview.textScale
                                            font.bold: true
                                            font.letterSpacing: 0.6
                                        }
                                    }
                                    Rectangle {
                                        visible: listPreview.project !== null
                                        height: Math.round(24 * listPreview.textScale / theme.fontScale)
                                        width: Math.min(listPreviewStatusLabel.implicitWidth + 20,
                                            listPreviewInfo.width - listPreviewPlatformLabel.implicitWidth - 28)
                                        radius: height / 2
                                        color: listPreview.installed
                                            ? Qt.rgba(theme.success.r, theme.success.g, theme.success.b, 0.16)
                                            : Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                                        Label {
                                            id: listPreviewStatusLabel
                                            anchors.centerIn: parent
                                            width: Math.min(implicitWidth, parent.width - 20)
                                            text: !listPreview.project ? ""
                                                : listPreview.project.name + (listPreview.installed ? " · Installed" : " · Available")
                                            color: listPreview.installed ? theme.success : theme.accentHover
                                            font.pixelSize: 11 * listPreview.textScale
                                            font.bold: true
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                                Label {
                                    width: parent.width
                                    text: listPreview.game
                                        ? (listPreview.game.metadataTitle || listPreview.game.title) : ""
                                    color: theme.textPrimary
                                    font.pixelSize: 28 * listPreview.textScale
                                    font.bold: true
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                }
                                Label {
                                    width: parent.width
                                    readonly property string year: listPreview.game && listPreview.game.metadataReleaseDate
                                        ? String(listPreview.game.metadataReleaseDate).substring(0, 4) : ""
                                    readonly property string rating: listPreview.game
                                        ? window.formatGameRating(listPreview.game.metadataRating) : ""
                                    visible: text.length > 0
                                    text: [year, rating].filter(part => part.length > 0).join("  ·  ")
                                    color: theme.textSecondary
                                    font.pixelSize: 14 * listPreview.textScale
                                }
                                Row {
                                    id: listPreviewActions
                                    topPadding: 6
                                    spacing: 10
                                    Button {
                                        id: listPreviewPlayButton
// Dark text and icon on the accent, as on every accent fill: white was
                                        // hard to read on light accents like Emerald Pulse (user, 2026-12-31).
                                        palette.buttonText: enabled ? theme.accentText : theme.textPrimary
                                        icon.color: enabled ? theme.accentText : theme.textPrimary
                                        visible: listPreview.installed
                                        enabled: !listPreview.running
                                        focusPolicy: Qt.NoFocus
                                        text: listPreview.running ? "Running…" : "Play"
                                        icon.source: "qrc:/icons/play.svg"
                                        icon.width: 16
                                        icon.height: 16
                                        implicitHeight: 44
                                        width: 130
                                        background: Rectangle {
                                            radius: height / 2
                                            color: listPreviewPlayButton.enabled ? theme.accent : theme.controlBackground
                                            border.width: 3
                                            border.color: theme.textPrimary
                                        }
                                        onClicked: window.libraryPrimaryAction(gameGrid.currentIndex)
                                    }
                                    Button {
                                        id: listPreviewDetailsButton
                                        focusPolicy: Qt.NoFocus
                                        text: "Details"
                                        implicitHeight: 44
                                        width: 120
                                        // A launcher to install: Details is the next step, so it
                                        // takes the accent (the install itself is on Game Details,
                                        // with what the launcher needs).
                                        readonly property bool leads: !listPreview.installed && listPreview.project !== null
                                        background: Rectangle {
                                            radius: height / 2
                                            color: listPreviewDetailsButton.leads
                                                ? (listPreviewDetailsButton.hovered ? theme.accentHover : theme.accent)
                                                : listPreviewDetailsButton.hovered ? theme.controlHover : theme.controlBackground
                                            border.width: listPreview.installed ? 0 : 3
                                            border.color: theme.textPrimary
                                        }
                                        onClicked: window.openLibraryGameDetails(listPreview.game)
                                    }
                                }
                            }

                            Label {
                                id: listPreviewOverview
                                // Beside the title, as many lines as fit above the screenshots;
                                // or under the cover on a narrow panel.
                                x: listPreview.wideLayout ? listPreviewInfo.x + listPreviewInfo.width + 36 : 28
                                y: listPreview.wideLayout ? listPreview.topBlockY + Math.round((listPreview.topBlockHeight - height) / 2)
                                    : listPreviewCover.y + listPreviewCover.height + 22
                                width: listPreview.width - x - 28
                                text: listPreview.game && listPreview.game.metadataOverview
                                    ? listPreview.game.metadataOverview : ""
                                visible: text.length > 0
                                color: theme.textSecondary
                                font.pixelSize: 14 * listPreview.textScale
                                lineHeight: 1.2
                                wrapMode: Text.WordWrap
                                maximumLineCount: listPreview.wideLayout
                                    ? Math.max(3, Math.floor(listPreview.topSpace / listPreview.overviewLine))
                                    : 4
                                elide: Text.ElideRight
                            }

                            Column {
                                id: listPreviewShots
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 28
                                anchors.rightMargin: 28
                                // Down at the panel's bottom edge (user, 2026-12-31).
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 24
                                spacing: 10
                                // Three thumbnails share the pane width, limited by the
                                // height between the top row and the bottom; hidden when
                                // too small.
                                readonly property real roomHeight: listPreview.height - 24 - listPreview.topRowMinimum - 30 - 24
                                    - 14 * listPreview.textScale - spacing - 13
                                readonly property real thumbWidth: Math.floor(Math.min(
                                    (width - 20) / 3, Math.max(0, roomHeight) * 16 / 9 + 10))
                                visible: listPreview.hasScreenshot ? thumbWidth >= 120
                                    : 24 + listPreview.topRowMinimum + 30 + height <= listPreview.height - 20
                                Label {
                                    text: "SCREENSHOTS"
                                    color: theme.textMuted
                                    font.pixelSize: 11 * listPreview.textScale
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                }
                                Row {
                                    spacing: 10
                                    Repeater {
                                        model: listPreview.shots.slice(0, 3)
                                        // Right from the list (or a click) reaches these; A
                                        // opens the screenshot full screen.
                                        delegate: Button {
                                            id: listShotButton
                                            required property string modelData
                                            required property int index
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            width: listPreviewShots.thumbWidth
                                            // The frame plus room for its focus ring (5) and lift (3).
                                            height: Math.round((width - 10) * 9 / 16) + 13
                                            padding: 0
                                            hoverEnabled: true
                                            Accessible.name: "Screenshot " + (index + 1)
                                            contentItem: Item {}
                                            // The same silver frame as Game Details (user, 2026-12-31).
                                            background: FramedScreenshot {
                                                source: listShotButton.modelData
                                                focused: listShotButton.activeFocus
                                                hovered: listShotButton.hovered
                                            }
                                            onClicked: screenshotViewer.show(listPreview.shots, index, listShotButton)
                                        }
                                    }
                                    Label {
                                        visible: !listPreview.hasScreenshot
                                        text: "No screenshots yet. Run Refresh All Metadata in Settings to fetch them."
                                        color: theme.textMuted
                                        font.pixelSize: 13 * listPreview.textScale
                                    }
                                }
                            }
                        }

                        // Hero carousel: drawn over the Library background the user
                        // chose (waves, image or gradient); one row of covers crosses the
                        // screen with the selected cover centered and enlarged, and the
                        // selected game's details and actions sit beneath it. Card
                        // positions come from LibraryGridLayout.carouselPositions.
                        // Selection mirrors gameGrid.currentIndex.
                        Item {
                            id: consoleView
                            // Screen readers: say which game is selected as it changes.
                            Accessible.role: Accessible.List
                            Accessible.name: window.focusedGameAnnouncement
                            anchors.fill: parent
                            // Run edge to edge across the window.
                            anchors.leftMargin: -30
                            anchors.rightMargin: -30
                            anchors.bottomMargin: gameGrid.hintBarClearance
                            visible: settingsManager.libraryView === "carousel" || opacity > 0
                            opacity: settingsManager.libraryView === "carousel" ? 1 : 0
                            Behavior on opacity {
                                enabled: !settingsManager.reducedMotion
                                NumberAnimation { duration: 210; easing.type: Easing.OutCubic }
                            }
                            clip: true

                            property int currentIndex: -1
                            readonly property int count: games.length
                            readonly property var games: window.libraryGames || []
                            readonly property var currentGame: count > 0
                                ? games[Math.max(0, Math.min(count - 1, currentIndex))] : null

                            // Kept for callers shared with the list-based views; card
                            // positions follow currentIndex automatically.
                            function positionViewAtIndex(index, mode) {}

                            onCountChanged: {
                                if (count > 0 && currentIndex < 0)
                                    currentIndex = Math.max(0, gameGrid.currentIndex)
                            }
                            onCurrentIndexChanged: {
                                if (currentIndex !== gameGrid.currentIndex)
                                    gameGrid.currentIndex = currentIndex
                            }
                            Component.onCompleted: currentIndex = Math.max(0, gameGrid.currentIndex)
                            Connections {
                                target: gameGrid
                                function onCurrentIndexChanged() {
                                    if (consoleView.currentIndex !== gameGrid.currentIndex)
                                        consoleView.currentIndex = gameGrid.currentIndex
                                }
                            }
                            Keys.onReturnPressed: window.libraryPrimaryAction(consoleView.currentIndex)
                            Keys.onEnterPressed: window.libraryPrimaryAction(consoleView.currentIndex)

                            // Sizes scale gently with the available height.
                            readonly property real layoutScale:
                                Math.min(1.25, Math.max(0.85, height / 760))
                            // Spacious, the user's choice (2027-01-01); it already follows
                            // the view's height through layoutScale, and Text size too.
                            readonly property real baseHeight: Math.round(250 * layoutScale * theme.fontScale)
                            readonly property real selectedHeight: Math.round(baseHeight * 1.43)
                            readonly property real gap: Math.round(30 * layoutScale)
                            readonly property real infoHeight: Math.ceil(196 * theme.fontScale)
                            // Center the row and the details beneath it as one block,
                            // biased slightly low so more of the backdrop shows above.
                            readonly property real blockHeight: selectedHeight + 26 + infoHeight
                            readonly property real rowCenterY: Math.round(Math.max(
                                selectedHeight / 2 + 16,
                                (height - blockHeight) * 0.6 + selectedHeight / 2))

                            function ratioAt(index) {
                                const game = games[index]
                                return LibraryGridLayout.gridFrameRatio(game ? game.platform : "")
                            }
                            readonly property var baseWidths: {
                                const widths = []
                                for (let i = 0; i < games.length; ++i)
                                    widths.push(Math.round(baseHeight * ratioAt(i)))
                                return widths
                            }
                            readonly property var positions: LibraryGridLayout.carouselPositions(
                                baseWidths, Math.max(0, currentIndex),
                                Math.round(selectedHeight * ratioAt(Math.max(0, currentIndex))),
                                gap, width / 2)

                            // Horizontal wheel or trackpad gestures step the selection.
                            WheelHandler {
                                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                                property real accumulated: 0
                                onWheel: function(event) {
                                    const delta = event.angleDelta.x !== 0 ? event.angleDelta.x : event.angleDelta.y
                                    accumulated += delta
                                    if (Math.abs(accumulated) >= 120) {
                                        const step = accumulated > 0 ? -1 : 1
                                        accumulated = 0
                                        consoleView.currentIndex = Math.max(0, Math.min(
                                            consoleView.count - 1, consoleView.currentIndex + step))
                                        window.activeInputDevice = "mouse"
                                    }
                                    event.accepted = true
                                }
                            }

                            Repeater {
                                model: settingsManager.libraryView === "carousel" ? consoleView.count : 0
                                delegate: Item {
                                    id: carouselCard
                                    required property int index
                                    readonly property var game: consoleView.games[index]
                                    readonly property bool isCurrent: index === consoleView.currentIndex
                                    readonly property real cardHeight:
                                        isCurrent ? consoleView.selectedHeight : consoleView.baseHeight
                                    readonly property real centerDistance:
                                        Math.abs(x + width / 2 - consoleView.width / 2)
                                    x: consoleView.positions[index] !== undefined ? consoleView.positions[index] : 0
                                    y: consoleView.rowCenterY - height / 2
                                    width: Math.round(cardHeight * consoleView.ratioAt(index))
                                    height: cardHeight
                                    z: isCurrent ? 2 : 1
                                    // Skip cards well outside the window.
                                    visible: x + width > -consoleView.width * 0.25
                                        && x < consoleView.width * 1.25
                                    // Only cards near the window slide; the rest jump
                                    // straight to their place. Animating every game on
                                    // each step made the Carousel slow with big libraries.
                                    readonly property bool animates: !settingsManager.reducedMotion
                                        && x + width > -consoleView.width * 0.6
                                        && x < consoleView.width * 1.6
                                    opacity: isCurrent ? 1
                                        : Math.max(0.16, 0.86 - centerDistance / (consoleView.width * 0.62))
                                    Behavior on x {
                                        enabled: carouselCard.animates
                                        NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
                                    }
                                    Behavior on width {
                                        enabled: carouselCard.animates
                                        NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
                                    }
                                    Behavior on height {
                                        enabled: carouselCard.animates
                                        NumberAnimation { duration: 260; easing.type: Easing.OutCubic }
                                    }

                                    // The cover is built only while the card is near the
                                    // window and the carousel shows.
                                    Loader {
                                        anchors.fill: parent
                                        active: carouselCard.visible && consoleView.visible
                                        sourceComponent: carouselCardContent
                                    }
                                    Component {
                                        id: carouselCardContent
                                        Item {
                                            GameArtwork {
                                                anchors.fill: parent
                                                source: carouselCard.game ? carouselCard.game.artworkPath || "" : ""
                                                // Decoded for the selected card's size from the
                                                // start, so a cover isn't loaded again when its
                                                // card becomes the big one.
                                                decodeWidth: Math.min(1024, Math.max(128, Math.ceil(
                                                    consoleView.selectedHeight * consoleView.ratioAt(carouselCard.index)
                                                    * window.screen.devicePixelRatio * 1.1 / 64) * 64))
                                                platform: carouselCard.game ? carouselCard.game.platform : ""
                                                highlighted: carouselCard.isCurrent || carouselCardMouse.containsMouse
                                                focused: carouselCard.isCurrent
                                                hovered: carouselCardMouse.containsMouse
                                                reducedMotion: settingsManager.reducedMotion
                                                themeTokens: theme
                                                frameMode: "platform"
                                                frameInset: 0
                                                showViewportBackground: false
                                                showFocusRing: true
                                            }

                                            // Hover only highlights: the row recenters under the
                                            // pointer, so hovering must not change the selection.
                                            // Click selects a card, or runs the primary action on
                                            // the selected one.
                                            MouseArea {
                                                id: carouselCardMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                Accessible.name: carouselCard.game
                                                    ? (carouselCard.game.metadataTitle || carouselCard.game.title) : ""
                                                onEntered: window.notePointer(mapToItem(null, mouseX, mouseY))
                                                onClicked: {
                                                    if (carouselCard.isCurrent)
                                                        window.libraryPrimaryAction(carouselCard.index)
                                                    else
                                                        consoleView.currentIndex = carouselCard.index
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // Selected game details and actions.
                            ColumnLayout {
                                id: carouselInfo
                                readonly property var game: consoleView.currentGame
                                readonly property var project: window.libraryGameProject(game)
                                readonly property bool installed: window.libraryGameInstalled(game)
                                readonly property bool running: project !== null
                                    && window.runningLaunchers[project.id] === true
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: consoleView.rowCenterY + consoleView.selectedHeight / 2 + 26
                                width: Math.min(parent.width - 120, 900)
                                spacing: 8
                                visible: game !== null

                                Row {
                                    Layout.alignment: Qt.AlignHCenter
                                    spacing: 8
                                    Rectangle {
                                        height: 24
                                        width: carouselPlatformLabel.implicitWidth + 20
                                        radius: 12
                                        color: Qt.rgba(theme.textPrimary.r, theme.textPrimary.g, theme.textPrimary.b, 0.14)
                                        Label {
                                            id: carouselPlatformLabel
                                            anchors.centerIn: parent
                                            text: carouselInfo.game
                                                ? window.platformDisplayName(carouselInfo.game.platform).toUpperCase() : ""
                                            color: theme.textPrimary
                                            font.pixelSize: 11 * theme.fontScale
                                            font.bold: true
                                            font.letterSpacing: 0.6
                                        }
                                    }
                                    Rectangle {
                                        visible: carouselInfo.project !== null
                                        height: 24
                                        width: carouselStatusLabel.implicitWidth + 20
                                        radius: 12
                                        color: carouselInfo.installed
                                            ? Qt.rgba(theme.success.r, theme.success.g, theme.success.b, 0.16)
                                            : Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                                        Label {
                                            id: carouselStatusLabel
                                            anchors.centerIn: parent
                                            text: !carouselInfo.project ? ""
                                                : carouselInfo.project.name
                                                    + (carouselInfo.installed ? " · Installed" : " · Available")
                                            color: carouselInfo.installed ? theme.success : theme.accentHover
                                            font.pixelSize: 11 * theme.fontScale
                                            font.bold: true
                                        }
                                    }
                                    Rectangle {
                                        height: 24
                                        width: carouselPositionLabel.implicitWidth + 20
                                        radius: 12
                                        color: Qt.rgba(theme.textPrimary.r, theme.textPrimary.g, theme.textPrimary.b, 0.08)
                                        Label {
                                            id: carouselPositionLabel
                                            anchors.centerIn: parent
                                            text: (consoleView.currentIndex + 1) + " of " + consoleView.count
                                            color: theme.textSecondary
                                            font.pixelSize: 11 * theme.fontScale
                                        }
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: carouselInfo.game
                                        ? (carouselInfo.game.metadataTitle || carouselInfo.game.title) : ""
                                    color: theme.textPrimary
                                    font.pixelSize: 36 * theme.fontScale
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    readonly property string year: carouselInfo.game && carouselInfo.game.metadataReleaseDate
                                        ? String(carouselInfo.game.metadataReleaseDate).substring(0, 4) : ""
                                    readonly property string rating: carouselInfo.game
                                        ? window.formatGameRating(carouselInfo.game.metadataRating) : ""
                                    visible: text.length > 0
                                    text: [year, rating].filter(part => part.length > 0).join("  ·  ")
                                    color: theme.textSecondary
                                    font.pixelSize: 14 * theme.fontScale
                                }

                                Row {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    spacing: 10
                                    Button {
                                        id: carouselPlayButton
// Dark text and icon on the accent, as on every accent fill: white was
                                        // hard to read on light accents like Emerald Pulse (user, 2026-12-31).
                                        palette.buttonText: enabled ? theme.accentText : theme.textPrimary
                                        icon.color: enabled ? theme.accentText : theme.textPrimary
                                        visible: carouselInfo.installed
                                        enabled: !carouselInfo.running
                                        focusPolicy: Qt.NoFocus
                                        text: carouselInfo.running ? "Running…" : "Play"
                                        icon.source: "qrc:/icons/play.svg"
                                        icon.width: 16
                                        icon.height: 16
                                        implicitHeight: 44
                                        width: 130
                                        background: Rectangle {
                                            radius: height / 2
                                            color: carouselPlayButton.enabled ? theme.accent : theme.controlBackground
                                            border.width: 3
                                            border.color: theme.textPrimary
                                        }
                                        onClicked: window.libraryPrimaryAction(consoleView.currentIndex)
                                    }
                                    Button {
                                        id: carouselDetailsButton
                                        focusPolicy: Qt.NoFocus
                                        text: "Details"
                                        implicitHeight: 44
                                        width: 120
                                        background: Rectangle {
                                            radius: height / 2
                                            color: carouselDetailsButton.hovered ? theme.controlHover : theme.controlBackground
                                            border.width: carouselInfo.installed ? 0 : 3
                                            border.color: theme.textPrimary
                                        }
                                        onClicked: window.openLibraryGameDetails(carouselInfo.game)
                                    }
                                }
                            }
                        }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: gameGrid.count === 0
                            radius: theme.radiusLarge
                            // Apply transparency to the panel fill only. Child text
                            // retains its own fully opaque theme colors.
                            color: Qt.rgba(theme.surface.r, theme.surface.g,
                                           theme.surface.b, 0.78)
                            border.color: theme.divider
                            ColumnLayout {
                                anchors.centerIn: parent
                                // While the on-screen keyboard is open, centre the
                                // message in the space above it instead of behind
                                // it, without leaving the panel (user, 2026-12-30).
                                anchors.verticalCenterOffset: onScreenKeyboard.shown
                                    ? Math.max(-(onScreenKeyboard.height + 72) / 2,
                                               -(parent.height - implicitHeight) / 2 + 12)
                                    : 0
                                Behavior on anchors.verticalCenterOffset {
                                    enabled: !settingsManager.reducedMotion
                                    NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                                }
                                width: Math.min(parent.width - 48, 440)
                                spacing: 12
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: window.librarySearchText.trim().length > 0 || window.libraryInstalledOnly
                                        ? "NO MATCHES" : "WELCOME TO YOUR COLLECTION"
                                    color: theme.accentHover
                                    font.pixelSize: 11 * theme.fontScale
                                    font.bold: true
                                    font.letterSpacing: 1.4
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: window.librarySearchText.trim().length > 0
                                        ? "No games match your search."
                                        : window.libraryInstalledOnly
                                        ? "No installed launchers here yet."
                                        : "Your library is ready for its first game."
                                    color: theme.textPrimary
                                    font.pixelSize: 22 * theme.fontScale
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: window.librarySearchText.trim().length === 0
                                    text: window.libraryInstalledOnly
                                        ? "Turn off Installed only in the system picker to see every game, then install a launcher from its Details page."
                                        : "Put games in their system folders and RecompStation finds them on its own."
                                    color: theme.textSecondary
                                    font.pixelSize: 13 * theme.fontScale
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: libraryScanner.scanning
                                    text: window.scanMessage
                                    color: theme.accent
                                    font.pixelSize: 12 * theme.fontScale
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }
                }

                Item {
                    id: settingsPage
                    property string section: "Appearance"
                    onSectionChanged: {
                        // Wine may have been installed or removed since the last look.
                        if (section === "Library")
                            wineSupport.refresh()
                        console.debug("[Settings QML] Section changed:", section)
                        window.previewThemeId = settingsManager.themeName
                        if (section === "Application")
                            storageUsage.refresh()
                        if (controllerManager.mappingCaptureActive && section !== "Controller")
                            controllerManager.cancelMappingCapture()
                    }

                    RowLayout {
                        id: settingsLayoutRow
                        anchors.fill: parent
                        spacing: 22

                        // Category rail: each entry shows a summary of its section's values.
                        Item {
                            id: settingsNavigationPanel
                            Layout.preferredWidth: 280
                            Layout.minimumWidth: 240
                            Layout.maximumWidth: 280
                            Layout.fillHeight: true

                            ColumnLayout {
                                id: settingsNavigationColumn
                                anchors.fill: parent
                                anchors.topMargin: 6
                                spacing: 4

                                Label {
                                    Layout.leftMargin: 12
                                    Layout.bottomMargin: 10
                                    text: "SETTINGS"
                                    color: theme.textMuted
                                    font.pixelSize: 11 * theme.fontScale
                                    font.bold: true
                                    font.letterSpacing: 1.4
                                }
                                SettingsNavItem {
                                    id: appearanceNavigationButton
                                    Layout.fillWidth: true
                                    text: "Appearance"
                                    iconSource: "qrc:/icons/appearance.svg"
                                    summary: window.settingsSectionSummary("Appearance")
                                    current: settingsPage.section === "Appearance"
                                    onClicked: settingsPage.section = "Appearance"
                                }
                                SettingsNavItem {
                                    id: displayNavigationButton
                                    Layout.fillWidth: true
                                    text: "Display"
                                    iconSource: "qrc:/icons/display.svg"
                                    summary: window.settingsSectionSummary("Display")
                                    current: settingsPage.section === "Display"
                                    onClicked: settingsPage.section = "Display"
                                }
                                SettingsNavItem {
                                    id: backgroundNavigationButton
                                    Layout.fillWidth: true
                                    text: "Background"
                                    iconSource: "qrc:/icons/background.svg"
                                    summary: window.settingsSectionSummary("Background")
                                    current: settingsPage.section === "Background"
                                    onClicked: settingsPage.section = "Background"
                                }
                                SettingsNavItem {
                                    id: libraryNavigationButton
                                    Layout.fillWidth: true
                                    text: "Library"
                                    iconSource: "qrc:/icons/library.svg"
                                    summary: window.settingsSectionSummary("Library")
                                    current: settingsPage.section === "Library"
                                    onClicked: settingsPage.section = "Library"
                                }
                                SettingsNavItem {
                                    id: metadataNavigationButton
                                    Layout.fillWidth: true
                                    text: "Metadata"
                                    iconSource: "qrc:/icons/metadata.svg"
                                    summary: window.settingsSectionSummary("Metadata")
                                    current: settingsPage.section === "Metadata"
                                    onClicked: settingsPage.section = "Metadata"
                                }
                                SettingsNavItem {
                                    id: controllerNavigationButton
                                    Layout.fillWidth: true
                                    text: "Controller"
                                    iconSource: "qrc:/icons/gamepad.svg"
                                    summary: window.settingsSectionSummary("Controller")
                                    current: settingsPage.section === "Controller"
                                    onClicked: settingsPage.section = "Controller"
                                }
                                SettingsNavItem {
                                    id: applicationNavigationButton
                                    Layout.fillWidth: true
                                    text: "Application"
                                    iconSource: "qrc:/icons/application.svg"
                                    summary: window.settingsSectionSummary("Application")
                                    current: settingsPage.section === "Application"
                                    onClicked: settingsPage.section = "Application"
                                }
                                Item { Layout.fillHeight: true }
                            }
                        }

                        Rectangle {
                            id: settingsContentCard
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: "transparent"
                            clip: true

                            ScrollView {
                                id: appearanceContent
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.topMargin: 6
                                anchors.bottomMargin: 64
                                anchors.leftMargin: 8
                                width: Math.min(parent.width - 16, window.settingsContentMaxWidth)
                                clip: true
                                visible: settingsPage.section === "Appearance"
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                ColumnLayout {
                                    width: appearanceContent.availableWidth
                                    spacing: 8

                                    Label {
                                        text: "Appearance"
                                        color: theme.textPrimary
                                        font.pixelSize: 30 * theme.fontScale
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        text: "A theme is a mode and an accent. Each accent sets its own mood; changes apply as soon as you pick them, and focusing a tile previews it."
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    SettingsGroupLabel { text: "THEME" }
                                    // Mode + Accent (mockup Themes-Appearance): Dark is easiest
                                    // on the eyes from the couch, Light suits bright rooms.
                                    SettingRow {
                                        title: "Mode"
                                        description: "Dark is easiest on the eyes from the couch; Light suits bright rooms."
                                        ValueCycler {
                                            id: themeModeSelector
                                            options: [
                                                { label: "Dark", value: "dark" },
                                                { label: "Light", value: "light" }
                                            ]
                                            value: settingsManager.themeMode
                                            onPicked: (value) => settingsManager.themeMode = value
                                        }
                                    }

                                    GridLayout {
                                        id: themeTileGrid
                                        Layout.fillWidth: true
                                        // Three accent tiles a row, as in the mockup
                                        // (Themes-Appearance); fewer when narrow.
                                        columns: width >= 690 ? 3 : width >= 450 ? 2 : 1
                                        // Each tile keeps room for its focus ring, which
                                        // already leaves a 12 px gap between panels.
                                        columnSpacing: 0
                                        rowSpacing: 0
                                        Repeater {
                                            model: theme.presets
                                            delegate: ThemeTile {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                themeId: modelData.id
                                                title: modelData.title
                                                description: modelData.description
                                                inUse: settingsManager.themeName === modelData.id
                                                // Preview the focused or hovered tile; fall back to the theme in use.
                                                onActiveFocusChanged: window.previewThemeId = activeFocus || hovered
                                                    ? modelData.id : settingsManager.themeName
                                                onHoveredChanged: window.previewThemeId = activeFocus || hovered
                                                    ? modelData.id : settingsManager.themeName
                                                onClicked: settingsManager.themeName = modelData.id
                                            }
                                        }
                                    }

                                    // With the colours: the light behind the selected game in its
                                    // cover's colour (mockup Cover-Tinted-Glow, user 2027-01-02).
                                    SettingRow {
                                        title: "Cover colours"
                                        description: "Tints the light behind the selected game with its cover's colour. Off keeps it in your accent colour."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            checked: settingsManager.coverColors
                                            onToggled: settingsManager.coverColors = checked
                                            Accessible.name: "Cover colours"
                                        }
                                    }

                                    SettingsGroupLabel { text: "TEXT & MOTION" }
                                    SettingRow {
                                        title: "Text size"
                                        description: "Applied on top of the interface scale in Display."
                                        ValueCycler {
                                            id: fontSizeSelector
                                            options: [
                                                { label: "Small", value: "small" },
                                                { label: "Medium", value: "medium" },
                                                { label: "Large", value: "large" }
                                            ]
                                            value: settingsManager.fontSize
                                            onPicked: (value) => settingsManager.fontSize = value
                                        }
                                    }
                                    SettingRow {
                                        title: "Reduced motion"
                                        description: "Turns off animated backgrounds, carousel slides, screenshot cycling, and the sheen on the selected cover."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            checked: settingsManager.reducedMotion
                                            onToggled: settingsManager.reducedMotion = checked
                                            Accessible.name: "Reduced motion"
                                        }
                                    }

                                    SettingsGroupLabel { text: "SOUNDS" }
                                    SettingRow {
                                        title: "Interface sounds"
                                        description: uiSounds.available
                                            ? "Soft sounds when you move, open, go back and play. Silent while a game is running."
                                            : "Not available: no sound output was found. The log has details."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            enabled: uiSounds.available
                                            checked: settingsManager.soundsEnabled && uiSounds.available
                                            onToggled: settingsManager.soundsEnabled = checked
                                            Accessible.name: "Interface sounds"
                                        }
                                    }
                                    SettingRow {
                                        title: "Volume"
                                        description: "Each change plays a sample."
                                        dimmed: !settingsManager.soundsEnabled || !uiSounds.available
                                        ValueCycler {
                                            id: soundVolumeSelector
                                            enabled: uiSounds.available && settingsManager.soundsEnabled
                                            options: [10, 20, 30, 40, 50, 60, 70, 80, 90, 100].map(
                                                v => ({ label: v + "%", value: v }))
                                            value: settingsManager.soundVolume
                                            onPicked: (value) => {
                                                settingsManager.soundVolume = value
                                                uiSounds.play("select")
                                            }
                                        }
                                    }
                                    Item { Layout.preferredHeight: 24 }
                                }
                            }

                            ScrollView {
                                id: displayContent
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.topMargin: 6
                                anchors.bottomMargin: 64
                                anchors.leftMargin: 8
                                width: Math.min(parent.width - 16, window.settingsContentMaxWidth)
                                clip: true
                                visible: settingsPage.section === "Display"
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                ColumnLayout {
                                    width: displayContent.availableWidth
                                    spacing: 8

                                    Label {
                                        text: "Display"
                                        color: theme.textPrimary
                                        font.pixelSize: 30 * theme.fontScale
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        text: "How RecompStation fills your screen. Your monitor resolution is never changed."
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    SettingsGroupLabel { text: "SCALING" }
                                    SettingRow {
                                        title: "Interface scale"
                                        description: interfaceScaleInfo.external
                                            ? "Scaling is set outside RecompStation (QT_SCALE_FACTOR=" + interfaceScaleInfo.environmentValue + "), so it's left as is."
                                            : "Auto picks a size from your screen height. Text, covers and spacing scale together."
                                        ValueCycler {
                                            id: interfaceScaleSelector
                                            preferredWidth: 250
                                            enabled: !interfaceScaleInfo.external
                                            options: settingsManager.interfaceScaleOptions().map(function(value) {
                                                return { label: window.interfaceScaleLabel(value), value: value }
                                            })
                                            value: settingsManager.interfaceScale
                                            onPicked: (value) => settingsManager.interfaceScale = value
                                        }
                                    }
                                    Rectangle {
                                        Layout.fillWidth: true
                                        visible: window.interfaceScaleRestartPending
                                        implicitHeight: scaleRestartRow.implicitHeight + 24
                                        radius: 12
                                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.12)
                                        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45)
                                        RowLayout {
                                            id: scaleRestartRow
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            anchors.leftMargin: 18
                                            spacing: 14
                                            Label {
                                                Layout.fillWidth: true
                                                text: "Restart RecompStation to switch from " + interfaceScaleInfo.applied + "% to "
                                                    + window.interfaceScalePercentFor(settingsManager.interfaceScale)
                                                    + "%. It reopens on this page."
                                                color: theme.textPrimary
                                                font.pixelSize: 13 * theme.fontScale
                                                wrapMode: Text.Wrap
                                            }
                                            Button {
                                                id: restartForScaleButton
                                                activeFocusOnTab: true
                                                focusPolicy: Qt.StrongFocus
                                                text: "Restart now"
                                                highlighted: true
                                                onClicked: settingsManager.requestApplicationRestart("Display")
                                            }
                                        }
                                    }
                                    SettingsGroupLabel { text: "WINDOW" }
                                    SettingRow {
                                        title: "Window mode"
                                        description: "Fullscreen gives the console experience. F11 switches at any time."
                                        ValueCycler {
                                            id: displayModeSelector
                                            options: [
                                                { label: "Fullscreen", value: "fullscreen" },
                                                { label: "Maximized", value: "maximized" },
                                                { label: "Windowed", value: "windowed" }
                                            ]
                                            value: settingsManager.displayMode
                                            onPicked: (mode) => {
                                                if (mode === "fullscreen" && window.visibility !== Window.FullScreen) {
                                                    window.preFullscreenMode = window.visibility === Window.Maximized
                                                        ? "maximized" : "windowed"
                                                    settingsManager.setRestoreDisplayMode(window.preFullscreenMode)
                                                }
                                                settingsManager.setDisplayMode(mode)
                                                window.applyDisplayMode(mode)
                                            }
                                        }
                                    }
                                    SettingRow {
                                        title: "Window size"
                                        description: settingsManager.displayMode === "windowed"
                                            ? "Sizes larger than your screen are scaled down to fit, keeping their shape."
                                            : "Used when the window mode is Windowed."
                                        dimmed: settingsManager.displayMode !== "windowed"
                                        ValueCycler {
                                            id: presentationSizeSelector
                                            enabled: settingsManager.displayMode === "windowed"
                                            options: [
                                                { label: "Keep current size", value: "system" },
                                                { label: "1280 × 720", value: "1280x720" },
                                                { label: "1920 × 1080", value: "1920x1080" },
                                                { label: "1920 × 1440 · 4:3", value: "1920x1440" },
                                                { label: "3440 × 1440 · 21:9", value: "3440x1440" },
                                                { label: "3840 × 2160", value: "3840x2160" },
                                                { label: "5120 × 2160 · 21:9", value: "5120x2160" }
                                            ]
                                            value: settingsManager.preferredPresentationSize
                                            onPicked: (size) => {
                                                settingsManager.setPreferredPresentationSize(size)
                                                if (size !== "system")
                                                    window.applyPreferredPresentationSize()
                                            }
                                        }
                                    }
                                    SettingsGroupLabel { text: "GRAPHICS" }
                                    SettingRow {
                                        title: "Renderer"
                                        description: rendererInUse === "environment"
                                            ? "Set outside RecompStation (QSG_RHI_BACKEND or QT_QUICK_BACKEND), so it's left as is."
                                            : "How the interface is drawn. Now using " + window.graphicsApiName(GraphicsInfo.api)
                                                + ". If the Library stutters, try another one. If one doesn't work, the next start goes back to Automatic."
                                        ValueCycler {
                                            id: rendererSelector
                                            preferredWidth: 250
                                            enabled: rendererInUse !== "environment"
                                            options: settingsManager.graphicsRendererOptions().map(function(value) {
                                                return { label: window.rendererLabel(value), value: value }
                                            })
                                            value: settingsManager.graphicsRenderer
                                            onPicked: (value) => settingsManager.graphicsRenderer = value
                                        }
                                    }
                                    Rectangle {
                                        Layout.fillWidth: true
                                        visible: rendererInUse !== "environment"
                                            && settingsManager.graphicsRenderer !== rendererInUse
                                        implicitHeight: rendererRestartRow.implicitHeight + 24
                                        radius: 12
                                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.12)
                                        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45)
                                        RowLayout {
                                            id: rendererRestartRow
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            anchors.leftMargin: 18
                                            spacing: 14
                                            Label {
                                                Layout.fillWidth: true
                                                text: "Restart RecompStation to draw with "
                                                    + window.rendererLabel(settingsManager.graphicsRenderer)
                                                    + ". It reopens on this page."
                                                color: theme.textPrimary
                                                font.pixelSize: 13 * theme.fontScale
                                                wrapMode: Text.Wrap
                                            }
                                            Button {
                                                activeFocusOnTab: true
                                                focusPolicy: Qt.StrongFocus
                                                text: "Restart now"
                                                highlighted: true
                                                onClicked: settingsManager.requestApplicationRestart("Display")
                                            }
                                        }
                                    }
                                    // Smoothing (mockups Anti-Aliasing and Smoothing-Setting,
                                    // user 2027-01-01): one choice for edges and covers.
                                    // Pixel-art backgrounds always stay crisp.
                                    SettingRow {
                                        title: "Smoothing"
                                        description: (settingsManager.smoothing === "sharp"
                                            ? "Edges and covers are drawn pixel for pixel: crisper and more pixelated; fine lines on covers can shimmer as they move."
                                            : settingsManager.smoothing === "balanced"
                                            ? "Light smoothing on the edges of shapes and moving covers; covers resized smoothly."
                                            : "Smooth edges on shapes, rings and moving covers; covers resized smoothly, with clean lines and readable print.")
                                            + " Pixel-art backgrounds always stay crisp."
                                        ValueCycler {
                                            preferredWidth: 250
                                            options: [
                                                { label: "Smooth", value: "smooth" },
                                                { label: "Balanced", value: "balanced" },
                                                { label: "Sharp", value: "sharp" }
                                            ]
                                            value: settingsManager.smoothing
                                            onPicked: (value) => settingsManager.setSmoothing(value)
                                        }
                                    }
                                    // Covers follow at once; the window's edge smoothing is
                                    // set when it is made, so that part waits for a restart.
                                    Rectangle {
                                        readonly property int wantedSamples: softwareGraphics ? 0
                                            : settingsManager.smoothing === "sharp" ? 0
                                            : settingsManager.smoothing === "balanced" ? 2 : 4
                                        Layout.fillWidth: true
                                        visible: wantedSamples !== windowSamplesAtStart
                                        implicitHeight: smoothingRestartRow.implicitHeight + 24
                                        radius: 12
                                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.12)
                                        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45)
                                        RowLayout {
                                            id: smoothingRestartRow
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            anchors.leftMargin: 18
                                            spacing: 14
                                            Label {
                                                Layout.fillWidth: true
                                                text: "Covers have changed already. Restart RecompStation for the new edge smoothing. It reopens on this page."
                                                color: theme.textPrimary
                                                font.pixelSize: 13 * theme.fontScale
                                                wrapMode: Text.Wrap
                                            }
                                            Button {
                                                activeFocusOnTab: true
                                                focusPolicy: Qt.StrongFocus
                                                text: "Restart now"
                                                highlighted: true
                                                onClicked: settingsManager.requestApplicationRestart("Display")
                                            }
                                        }
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.topMargin: 6
                                        Layout.leftMargin: 4
                                        visible: !settingsPreviewPane.visible
                                        text: (interfaceScaleInfo.screenName || "This screen") + ": " + interfaceScaleInfo.logicalWidth
                                            + " × " + interfaceScaleInfo.logicalHeight + " · Auto scale " + interfaceScaleInfo.auto + "%"
                                        color: theme.textMuted
                                        font.pixelSize: 12 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    Item { Layout.preferredHeight: 16 }
                                }
                            }

                            ScrollView {
                                id: backgroundContent
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.topMargin: 6
                                anchors.bottomMargin: 64
                                anchors.leftMargin: 8
                                width: Math.min(parent.width - 16, window.settingsContentMaxWidth)
                                clip: true
                                visible: settingsPage.section === "Background"
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                ColumnLayout {
                                    width: backgroundContent.availableWidth
                                    spacing: 8

                                    Label {
                                        text: "Background"
                                        color: theme.textPrimary
                                        font.pixelSize: 30 * theme.fontScale
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        text: "The backdrop behind your Library."
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    SettingsGroupLabel { text: "STYLE" }
                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: width >= 520 ? 3 : 1
                                        columnSpacing: 10
                                        rowSpacing: 10
                                        Repeater {
                                            model: [
                                                { value: "static", title: "Still", description: window.stillPattern(libraryVisualSettings.stillPattern).label },
                                                { value: "animated", title: "Moving", description: window.movingScene(libraryVisualSettings.movingScene).label },
                                                { value: "custom", title: "Image", description: "Your own wallpaper" }
                                            ]
                                            delegate: BackgroundStyleTile {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                styleValue: modelData.value
                                                title: modelData.title
                                                description: modelData.description
                                                current: settingsManager.libraryBackgroundType === modelData.value
                                                wallpaper: settingsManager.customLibraryBackground
                                                waveColor: window.waveColorValue
                                                pattern: window.stillPattern(libraryVisualSettings.stillPattern).value
                                                scene: window.movingSceneValue
                                                onClicked: settingsManager.libraryBackgroundType = modelData.value
                                            }
                                        }
                                    }

                                    // Still's patterns, shown while Still is chosen (as
                                    // the Waves settings are for Waves).
                                    SettingsGroupLabel {
                                        visible: settingsManager.libraryBackgroundType === "static"
                                        text: "PATTERN"
                                    }
                                    GridLayout {
                                        Layout.fillWidth: true
                                        visible: settingsManager.libraryBackgroundType === "static"
                                        columns: width >= 520 ? 5 : 2
                                        columnSpacing: 8
                                        rowSpacing: 8
                                        Repeater {
                                            model: window.stillPatterns
                                            delegate: BackgroundStyleTile {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                implicitHeight: 104
                                                styleValue: "static"
                                                pattern: modelData.value
                                                title: modelData.label
                                                compact: true
                                                current: window.stillPattern(libraryVisualSettings.stillPattern).value === modelData.value
                                                onClicked: libraryVisualSettings.stillPattern = modelData.value
                                            }
                                        }
                                    }

                                    SettingsGroupLabel {
                                        visible: settingsManager.libraryBackgroundType === "animated"
                                        text: "SCENE"
                                    }
                                    // Moving's scenes, shown while Moving is chosen (as the
                                    // patterns are for Still). Each preview is a paused frame.
                                    GridLayout {
                                        Layout.fillWidth: true
                                        visible: settingsManager.libraryBackgroundType === "animated"
                                        columns: width >= 520 ? 4 : 2
                                        columnSpacing: 8
                                        rowSpacing: 8
                                        Repeater {
                                            model: window.movingScenes
                                            delegate: BackgroundStyleTile {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                implicitHeight: 104
                                                styleValue: "animated"
                                                scene: modelData.value
                                                waveColor: window.waveColorValue
                                                title: modelData.label
                                                compact: true
                                                current: window.movingSceneValue === modelData.value
                                                onClicked: libraryVisualSettings.movingScene = modelData.value
                                            }
                                        }
                                    }
                                    SettingsGroupLabel {
                                        visible: settingsManager.libraryBackgroundType === "animated"
                                        text: window.movingScene(libraryVisualSettings.movingScene).label.toUpperCase()
                                    }
                                    SettingRow {
                                        visible: settingsManager.libraryBackgroundType === "animated"
                                        title: "Color"
                                        description: libraryVisualSettings.waveColor === "theme" ? "Follows your accent."
                                            : libraryVisualSettings.waveColor === "custom" ? "Pick the hue below."
                                            : window.movingScene(libraryVisualSettings.movingScene).colorHint
                                        ColorSwatchPicker {
                                            options: window.waveColorPresets
                                            value: libraryVisualSettings.waveColor
                                            onPicked: (color) => libraryVisualSettings.waveColor = color
                                        }
                                    }
                                    SettingRow {
                                        visible: settingsManager.libraryBackgroundType === "animated"
                                            && libraryVisualSettings.waveColor === "custom"
                                        title: "Custom hue"
                                        description: "Any color around the wheel."
                                        ValueCycler {
                                            options: window.waveHueOptions
                                            value: libraryVisualSettings.waveCustomHue
                                            onPicked: (hue) => libraryVisualSettings.waveCustomHue = hue
                                        }
                                    }
                                    SettingRow {
                                        visible: settingsManager.libraryBackgroundType === "animated"
                                        title: "Motion"
                                        description: settingsManager.reducedMotion
                                            ? "Paused while Reduced motion is on (Appearance)."
                                            : window.movingScene(libraryVisualSettings.movingScene).motionHint
                                        ValueCycler {
                                            options: [
                                                { label: "Calm", value: "calm" },
                                                { label: "Normal", value: "normal" },
                                                { label: "Lively", value: "lively" }
                                            ]
                                            value: libraryVisualSettings.waveMotion
                                            onPicked: (motion) => libraryVisualSettings.waveMotion = motion
                                        }
                                    }
                                    SettingRow {
                                        visible: settingsManager.libraryBackgroundType === "animated"
                                        title: "Quality"
                                        description: softwareGraphics
                                            ? "This computer draws without a graphics card, so Auto keeps the scene light."
                                            : "Lower settings are easier on older or built-in graphics."
                                        ValueCycler {
                                            options: [
                                                { label: "Auto · " + (window.waveQualityResolved === "low" ? "Low"
                                                    : window.waveQualityResolved === "balanced" ? "Balanced" : "High"), value: "auto" },
                                                { label: "High", value: "high" },
                                                { label: "Balanced", value: "balanced" },
                                                { label: "Low", value: "low" }
                                            ]
                                            value: libraryVisualSettings.waveQuality
                                            onPicked: (quality) => libraryVisualSettings.waveQuality = quality
                                        }
                                    }

                                    SettingsGroupLabel {
                                        visible: settingsManager.libraryBackgroundType === "custom"
                                        text: "IMAGE"
                                    }
                                    SettingRow {
                                        id: customBackgroundActionsRow
                                        visible: settingsManager.libraryBackgroundType === "custom"
                                        title: settingsManager.customLibraryBackground.length > 0 ? "Wallpaper" : "Choose a wallpaper"
                                        description: settingsManager.customLibraryBackground.length > 0
                                            ? decodeURIComponent(settingsManager.customLibraryBackground.toString().split("/").pop())
                                            : "A PNG, JPEG or WebP image."
                                        RowLayout {
                                            spacing: 8
                                            Button {
                                                activeFocusOnTab: true
                                                focusPolicy: Qt.StrongFocus
                                                text: settingsManager.customLibraryBackground.length > 0 ? "Choose another" : "Choose image"
                                                highlighted: settingsManager.customLibraryBackground.length === 0
                                                onClicked: libraryBackgroundFileDialog.open()
                                                background: Rectangle {
                                                    radius: 9
                                                    color: parent.activeFocus ? theme.elevatedSurface
                                                        : (parent.highlighted ? theme.accent : theme.surface)
                                                    border.color: theme.accent
                                                    border.width: parent.activeFocus ? 2 : 0
                                                }
                                                contentItem: Label {
                                                    text: parent.text
                                                    color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                    opacity: parent.enabled ? 1 : 0.5
                                                    font.pixelSize: 13 * theme.fontScale
                                                    font.weight: Font.DemiBold
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                                leftPadding: 16
                                                rightPadding: 16
                                                implicitHeight: 38
                                            }
                                            Button {
                                                activeFocusOnTab: true
                                                focusPolicy: Qt.StrongFocus
                                                visible: settingsManager.customLibraryBackground.length > 0
                                                text: "Clear"
                                                onClicked: settingsManager.setCustomLibraryBackground("")
                                                background: Rectangle {
                                                    radius: 9
                                                    color: parent.activeFocus ? theme.elevatedSurface
                                                        : (parent.highlighted ? theme.accent : theme.surface)
                                                    border.color: theme.accent
                                                    border.width: parent.activeFocus ? 2 : 0
                                                }
                                                contentItem: Label {
                                                    text: parent.text
                                                    color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                    opacity: parent.enabled ? 1 : 0.5
                                                    font.pixelSize: 13 * theme.fontScale
                                                    font.weight: Font.DemiBold
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                                leftPadding: 16
                                                rightPadding: 16
                                                implicitHeight: 38
                                            }
                                        }
                                    }
                                    SettingRow {
                                        visible: settingsManager.libraryBackgroundType === "custom"
                                        dimmed: settingsManager.customLibraryBackground.length === 0
                                        title: "Fit"
                                        description: "Fill covers the screen and crops the edges. Fit shows the whole image over a blurred copy of itself."
                                        ValueCycler {
                                            options: [
                                                { label: "Fill", value: "fill" },
                                                { label: "Fit", value: "fit" }
                                            ]
                                            value: libraryVisualSettings.wallpaperFit
                                            onPicked: (fit) => libraryVisualSettings.wallpaperFit = fit
                                        }
                                    }
                                    SettingRow {
                                        visible: settingsManager.libraryBackgroundType === "custom"
                                        dimmed: settingsManager.customLibraryBackground.length === 0
                                        title: "Dim"
                                        description: "Darkens the wallpaper so covers and text stay readable on bright images."
                                        ValueCycler {
                                            options: [0, 15, 30, 45, 60].map(function(percent) {
                                                return { label: percent === 0 ? "Off" : percent + "%", value: percent }
                                            })
                                            value: libraryVisualSettings.wallpaperDim
                                            onPicked: (percent) => libraryVisualSettings.wallpaperDim = percent
                                        }
                                    }
                                    Item { Layout.preferredHeight: 16 }
                                }
                            }

                            ScrollView {
                                id: libraryContent
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.topMargin: 6
                                anchors.bottomMargin: 64
                                anchors.leftMargin: 8
                                width: Math.min(parent.width - 16, window.settingsContentMaxWidth)
                                clip: true
                                visible: settingsPage.section === "Library"
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                ColumnLayout {
                                    width: libraryContent.availableWidth
                                    spacing: 8

                                    Label {
                                        text: "Library"
                                        color: theme.textPrimary
                                        font.pixelSize: 30 * theme.fontScale
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        text: "Where your games live and how RecompStation finds them."
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    SettingsGroupLabel { text: "ADD GAMES" }
                                    SettingRow {
                                        title: "Add games"
                                        description: "Find games in other folders and copy them into your library, sorted by system. You can also drop files onto RecompStation."
                                        Button {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            text: gameImporter.importing ? "Adding…" : "Add games…"
                                            onClicked: window.openAddGames([])
                                            leftPadding: 16
                                            rightPadding: 16
                                            implicitHeight: 38
                                            background: Rectangle {
                                                radius: 9
                                                color: parent.activeFocus ? theme.elevatedSurface : theme.accent
                                                border.color: theme.accent
                                                border.width: parent.activeFocus ? 2 : 0
                                            }
                                            contentItem: Label {
                                                text: parent.text
                                                color: parent.activeFocus ? theme.textPrimary : theme.accentText
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                        }
                                    }
                                    SettingsGroupLabel { text: "LOCATION" }
                                    SettingRow {
                                        title: "Library folder"
                                        description: platformManager.libraryConfigured
                                            ? platformManager.displayPath(platformManager.libraryDirectory)
                                            : "No library folder selected yet."
                                        RowLayout {
                                            spacing: 8
                                            Button {
                                                activeFocusOnTab: true
                                                focusPolicy: Qt.StrongFocus
                                                visible: platformManager.libraryConfigured
                                                text: Qt.platform.os === "windows" ? "Open in File Explorer" : "Open folder"
                                                onClicked: Qt.openUrlExternally(window.fileUrl(platformManager.libraryDirectory))
                                                background: Rectangle {
                                                    radius: 9
                                                    color: parent.activeFocus ? theme.elevatedSurface : theme.surface
                                                    border.color: theme.accent
                                                    border.width: parent.activeFocus ? 2 : 0
                                                }
                                                contentItem: Label {
                                                    text: parent.text
                                                    color: theme.textPrimary
                                                    font.pixelSize: 13 * theme.fontScale
                                                    font.weight: Font.DemiBold
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                                leftPadding: 16
                                                rightPadding: 16
                                                implicitHeight: 38
                                            }
                                            Button {
                                                activeFocusOnTab: true
                                                focusPolicy: Qt.StrongFocus
                                                text: "Change folder"
                                                enabled: platformManager.libraryConfigured
                                                onClicked: window.openLibraryFolderBrowser()
                                            background: Rectangle {
                                                radius: 9
                                                color: parent.activeFocus ? theme.elevatedSurface
                                                    : (parent.highlighted ? theme.accent : theme.surface)
                                                border.color: theme.accent
                                                border.width: parent.activeFocus ? 2 : 0
                                            }
                                            contentItem: Label {
                                                text: parent.text
                                                color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                opacity: parent.enabled ? 1 : 0.5
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            leftPadding: 16
                                            rightPadding: 16
                                            implicitHeight: 38
                                            }
                                        }
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.leftMargin: 4
                                        text: "Changing it doesn't move or delete any games. Each system gets its own folder inside."
                                        color: theme.textMuted
                                        font.pixelSize: 12 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    SettingsGroupLabel { text: "SCANNING" }
                                    SettingRow {
                                        title: "Scan library on startup"
                                        description: "Looks for new or removed games at startup. Changes are also noticed while RecompStation is open."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            checked: settingsManager.scanOnStartup
                                            onToggled: settingsManager.setScanOnStartup(checked)
                                            Accessible.name: "Scan library on startup"
                                        }
                                    }
                                    SettingRow {
                                        title: "When new games are found"
                                        description: settingsManager.newGamesPolicy === "auto"
                                            ? "New games are added by themselves, behind a short \"please wait\"."
                                            : settingsManager.newGamesPolicy === "manual"
                                            ? "New games wait until you press Scan now. Removed games still leave."
                                            : "Asks before adding them. \"Do not ask again\" sets this to your answer."
                                        ValueCycler {
                                            options: [
                                                { label: "Ask first", value: "ask" },
                                                { label: "Import automatically", value: "auto" },
                                                { label: "Only with Scan now", value: "manual" }
                                            ]
                                            value: settingsManager.newGamesPolicy
                                            preferredWidth: 260
                                            onPicked: (value) => settingsManager.setNewGamesPolicy(value)
                                        }
                                    }
                                    SettingRow {
                                        title: "Scan now"
                                        description: window.scanMessage.length > 0 ? window.scanMessage
                                            : "Adds new games and removes missing ones now, whatever is chosen above."
                                        Button {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            text: libraryScanner.scanning ? "Scanning…" : "Scan library"
                                            highlighted: true
                                            enabled: platformManager.libraryConfigured && !libraryScanner.scanning
                                            onClicked: libraryScanner.scanAllAsync()
                                        background: Rectangle {
                                            radius: 9
                                            color: parent.activeFocus ? theme.elevatedSurface
                                                : (parent.highlighted ? theme.accent : theme.surface)
                                            border.color: theme.accent
                                            border.width: parent.activeFocus ? 2 : 0
                                        }
                                        contentItem: Label {
                                            text: parent.text
                                            color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                            opacity: parent.enabled ? 1 : 0.5
                                            font.pixelSize: 13 * theme.fontScale
                                            font.weight: Font.DemiBold
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        leftPadding: 16
                                        rightPadding: 16
                                        implicitHeight: 38
                                        }
                                    }
                                    SettingsGroupLabel { text: "PLAYING" }
                                    SettingRow {
                                        title: "Prepare games for launchers"
                                        description: "Hands your game to its launcher when you press Play, so you don't have to find the file in each launcher. Your game files are never changed."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            checked: settingsManager.prepareGameFiles
                                            onToggled: settingsManager.setPrepareGameFiles(checked)
                                            Accessible.name: "Prepare games for launchers"
                                        }
                                    }
                                    SettingRow {
                                        title: "Start games in fullscreen"
                                        description: "Sets each launcher to fullscreen from its second start on. If you change it in the launcher later, your choice is kept."
                                        dimmed: !settingsManager.prepareGameFiles
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            enabled: settingsManager.prepareGameFiles
                                            checked: settingsManager.startGamesFullscreen
                                            onToggled: settingsManager.setStartGamesFullscreen(checked)
                                            Accessible.name: "Start games in fullscreen"
                                        }
                                    }
                                    // Linux only. Greyed out until Wine is found on the system's
                                    // program path; the player installs Wine themselves.
                                    SettingRow {
                                        visible: wineSupport.supported
                                        title: "Windows launchers through Wine"
                                        description: wineSupport.available
                                            ? "Lets you install a game's Windows launcher when it has no Linux one, or when you pick it on the game's page. Uses Wine " + wineSupport.version + " as your system has it set up."
                                            : "Lets you install a game's Windows launcher when it has no Linux one."
                                        note: wineSupport.available ? ""
                                            : wineSupport.checking ? "Looking for Wine…" : "Install Wine to use this."
                                        dimmed: !wineSupport.available
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            enabled: wineSupport.available
                                            checked: settingsManager.windowsLaunchersThroughWine
                                            onToggled: settingsManager.setWindowsLaunchersThroughWine(checked)
                                            Accessible.name: "Windows launchers through Wine"
                                        }
                                    }
                                    Item { Layout.preferredHeight: 16 }
                                }
                            }

                            ScrollView {
                                id: applicationContent
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.topMargin: 6
                                anchors.bottomMargin: 64
                                anchors.leftMargin: 8
                                width: Math.min(parent.width - 16, window.settingsContentMaxWidth)
                                clip: true
                                visible: settingsPage.section === "Application"
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                ColumnLayout {
                                    width: applicationContent.availableWidth
                                    spacing: 8

                                    Label {
                                        text: "Application"
                                        color: theme.textPrimary
                                        font.pixelSize: 30 * theme.fontScale
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        text: "Version and updates, storage, logs, and resetting settings."
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    SettingsGroupLabel { text: "ABOUT" }
                                    SettingRow {
                                        title: "RecompStation " + Qt.application.version
                                        description: "A library and launcher for native recompilation ports."
                                        Button {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            text: "Project page"
                                            onClicked: Qt.openUrlExternally("https://github.com/MetalSJ13/RecompStation")
                                            background: Rectangle {
                                                radius: 9
                                                color: parent.activeFocus ? theme.elevatedSurface
                                                    : (parent.highlighted ? theme.accent : theme.surface)
                                                border.color: theme.accent
                                                border.width: parent.activeFocus ? 2 : 0
                                            }
                                            contentItem: Label {
                                                text: parent.text
                                                color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                opacity: parent.enabled ? 1 : 0.5
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            leftPadding: 16
                                            rightPadding: 16
                                            implicitHeight: 38
                                        }
                                    }

                                    SettingsGroupLabel { text: "UPDATES" }
                                    SettingRow {
                                        id: updateStatusRow
                                        readonly property string updateState: appUpdater.state
                                        title: !appUpdater.canInstall && !appUpdater.updateAvailable
                                                 ? "This copy can't update itself"
                                            : updateState === "checking" ? "Checking for updates…"
                                            : updateState === "downloading"
                                              ? "Downloading " + appUpdater.latestVersion + "…"
                                            : updateState === "verifying" ? "Checking the download…"
                                            : updateState === "ready" ? "RecompStation " + appUpdater.latestVersion + " is ready"
                                            : appUpdater.updateAvailable ? "RecompStation " + appUpdater.latestVersion + " is available"
                                            : updateState === "checkFailed" ? "Couldn't check for updates"
                                            : appUpdater.lastChecked.length > 0 ? "You're up to date"
                                            : "Updates"
                                        description: !appUpdater.canInstall
                                                ? (appUpdater.installKind === "windows"
                                                   ? "The Windows version can't update itself yet. Get new versions from the website."
                                                   : "It was built from source. Get new versions from the website.")
                                            : updateState === "checkFailed" ? appUpdater.errorMessage
                                            : updateState === "failed" ? appUpdater.errorMessage
                                            : updateState === "ready" ? "Restart RecompStation to start using it."
                                            : appUpdater.lastChecked.length > 0 ? "Checked " + appUpdater.lastChecked
                                            : "Not checked yet"
                                        RowLayout {
                                            spacing: 8
                                            SettingsButton {
                                                visible: appUpdater.canInstall
                                                    && (appUpdater.updateAvailable || updateStatusRow.updateState === "ready")
                                                primary: true
                                                text: updateStatusRow.updateState === "ready" ? "Restart now"
                                                    : updateStatusRow.updateState === "downloading"
                                                      || updateStatusRow.updateState === "verifying" ? "Show"
                                                    : "Update…"
                                                onClicked: {
                                                    if (updateStatusRow.updateState === "ready")
                                                        appUpdater.restartNow()
                                                    else
                                                        updateDialog.open()
                                                }
                                            }
                                            SettingsButton {
                                                visible: !appUpdater.canInstall
                                                primary: appUpdater.updateAvailable
                                                text: "Get the latest version"
                                                onClicked: Qt.openUrlExternally(appUpdater.releaseUrl.length > 0
                                                    ? appUpdater.releaseUrl
                                                    : "https://github.com/MetalSJ13/RecompStation/releases/latest")
                                            }
                                            SettingsButton {
                                                text: "Check now"
                                                enabled: updateStatusRow.updateState !== "checking"
                                                    && updateStatusRow.updateState !== "downloading"
                                                    && updateStatusRow.updateState !== "verifying"
                                                    && updateStatusRow.updateState !== "ready"
                                                onClicked: appUpdater.checkNow()
                                            }
                                        }
                                    }
                                    SettingRow {
                                        title: "Check automatically"
                                        description: "Once a day when RecompStation starts. It always asks before updating."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            checked: appUpdater.checkAutomatically
                                            onToggled: appUpdater.checkAutomatically = checked
                                            Accessible.name: "Check for updates automatically"
                                        }
                                    }
                                    SettingRow {
                                        visible: appUpdater.skippedVersion.length > 0
                                        title: "You skipped " + appUpdater.skippedVersion
                                        description: "Newer versions are still offered."
                                        SettingsButton {
                                            text: "Show it again"
                                            onClicked: appUpdater.clearSkippedVersion()
                                        }
                                    }

                                    SettingsGroupLabel { text: "STORAGE" }
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: storageColumn.implicitHeight + 28
                                        radius: 12
                                        color: theme.sidebarBackground
                                        ColumnLayout {
                                            id: storageColumn
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            anchors.margins: 14
                                            anchors.leftMargin: 18
                                            anchors.rightMargin: 18
                                            spacing: 10
                                            Repeater {
                                                model: [
                                                    { key: "launchers", label: "Launchers (" + launcherDownloadManager.installedLaunchers().length + ")" },
                                                    { key: "artwork", label: "Covers and screenshots" },
                                                    { key: "launchBoxCatalog", label: "LaunchBox catalog" },
                                                    { key: "downloads", label: "Leftover downloads" }
                                                ]
                                                delegate: RowLayout {
                                                    required property var modelData
                                                    readonly property real bytes: storageUsage.usage[modelData.key] || 0
                                                    readonly property real largest: Math.max(1, storageUsage.usage.launchers || 0,
                                                        storageUsage.usage.artwork || 0, storageUsage.usage.launchBoxCatalog || 0,
                                                        storageUsage.usage.downloads || 0)
                                                    Layout.fillWidth: true
                                                    spacing: 14
                                                    Label {
                                                        Layout.preferredWidth: 190
                                                        text: modelData.label
                                                        color: theme.textPrimary
                                                        font.pixelSize: 13 * theme.fontScale
                                                        elide: Text.ElideRight
                                                    }
                                                    Rectangle {
                                                        Layout.fillWidth: true
                                                        Layout.preferredHeight: 8
                                                        radius: 4
                                                        color: theme.surface
                                                        Rectangle {
                                                            width: parent.width * Math.min(1, parent.parent.bytes / parent.parent.largest)
                                                            height: parent.height
                                                            radius: 4
                                                            color: theme.accent
                                                            Behavior on width {
                                                                enabled: !settingsManager.reducedMotion
                                                                NumberAnimation { duration: 220 }
                                                            }
                                                        }
                                                    }
                                                    Label {
                                                        Layout.preferredWidth: 80
                                                        horizontalAlignment: Text.AlignRight
                                                        text: storageUsage.measuring && !storageUsage.usage.total ? "…" : window.formatBytes(parent.bytes)
                                                        color: theme.textSecondary
                                                        font.pixelSize: 13 * theme.fontScale
                                                    }
                                                }
                                            }
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: "Your game files are never moved or deleted."
                                                    color: theme.textMuted
                                                    font.pixelSize: 11.5 * theme.fontScale
                                                    wrapMode: Text.Wrap
                                                }
                                                Button {
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    visible: (storageUsage.usage.downloads || 0) > 0
                                                    enabled: Object.keys(window.pendingDownloadRequests).length === 0
                                                        && Object.keys(window.pendingInstallRequests).length === 0
                                                    text: "Clear leftovers"
                                                    onClicked: storageUsage.clearDownloadLeftovers()
                                            background: Rectangle {
                                                radius: 9
                                                color: parent.activeFocus ? theme.elevatedSurface
                                                    : (parent.highlighted ? theme.accent : theme.surface)
                                                border.color: theme.accent
                                                border.width: parent.activeFocus ? 2 : 0
                                            }
                                            contentItem: Label {
                                                text: parent.text
                                                color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                opacity: parent.enabled ? 1 : 0.5
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            leftPadding: 16
                                            rightPadding: 16
                                            implicitHeight: 38
                                                }
                                            }
                                        }
                                    }
                                    // Every installed launcher, to uninstall several at once.
                                    // Closed by default; opened, the list is part of the
                                    // page and scrolls with it (no box inside the page).
                                    SettingRow {
                                        visible: window.installedLaunchersList.length > 0
                                        title: "Installed launchers"
                                        description: window.installedLaunchersList.length
                                            + (window.installedLaunchersList.length === 1 ? " launcher" : " launchers")
                                            + (storageUsage.usage.launchers ? " \u00B7 " + window.formatBytes(storageUsage.usage.launchers) : "")
                                            + " \u00B7 pick several to uninstall at once"
                                        SettingsButton {
                                            id: launcherListToggle
                                            text: window.launcherListOpen ? "Hide \u25B4" : "Show \u25BE"
                                            onClicked: {
                                                window.launcherListOpen = !window.launcherListOpen
                                                if (window.launcherListOpen)
                                                    storageUsage.refresh()
                                                else
                                                    window.launcherSelection = ({})
                                            }
                                        }
                                    }
                                    Rectangle {
                                        id: launcherListPanel
                                        Layout.fillWidth: true
                                        visible: window.launcherListOpen && window.installedLaunchersList.length > 0
                                        implicitHeight: launcherListColumn.implicitHeight + 24
                                        radius: 12
                                        color: theme.sidebarBackground
                                        ColumnLayout {
                                            id: launcherListColumn
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            anchors.margins: 12
                                            spacing: 4
                                            Flow {
                                                Layout.fillWidth: true
                                                Layout.bottomMargin: 6
                                                spacing: 8
                                                SettingsButton {
                                                    compact: true
                                                    text: "Select all"
                                                    enabled: !window.bulkUninstalling
                                                    onClicked: window.selectLaunchers("all")
                                                }
                                                SettingsButton {
                                                    compact: true
                                                    text: "Select none"
                                                    enabled: !window.bulkUninstalling && window.selectedLauncherEntries.length > 0
                                                    onClicked: window.selectLaunchers("none")
                                                }
                                                SettingsButton {
                                                    compact: true
                                                    visible: window.orphanedLaunchers.length > 0
                                                    text: "Without a game (" + window.orphanedLaunchers.length + ")"
                                                    enabled: !window.bulkUninstalling
                                                    onClicked: window.selectLaunchers("withoutGame")
                                                }
                                                SettingsButton {
                                                    compact: true
                                                    danger: true
                                                    visible: window.selectedLauncherEntries.length > 0
                                                    enabled: !window.bulkUninstalling
                                                    text: "Uninstall " + window.selectedLauncherEntries.length
                                                        + (window.selectedLauncherEntries.length === 1 ? " launcher" : " launchers")
                                                    onClicked: window.openUninstallDialog(window.selectedLauncherEntries.map(entry => entry.projectId), true)
                                                }
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                Layout.leftMargin: 6
                                                visible: window.bulkUninstalling || window.bulkUninstallMessage.length > 0
                                                text: window.bulkUninstalling
                                                    ? "Removing " + (window.bulkUninstallDone + 1) + " of " + window.bulkUninstallTotal
                                                      + " \u00B7 " + window.bulkUninstallCurrent
                                                    : window.bulkUninstallMessage
                                                color: window.bulkUninstalling ? theme.accent : theme.textSecondary
                                                font.pixelSize: 12.5 * theme.fontScale
                                                wrapMode: Text.Wrap
                                            }
                                            Repeater {
                                                model: window.launcherListEntries
                                                delegate: Button {
                                                    id: launcherRow
                                                    required property var modelData
                                                    readonly property bool selected: window.launcherSelection[modelData.projectId] === true
                                                    Layout.fillWidth: true
                                                    implicitHeight: 44
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    enabled: !window.bulkUninstalling
                                                    Accessible.role: Accessible.CheckBox
                                                    Accessible.checkable: true
                                                    Accessible.checked: selected
                                                    Accessible.name: modelData.name + ", " + window.formatBytes(modelData.bytes)
                                                    onClicked: window.setLauncherSelected(modelData.projectId, !selected)
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: launcherRow.activeFocus ? Qt.lighter(theme.sidebarBackground, 1.12)
                                                            : launcherRow.hovered ? theme.controlHover : "transparent"
                                                        border.width: launcherRow.activeFocus ? 2 : 0
                                                        border.color: theme.accent
                                                    }
                                                    contentItem: RowLayout {
                                                        spacing: 14
                                                        opacity: launcherRow.enabled ? 1 : 0.5
                                                        Rectangle {
                                                            Layout.leftMargin: 4
                                                            implicitWidth: 20
                                                            implicitHeight: 20
                                                            radius: 6
                                                            color: launcherRow.selected ? theme.accent : "transparent"
                                                            border.width: 2
                                                            border.color: launcherRow.selected ? theme.accent : theme.textMuted
                                                            Label {
                                                                anchors.centerIn: parent
                                                                visible: launcherRow.selected
                                                                text: "\u2713"
                                                                color: theme.accentText
                                                                font.pixelSize: 12 * theme.fontScale
                                                                font.bold: true
                                                            }
                                                        }
                                                        Label {
                                                            text: launcherRow.modelData.name
                                                            color: theme.textPrimary
                                                            font.pixelSize: 13.5 * theme.fontScale
                                                            font.weight: Font.DemiBold
                                                            elide: Text.ElideRight
                                                            Layout.maximumWidth: launcherRow.width * 0.5
                                                        }
                                                        Label {
                                                            Layout.fillWidth: true
                                                            text: launcherRow.modelData.systems
                                                                + (launcherRow.modelData.withoutGame ? " \u00B7 no game in your library" : "")
                                                            color: theme.textMuted
                                                            font.pixelSize: 11.5 * theme.fontScale
                                                            elide: Text.ElideRight
                                                        }
                                                        Label {
                                                            Layout.rightMargin: 6
                                                            text: storageUsage.measuring && launcherRow.modelData.bytes === 0
                                                                ? "\u2026" : window.formatBytes(launcherRow.modelData.bytes)
                                                            color: theme.textSecondary
                                                            font.pixelSize: 13 * theme.fontScale
                                                        }
                                                    }
                                                }
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                Layout.leftMargin: 6
                                                Layout.topMargin: 4
                                                text: "Uninstalling asks what to keep of the files each launcher made: its saves, its saves and game data, or nothing. The games in your library are never touched."
                                                color: theme.textMuted
                                                font.pixelSize: 11.5 * theme.fontScale
                                                wrapMode: Text.Wrap
                                            }
                                        }
                                    }
                                    SettingRow {
                                        title: "Data folder"
                                        description: platformManager.dataDirectory
                                        Button {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            text: "Open folder"
                                            onClicked: Qt.openUrlExternally(window.fileUrl(platformManager.dataDirectory))
                                            background: Rectangle {
                                                radius: 9
                                                color: parent.activeFocus ? theme.elevatedSurface
                                                    : (parent.highlighted ? theme.accent : theme.surface)
                                                border.color: theme.accent
                                                border.width: parent.activeFocus ? 2 : 0
                                            }
                                            contentItem: Label {
                                                text: parent.text
                                                color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                opacity: parent.enabled ? 1 : 0.5
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            leftPadding: 16
                                            rightPadding: 16
                                            implicitHeight: 38
                                        }
                                    }

                                    SettingsGroupLabel { text: "DIAGNOSTICS" }
                                    SettingRow {
                                        title: "Runtime log"
                                        description: "Attach these when reporting a problem. Your home folder's name is left out."
                                        Button {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            text: "Open log folder"
                                            onClicked: Qt.openUrlExternally(window.fileUrl(platformManager.dataDirectory + "/logs"))
                                            background: Rectangle {
                                                radius: 9
                                                color: parent.activeFocus ? theme.elevatedSurface
                                                    : (parent.highlighted ? theme.accent : theme.surface)
                                                border.color: theme.accent
                                                border.width: parent.activeFocus ? 2 : 0
                                            }
                                            contentItem: Label {
                                                text: parent.text
                                                color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                opacity: parent.enabled ? 1 : 0.5
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            leftPadding: 16
                                            rightPadding: 16
                                            implicitHeight: 38
                                        }
                                    }
                                    SettingRow {
                                        title: "Detailed logging"
                                        description: "Adds more detail to the log while tracking down a problem. Leave it off otherwise."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            checked: settingsManager.detailedLogging
                                            onToggled: settingsManager.setDetailedLogging(checked)
                                            Accessible.name: "Detailed logging"
                                        }
                                    }

                                    SettingsGroupLabel { text: "RESET" }
                                    SettingRow {
                                        title: "Reset settings"
                                        description: window.resetSettingsArmed
                                            ? "Press again to reset and restart RecompStation."
                                            : "Puts every setting back to its default. Your games, library folder, covers, launchers and TheGamesDB key are kept."
                                        Button {
                                            id: resetSettingsButton
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            text: window.resetSettingsArmed ? "Confirm reset" : "Reset…"
                                            highlighted: window.resetSettingsArmed
                                            onClicked: {
                                                if (!window.resetSettingsArmed) {
                                                    window.resetSettingsArmed = true
                                                    resetSettingsDisarmTimer.restart()
                                                    return
                                                }
                                                window.resetSettingsArmed = false
                                                libraryVisualSettings.waveColor = "theme"
                                                libraryVisualSettings.waveCustomHue = 220
                                                libraryVisualSettings.waveMotion = "normal"
                                                libraryVisualSettings.waveQuality = "auto"
                                                libraryVisualSettings.wallpaperFit = "fill"
                                                libraryVisualSettings.wallpaperDim = 15
                                                if (settingsManager.resetPreferences())
                                                    settingsManager.requestApplicationRestart("Application")
                                            }
                                            background: Rectangle {
                                                radius: 9
                                                color: parent.activeFocus ? theme.elevatedSurface
                                                    : (parent.highlighted ? theme.accent : theme.surface)
                                                border.color: theme.accent
                                                border.width: parent.activeFocus ? 2 : 0
                                            }
                                            contentItem: Label {
                                                text: parent.text
                                                color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                opacity: parent.enabled ? 1 : 0.5
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            leftPadding: 16
                                            rightPadding: 16
                                            implicitHeight: 38
                                            Timer {
                                                id: resetSettingsDisarmTimer
                                                interval: 6000
                                                onTriggered: window.resetSettingsArmed = false
                                            }
                                        }
                                    }
                                    Item { Layout.preferredHeight: 16 }
                                }
                            }

                            ScrollView {
                                id: metadataContent
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.topMargin: 6
                                anchors.bottomMargin: 64
                                anchors.leftMargin: 8
                                width: Math.min(parent.width - 16, window.settingsContentMaxWidth)
                                clip: true
                                visible: settingsPage.section === "Metadata"
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                ColumnLayout {
                                    width: metadataContent.availableWidth
                                    spacing: 8

                                    Label {
                                        text: "Metadata"
                                        color: theme.textPrimary
                                        font.pixelSize: 30 * theme.fontScale
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        text: "Where game names, descriptions, covers and screenshots come from."
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    SettingsGroupLabel { text: "PROVIDERS" }

                                    // TheGamesDB: online, needs a key.
                                    Rectangle {
                                        id: theGamesDbCard
                                        Layout.fillWidth: true
                                        implicitHeight: theGamesDbColumn.implicitHeight + 28
                                        radius: 12
                                        color: theme.sidebarBackground
                                        border.width: window.isDescendantOf(window.activeFocusItem, theGamesDbCard) ? 2 : 0
                                        border.color: theme.accent
                                        property bool editingKey: false
                                        readonly property string keySource: settingsManager.theGamesDbKeySource
                                        readonly property string connection: metadataManager.connectionState

                                        ColumnLayout {
                                            id: theGamesDbColumn
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            anchors.margins: 14
                                            anchors.leftMargin: 18
                                            spacing: 10
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 12
                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 3
                                                    Label {
                                                        text: "TheGamesDB  <font color=\"" + theme.textMuted + "\">· online</font>"
                                                        textFormat: Text.StyledText
                                                        color: theme.textPrimary
                                                        font.pixelSize: 14.5 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                    }
                                                    Label {
                                                        Layout.fillWidth: true
                                                        text: "Descriptions, ratings, covers and gameplay screenshots. Needs a free API key."
                                                        color: theme.textMuted
                                                        font.pixelSize: 12 * theme.fontScale
                                                        wrapMode: Text.Wrap
                                                    }
                                                }
                                                StatusPill {
                                                    text: !settingsManager.theGamesDbEnabled ? "Off"
                                                        : theGamesDbCard.connection === "connected" ? "● Connected"
                                                        : theGamesDbCard.connection === "ready" ? "● Ready"
                                                        : theGamesDbCard.connection === "checking" ? "Checking…"
                                                        : theGamesDbCard.connection === "unconfigured" ? "No key"
                                                        : "● Can't connect"
                                                    tone: !settingsManager.theGamesDbEnabled ? "neutral"
                                                        : (theGamesDbCard.connection === "connected"
                                                            || theGamesDbCard.connection === "ready") ? "good"
                                                        : theGamesDbCard.connection === "error" ? "bad" : "warning"
                                                }
                                                ToggleSwitch {
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    checked: settingsManager.theGamesDbEnabled
                                                    onToggled: settingsManager.setTheGamesDbEnabled(checked)
                                                    Accessible.name: "Use TheGamesDB"
                                                }
                                            }
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8
                                                visible: settingsManager.theGamesDbEnabled
                                                Rectangle {
                                                    Layout.fillWidth: true
                                                    Layout.preferredHeight: 38
                                                    radius: 9
                                                    color: theme.windowBackground
                                                    border.width: theGamesDbKeyField.activeFocus ? 2 : 1
                                                    border.color: theGamesDbKeyField.activeFocus ? theme.accent : theme.divider
                                                    Label {
                                                        anchors.fill: parent
                                                        anchors.leftMargin: 12
                                                        anchors.rightMargin: 12
                                                        visible: !theGamesDbCard.editingKey
                                                        verticalAlignment: Text.AlignVCenter
                                                        elide: Text.ElideRight
                                                        text: theGamesDbCard.keySource === "none" ? "No key yet"
                                                            : "••••••••••••••••••••" + settingsManager.theGamesDbKeyHint
                                                        color: theGamesDbCard.keySource === "none" ? theme.textMuted : theme.textSecondary
                                                        font.family: "monospace"
                                                        font.pixelSize: 13 * theme.fontScale
                                                    }
                                                    TextField {
                                                        id: theGamesDbKeyField
                                                        anchors.fill: parent
                                                        visible: theGamesDbCard.editingKey
                                                        activeFocusOnTab: theGamesDbCard.editingKey
                                                        placeholderText: "Paste your TheGamesDB API key"
                                                        echoMode: TextInput.Password
                                                        passwordMaskDelay: 600
                                                        font.family: "monospace"
                                                        font.pixelSize: 13 * theme.fontScale
                                                        color: theme.textPrimary
                                                        background: Item {}
                                                        leftPadding: 12
                                                        rightPadding: 12
                                                        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                                                        onAccepted: theGamesDbSaveKeyButton.clicked()
                                                        Keys.onEscapePressed: (event) => {
                                                            theGamesDbCard.editingKey = false
                                                            theGamesDbKeyChangeButton.forceActiveFocus()
                                                            event.accepted = true
                                                        }
                                                    }
                                                }
                                                Button {
                                                    id: theGamesDbKeyChangeButton
                                                    visible: !theGamesDbCard.editingKey && theGamesDbCard.keySource !== "environment"
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    text: theGamesDbCard.keySource === "none" ? "Add key" : "Change key"
                                                    highlighted: theGamesDbCard.keySource === "none"
                                                    onClicked: {
                                                        theGamesDbKeyField.text = ""
                                                        theGamesDbCard.editingKey = true
                                                        window.theGamesDbKeyMessage = ""
                                                        Qt.callLater(function() { theGamesDbKeyField.forceActiveFocus() })
                                                    }
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: parent.activeFocus ? theme.elevatedSurface
                                                            : (parent.highlighted ? theme.accent : theme.surface)
                                                        border.color: theme.accent
                                                        border.width: parent.activeFocus ? 2 : 0
                                                    }
                                                    contentItem: Label {
                                                        text: parent.text
                                                        color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                        opacity: parent.enabled ? 1 : 0.5
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    leftPadding: 16
                                                    rightPadding: 16
                                                    implicitHeight: 38
                                                }
                                                Button {
                                                    id: theGamesDbSaveKeyButton
                                                    visible: theGamesDbCard.editingKey
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    text: "Save"
                                                    highlighted: true
                                                    onClicked: {
                                                        if (settingsManager.saveTheGamesDbApiKey(theGamesDbKeyField.text)) {
                                                            window.theGamesDbKeyMessage = "Key saved. Checking it with TheGamesDB…"
                                                            theGamesDbCard.editingKey = false
                                                            theGamesDbKeyField.text = ""
                                                            Qt.callLater(function() { theGamesDbKeyChangeButton.forceActiveFocus() })
                                                        } else {
                                                            window.theGamesDbKeyMessage = "That doesn't look like a TheGamesDB key: it should be 16 to 128 letters and digits."
                                                        }
                                                    }
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: parent.activeFocus ? theme.elevatedSurface
                                                            : (parent.highlighted ? theme.accent : theme.surface)
                                                        border.color: theme.accent
                                                        border.width: parent.activeFocus ? 2 : 0
                                                    }
                                                    contentItem: Label {
                                                        text: parent.text
                                                        color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                        opacity: parent.enabled ? 1 : 0.5
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    leftPadding: 16
                                                    rightPadding: 16
                                                    implicitHeight: 38
                                                }
                                                Button {
                                                    visible: theGamesDbCard.editingKey
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    text: "Cancel"
                                                    onClicked: {
                                                        theGamesDbCard.editingKey = false
                                                        theGamesDbKeyField.text = ""
                                                        window.theGamesDbKeyMessage = ""
                                                        theGamesDbKeyChangeButton.forceActiveFocus()
                                                    }
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: parent.activeFocus ? theme.elevatedSurface
                                                            : (parent.highlighted ? theme.accent : theme.surface)
                                                        border.color: theme.accent
                                                        border.width: parent.activeFocus ? 2 : 0
                                                    }
                                                    contentItem: Label {
                                                        text: parent.text
                                                        color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                        opacity: parent.enabled ? 1 : 0.5
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    leftPadding: 16
                                                    rightPadding: 16
                                                    implicitHeight: 38
                                                }
                                                Button {
                                                    visible: !theGamesDbCard.editingKey && theGamesDbCard.keySource !== "none"
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    text: metadataManager.connectionState === "checking" ? "Testing…" : "Test"
                                                    enabled: metadataManager.connectionState !== "checking"
                                                    onClicked: {
                                                        window.theGamesDbKeyMessage = ""
                                                        metadataManager.refreshProvider()
                                                    }
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: parent.activeFocus ? theme.elevatedSurface
                                                            : (parent.highlighted ? theme.accent : theme.surface)
                                                        border.color: theme.accent
                                                        border.width: parent.activeFocus ? 2 : 0
                                                    }
                                                    contentItem: Label {
                                                        text: parent.text
                                                        color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                        opacity: parent.enabled ? 1 : 0.5
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    leftPadding: 16
                                                    rightPadding: 16
                                                    implicitHeight: 38
                                                }
                                                Button {
                                                    visible: !theGamesDbCard.editingKey && theGamesDbCard.keySource === "saved"
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    text: "Remove"
                                                    onClicked: {
                                                        settingsManager.clearTheGamesDbApiKey()
                                                        window.theGamesDbKeyMessage = "Saved key removed."
                                                    }
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: parent.activeFocus ? theme.elevatedSurface
                                                            : (parent.highlighted ? theme.accent : theme.surface)
                                                        border.color: theme.accent
                                                        border.width: parent.activeFocus ? 2 : 0
                                                    }
                                                    contentItem: Label {
                                                        text: parent.text
                                                        color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                        opacity: parent.enabled ? 1 : 0.5
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    leftPadding: 16
                                                    rightPadding: 16
                                                    implicitHeight: 38
                                                }
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                visible: settingsManager.theGamesDbEnabled && text.length > 0
                                                text: {
                                                    if (window.theGamesDbKeyMessage.length > 0 && theGamesDbCard.connection !== "connected"
                                                            && theGamesDbCard.connection !== "ready"
                                                            && theGamesDbCard.connection !== "error")
                                                        return window.theGamesDbKeyMessage
                                                    const parts = []
                                                    if (theGamesDbCard.keySource === "environment")
                                                        parts.push("Using the key from RECOMPSTATION_TGDB_API_KEY")
                                                    else if (theGamesDbCard.keySource === "saved")
                                                        parts.push("Key saved privately")
                                                    // A public key's allowance is a rolling 30 days.
                                                    if ((theGamesDbCard.connection === "connected" || theGamesDbCard.connection === "ready")
                                                            && metadataManager.remainingAllowance >= 0)
                                                        parts.push(metadataManager.remainingAllowance.toLocaleString(Qt.locale(), "f", 0)
                                                            + " requests left")
                                                    if (metadataManager.automaticPauseReason.length > 0)
                                                        parts.push(metadataManager.automaticPauseReason)
                                                    if (theGamesDbCard.connection === "error")
                                                        parts.push(metadataManager.connectionError)
                                                    return parts.join(" · ")
                                                }
                                                color: theGamesDbCard.connection === "error" ? theme.error : theme.textMuted
                                                font.pixelSize: 11.5 * theme.fontScale
                                                wrapMode: Text.Wrap
                                            }
                                        }
                                    }

                                    // LaunchBox: offline catalog, no key.
                                    Rectangle {
                                        id: launchBoxCard
                                        Layout.fillWidth: true
                                        implicitHeight: launchBoxColumn.implicitHeight + 28
                                        radius: 12
                                        color: theme.sidebarBackground
                                        border.width: window.isDescendantOf(window.activeFocusItem, launchBoxCard) ? 2 : 0
                                        border.color: theme.accent

                                        ColumnLayout {
                                            id: launchBoxColumn
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            anchors.margins: 14
                                            anchors.leftMargin: 18
                                            spacing: 10
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 12
                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 3
                                                    Label {
                                                        text: "LaunchBox Games Database  <font color=\"" + theme.textMuted + "\">· offline catalog</font>"
                                                        textFormat: Text.StyledText
                                                        color: theme.textPrimary
                                                        font.pixelSize: 14.5 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                    }
                                                    Label {
                                                        Layout.fillWidth: true
                                                        text: "Descriptions, covers and screenshots from a catalog kept on your computer. No key needed, and it works offline once downloaded (about 106 MB)."
                                                        color: theme.textMuted
                                                        font.pixelSize: 12 * theme.fontScale
                                                        wrapMode: Text.Wrap
                                                    }
                                                }
                                                StatusPill {
                                                    text: !settingsManager.launchBoxEnabled ? "Off"
                                                        : launchBoxCatalogManager.busy ? "Working…"
                                                        : launchBoxCatalogManager.catalogAvailable
                                                            ? "● Installed · " + window.formatBytes(launchBoxCatalogManager.catalogSizeBytes)
                                                            : "Not downloaded"
                                                    tone: !settingsManager.launchBoxEnabled ? "neutral"
                                                        : launchBoxCatalogManager.catalogAvailable ? "good" : "warning"
                                                }
                                                ToggleSwitch {
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    checked: settingsManager.launchBoxEnabled
                                                    onToggled: settingsManager.setLaunchBoxEnabled(checked)
                                                    Accessible.name: "Use LaunchBox"
                                                }
                                            }
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8
                                                visible: settingsManager.launchBoxEnabled
                                                Label {
                                                    Layout.fillWidth: true
                                                    // An installed catalog never asks to be downloaded,
                                                    // even without a recorded update date.
                                                    text: launchBoxCatalogManager.busy
                                                            || (window.launchBoxStatusMessage.length > 0
                                                                && !launchBoxCatalogManager.catalogAvailable)
                                                        ? window.launchBoxStatusMessage
                                                        : settingsManager.launchBoxLastUpdated.length > 0
                                                            ? "Updated " + window.formatShortDate(settingsManager.launchBoxLastUpdated)
                                                        : launchBoxCatalogManager.catalogAvailable ? "Catalog installed."
                                                        : "Download the catalog to start matching with LaunchBox."
                                                    color: theme.textMuted
                                                    font.pixelSize: 11.5 * theme.fontScale
                                                    wrapMode: Text.Wrap
                                                }
                                                Button {
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    visible: !launchBoxCatalogManager.busy
                                                    text: launchBoxCatalogManager.catalogAvailable ? "Update catalog" : "Download catalog"
                                                    highlighted: !launchBoxCatalogManager.catalogAvailable
                                                    onClicked: launchBoxCatalogManager.updateCatalog()
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: parent.activeFocus ? theme.elevatedSurface
                                                            : (parent.highlighted ? theme.accent : theme.surface)
                                                        border.color: theme.accent
                                                        border.width: parent.activeFocus ? 2 : 0
                                                    }
                                                    contentItem: Label {
                                                        text: parent.text
                                                        color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                        opacity: parent.enabled ? 1 : 0.5
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    leftPadding: 16
                                                    rightPadding: 16
                                                    implicitHeight: 38
                                                }
                                                Button {
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    visible: launchBoxCatalogManager.busy
                                                    text: "Cancel"
                                                    onClicked: launchBoxCatalogManager.cancelUpdate()
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: parent.activeFocus ? theme.elevatedSurface
                                                            : (parent.highlighted ? theme.accent : theme.surface)
                                                        border.color: theme.accent
                                                        border.width: parent.activeFocus ? 2 : 0
                                                    }
                                                    contentItem: Label {
                                                        text: parent.text
                                                        color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                        opacity: parent.enabled ? 1 : 0.5
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    leftPadding: 16
                                                    rightPadding: 16
                                                    implicitHeight: 38
                                                }
                                            }
                                            // A catalog downloaded before a system was supported has
                                            // none of its games: say which, and that Update fixes it.
                                            Label {
                                                Layout.fillWidth: true
                                                visible: settingsManager.launchBoxEnabled && !launchBoxCatalogManager.busy
                                                    && launchBoxCatalogManager.missingSystems.length > 0
                                                text: "Your catalog has no games for "
                                                    + launchBoxCatalogManager.missingSystems.map(p => window.platformDisplayName(p)).join(", ")
                                                    + ". It was downloaded before RecompStation supported "
                                                    + (launchBoxCatalogManager.missingSystems.length === 1 ? "it" : "them")
                                                    + ". Update catalog adds them."
                                                color: theme.warningText
                                                font.pixelSize: 12 * theme.fontScale
                                                wrapMode: Text.Wrap
                                            }
                                            LaunchBoxProgress {
                                                Layout.fillWidth: true
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                visible: settingsManager.launchBoxEnabled && launchBoxArtworkManager.status.length > 0
                                                text: launchBoxArtworkManager.status
                                                color: theme.textMuted
                                                font.pixelSize: 11.5 * theme.fontScale
                                                wrapMode: Text.Wrap
                                            }
                                        }
                                    }

                                    SettingRow {
                                        title: "Ask first"
                                        description: settingsManager.metadataProviderOrder === "launchbox"
                                            ? "LaunchBox is checked first; TheGamesDB fills in games it doesn't know."
                                            : "TheGamesDB is checked first; LaunchBox fills in games it can't match or when it's unreachable."
                                        ValueCycler {
                                            options: [
                                                { label: "LaunchBox", value: "launchbox" },
                                                { label: "TheGamesDB", value: "thegamesdb" }
                                            ]
                                            value: settingsManager.metadataProviderOrder
                                            onPicked: (order) => settingsManager.setMetadataProviderOrder(order)
                                        }
                                    }

                                    SettingsGroupLabel { text: "AUTOMATION" }
                                    SettingRow {
                                        title: "Match new games automatically"
                                        description: "Looks up new games as soon as they're found. If a source can't be reached, it tries again later."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            checked: settingsManager.automaticMetadataMatchingEnabled
                                            onToggled: settingsManager.setAutomaticMetadataMatchingEnabled(checked)
                                            Accessible.name: "Match new games automatically"
                                        }
                                    }
                                    SettingRow {
                                        title: "Download covers and screenshots"
                                        description: "Right after a game is matched."
                                        ToggleSwitch {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            checked: settingsManager.automaticArtworkDownloadsEnabled
                                            onToggled: settingsManager.setAutomaticArtworkDownloadsEnabled(checked)
                                            Accessible.name: "Download covers and screenshots automatically"
                                        }
                                    }

                                    SettingsGroupLabel { text: "WHOLE LIBRARY" }
                                    SettingRow {
                                        title: "Refresh all metadata"
                                        description: metadataMatcher.busy && metadataMatcher.totalCount > 0
                                            ? "Matching " + metadataMatcher.completedCount + " of " + metadataMatcher.totalCount + "…"
                                            : "Retries every game without a match, and fetches missing covers and screenshots. Existing matches are kept."
                                        Button {
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            text: window.universalRefreshPending || metadataMatcher.busy ? "Refreshing…" : "Refresh"
                                            highlighted: true
                                            enabled: (metadataManager.configured
                                                || (settingsManager.launchBoxEnabled && launchBoxCatalogManager.catalogAvailable))
                                                && !window.universalRefreshPending
                                                && !metadataMatcher.busy
                                                && !screenshotManager.busy
                                                && !launchBoxCatalogManager.busy
                                            onClicked: {
                                                window.universalRefreshPending = true
                                                window.scanMessage = "Refreshing metadata and available artwork for your library…"
                                                metadataMatcher.scrapeLibrary(true, true)
                                            }
                                                    background: Rectangle {
                                                        radius: 9
                                                        color: parent.activeFocus ? theme.elevatedSurface
                                                            : (parent.highlighted ? theme.accent : theme.surface)
                                                        border.color: theme.accent
                                                        border.width: parent.activeFocus ? 2 : 0
                                                    }
                                                    contentItem: Label {
                                                        text: parent.text
                                                        color: parent.highlighted && !parent.activeFocus ? theme.accentText : theme.textPrimary
                                                        opacity: parent.enabled ? 1 : 0.5
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.weight: Font.DemiBold
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    leftPadding: 16
                                                    rightPadding: 16
                                                    implicitHeight: 38
                                        }
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.leftMargin: 4
                                        visible: !settingsPreviewPane.visible && metadataMatcher.status.length > 0
                                        text: metadataMatcher.status
                                        color: theme.textMuted
                                        font.pixelSize: 12 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    Item { Layout.preferredHeight: 16 }
                                }
                            }

                            ScrollView {
                                id: controllerContent
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.topMargin: 6
                                anchors.bottomMargin: 64
                                anchors.leftMargin: 8
                                width: Math.min(parent.width - 16, window.settingsContentMaxWidth)
                                clip: true
                                visible: settingsPage.section === "Controller"
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                ColumnLayout {
                                    width: controllerContent.availableWidth
                                    spacing: 16

                                    Label {
                                        text: "Controller"
                                        color: theme.textPrimary
                                        font.pixelSize: 30 * theme.fontScale
                                        font.bold: true
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        text: "Your controller, the button symbols RecompStation shows, and what each button does."
                                        color: theme.textSecondary
                                        font.pixelSize: 14 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }

                                    // Connected device: a line drawing of its layout, no logos.
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: controllerInfoColumn.implicitHeight + 32
                                        radius: 12
                                        color: theme.sidebarBackground
                                        RowLayout {
                                            id: controllerInfoColumn
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.verticalCenter: parent.verticalCenter
                                            anchors.leftMargin: 20
                                            anchors.rightMargin: 18
                                            spacing: 20
                                            // The mockup's picture (Controller-Icons, user
                                            // 2027-01-01), the same shapes as the hint bar's badge;
                                            // keyboard and mouse when no controller is connected.
                                            // The button test keeps its detailed drawing.
                                            ControllerPicture {
                                                Layout.preferredWidth: 150
                                                Layout.preferredHeight: 93
                                                kind: controllerManager.connected ? window.controllerDrawing : "keyboard"
                                                lineColor: controllerManager.connected ? theme.textSecondary : theme.textSubtle
                                                accentColor: controllerManager.connected ? theme.accent : theme.textSubtle
                                                opacity: controllerManager.connected ? 1.0 : 0.7
                                            }
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 5
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: controllerManager.connected
                                                        ? controllerManager.controllerName : "No controller connected"
                                                    color: theme.textPrimary
                                                    font.pixelSize: 17 * theme.fontScale
                                                    font.bold: true
                                                    elide: Text.ElideRight
                                                }
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: controllerManager.connected ? window.layoutDescription()
                                                        : controllerManager.available
                                                            ? "Connect a controller by USB or Bluetooth; it is picked up automatically."
                                                            : "Controller support is unavailable in this build."
                                                    color: theme.textSecondary
                                                    font.pixelSize: 12.5 * theme.fontScale
                                                    wrapMode: Text.Wrap
                                                }
                                                Label {
                                                    Layout.fillWidth: true
                                                    visible: controllerManager.connected
                                                    text: "Button prompts across RecompStation use these symbols."
                                                    color: theme.textMuted
                                                    font.pixelSize: 12 * theme.fontScale
                                                    wrapMode: Text.Wrap
                                                }
                                            }
                                            StatusPill {
                                                text: controllerManager.connected ? "● Connected" : "Not connected"
                                                tone: controllerManager.connected ? "good" : "neutral"
                                            }
                                        }
                                    }

                                    SettingsGroupLabel { text: "OPTIONS" }
                                    SettingRow {
                                        title: "Controller navigation"
                                        description: "Use a connected controller to move around RecompStation. Keyboard and mouse always work."
                                        ToggleSwitch {
                                            checked: controllerManager.inputEnabled
                                            onToggled: controllerManager.inputEnabled = checked
                                            Accessible.name: "Controller navigation"
                                        }
                                    }

                                    SettingsGroupLabel { text: "BUTTON MAPPINGS" }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 2
                                        text: controllerManager.connected
                                            ? "Saved separately for this controller. Add another input to any action, or replace its inputs."
                                            : "Connect a controller to change its mappings."
                                        color: theme.textSecondary
                                        font.pixelSize: 12 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                    Repeater {
                                        id: mappingRows
                                        model: window.mappingActions
                                        delegate: Rectangle {
                                            id: mappingRow
                                            required property var modelData
                                            readonly property string actionKey: modelData.key
                                            readonly property bool capturing: controllerManager.mappingCaptureActive
                                                && controllerManager.mappingCaptureAction === actionKey
                                            readonly property bool replacing: capturing
                                                && controllerManager.mappingCaptureReplaceExisting
                                            readonly property bool waitingForRelease: capturing
                                                && controllerManager.mappingCaptureWaitingForRelease
                                                && controllerManager.mappingCaptureHeldInput.length > 0
                                            readonly property bool flashing: window.mappingFlash.action === actionKey
                                            readonly property string conflictLabel: flashing
                                                && window.mappingFlash.kind === "added"
                                                ? window.mappingConflict(actionKey, window.mappingFlash.input) : ""
                                            readonly property var bindings: {
                                                const revision = controllerManager.profileRevision
                                                const profile = settingsManager.controllerProfile(controllerManager.controllerGuid)
                                                return profile[actionKey] || []
                                            }
                                            Layout.fillWidth: true
                                            implicitHeight: mappingColumn.implicitHeight + 24
                                            radius: 12
                                            clip: true
                                            // Rows other than the one listening step back.
                                            opacity: controllerManager.mappingCaptureActive && !capturing ? 0.42 : 1
                                            color: capturing ? theme.surface : theme.sidebarBackground
                                            border.width: capturing || (flashing && window.mappingFlash.kind === "added") ? 2 : 1
                                            border.color: capturing ? theme.accent
                                                : flashing && window.mappingFlash.kind === "added"
                                                    ? (conflictLabel.length > 0 ? theme.warning : theme.success)
                                                : theme.divider
                                            Accessible.role: Accessible.Grouping
                                            Accessible.name: modelData.label
                                            function focusAdd() { addMappingButton.forceActiveFocus() }

                                            ColumnLayout {
                                                id: mappingColumn
                                                anchors.left: parent.left
                                                anchors.right: parent.right
                                                anchors.top: parent.top
                                                anchors.margins: 12
                                                anchors.leftMargin: 16
                                                spacing: 10
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 10
                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 7
                                                        Label {
                                                            text: mappingRow.modelData.label
                                                            color: theme.textPrimary
                                                            font.pixelSize: 13.5 * theme.fontScale
                                                            font.bold: true
                                                        }
                                                        Flow {
                                                            Layout.fillWidth: true
                                                            spacing: 6
                                                            Repeater {
                                                                id: bindingRepeater
                                                                model: mappingRow.bindings
                                                                delegate: Rectangle {
                                                                    id: bindingChip
                                                                    required property var modelData
                                                                    required property int index
                                                                    readonly property bool isNew: mappingRow.flashing
                                                                        && window.mappingFlash.kind === "added"
                                                                        && window.mappingFlash.input === modelData
                                                                    implicitWidth: bindingChipRow.implicitWidth + 14
                                                                    implicitHeight: Math.round(30 * theme.fontScale)
                                                                    radius: 8
                                                                    // Replace mode strikes out what the new input replaces.
                                                                    opacity: mappingRow.replacing ? 0.45 : 1
                                                                    color: isNew ? Qt.rgba(theme.success.r, theme.success.g, theme.success.b, 0.16)
                                                                        : theme.surface
                                                                    border.width: isNew ? 2 : 1
                                                                    border.color: isNew
                                                                        ? (mappingRow.conflictLabel.length > 0 ? theme.warning : theme.success)
                                                                        : theme.divider
                                                                    RowLayout {
                                                                        id: bindingChipRow
                                                                        anchors.fill: parent
                                                                        anchors.leftMargin: 9
                                                                        anchors.rightMargin: 4
                                                                        spacing: 4
                                                                        InputKeyChip {
                                                                            bare: true
                                                                            size: 24
                                                                            key: window.inputGlyph(bindingChip.modelData)
                                                                            token: bindingChip.modelData
                                                                            round: window.isFaceButton(bindingChip.modelData)
                                                                            keyColor: window.isFaceButton(bindingChip.modelData)
                                                                                ? window.inputGlyphColor(bindingChip.modelData) : theme.textPrimary
                                                                            strikeout: mappingRow.replacing
                                                                        }
                                                                        Button {
                                                                            id: removeBindingButton
                                                                            // The last input of an action can't be removed.
                                                                            visible: bindingRepeater.count > 1 && !mappingRow.capturing
                                                                            enabled: controllerManager.connected && !controllerManager.mappingCaptureActive
                                                                            activeFocusOnTab: true
                                                                            focusPolicy: Qt.StrongFocus
                                                                            implicitWidth: 22
                                                                            implicitHeight: 22
                                                                            padding: 0
                                                                            Accessible.name: "Remove " + window.inputGlyph(bindingChip.modelData)
                                                                                + " from " + mappingRow.modelData.label
                                                                            background: Rectangle {
                                                                                radius: 6
                                                                                color: removeBindingButton.activeFocus || removeBindingButton.hovered
                                                                                    ? theme.elevatedSurface : "transparent"
                                                                                border.color: theme.accent
                                                                                border.width: removeBindingButton.activeFocus ? 2 : 0
                                                                            }
                                                                            contentItem: Label {
                                                                                text: "×"
                                                                                color: theme.textMuted
                                                                                font.pixelSize: 14 * theme.fontScale
                                                                                horizontalAlignment: Text.AlignHCenter
                                                                                verticalAlignment: Text.AlignVCenter
                                                                            }
                                                                            onClicked: {
                                                                                const profile = settingsManager.controllerProfile(controllerManager.controllerGuid)
                                                                                const current = profile[mappingRow.actionKey] || []
                                                                                if (current.length <= 1)
                                                                                    return
                                                                                const updated = current.slice()
                                                                                updated.splice(bindingChip.index, 1)
                                                                                profile[mappingRow.actionKey] = updated
                                                                                if (settingsManager.saveControllerProfile(controllerManager.controllerGuid, profile))
                                                                                    controllerManager.reloadControllerProfile()
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                        Label {
                                                            visible: bindingRepeater.count === 0
                                                            text: "No inputs yet"
                                                            color: theme.textSecondary
                                                            font.pixelSize: 12 * theme.fontScale
                                                        }
                                                    }
                                                    SettingsButton {
                                                        id: addMappingButton
                                                        visible: !mappingRow.capturing
                                                        text: "Add"
                                                        glyph: "+"
                                                        enabled: controllerManager.connected && !controllerManager.mappingCaptureActive
                                                        Accessible.name: "Add an input to " + mappingRow.modelData.label
                                                        onClicked: controllerManager.startMappingCapture(mappingRow.actionKey, false)
                                                    }
                                                    SettingsButton {
                                                        visible: !mappingRow.capturing
                                                        text: "Replace"
                                                        enabled: controllerManager.connected && !controllerManager.mappingCaptureActive
                                                        Accessible.name: "Replace the inputs of " + mappingRow.modelData.label
                                                        onClicked: controllerManager.startMappingCapture(mappingRow.actionKey, true)
                                                    }
                                                    SettingsButton {
                                                        id: cancelMappingCaptureButton
                                                        visible: mappingRow.capturing
                                                        text: "Cancel"
                                                        onClicked: controllerManager.cancelMappingCapture()
                                                        // Keep focus on the row while it listens, so keyboard
                                                        // users can cancel straight away.
                                                        onVisibleChanged: if (visible) forceActiveFocus()
                                                    }
                                                }

                                                // Listening panel: what to do now, and how long is left.
                                                Rectangle {
                                                    visible: mappingRow.capturing
                                                    Layout.fillWidth: true
                                                    implicitHeight: listenRow.implicitHeight + 24
                                                    radius: 10
                                                    color: theme.windowBackground
                                                    border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.35)
                                                    RowLayout {
                                                        id: listenRow
                                                        anchors.left: parent.left
                                                        anchors.right: parent.right
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        anchors.leftMargin: 14
                                                        anchors.rightMargin: 14
                                                        spacing: 14
                                                        Rectangle {
                                                            id: listenRing
                                                            Layout.preferredWidth: 34
                                                            Layout.preferredHeight: 34
                                                            radius: 17
                                                            color: "transparent"
                                                            border.width: 2
                                                            border.color: mappingRow.waitingForRelease ? theme.textMuted : theme.accent
                                                            Rectangle {
                                                                anchors.centerIn: parent
                                                                width: 12
                                                                height: 12
                                                                radius: 6
                                                                color: mappingRow.waitingForRelease ? "transparent" : theme.accent
                                                                border.width: mappingRow.waitingForRelease ? 2 : 0
                                                                border.color: theme.textMuted
                                                            }
                                                            // A slow pulse while listening (off under Reduced motion).
                                                            SequentialAnimation on opacity {
                                                                running: mappingRow.capturing && !mappingRow.waitingForRelease
                                                                    && !settingsManager.reducedMotion
                                                                loops: Animation.Infinite
                                                                NumberAnimation { to: 0.45; duration: 700; easing.type: Easing.InOutSine }
                                                                NumberAnimation { to: 1.0; duration: 700; easing.type: Easing.InOutSine }
                                                                onRunningChanged: if (!running) listenRing.opacity = 1
                                                            }
                                                        }
                                                        ColumnLayout {
                                                            Layout.fillWidth: true
                                                            spacing: 3
                                                            Label {
                                                                Layout.fillWidth: true
                                                                textFormat: Text.StyledText
                                                                text: mappingRow.waitingForRelease
                                                                    ? "Let go of " + window.inputGlyphMarkup(controllerManager.mappingCaptureHeldInput) + " first"
                                                                    : mappingRow.replacing
                                                                        ? "Press the new input for " + mappingRow.modelData.label
                                                                        : "Press an input for " + mappingRow.modelData.label
                                                                color: theme.textPrimary
                                                                font.pixelSize: 14.5 * theme.fontScale
                                                                font.bold: true
                                                                wrapMode: Text.Wrap
                                                            }
                                                            Label {
                                                                Layout.fillWidth: true
                                                                textFormat: Text.StyledText
                                                                text: mappingRow.waitingForRelease
                                                                    ? "The button you used to start isn't recorded."
                                                                    : mappingRow.replacing && mappingRow.bindings.length > 0
                                                                        ? "It replaces " + mappingRow.bindings.map(b => window.inputGlyphMarkup(b)).join(" and ")
                                                                        : "A button, trigger, D-pad direction, the left stick or a stick click"
                                                                color: theme.textMuted
                                                                font.pixelSize: 12.5 * theme.fontScale
                                                                wrapMode: Text.Wrap
                                                            }
                                                        }
                                                        Label {
                                                            text: Math.ceil(window.mappingCaptureRemainingMs / 1000) + " s"
                                                            color: theme.textMuted
                                                            font.pixelSize: 13 * theme.fontScale
                                                            font.bold: true
                                                            Accessible.ignored: true
                                                        }
                                                    }
                                                }

                                                // After a capture: added (with a clash warning) or nothing pressed.
                                                RowLayout {
                                                    visible: mappingRow.flashing
                                                    Layout.fillWidth: true
                                                    spacing: 8
                                                    Rectangle {
                                                        visible: window.mappingFlash.kind === "added" && mappingRow.conflictLabel.length === 0
                                                        implicitWidth: addedPillLabel.implicitWidth + 16
                                                        implicitHeight: addedPillLabel.implicitHeight + 6
                                                        radius: height / 2
                                                        color: Qt.rgba(theme.success.r, theme.success.g, theme.success.b, 0.16)
                                                        Label {
                                                            id: addedPillLabel
                                                            anchors.centerIn: parent
                                                            text: "ADDED"
                                                            color: theme.success
                                                            font.pixelSize: 10.5 * theme.fontScale
                                                            font.bold: true
                                                        }
                                                    }
                                                    Label {
                                                        Layout.fillWidth: true
                                                        textFormat: Text.StyledText
                                                        wrapMode: Text.Wrap
                                                        font.pixelSize: 12.5 * theme.fontScale
                                                        color: window.mappingFlash.kind === "timeout" ? theme.textMuted
                                                            : mappingRow.conflictLabel.length > 0 ? theme.warningText : theme.success
                                                        text: window.mappingFlash.kind === "timeout"
                                                            ? "◷  Nothing was pressed, so nothing changed."
                                                            : mappingRow.conflictLabel.length > 0
                                                                ? "⚠  " + window.inputGlyphMarkup(window.mappingFlash.input) + " is also "
                                                                    + mappingRow.conflictLabel + ", so it will do both. Remove it from one of them if that's not what you want."
                                                                : window.inputGlyphMarkup(window.mappingFlash.input) + " now also works for "
                                                                    + mappingRow.modelData.label + "."
                                                    }
                                                }
                                            }

                                            // Countdown along the bottom edge of the listening row.
                                            Rectangle {
                                                visible: mappingRow.capturing
                                                anchors.left: parent.left
                                                anchors.bottom: parent.bottom
                                                height: 3
                                                radius: 1.5
                                                color: theme.accent
                                                width: parent.width * Math.max(0, window.mappingCaptureRemainingMs)
                                                    / controllerManager.mappingCaptureTimeoutMs
                                            }
                                        }
                                    }
                                    SettingRow {
                                        title: "Reset mappings"
                                        description: "Restore this controller's default buttons."
                                        enabled: controllerManager.connected
                                        Button {
                                            id: resetControllerProfileButton
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            enabled: controllerManager.connected
                                            text: "Reset to defaults"
                                            onClicked: controllerManager.resetConnectedControllerProfile()
                                            leftPadding: 16
                                            rightPadding: 16
                                            implicitHeight: 38
                                            background: Rectangle {
                                                radius: 9
                                                color: parent.activeFocus ? theme.elevatedSurface : theme.surface
                                                border.color: theme.accent
                                                border.width: parent.activeFocus ? 2 : 0
                                            }
                                            contentItem: Label {
                                                text: parent.text
                                                color: theme.textPrimary
                                                opacity: parent.enabled ? 1 : 0.5
                                                font.pixelSize: 13 * theme.fontScale
                                                font.weight: Font.DemiBold
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Right-hand pane: a live preview or reference for the current section.
                        // Hidden when the window is too narrow to give the rows room.
                        Rectangle {
                            id: settingsPreviewPane
                            readonly property bool hasContent: settingsPage.section === "Appearance"
                                || settingsPage.section === "Display"
                                || settingsPage.section === "Background"
                                || settingsPage.section === "Metadata"
                                || settingsPage.section === "Controller"
                                || settingsPage.section === "Application"
                                || (settingsPage.section === "Library" && wineSupport.supported)
                            visible: hasContent && settingsLayoutRow.width >= 1180
                            Layout.preferredWidth: Math.max(340, Math.min(460, settingsLayoutRow.width * 0.28))
                            Layout.fillHeight: true
                            radius: 16
                            color: theme.sidebarBackground
                            border.color: theme.divider
                            clip: true

                            readonly property var previewGame: {
                                const games = window.libraryGames || []
                                return games.length > 0 ? games[Math.max(0, Math.min(games.length - 1, gameGrid.currentIndex))] : null
                            }
                            readonly property var previewColors: theme.paletteFor(window.previewThemeId)

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10
                                visible: settingsPage.section === "Appearance"

                                SettingsGroupLabel {
                                    Layout.topMargin: 0
                                    text: "LIVE PREVIEW · " + window.themeTitle(window.previewThemeId).toUpperCase()
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: width * 0.62
                                    radius: 12
                                    color: settingsPreviewPane.previewColors.windowBackground
                                    border.color: settingsPreviewPane.previewColors.divider
                                    clip: true
                                    Behavior on color { enabled: !settingsManager.reducedMotion; ColorAnimation { duration: 160 } }

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        height: 34
                                        color: settingsPreviewPane.previewColors.sidebarBackground
                                        Row {
                                            anchors.verticalCenter: parent.verticalCenter
                                            x: 12
                                            spacing: 6
                                            Rectangle { width: 48; height: 12; radius: 6; color: settingsPreviewPane.previewColors.accent }
                                            Rectangle { width: 34; height: 12; radius: 6; color: settingsPreviewPane.previewColors.surface }
                                            Rectangle { width: 34; height: 12; radius: 6; color: settingsPreviewPane.previewColors.surface }
                                        }
                                    }
                                    GameArtwork {
                                        id: themePreviewCover
                                        x: 14
                                        y: 48
                                        width: parent.width * 0.32
                                        height: parent.height - 62
                                        source: settingsPreviewPane.previewGame ? settingsPreviewPane.previewGame.artworkPath : ""
                                        platform: settingsPreviewPane.previewGame ? settingsPreviewPane.previewGame.platform : ""
                                        reducedMotion: settingsManager.reducedMotion
                                        themeTokens: theme
                                        frameAlignment: "center"
                                    }
                                    Column {
                                        anchors.left: themePreviewCover.right
                                        anchors.leftMargin: 14
                                        anchors.right: parent.right
                                        anchors.rightMargin: 14
                                        y: 56
                                        spacing: 6
                                        Label {
                                            width: parent.width
                                            text: settingsPreviewPane.previewGame
                                                ? (settingsPreviewPane.previewGame.metadataTitle || settingsPreviewPane.previewGame.title) : "Your game"
                                            color: settingsPreviewPane.previewColors.textPrimary
                                            font.pixelSize: 15 * theme.fontScale
                                            font.bold: true
                                            elide: Text.ElideRight
                                        }
                                        Label {
                                            width: parent.width
                                            text: settingsPreviewPane.previewGame
                                                ? window.platformDisplayName(settingsPreviewPane.previewGame.platform) : "Platform"
                                            color: settingsPreviewPane.previewColors.textSecondary
                                            font.pixelSize: 11 * theme.fontScale
                                            elide: Text.ElideRight
                                        }
                                        Row {
                                            spacing: 8
                                            topPadding: 8
                                            Rectangle {
                                                width: 84; height: 28; radius: 7
                                                color: settingsPreviewPane.previewColors.accent
                                                Label {
                                                    anchors.centerIn: parent
                                                    text: "▶  Play"
                                                    color: settingsPreviewPane.previewColors.accentText
                                                    font.pixelSize: 11.5 * theme.fontScale
                                                    font.bold: true
                                                }
                                            }
                                            Rectangle {
                                                width: 70; height: 28; radius: 7
                                                color: settingsPreviewPane.previewColors.elevatedSurface
                                                Label {
                                                    anchors.centerIn: parent
                                                    text: "Details"
                                                    color: settingsPreviewPane.previewColors.textPrimary
                                                    font.pixelSize: 11.5 * theme.fontScale
                                                }
                                            }
                                        }
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: "The preview follows the focused theme. Select it to apply it everywhere."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Item { Layout.fillHeight: true }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10
                                visible: settingsPage.section === "Controller"

                                SettingsGroupLabel { Layout.topMargin: 0; text: "BUTTON TEST" }
                                // The mockup's picture (Controller-Icons, user
                                // 2027-01-01), its parts lighting up as they are pressed.
                                ControllerPicture {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: width * 0.62
                                    kind: window.controllerDrawing
                                    activeInputs: settingsPage.section === "Controller" ? controllerManager.activeInputs : []
                                    lineColor: controllerManager.connected ? theme.textSecondary : theme.textSubtle
                                    accentColor: controllerManager.connected ? theme.accent : theme.textSubtle
                                    litColor: theme.accentHover
                                }
                                // Shoulder buttons and triggers are not on the front of the drawing.
                                Row {
                                    Layout.alignment: Qt.AlignHCenter
                                    spacing: 8
                                    Repeater {
                                        model: ["lefttrigger", "leftshoulder", "back", "start", "rightshoulder", "righttrigger"]
                                        delegate: Rectangle {
                                            required property string modelData
                                            readonly property bool lit: controllerManager.activeInputs.indexOf(modelData) >= 0
                                            width: Math.max(44, shoulderLabel.implicitWidth + 18)
                                            height: 28
                                            radius: 8
                                            color: lit ? theme.accent : theme.surface
                                            Label {
                                                id: shoulderLabel
                                                anchors.centerIn: parent
                                                text: window.inputGlyph(modelData)
                                                color: parent.lit ? theme.accentText : theme.textSecondary
                                                font.pixelSize: 12 * theme.fontScale
                                                font.bold: true
                                            }
                                        }
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    Layout.topMargin: 10
                                    horizontalAlignment: Text.AlignHCenter
                                    text: !controllerManager.connected ? "Connect a controller to test it."
                                        : controllerManager.activeInputs.length === 0 ? "Press any button"
                                        : controllerManager.activeInputs.filter(function(token) {
                                              return token !== "leftstick" && token !== "rightstick"
                                          }).map(window.inputGlyph).join("  ·  ")
                                    color: theme.textPrimary
                                    font.pixelSize: 15 * theme.fontScale
                                    font.bold: true
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: "Buttons light up on the drawing as you press them, so you can check a controller or a new mapping before playing."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Item { Layout.fillHeight: true }
                            }

                            // Library: what Windows launchers through Wine means (Linux only).
                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10
                                visible: settingsPage.section === "Library" && wineSupport.supported

                                SettingsGroupLabel { Layout.topMargin: 0; text: "WINDOWS LAUNCHERS" }
                                Repeater {
                                    model: wineSupport.available
                                        ? ["Some recompilations only offer a Windows launcher. With Wine, those can run here too.",
                                           "Linux launchers always come first: when a project has both, Play installs the Linux one unless you choose Windows on the game's page.",
                                           "RecompStation uses your Wine as it is. It doesn't install Wine or change its settings."]
                                        : ["Some recompilations only offer a Windows launcher. With Wine installed, they can run here too.",
                                           "Once Wine is installed and working on your system, this option becomes available on its own. RecompStation uses Wine as you have it set up."]
                                    delegate: Label {
                                        required property string modelData
                                        Layout.fillWidth: true
                                        text: modelData
                                        color: theme.textSecondary
                                        font.pixelSize: 12.5 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                }
                                SettingsGroupLabel { text: "GOOD TO KNOW"; visible: wineSupport.available }
                                Repeater {
                                    model: wineSupport.available
                                        ? ["Windows launchers open to their own menu, where you pick the game.",
                                           "Their saves are kept in Wine's folders.",
                                           "Not every launcher runs well under Wine."]
                                        : []
                                    delegate: Label {
                                        required property string modelData
                                        Layout.fillWidth: true
                                        text: modelData
                                        color: theme.textSecondary
                                        font.pixelSize: 12.5 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                }
                                Item { Layout.fillHeight: true }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10
                                visible: settingsPage.section === "Application"
                                    && !(window.launcherListOpen && (window.selectedLauncherEntries.length > 0 || window.bulkUninstalling))

                                SettingsGroupLabel { Layout.topMargin: 0; text: "WHERE THINGS LIVE" }
                                Label {
                                    Layout.fillWidth: true
                                    text: "Everything RecompStation downloads or creates is kept in its data folder."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: "Your game files stay where you put them and are never moved or deleted."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                SettingsGroupLabel { text: "IN TOTAL" }
                                Label {
                                    text: storageUsage.usage.total ? window.formatBytes(storageUsage.usage.total) : "Measuring…"
                                    color: theme.textPrimary
                                    font.pixelSize: 22 * theme.fontScale
                                    font.bold: true
                                }
                                Item { Layout.fillHeight: true }
                            }

                            // Launchers picked in the list: how many, which, the space freed.
                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10
                                visible: settingsPage.section === "Application"
                                    && window.launcherListOpen && (window.selectedLauncherEntries.length > 0 || window.bulkUninstalling)

                                SettingsGroupLabel { Layout.topMargin: 0; text: window.bulkUninstalling ? "UNINSTALLING" : "SELECTED" }
                                Label {
                                    text: window.bulkUninstalling
                                        ? (window.bulkUninstallDone + 1) + " of " + window.bulkUninstallTotal
                                        : window.selectedLauncherEntries.length
                                          + (window.selectedLauncherEntries.length === 1 ? " launcher" : " launchers")
                                    color: theme.textPrimary
                                    font.pixelSize: 22 * theme.fontScale
                                    font.bold: true
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: window.bulkUninstalling ? window.bulkUninstallCurrent
                                        : window.launcherNamesText(window.selectedLauncherEntries) + ". Frees "
                                          + window.formatBytes(window.selectedLauncherBytes) + "."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                SettingsButton {
                                    Layout.fillWidth: true
                                    visible: !window.bulkUninstalling
                                    danger: true
                                    text: "Uninstall " + window.selectedLauncherEntries.length
                                        + (window.selectedLauncherEntries.length === 1 ? " launcher" : " launchers")
                                    onClicked: window.openUninstallDialog(window.selectedLauncherEntries.map(entry => entry.projectId), true)
                                }
                                SettingsGroupLabel { text: "WHAT STAYS" }
                                Label {
                                    Layout.fillWidth: true
                                    text: "Uninstalling asks what to keep of the files it made, and the games in your library are never touched. Install a launcher again from its game's Details page."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Item { Layout.fillHeight: true }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10
                                visible: settingsPage.section === "Metadata"

                                SettingsGroupLabel { Layout.topMargin: 0; text: "HOW MATCHING WORKS" }
                                Label {
                                    Layout.fillWidth: true
                                    text: "New games are looked up by file name and title, in the order you chose. A game is only matched when one result clearly fits, so you won't get the wrong cover."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                SettingsGroupLabel { text: "LATEST RUN" }
                                Label {
                                    Layout.fillWidth: true
                                    text: metadataMatcher.status.length > 0 ? metadataMatcher.status : "Nothing has run yet in this session."
                                    color: theme.textPrimary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: screenshotManager.status.length > 0
                                    text: screenshotManager.status
                                    color: theme.textMuted
                                    font.pixelSize: 12 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                SettingsGroupLabel { text: "GETTING A THEGAMESDB KEY" }
                                Label {
                                    Layout.fillWidth: true
                                    text: "Ask for a free key on the TheGamesDB forums, then choose Add key and paste it. It's stored privately on this computer."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Item { Layout.fillHeight: true }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10
                                visible: settingsPage.section === "Background"

                                SettingsGroupLabel { Layout.topMargin: 0; text: "LIVE PREVIEW" }
                                Rectangle {
                                    id: backgroundPreviewFrame
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: width * 9 / 16
                                    radius: 12
                                    clip: true
                                    gradient: Gradient {
                                        GradientStop { position: 0.0; color: theme.backgroundTop }
                                        GradientStop { position: 1.0; color: theme.backgroundBottom }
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
                                            running: settingsPreviewPane.visible && settingsPage.section === "Background"
                                                && !settingsManager.reducedMotion && window.active
                                        }
                                    WallpaperBackground {
                                        anchors.fill: parent
                                        visible: settingsManager.libraryBackgroundType === "custom"
                                            && settingsManager.customLibraryBackground.length > 0
                                        source: visible ? settingsManager.customLibraryBackground : ""
                                        fitMode: libraryVisualSettings.wallpaperFit
                                        dimPercent: libraryVisualSettings.wallpaperDim
                                        dimColor: theme.windowBackground
                                    }
                                    // Stand-in covers, so the dim level can be judged against cards.
                                    Row {
                                        anchors.left: parent.left
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 12
                                        spacing: 7
                                        Repeater {
                                            model: 6
                                            Rectangle {
                                                required property int index
                                                anchors.bottom: parent ? parent.bottom : undefined
                                                width: backgroundPreviewFrame.width * 0.11
                                                height: width * (index % 2 === 0 ? 1.4 : 1.15)
                                                radius: 4
                                                color: Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.92)
                                                border.width: index === 1 ? 2 : 0
                                                border.color: theme.accent
                                            }
                                        }
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: settingsManager.libraryBackgroundType === "custom"
                                        ? "Your image is loaded at your screen's size. Fill crops the edges; Fit keeps the whole image."
                                        : settingsManager.libraryBackgroundType === "animated"
                                            ? "Drawn live by your graphics card. It pauses while a game is running and under Reduced motion."
                                            : libraryVisualSettings.stillPattern === "gradient"
                                                ? "A quiet gradient in your theme's colors."
                                                : "Drawn once and kept, so it costs nothing while you browse."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Item { Layout.fillHeight: true }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 20
                                spacing: 10
                                visible: settingsPage.section === "Display"

                                SettingsGroupLabel { Layout.topMargin: 0; text: "AUTO SCALE BY SCREEN HEIGHT" }
                                Repeater {
                                    model: [
                                        { label: "Below 900p (720p, Steam Deck)", percent: 85 },
                                        { label: "1080p · 1200p", percent: 100 },
                                        { label: "1440p · 1600p", percent: 125 },
                                        { label: "1800p", percent: 150 },
                                        { label: "2160p (4K)", percent: 175 },
                                        { label: "2880p and above", percent: 200 }
                                    ]
                                    delegate: RowLayout {
                                        required property var modelData
                                        readonly property bool matches: modelData.percent === interfaceScaleInfo.auto
                                        Layout.fillWidth: true
                                        Label {
                                            Layout.fillWidth: true
                                            text: modelData.label
                                            color: parent.matches ? theme.textPrimary : theme.textSecondary
                                            font.pixelSize: 13 * theme.fontScale
                                        }
                                        Label {
                                            text: modelData.percent + "%"
                                            color: parent.matches ? theme.accent : theme.textSecondary
                                            font.pixelSize: 13 * theme.fontScale
                                            font.bold: true
                                        }
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    Layout.topMargin: 6
                                    text: "Your desktop's own scaling counts first, so a 4K screen already at 200% is treated as 1080p and isn't scaled twice."
                                    color: theme.textSecondary
                                    font.pixelSize: 12.5 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                SettingsGroupLabel { text: "THIS SCREEN" }
                                Label {
                                    Layout.fillWidth: true
                                    text: (interfaceScaleInfo.screenName || "Current display") + " · "
                                        + interfaceScaleInfo.logicalWidth + " × " + interfaceScaleInfo.logicalHeight
                                    color: theme.textPrimary
                                    font.pixelSize: 13.5 * theme.fontScale
                                    font.bold: true
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: "Auto would use " + interfaceScaleInfo.auto + "% · now using " + interfaceScaleInfo.applied + "%"
                                        + (interfaceScaleInfo.external ? " (from QT_SCALE_FACTOR)" : "")
                                    color: theme.textMuted
                                    font.pixelSize: 12 * theme.fontScale
                                    wrapMode: Text.Wrap
                                }
                                Item { Layout.fillHeight: true }
                            }
                        }
                    }
                }
            }

            FileDialog {
                id: libraryBackgroundFileDialog
                title: "Choose a Library Background"
                nameFilters: ["Images (*.png *.jpg *.jpeg *.webp)"]
                onAccepted: settingsManager.setCustomLibraryBackground(selectedFile.toString())
            }

            ShaderEffectSource {
                id: pageTransitionSnapshot
                anchors.fill: mainPageStack
                sourceItem: mainPageStack
                live: false
                hideSource: false
                recursive: true
                // A slightly smaller snapshot texture reduces GPU work during
                // navigation, while smooth filtering keeps the transition crisp.
                textureSize: Qt.size(Math.max(1, Math.round(width * 0.75)),
                                      Math.max(1, Math.round(height * 0.75)))
                smooth: true
                visible: window.navigationTransitionRunning
                z: 10
            }
        }
    
        // The top edge: the pointer there drops the toolbar in.
        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 10
            z: 21
            visible: !window.toolbarShown && !gameDetailsPopup.visible
            HoverHandler {
                acceptedDevices: PointerDevice.Mouse
                onHoveredChanged: {
                    if (hovered) {
                        toolbarLeaveTimer.stop()
                        window.toolbarPointerInside = true
                    }
                }
            }
        }
        Timer {
            id: toolbarLeaveTimer
            interval: 600
            onTriggered: window.toolbarPointerInside = false
        }

        Rectangle {
            id: topNavigationBar
            // Off screen above the window while hidden (still there, so focus
            // can move into it); drops in over 0.3 s.
            y: window.toolbarShown ? 0 : -height - 16
            Behavior on y {
                enabled: !settingsManager.reducedMotion
                NumberAnimation { duration: 300; easing.type: Easing.OutCubic }
            }
            Keys.onPressed: function(event) {
                if (!event.isAutoRepeat)
                    window.activeInputDevice = "keyboard"
            }
            HoverHandler {
                acceptedDevices: PointerDevice.Mouse
                onPointChanged: window.notePointer(point.scenePosition)
                onHoveredChanged: {
                    if (hovered) {
                        toolbarLeaveTimer.stop()
                        window.toolbarPointerInside = true
                    } else {
                        toolbarLeaveTimer.restart()
                    }
                }
            }
            anchors.left: parent.left
            anchors.right: parent.right
            height: 88
            color: Qt.rgba(theme.sidebarBackground.r,
                           theme.sidebarBackground.g,
                           theme.sidebarBackground.b, 0.72)
            border.color: theme.divider
            border.width: 1
            z: 20
            visible: !gameDetailsPopup.visible

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 30
                anchors.rightMargin: 30
                spacing: 24

                RowLayout {
                    spacing: 10
                    Image {
                        source: "qrc:/qt/qml/RecompStation/assets/logo/recompstation-mark.svg"
                        sourceSize: Qt.size(128, 128)
                        fillMode: Image.PreserveAspectFit
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        smooth: true
                        Accessible.ignored: true
                    }
                    Label {
                        text: "RecompStation"
                        color: theme.textPrimary
                        font.pixelSize: 17 * theme.fontScale
                        font.bold: true
                    }
                }

                // Compact Library toolbar: the system picker (LB/RB step
                // through systems on a controller), an expanding search control, a segmented view
                // switcher, and a card-size button. Keeps the libraryFilterPanel
                // id because directional focus and Select route through it.
                Item {
                    id: libraryFilterPanel
                    visible: currentPage === "Library"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 430
                    Layout.preferredHeight: 44

                    RowLayout {
                        anchors.fill: parent
                        spacing: 12

                        // LB / RB hints flank the pills while a controller is active.
                        Label {
                            visible: window.activeInputDevice === "controller"
                                && controllerManager.connected
                            text: window.platformCycleButtonLabels()[0]
                            color: theme.textMuted
                            font.pixelSize: 10 * theme.fontScale
                            font.bold: true
                            leftPadding: 6
                            rightPadding: 6
                            topPadding: 2
                            bottomPadding: 2
                            background: Rectangle {
                                radius: 4
                                color: "transparent"
                                border.color: theme.divider
                            }
                        }

                        // System picker: one chip naming the current system.
                        // LB/RB step through systems without opening it; click
                        // or Select opens the full list. The header keeps its
                        // size however many systems the library has.
                        Button {
                            id: systemPickerButton
                            readonly property int gameCount:
                                window.systemFilterCount(window.selectedPlatform)
                            activeFocusOnTab: true
                            focusPolicy: Qt.StrongFocus
                            Layout.preferredHeight: 34
                            leftPadding: 14
                            rightPadding: 12
                            topPadding: 0
                            bottomPadding: 0
                            Accessible.name: "System: " + window.systemLabel(window.selectedPlatform)
                                + (window.libraryInstalledOnly ? ", installed only" : "")
                                + ", " + gameCount + (gameCount === 1 ? " game" : " games")
                            Accessible.role: Accessible.ButtonDropDown
                            contentItem: Row {
                                spacing: 8
                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    // Installed only is in the picker, so say it's on.
                                    text: window.systemLabel(window.selectedPlatform)
                                        + (window.libraryInstalledOnly ? " \u00B7 Installed" : "")
                                    color: theme.textPrimary
                                    font.pixelSize: 13 * theme.fontScale
                                    font.bold: true
                                }
                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: systemPickerButton.gameCount
                                    color: theme.textMuted
                                    font.pixelSize: 12 * theme.fontScale
                                }
                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "\u25BE"
                                    color: theme.textMuted
                                    font.pixelSize: 11 * theme.fontScale
                                }
                            }
                            background: Rectangle {
                                radius: height / 2
                                color: systemPicker.visible
                                    ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.22)
                                    : systemPickerButton.hovered ? theme.controlHover
                                    : Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.8)
                                border.width: systemPickerButton.activeFocus || systemPicker.visible ? 2 : 0
                                border.color: theme.accent
                            }
                            onClicked: systemPicker.visible ? systemPicker.close() : systemPicker.open()

                            Popup {
                                id: systemPicker
                                y: systemPickerButton.height + 8
                                width: 560
                                padding: 16
                                topPadding: 14
                                modal: true
                                dim: false
                                focus: true
                                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                                onOpened: Qt.callLater(function() {
                                    const items = []
                                    window.collectFocusableItems(systemPickerContent, items, [])
                                    const current = items.find(function(item) {
                                        return item.systemName === window.selectedPlatform
                                    })
                                    if (current)
                                        current.forceActiveFocus()
                                    else if (items.length > 0)
                                        items[0].forceActiveFocus()
                                })
                                onClosed: systemPickerButton.forceActiveFocus()
                                background: Rectangle {
                                    radius: 14
                                    color: theme.windowBackground
                                    border.color: theme.divider
                                }

                                contentItem: ColumnLayout {
                                    id: systemPickerContent
                                    spacing: 8

                                    // "All systems" alone, full width; then every system with
                                    // games in one grid (no maker headings), in the order
                                    // LB / RB step through them.
                                    Repeater {
                                        model: [{ title: "", columns: 1, systems: ["All Platforms"] },
                                                { title: "Systems", columns: 4, systems: window.librarySystems }]
                                        delegate: ColumnLayout {
                                            id: systemGroup
                                            required property var modelData
                                            Layout.fillWidth: true
                                            spacing: 7
                                            Label {
                                                visible: systemGroup.modelData.title.length > 0
                                                Layout.topMargin: 4
                                                text: systemGroup.modelData.title.toUpperCase()
                                                color: theme.textMuted
                                                font.pixelSize: 10.5 * theme.fontScale
                                                font.bold: true
                                                font.letterSpacing: 1.3
                                            }
                                            GridLayout {
                                                Layout.fillWidth: true
                                                columns: systemGroup.modelData.columns
                                                columnSpacing: 7
                                                rowSpacing: 7
                                                Repeater {
                                                    model: systemGroup.modelData.systems
                                                    delegate: Button {
                                                        id: option
                                                        required property string modelData
                                                        readonly property string systemName: modelData
                                                        readonly property bool selected:
                                                            window.selectedPlatform === modelData
                                                        readonly property int gameCount:
                                                            window.systemFilterCount(modelData)
                                                        Layout.fillWidth: true
                                                        Layout.preferredWidth: 1
                                                        activeFocusOnTab: true
                                                        focusPolicy: Qt.StrongFocus
                                                        implicitHeight: 36
                                                        leftPadding: 12
                                                        rightPadding: 12
                                                        topPadding: 0
                                                        bottomPadding: 0
                                                        Accessible.name: window.systemLabel(modelData) + ", " + gameCount
                                                            + (gameCount === 1 ? " game" : " games")
                                                        contentItem: RowLayout {
                                                            spacing: 8
                                                            Label {
                                                                Layout.fillWidth: true
                                                                text: window.systemLabel(option.modelData)
                                                                elide: Text.ElideRight
                                                                color: option.selected
                                                                    ? (theme.light ? theme.accentText : theme.windowBackground)
                                                                    : theme.textPrimary
                                                                font.pixelSize: 13.5 * theme.fontScale
                                                                font.bold: option.selected
                                                            }
                                                            Label {
                                                                text: option.gameCount
                                                                color: option.selected
                                                                    ? (theme.light ? Qt.rgba(1, 1, 1, 0.8)
                                                                       : Qt.rgba(theme.windowBackground.r, theme.windowBackground.g,
                                                                                 theme.windowBackground.b, 0.7))
                                                                    : theme.textMuted
                                                                font.pixelSize: 12 * theme.fontScale
                                                            }
                                                        }
                                                        background: Rectangle {
                                                            radius: 8
                                                            // Selected: white in Dark; the accent in Light, where
                                                            // the main text colour would make a black block.
                                                            color: option.selected ? (theme.light ? theme.accent : theme.textPrimary)
                                                                : option.hovered ? theme.controlHover
                                                                : Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.8)
                                                            border.width: option.activeFocus ? 2 : 0
                                                            border.color: theme.light && option.selected ? theme.textPrimary : theme.accent
                                                        }
                                                        onClicked: {
                                                            window.selectLibraryPlatform(option.modelData)
                                                            systemPicker.close()
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    // Sort: one choice at a time, inside each system's group;
                                    // Installed only shows only installed games, A-Z.
                                    Label {
                                        Layout.topMargin: 6
                                        text: "SORT"
                                        color: theme.textMuted
                                        font.pixelSize: 10.5 * theme.fontScale
                                        font.bold: true
                                        font.letterSpacing: 1.3
                                    }
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: sortRow.implicitHeight + 8
                                        radius: 10
                                        color: Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.8)
                                        RowLayout {
                                            id: sortRow
                                            anchors.fill: parent
                                            anchors.margins: 4
                                            spacing: 4
                                            Repeater {
                                                model: [{ id: "az", label: "A\u2013Z", name: "Title, A to Z" },
                                                        { id: "za", label: "Z\u2013A", name: "Title, Z to A" },
                                                        { id: "newest", label: "Newest", name: "Newest first" },
                                                        { id: "oldest", label: "Oldest", name: "Oldest first" },
                                                        { id: "installed", label: "Installed only",
                                                          name: "Installed only, A to Z" }]
                                                delegate: Button {
                                                    id: sortOption
                                                    required property var modelData
                                                    readonly property bool selected: window.librarySort === modelData.id
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: modelData.id === "installed" ? 1.6 : 1
                                                    activeFocusOnTab: true
                                                    focusPolicy: Qt.StrongFocus
                                                    implicitHeight: 32
                                                    text: modelData.label
                                                    Accessible.name: "Sort: " + modelData.name
                                                        + (selected ? ", selected" : "")
                                                    contentItem: Label {
                                                        text: sortOption.text
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                        color: sortOption.selected ? theme.windowBackground : theme.textSecondary
                                                        font.pixelSize: 13 * theme.fontScale
                                                        font.bold: true
                                                    }
                                                    background: Rectangle {
                                                        radius: 7
                                                        color: sortOption.selected ? theme.accent
                                                            : sortOption.hovered ? theme.controlHover : "transparent"
                                                        border.width: sortOption.activeFocus ? 2 : 0
                                                        border.color: theme.textPrimary
                                                    }
                                                    onClicked: {
                                                        window.setLibrarySort(modelData.id)
                                                        systemPicker.close()
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    Label {
                                        Layout.topMargin: 4
                                        Layout.fillWidth: true
                                        text: "Only systems with games are listed \u00B7 Sorting applies inside each system's group"
                                            + (window.activeInputDevice === "controller" && controllerManager.connected
                                               ? " \u00B7 " + window.inputGlyph(window.actionInput("select", "a")) + " to pick \u00B7 "
                                                 + window.inputGlyph(window.actionInput("back", "b")) + " to close"
                                               : "")
                                        color: theme.textMuted
                                        font.pixelSize: 11.5 * theme.fontScale
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }

                        Label {
                            visible: window.activeInputDevice === "controller"
                                && controllerManager.connected
                            text: window.platformCycleButtonLabels()[1]
                            color: theme.textMuted
                            font.pixelSize: 10 * theme.fontScale
                            font.bold: true
                            leftPadding: 6
                            rightPadding: 6
                            topPadding: 2
                            bottomPadding: 2
                            background: Rectangle {
                                radius: 4
                                color: "transparent"
                                border.color: theme.divider
                            }
                        }

                        Item { Layout.fillWidth: true }

                        // Search: a round button that expands into a field. It stays
                        // open while it has focus or holds text.
                        Item {
                            id: librarySearchControl
                            // Set by the button so the field is visible before it takes focus.
                            property bool openRequested: false
                            readonly property bool open: openRequested
                                || librarySearchField.activeFocus || librarySearchField.text.length > 0
                            Layout.preferredWidth: open ? 240 : 36
                            Layout.preferredHeight: 36
                            Behavior on Layout.preferredWidth {
                                enabled: !settingsManager.reducedMotion
                                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                            }

                            TextField {
                                id: librarySearchField
                                anchors.fill: parent
                                visible: librarySearchControl.open
                                activeFocusOnTab: librarySearchControl.open
                                focusPolicy: Qt.StrongFocus
                                placeholderText: "Search games"
                                selectByMouse: true
                                color: theme.textPrimary
                                font.pixelSize: 12 * theme.fontScale
                                leftPadding: 34
                                rightPadding: 10
                                Accessible.name: "Search games"
                                onActiveFocusChanged: {
                                    if (!activeFocus) {
                                        librarySearchControl.openRequested = false
                                        onScreenKeyboard.shown = false
                                    }
                                }
                                // A physical keyboard types here directly, so
                                // the on-screen one steps aside.
                                Keys.onPressed: function(event) {
                                    if (onScreenKeyboard.shown) {
                                        window.activeInputDevice = "keyboard"
                                        onScreenKeyboard.shown = false
                                    }
                                    event.accepted = false
                                }
                                // Keyboard: Enter or Down moves to the results; Escape
                                // clears the search, then leaves the field.
                                onAccepted: window.focusLibraryContent()
                                Keys.onDownPressed: function(event) {
                                    window.activeInputDevice = "keyboard"
                                    window.focusLibraryContent()
                                    event.accepted = true
                                }
                                Keys.onEscapePressed: function(event) {
                                    window.activeInputDevice = "keyboard"
                                    if (text.length > 0)
                                        text = ""
                                    else
                                        window.focusLibraryContent()
                                    event.accepted = true
                                }
                                onTextChanged: {
                                    window.librarySearchText = text
                                    gameGrid.currentIndex = 0
                                }
                                background: Rectangle {
                                    radius: height / 2
                                    color: theme.surface
                                    border.color: librarySearchField.activeFocus ? theme.accent : theme.divider
                                    border.width: librarySearchField.activeFocus ? 2 : 1
                                }
                            }
                            Button {
                                id: librarySearchButton
                                anchors.fill: parent
                                visible: !librarySearchControl.open
                                activeFocusOnTab: !librarySearchControl.open
                                focusPolicy: Qt.StrongFocus
                                Accessible.name: "Search games"
                                padding: 0
                                contentItem: Item {}
                                background: Rectangle {
                                    radius: height / 2
                                    color: librarySearchButton.hovered ? theme.controlHover
                                        : Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.8)
                                    border.width: librarySearchButton.activeFocus ? 2 : 0
                                    border.color: theme.accent
                                }
                                onClicked: {
                                    if (window.activeInputDevice === "controller")
                                        window.openOnScreenKeyboard()
                                    else
                                        window.openLibrarySearch()
                                }
                            }
                            // Magnifier glyph shared by both states.
                            Item {
                                width: 16
                                height: 16
                                x: librarySearchControl.open ? 12 : (parent.width - width) / 2
                                anchors.verticalCenter: parent.verticalCenter
                                Rectangle {
                                    x: 0; y: 0
                                    width: 11; height: 11
                                    radius: 5.5
                                    color: "transparent"
                                    border.width: 2
                                    border.color: theme.textSecondary
                                }
                                Rectangle {
                                    x: 10; y: 9
                                    width: 2; height: 7
                                    radius: 1
                                    rotation: -45
                                    color: theme.textSecondary
                                }
                            }
                        }

                        // The view: one pill like the system picker, opening a menu
                        // (mockup Toolbar-View-Menu, user 2027-01-02). It was four
                        // tabs taking most of the toolbar's right side for a choice
                        // made rarely.
                        Button {
                            id: viewPickerButton
                            readonly property var views: [
                                { label: "Shelves", value: "shelves", detail: "Rows by system, with a spotlight on the selected game" },
                                { label: "Grid", value: "grid", detail: "Every game as a card" },
                                { label: "List", value: "list", detail: "Rows beside a preview of the selected game" },
                                { label: "Carousel", value: "carousel", detail: "One big cover at a time" }
                            ]
                            readonly property var current: views.find(function(view) {
                                return view.value === settingsManager.libraryView
                            }) || views[0]
                            activeFocusOnTab: true
                            focusPolicy: Qt.StrongFocus
                            Layout.preferredHeight: 34
                            leftPadding: 14
                            rightPadding: 12
                            topPadding: 0
                            bottomPadding: 0
                            Accessible.name: "View: " + current.label
                            Accessible.role: Accessible.ButtonDropDown
                            contentItem: Row {
                                spacing: 8
                                ViewIcon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    kind: viewPickerButton.current.value
                                    color: theme.accent
                                }
                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: viewPickerButton.current.label
                                    color: theme.textPrimary
                                    font.pixelSize: 13 * theme.fontScale
                                    font.bold: true
                                }
                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "\u25BE"
                                    color: theme.textMuted
                                    font.pixelSize: 11 * theme.fontScale
                                }
                            }
                            background: Rectangle {
                                radius: height / 2
                                color: viewPicker.visible
                                    ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.22)
                                    : viewPickerButton.hovered ? theme.controlHover
                                    : Qt.rgba(theme.surface.r, theme.surface.g, theme.surface.b, 0.8)
                                border.width: viewPickerButton.activeFocus || viewPicker.visible ? 2 : 0
                                border.color: theme.accent
                            }
                            onClicked: viewPicker.visible ? viewPicker.close() : viewPicker.open()

                            Popup {
                                id: viewPicker
                                y: viewPickerButton.height + 8
                                x: viewPickerButton.width - width
                                width: 360
                                padding: 8
                                modal: true
                                dim: false
                                focus: true
                                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                                // The d-pad starts on the current view.
                                onOpened: Qt.callLater(function() {
                                    const index = viewPickerButton.views.indexOf(viewPickerButton.current)
                                    const item = viewPickerRepeater.itemAt(Math.max(0, index))
                                    if (item)
                                        item.forceActiveFocus()
                                })
                                onClosed: viewPickerButton.forceActiveFocus()
                                background: Rectangle {
                                    radius: 14
                                    color: theme.windowBackground
                                    border.color: theme.divider
                                }

                                contentItem: ColumnLayout {
                                    id: viewPickerContent
                                    spacing: 2
                                    Label {
                                        Layout.leftMargin: 12
                                        Layout.topMargin: 6
                                        Layout.bottomMargin: 4
                                        text: "VIEW"
                                        color: theme.textMuted
                                        font.pixelSize: 10.5 * theme.fontScale
                                        font.bold: true
                                        font.letterSpacing: 0.7
                                    }
                                    Repeater {
                                        id: viewPickerRepeater
                                        model: viewPickerButton.views
                                        delegate: Button {
                                            id: viewOption
                                            required property var modelData
                                            required property int index
                                            readonly property bool selected: settingsManager.libraryView === modelData.value
                                            Layout.fillWidth: true
                                            activeFocusOnTab: true
                                            focusPolicy: Qt.StrongFocus
                                            padding: 10
                                            leftPadding: 12
                                            rightPadding: 12
                                            Accessible.name: modelData.label + " view" + (selected ? ", current" : "")
                                            KeyNavigation.up: index > 0 ? viewPickerRepeater.itemAt(index - 1) : null
                                            KeyNavigation.down: index < viewPickerButton.views.length - 1
                                                ? viewPickerRepeater.itemAt(index + 1) : null
                                            contentItem: RowLayout {
                                                spacing: 12
                                                Rectangle {
                                                    Layout.preferredWidth: 32
                                                    Layout.preferredHeight: 32
                                                    radius: 9
                                                    color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                                                    ViewIcon {
                                                        anchors.centerIn: parent
                                                        kind: viewOption.modelData.value
                                                        color: theme.accent
                                                    }
                                                }
                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 2
                                                    Label {
                                                        Layout.fillWidth: true
                                                        text: viewOption.modelData.label
                                                        color: theme.textPrimary
                                                        font.pixelSize: 14 * theme.fontScale
                                                        font.bold: true
                                                    }
                                                    Label {
                                                        Layout.fillWidth: true
                                                        text: viewOption.modelData.detail
                                                        color: theme.textSecondary
                                                        font.pixelSize: 12 * theme.fontScale
                                                        wrapMode: Text.Wrap
                                                    }
                                                }
                                                Label {
                                                    Layout.preferredWidth: 16
                                                    text: viewOption.selected ? "\u2713" : ""
                                                    color: theme.accent
                                                    font.pixelSize: 14 * theme.fontScale
                                                    font.bold: true
                                                }
                                            }
                                            background: Rectangle {
                                                radius: 10
                                                color: viewOption.activeFocus ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.14)
                                                    : viewOption.hovered ? theme.controlHover : "transparent"
                                                border.width: viewOption.activeFocus ? 2 : 0
                                                border.color: theme.accent
                                            }
                                            onClicked: {
                                                settingsManager.libraryView = modelData.value
                                                viewPicker.close()
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Keeps the Menu button right-aligned when the Library toolbar
                // is hidden (Settings).
                Item {
                    Layout.fillWidth: true
                    visible: !libraryFilterPanel.visible
                }

                RowLayout {
                    id: headerPageButtons
                    spacing: 22

                    // Update progress while the dialog is hidden; opens it.
                    Button {
                        id: headerUpdateChip
                        readonly property string updateState: appUpdater.state
                        visible: (updateState === "downloading" || updateState === "verifying"
                                  || updateState === "ready") && !updateDialog.visible
                        Accessible.name: text
                        text: updateState === "ready" ? "Restart to update"
                            : updateState === "verifying" ? "Checking update…"
                            : "Update " + appUpdater.latestVersion + " · "
                              + (appUpdater.bytesTotal > 0
                                 ? Math.floor(100 * appUpdater.bytesReceived / appUpdater.bytesTotal) : 0) + "%"
                        Layout.preferredHeight: 32
                        leftPadding: 14
                        rightPadding: 14
                        onClicked: updateDialog.open()
                        background: Rectangle {
                            radius: height / 2
                            color: headerUpdateChip.updateState === "ready" ? theme.accent
                                : Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.22)
                            border.color: theme.textPrimary
                            border.width: headerUpdateChip.activeFocus ? 2 : 0
                        }
                        contentItem: Label {
                            text: headerUpdateChip.text
                            color: headerUpdateChip.updateState === "ready" ? theme.accentText : theme.textPrimary
                            font.pixelSize: 12 * theme.fontScale
                            font.bold: true
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                }
            }
        }

        // A popup of its own, above Game Details (also a popup) and the
        // rest of the window, so Menu/Start opens it from anywhere.
        Popup {
            id: systemMenuPopup
            parent: Overlay.overlay
            x: 0
            y: 0
            z: 1000
            width: window.width
            height: window.height
            padding: 0
            modal: true
            dim: false
            focus: true
            closePolicy: Popup.NoAutoClose
            visible: window.systemMenuVisible || window.systemMenuClosing
            background: null
            enter: null
            exit: null

            contentItem: Item {
                id: systemMenuOverlay
                opacity: window.systemMenuVisible ? 1 : 0
                focus: window.systemMenuVisible
                enabled: window.systemMenuVisible
                Behavior on opacity {
                    enabled: !settingsManager.reducedMotion
                    NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                }
                onOpacityChanged: {
                    if (!window.systemMenuVisible && opacity <= 0.001)
                        window.systemMenuClosing = false
                }

                Rectangle {
                    anchors.fill: parent
                    color: Qt.rgba(theme.windowBackground.r, theme.windowBackground.g,
                                   theme.windowBackground.b, 0.84)
                }

                Rectangle {
                    id: systemMenuPanel
                    anchors.centerIn: parent
                    scale: window.systemMenuVisible ? 1 : 0.94
                    Behavior on scale {
                        enabled: !settingsManager.reducedMotion
                        NumberAnimation { duration: 220; easing.type: Easing.OutBack }
                    }
                    width: Math.min(parent.width - 48, 600)
                    height: systemMenuContent.implicitHeight + 76
                    radius: theme.radiusLarge
                    color: theme.sidebarBackground
                    border.color: theme.divider
                    border.width: 1

                    ColumnLayout {
                        id: systemMenuContent
                        anchors.fill: parent
                        anchors.margins: 36
                        spacing: 14

                        Label {
                            Layout.fillWidth: true
                            text: window.quitConfirmationVisible ? "Quit RecompStation?" : "RecompStation"
                            color: theme.textPrimary
                            font.pixelSize: 29 * theme.fontScale
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                        }
                        Label {
                            Layout.fillWidth: true
                            text: window.quitConfirmationVisible
                                  ? "Are you sure you want to close RecompStation?"
                                  : "What would you like to do?"
                            color: theme.textSecondary
                            font.pixelSize: 15 * theme.fontScale
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                        }

                        component MenuChoice: Button {
                            id: choice
                            // A key that does the same from anywhere (F11, Ctrl+Q).
                            property string shortcutText: ""
                            Layout.fillWidth: true
                            Layout.preferredHeight: 62
                            activeFocusOnTab: true
                            focusPolicy: Qt.StrongFocus
                            leftPadding: 18
                            rightPadding: 18
                            background: Rectangle {
                                radius: theme.radiusCard
                                color: choice.activeFocus ? theme.controlHover : theme.surface
                                border.width: choice.activeFocus ? 2 : 1
                                border.color: choice.activeFocus ? theme.accent : theme.divider
                                Rectangle {
                                    width: 4
                                    radius: 2
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 8
                                    color: choice.activeFocus ? theme.accent : "transparent"
                                }
                            }
                            contentItem: RowLayout {
                                spacing: 12
                                Label {
                                    Layout.fillWidth: true
                                    text: choice.text
                                    color: choice.activeFocus ? theme.textPrimary : theme.textSecondary
                                    font.pixelSize: 17 * theme.fontScale
                                    font.bold: choice.activeFocus
                                    verticalAlignment: Text.AlignVCenter
                                }
                                Label {
                                    visible: choice.shortcutText !== ""
                                    text: choice.shortcutText
                                    color: theme.textSecondary
                                    font.pixelSize: 13 * theme.fontScale
                                }
                                Label {
                                    text: choice.activeFocus ? "●" : ""
                                    color: theme.accent
                                    font.pixelSize: 13
                                }
                            }
                        }

                        MenuChoice {
                            id: resumeMenuButton
                            text: "Resume"
                            visible: !window.quitConfirmationVisible
                            onClicked: {
                                window.quitConfirmationVisible = false
                                window.closeSystemMenu()
                            }
                        }
                        // Every device reaches these, so nothing is keyboard-only
                        // (navigation mockup, user 2026-12-30).
                        MenuChoice {
                            id: libraryMenuButton
                            text: "Library"
                            visible: !window.quitConfirmationVisible
                            onClicked: {
                                window.closeSystemMenu(true)
                                if (gameDetailsPopup.visible)
                                    gameDetailsPopup.close()
                                window.navigateToPage("Library")
                            }
                        }
                        MenuChoice {
                            id: settingsMenuButton
                            text: "Settings"
                            visible: !window.quitConfirmationVisible
                            onClicked: {
                                window.closeSystemMenu(true)
                                if (gameDetailsPopup.visible)
                                    gameDetailsPopup.close()
                                window.navigateToPage("Settings")
                            }
                        }
                        MenuChoice {
                            id: addGamesMenuButton
                            text: "Add games"
                            visible: !window.quitConfirmationVisible && window.firstRunStep < 0
                            onClicked: {
                                window.closeSystemMenu(true)
                                if (gameDetailsPopup.visible)
                                    gameDetailsPopup.close()
                                window.openAddGames([])
                            }
                        }
                        // Fullscreen was taken out to keep the Menu short; F11 and
                        // Settings > Display still switch it (user, 2026-12-31).
                        MenuChoice {
                            id: quitMenuButton
                            text: "Quit RecompStation"
                            shortcutText: "Ctrl+Q"
                            visible: !window.quitConfirmationVisible
                            onClicked: {
                                window.quitConfirmationVisible = true
                                Qt.callLater(function() { confirmQuitButton.forceActiveFocus() })
                            }
                        }
                        MenuChoice {
                            id: confirmQuitButton
                            text: "Yes, quit"
                            visible: window.quitConfirmationVisible
                            onClicked: Qt.quit()
                        }
                        MenuChoice {
                            id: cancelQuitButton
                            text: "Cancel"
                            visible: window.quitConfirmationVisible
                            onClicked: {
                                window.quitConfirmationVisible = false
                                Qt.callLater(function() { resumeMenuButton.forceActiveFocus() })
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: theme.divider
                        }
                        Row {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.topMargin: 2
                            spacing: 18
                            Repeater {
                                model: window.systemMenuHintItems()
                                delegate: Row {
                                    required property var modelData
                                    spacing: 6
                                    Image {
                                        visible: modelData.icon !== ""
                                        source: modelData.icon
                                        width: 18
                                        height: 18
                                        sourceSize: Qt.size(36, 36)
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    InputKeyChip {
                                        visible: modelData.key !== ""
                                        key: modelData.key
                                        token: modelData.token || ""
                                        keyColor: modelData.color
                                        round: modelData.round
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Label {
                                        text: modelData.label
                                        color: theme.textSecondary
                                        font.pixelSize: 12 * theme.fontScale
                                        font.weight: Font.DemiBold
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                            }
                        }
                    }
                }

                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back
                            || event.key === Qt.Key_Backspace) {
                        window.controllerBack("keyboard")
                        event.accepted = true
                    }
                }

                onVisibleChanged: {
                    if (visible)
                        Qt.callLater(function() { resumeMenuButton.forceActiveFocus() })
                }
            }
        }

        OnScreenKeyboard {
            id: onScreenKeyboard
            target: librarySearchField
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 72
            z: 31
            onDoneRequested: window.closeOnScreenKeyboard(true)
        }

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14
            width: Math.min(parent.width - 48, inputHintRow.implicitWidth + 44)
            height: window.hintBarHeight
            radius: height / 2
            color: Qt.rgba(theme.sidebarBackground.r, theme.sidebarBackground.g,
                           theme.sidebarBackground.b, 0.90)
            border.color: theme.divider
            z: 30
            visible: !gameDetailsPopup.visible && currentPage !== ""

            Row {
                id: inputHintRow
                anchors.centerIn: parent
                spacing: 20

                // Which kind of controller the buttons shown are for
                // (mockup Controller-Icons, user 2027-01-01).
                ControllerBadge {
                    visible: controllerManager.connected && window.activeInputDevice === "controller"
                    kind: window.controllerDrawing
                    iconHeight: 20
                    fontSize: window.hintFontSize
                    anchors.verticalCenter: parent.verticalCenter
                }

                Repeater {
                    model: window.inputHintItems()
                    delegate: Item {
                        id: hintItem
                        required property var modelData
                        implicitWidth: hintContent.implicitWidth
                        implicitHeight: hintContent.implicitHeight
                        width: implicitWidth
                        height: implicitHeight
                        anchors.verticalCenter: parent ? parent.verticalCenter : undefined

                        // Menu and Toolbar can be clicked, for a mouse.
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            enabled: (hintItem.modelData.action || "") !== ""
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                if (hintItem.modelData.action === "menu")
                                    window.openSystemMenu()
                                else if (hintItem.modelData.action === "toolbar")
                                    window.toggleToolbar()
                            }
                        }

                    Row {
                        id: hintContent
                        spacing: 8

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
        }
    }
}
