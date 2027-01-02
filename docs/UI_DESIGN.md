# RecompStation UI and Experience Specification

Last reviewed: 2026-12-17. This document describes the interface as it is built, and the rules new work follows. The current status and roadmap are in [`DEVELOPMENT.md`](../DEVELOPMENT.md); earlier design audits and step-by-step history are in [`development-history.md`](development-history.md).

## Product identity

RecompStation is a dedicated environment for browsing and playing the user's own game collection through native recompilation projects. It is not a storefront and does not imitate an existing dashboard (RecompLauncher, Steam Big Picture and others were references only). It should feel polished, responsive, immersive and distinctly RecompStation.

The library is the centre of the application. Players spend their time browsing and playing, not maintaining metadata or managing launchers: scanning, matching, artwork, launcher installs and updates happen in the background or in the context of a game.

Avoid storefront patterns: promotional modules, sales-like badges, recommendations, marketing copy.

## Application shell

- **Two destinations:** Library (the default) and Settings, as tabs at the right of the header. Platforms, metadata and launchers are not destinations of their own.
- **Selected cover polish** (mockups Cover-Sheen-Glow and Cover-Tinted-Glow, user 2027-01-02): in Grid and Shelves a soft band of light crosses the selected cover when it is selected (450 ms) and again every 3 s while it stays selected, on the render thread and off with Reduced motion. (A breathing accent glow was tried and dropped: inside the focus ring it was barely visible, user 2027-01-02.) The light behind the Shelves spotlight, the List preview and Game Details takes the selected cover's main colour (the strongest hue family in a 32 px copy, brightened, worked out once per cover and cached; it eases over 0.4 s), gentler in Light; buttons and focus rings keep the accent. Settings › Appearance › Cover colours turns the tint off (on by default); a cover with no clear colour keeps the accent.
- **Hint bar:** a pill floating at the bottom centre, on clear space in every view (mockup Hint-Bar-Floating, option C, user 2027-01-02): 56 px tall with 30 px chips and 13.5 px words, the controller badge first. Grid, the All systems grid, Shelves and List end 8 px above it and fade out over their last 56 px (shaders/bottomfade.frag, as a layer effect, multisampled like the window), with 56 px more to scroll so the last row comes up clear; moving down keeps the selected card above the fade. List's preview panel keeps its whole frame, ending above the bar. Game Details' hint bar is the same size, with the badge.
- **Header:** what on the left, how on the right (mockups Toolbar-Layout and Toolbar-View-Menu, user 2027-01-02). Left: the logo and name, then the system picker between LB and RB, next to the page heading it changes. Right, on the Library: a search button and the view picker, a pill like the system picker showing the current view's icon and name; it opens a menu of the four views (Shelves, Grid, List, Carousel), each with an icon and one line, a tick on the current one, the d-pad starting there; A chooses, B or a click outside closes. An update chip shows while an update downloads. Calling up the toolbar puts focus on the system picker. The Menu (Library, Settings and the rest) opens with Start / ≡, Esc, or a click on Menu in the hint bar; the header no longer has a Menu button. The header is hidden everywhere until asked for (mockup Toolbar-On-Demand): it drops in over 0.3 s, pushing the page down, with View / Select on a controller (the Toolbar action, remappable; Start stays the Menu), Tab, Up from the top of the page, or the pointer at the top edge, and slides away on View again, B, Down, the pointer leaving it or 5 seconds without input. It stays while a Library search is active, so the search shown is always in view. The hint bar shows its button. The pad's two middle buttons are drawn as their own icons in hint chips: View (two windows) and Menu (≡) on Xbox and most other pads, Create (three short rays) and Options (≡) on PlayStation, − and + on Nintendo.
- **Hint bar:** a small bar at the bottom shows the actions available right now. It follows the last input used: controller glyphs that match the connected controller (Xbox or PlayStation layout, and the user's remapping), keyboard keys, or mouse hints.
- **System menu:** an overlay opened with the controller's Menu/Start button, with Resume, Library, Settings, Add games and Quit RecompStation (Fullscreen is on F11 and in Settings › Display); Ctrl+Q opens it at the quit confirmation. It takes precedence over everything else and closes back to where the user was.
- **Window:** fullscreen on every launch, declared before the window appears so there is no windowed-to-fullscreen jump. F11 toggles fullscreen for the session. Windowed and Maximized are available in Settings › Display.
- **First-time setup:** a full-window flow shown until a library folder is chosen: library folder (suggests `~/Games/RecompStation` or `~/RecompStation`), Add games, covers and info (the LaunchBox catalog download with stages, and rounded Cancel and Retry), ready. Every step after the first has ← Back beside its other buttons; Esc and B also go back, and a finished step in the row at the top can be clicked to return to it. Moving on, the line to the next step fills (0.6 s) and the new step's bubble then pulses; going back empties it. Reduced motion: at once, no pulse. No hint bar here: the buttons say what to do.

## Intro screen

While the Library loads at startup, an intro screen covers the whole window, so nobody sees empty views and wonders where their games are. On the theme's gradient, the logo builds itself: its trail of pixels flies in from the left and joins the d-pad, "RecompStation" appears under it, then a thin accent progress bar and one plain line saying what is happening: "Loading your library…", "Loading your N games…", "Getting the covers ready…". While it waits, the pixels shimmer along the trail. One step at a time, each with time to read it: the logo starts right after the window's first frame and builds itself completely, then stays whole for a moment (1.8 s in all, with nothing heavy running, so it never stalls); then "Loading your library…" (1.2 s) while the games are read; then "Loading your N games…" (at least 1 s before the Library is built), which stays up while the Library is built from them (the busy part, when the app may pause for a moment); then "Getting the covers ready…" until the covers on screen have loaded or failed (at least 0.8 s, at most 8 s); then it fades into the Library, which takes focus at once so the d-pad and keys work straight away. Nothing else runs while the intro shows: the startup check for new games and the update check wait until you pause after it (2.5 s with no input, at the latest 30 s after), since the check makes the Library stutter briefly, a refresh asked for meanwhile waits, and the Moving background waits under it. Not shown before first-time setup. Reduced motion: the logo is shown whole, without motion.

## Library

### System picker and search

- One chip in the header: "All systems" with the game count, or the selected system ("· Installed" added while Installed only is chosen). Its panel has "All systems" on top, then every system that has games in one grid of equal chips (no maker headings), then a Sort row. LB/RB (Q/E) step through All systems and the systems only, in the panel's order; the controller's Select button opens the panel. Picking a system or a sort choice plays the switch sound and closes the panel; opening it is silent.
- Fourteen systems, listed Nintendo, then Sony, then Microsoft, each in release order: Game Boy, Super Nintendo, Nintendo 64, Game Boy Color, Game Boy Advance, GameCube, Nintendo DS, Wii, Nintendo 3DS, Wii U, PlayStation, PlayStation 2, Xbox, Xbox 360.
- Search is a button that expands into a field. It filters by title as the user types, within the selected system, ignoring case, accents, spaces and punctuation, and shows a clear no-results state.
- With a controller, Search (Y; X is Details) opens the field with an on-screen keyboard below it: the typed text with its cursor, digits, letters and `' - . :`, then Clear, Space, Delete and Done. The D-pad moves (wrapping at the edges; Up from the top row goes to the results), A types, X deletes, Y adds a space, LB/RB move the cursor shown in the text line above the keys, and B, R2/RT, Menu or Done close it and go to the first result, keeping the search. Keys can be clicked too; typing on a physical keyboard closes it. Keys play the Glass key sounds (a letter in three pitches, Space and Delete) and moving between them plays Move.
- Sort (one choice at a time, kept between starts): A–Z (default) and Z–A by the title shown on the card; Newest and Oldest by release year, games without one last; Installed only, the games with a launcher installed, A–Z. Games are sorted inside each system's group, so the views keep one section per system.

### Views

Four views share the same filtered games, selection and system choice. The view and each view's size preset persist. Carousel is the default for new installs.

**Shelves.** A banner at the top for the selected game, with rounded corners: the cover at its true shape on the left, then the system and launcher chips, title, year and rating, a three-line overview, and Play (when installed) or Details (in the accent when a launcher is available). Below it, one horizontal shelf per system; moving along a shelf keeps half the next cover in view. A placeholder cover shows the title instead. A shelf cut off at the top or bottom of the view fades. Touch-ups (mockup Shelves-Touch-Ups, option C): each shelf sits on one nearly solid panel with the cover rim as a fine outline, with room between shelves; covers have the edge rim and a soft shadow that becomes an accent glow when selected; an installed game shows a small green tick on its cover's corner instead of a caption. The spotlight reads across like the List preview: cover, then chips, title (up to two lines) and buttons, then the description filling the right, as many lines as fit; the cover-coloured wash is gone. Under 1100 px the description stays under the title. Shelves show only whole covers (mockup Shelves-Row-Arrows, option B): a gutter at each end of a long shelf holds a round arrow, lit when more games lie that way and dim at the start or end (a click slides a shelf-width along); moving past the last whole cover slides the shelf by whole covers; "4 of 19" at the top right of the selected shelf says where you are. A long shelf spreads its whole covers evenly across the room between the arrows, so wide covers leave no gap. The shelves scroll by whole shelves, so none is left cut off under the spotlight.

**Grid.** Artwork-forward: the cover is the card, with the edge rim and a soft shadow, and the focus ring sits outside the artwork; the selected cover's shadow becomes a soft accent glow. Each system's row, header included, sits on one nearly solid panel (88% of the surface colour) with the cover rim as a fine outline, so titles never sit on the moving scene; one system's Grid sits on a single panel. DS and 3DS covers get space for a wide 1.12 shape (most of their scans), not the square placeholder shape. Cards are 270 px wide (see Card sizes); columns fill the full width without a trailing empty strip. With All systems, the grid is sectioned by system, each section with a header (name and game count). Captions show the matched title, then "Installed" (green) or "Launcher available" (accent), or nothing when no launcher supports the game. Only the selected cover grows, from its bottom edge, so titles stay level across a row. Section headers sit just above their covers. Both grids leave a 14 px left inset so the grown selected cover and its ring are never clipped.

**List.** Rows on the left (about 45% of the width, 420–900 px) and a preview pane on the right. Rows: a platform-shaped thumbnail in a fixed column so titles align, the title, system and year, and "Installed" or "Launcher available". Thumbnails are 84 px tall (see Card sizes). With All systems, rows are grouped under system headers. Rows are nearly solid (88% of the surface colour) with the cover rim as a fine outline, matching the preview pane. The selected row has an elevated surface, an accent border and a slight scale. The preview pane, edged with the cover rim and a soft shadow, has no big screenshot. Its top row reads across: the cover (with its edge rim), then the system and status chips, title, year and rating, Play (when installed) and Details, then the overview, with as many lines as fit above the screenshots; the three are centred together in that space. Up to three framed screenshots sit across the whole width along the panel's bottom edge. The pane's text grows with the panel, up to 30% larger on a wide one, on top of Text size. Under 1100 px wide the overview goes under the cover (four lines). Details takes the accent when a launcher is available but not installed; installing stays on Game Details, with what the launcher needs. A's hint reads Details then, and the separate Details hint is left out.

**Carousel.** The selected game's first screenshot fills the window behind the page (a blurred, dimmed cover when there is none), cross-fading between selections under a gradient that keeps text legible; the collection heading is hidden. One edge-to-edge row of covers in their platform shapes, the selected one centred and about 1.43× larger with the focus ring, fading toward the window edges. Size presets set the row height (170 / 210 / 250 px, scaled gently with window height). Beneath it: system and position ("N of M") chips, title, year and rating, Play when installed, and Details.

### Card sizes

Each view has one fixed card size chosen by the user on a 21:9 screen (2560 × 1080) in January 2027 (mockups Sizes-Grid, Sizes-Shelves, Sizes-List and Sizes-Carousel); the Compact / Comfortable / Spacious toggle was removed from the toolbar. The sizes follow the window's height (1080 is the reference; within 8% of it nothing changes) and Text size; Carousel already scaled with its view's height. For reference, the toggle's sizes were:

| View | Measured as | Compact | Comfortable | Spacious | Chosen |
|---|---|---|---|---|---|
| Grid | card width | 220 px | 270 px | 350 px | Comfortable, 270 px |
| Shelves | cover height | 150 px | 190 px | 236 px | Comfortable, 190 px |
| List | row cover height | 60 px | 84 px | 108 px | Comfortable, 84 px |
| Carousel | card height | 170 px | 210 px | 250 px | Spacious, 250 px |

Grid also capped its columns on screens 3000 px wide or more: Compact 10, Comfortable 8, Spacious 6. List's Compact size left out each row's "Installed" / "Launcher available" line.

### Covers

- Each cover uses its system's box shape: N64 and SNES 7:5; PlayStation 1:1; GameCube, Wii, Wii U, PS2 and Xbox 5:7; Game Boy, Game Boy Color and Game Boy Advance 0.92. A cover whose real shape differs by more than 12% (for example a PAL portrait N64 box) keeps its own shape.
- Artwork comes from LaunchBox and TheGamesDB only.
- A game without a cover gets a placeholder at its system's shape: a plain dark tile with the logo faintly in the middle.

### Interaction

- Directional input moves the selection; Enter/A plays an installed recompilation or opens Game Details; the Details action (Y by default, `I` on the keyboard) opens Game Details from any view. Clicking a cover opens Game Details; in the Carousel, hover highlights without changing the selection.
- Switching views cross-fades. Grid plays a staggered bottom-up entrance (cards in a row appear left to right) on startup when there is no intro screen (the intro's fade is the entrance), when switching to Grid and when returning from Settings; searching, filtering and opening or closing Game Details do not replay it.
- Grid and List fade cards near the top and bottom edges while scrolling (smoothstep, minimum opacity 0.18), only on an edge with more games past it: at the very top or bottom the first or last row is solid.
- Selection and focus are separate: the selected game stays selected while focus moves to the header or a dialog.
- Screen readers hear the selected game and its system in every view.

### Backgrounds

Settings › Background, Library only:
- **Still:** one tile with six patterns in the theme's colours, previewed when the tile is opened: Gradient (the default, matching first-time setup, dithered so it fades without bands), CRT glow, Circuit board, Checkered floor (board Still-Checkerboard, option B: a checkered floor in the accent running to a glowing horizon under a plain sky; squares sized by the window's height so wide screens see more floor; the nearest rows toned down where the covers and hint bar sit; 16 samples per point so the far rows don't shimmer; it replaced the overworld map on 2027-01-02, and a saved Overworld map shows it), and two scenes from game screens (board Still-Game-Screens): Attract mode (an invented space shooter: YOUR SCORE, HIGH SCORE, three rows of original enemies, one exploding above your ship's shot) and High scores (a CRT table with RANK, NAME and SCORE, a marker on the newest entry, INSERT COIN). CRT glow shares High scores' scanlines (every third art pixel) and the tube's rounded corners, with a stronger accent glow in Dark. In the small Settings previews the two game screens are the same picture shrunk from a 540-pixel-tall canvas and averaged, so they don't overlap. All follow the accent, with gentler Light versions, and are drawn in whole screen points (about two per pixel-art dot at 1080p) so they stay crisp (`shaders/retro.frag`, `RetroBackground.qml`, drawn once into a cached layer). All art is original.
- **Moving:** one tile with four scenes drawn live by GPU shaders (`WaveBackground.qml`): Waves (two ribbons of thin glowing lines), Floating lights, Falling petals and Sand dunes (`shaders/waves.frag`, `lights.frag`, `petals.frag`, `dunes.frag`). In Light, scenes that add light draw it as ink in their colours instead. Colour: Match accent (first, and the default), presets or a custom hue; Motion (Calm / Normal / Lively); Quality (Auto, High, Balanced at 75% resolution, Low at half resolution and 30 fps). It pauses on its current frame under Reduced motion, while a game runs, and when the window is inactive or minimized. Qt's software renderer falls back to the gradient.
- **Image:** the user's still image (PNG, JPEG, WebP), decoded at screen size; Fill (crop) or Fit (whole image over a blurred copy) and an adjustable Dim.

No wallpaper editor and no arbitrary colour or layout controls.

## Game Details

A full-window page that opens as part of the Library rather than over it. Opening it, the chosen cover glides and grows from its card to its place on the page while the Library's other covers fade away under the same background and the details fade in around it (about 800 ms; closing about 620 ms); Back plays it in reverse and lands the cover in its card (after LB/RB, the card of the game now shown). Nothing dims the Library. If no cover is on screen to fly from, the page's cover fades in with the text. It sits on the Library's own background, so the theme carries into it; the cover has a fine edge rim and shadow so dark covers never blend in; About and the screenshots sit on a nearly solid panel styled like the Recompilation card beside it (88% of the surface colour, the divider as a fine edge, the same corners and 20 px inner margin), so the text reads over any background; screenshot thumbnails are at most 30% of the window's height wide (250–380 px) so the panel fits without scrolling on a short screen; screenshots appear only in their row, each in a brushed-silver frame with rounded corners, the same in Dark and Light (focus lifts it with an accent ring and glow), and A or a click opens one in the full-screen viewer (Left/Right or LB/RB page, B or Esc returns). A multi-disc game shows its disc count beside the year and rating ("3 discs"), with a warning naming any missing disc. Back to Library (B, Esc or the button) returns to the same selection; LB/RB switch to the previous or next game, sliding the page in from that side with the shoulder-button sound, with the position ("N of M") in the corner. Menu/Start opens the system menu on top of Game Details; closing it returns to the same game and button.

**Hero.** The first screenshot as a backdrop under a wash that is darkest on the left, behind the text, the cover at its true shape, chips for the system and the recompilation project with its state ("Installed", "Available"), the title, year and rating.

**Actions.** One primary action that follows the launcher's state: Find compatible launcher → Install → Downloading/Installing → Play. Install asks first ("Install this launcher?" Yes / No, with Yes focused); Yes checks GitHub once for the newest release and installs that, never a release remembered from an earlier check; the focused choice grows and gets a thick ring, as do the update prompt's buttons. Beside it, as pills of the same shape and height in a quieter fill: Check for updates, which becomes "Update to <version>" in the accent when a newer release is out (not while the game runs), and ⋯, a drop-down with Show install folder, Open launcher log and Uninstall… (set apart in red, with a confirmation).

**Status line.** One line under the actions with a coloured dot: ready to play, checking your copy, wrong version or wrong game (region and revision read from the ROM), update available ("your saves are kept"), up to date, or why no package fits this system (Windows or macOS only, ARM only, Flatpak only, no downloads).

**About and screenshots.** The overview, and up to three selectable screenshots that open a full-screen viewer.

**Recompilation card.** Kept short for players:
- Project name and repository.
- Status (Installed, Not installed, Downloading…), Version (the installed version, plus "· vX available"; or the latest release and its build when not installed, the only place it is shown), Systems (only when the launcher plays more than one, e.g. "GameCube, Wii"), Build tools (for launchers that build the game), and Requires (the game file it needs, e.g. "Banjo-Tooie (USA) ROM"). A Windows launcher that builds the game with Windows tools keeps Install on Linux (through Wine), with a "May not work through Wine" note until it is installed.
- Launch section, when the project has a launch recipe: the game file from the library, a per-game Window choice (◀ Default (fullscreen) ▶, applied from the game's second start), and the saves folder with Open folder.
- Package file names, install paths and checksum details are deliberately not shown; the install folder is in the ⋯ menu.

**Without game info.** A "No game info" chip, the file name under the title, Find game info and Metadata settings buttons, an About card explaining what happened, empty screenshot frames, and an accent glow behind the page when there is neither a screenshot nor a cover.

Opening plays the Open sound in every view, closing plays Back once.

## Settings

Layout: a category rail on the left, each entry with a one-line summary of its current values; setting rows in the middle, capped at 880 px; and, when the window is wide enough, a preview or reference pane on the right (Appearance, Display, Background, Metadata). Choices are ◀ value ▶ rows (`ValueCycler.qml`: left at the first value returns to the rail), switches (`ToggleSwitch.qml`), tiles or Settings-style buttons (`SettingsButton.qml`). No dropdowns and no Apply buttons; changes save immediately. LB/RB (Q/E) switch categories; Back returns to the Library when nothing nested is open.

- **Appearance:** theme tiles, one per accent (Cobalt Tide, Midnight Violet, Emerald Pulse, Crimson Spark, Amber Glow, Sakura Bloom), three a row, each drawn in its own panel colour with a round accent swatch, its name and a line about its mood (Cobalt Tide is the default); in Dark mode each accent also tints the backgrounds and panels, its own mood. Selecting applies and saves. Above them, Mode: Dark (the default) or Light, which shares one light base with each accent deepened for contrast. Then Text size, Reduced motion, and Sounds (Interface sounds on/off, volume).
- **Display:** Interface scale (Auto from the screen's logical height, or 75–200%; applied at startup, so changing it offers a restart that reopens this page), Windowed / Maximized / Fullscreen, and window-size presets for Windowed mode. The screen is shown for information; RecompStation never changes the monitor's mode.
- **Background:** Still, Moving or Image, with their options (see Backgrounds).
- **Library:** library folder and system folders, Add games, startup scan and manual scan, "When new games are found" (Ask first, Import automatically, Only with Scan now), and Playing (prepare games for their launcher, start games in fullscreen).
- **Metadata:** provider cards (LaunchBox with catalog download, update, size and any systems missing from an old catalog; TheGamesDB with the user's own key, stored privately, its connection and requests left), which provider is asked first (LaunchBox by default), automatic matching and artwork switches, and Refresh all metadata.
- **Controller:** connected devices, a drawing of the controller with a live button test, button symbols, and remapping. Capturing a button shows clear states: let go first, listening with a 15-second countdown, replacing (old inputs struck out), added (with a warning when another action uses it), and nothing pressed; other rows dim. No sounds while mapping.
- **Application:** about (version), Updates (status, Check now, Update…, Check automatically, a skipped version), storage use with an "Installed launchers" list (every launcher with its size, largest first; Select all / Select none / Without a game; the side panel shows what is ticked, the space freed and Uninstall), data and log folders, detailed logging, and reset settings.

Only settings with real behaviour are shown; no placeholder controls. Descriptions are written for players: what the setting does and what it keeps, in a sentence or two, without internals (file layouts, environment variables, render percentages, retry timings).

## Application updates

- Checked at most once a day at startup (Settings › Application › Check automatically, on by default) or with Check now; RecompStation always asks before updating.
- A newer version is offered once, when nothing else is in the way: title, "You have 0.1.0 · released … · 61 MB", What's new (the Changes section of the release notes), a one-line promise that games, settings and launchers stay as they are, and Update now / Remind me later / Skip <version>. A line under the buttons explains the focused one; skipping shows "Skipped <version> · Undo".
- The same panel then shows downloading (Hide keeps it going, with a header chip), checking, ready (Restart now / Later) and failed (nothing changed).
- Wording avoids internals (checksums, file types, build steps). Release notes describe what improved in RecompStation, never "this game works now".
- Copies built from source say they can't update themselves and link to the website.

## Visual language

- Smoothing (mockups Anti-Aliasing and Smoothing-Setting, user 2027-01-01): one choice in Settings › Display › Graphics, Smooth (default), Balanced or Sharp. Smooth draws the window with 4× multisampling when the GPU does the drawing, Balanced 2×, Sharp none; edges apply at the next start (a notice with Restart now says so), covers at once. Smooth and Balanced resize covers smoothly (mipmapped); Sharp draws them to the nearest pixel. Covers are decoded at the size they are shown (device pixels, with room for the focused card's growth, 128–1024 px, only ever growing; Carousel decodes for the selected card's size), so fine lines and small print stay clean. Pixel-art backgrounds stay crisp whatever is chosen: whole-number art pixels, never smoothed.

- Dark, layered surfaces rather than flat black; strong typography, consistent spacing and radii, subtle separation.
- Themes are complete visual systems (background, surfaces, controls, text, status colours, artwork overlays): Electric Blue (default), Midnight Violet, Aurora (deep teal, mint accent) and Carbon (graphite, crimson accent). Ember was retired in November 2026; saved Ember settings move to Electric Blue.
- Muted text meets WCAG AA (4.5:1) on panels in every theme.
- Bundled SVG icons for navigation and actions; no Unicode symbols as icons (the ◀ ▶ arrows in value rows are the exception).
- Focus is always visible and distinct from hover; the active tab and Settings category are clearly marked.
- Motion is smooth and purposeful (the chosen cover carries over from the Library into Game Details, and the details fade in around it) and respects Reduced motion everywhere.

## Sounds

The "Glass, refined" set, original and synthesized (`tools/sounds/`), played through SDL2 audio:
- Move when focus moves, Open a game, Back, a swoosh when cycling with the shoulder buttons, a switch sound for picking a system, menus, switches on and off, Play and a failed launch.
- Rapid repeats are thinned so held directions don't stack; silent while a game runs, and never while mapping buttons.
- On by default at 60%; Settings › Appearance › Sounds.

## Input and accessibility

- Controller kinds (mockup Controller-Icons, user 2027-01-01): Xbox, PlayStation and Nintendo Pro layouts as before; two Joy-Cons used as one (SDL joins them by default) are the Nintendo layout, drawn as a pair in Settings › Controller. Any other pad is generic: its face buttons show as position symbols (four dots, the one to press filled) and its small buttons as Select and Start, since printed labels vary; its Settings picture is a plain pad (d-pad and four buttons). The hint bar starts with a badge for the connected kind (a small drawing and its name: Xbox, PlayStation, Nintendo, Joy-Con pair or Controller). Settings › Controller's card and its button test show the same shapes as a larger filled picture (ControllerPicture.qml; keyboard and mouse in the card when no controller is connected); in the button test each part lights up as it is pressed. In the hint bar every button is a round chip of one size, as on the mockup: Navigate is a filled d-pad in a chip, and Menu and the toolbar's button are round like A and B. The drawings are RecompStation's own generic shapes. A single Joy-Con held sideways is left for later (it shows as generic).

- Controller, keyboard and mouse all reach everything. Xbox and PlayStation controllers have default mappings and can be remapped; a second controller takes over when it is used.
- While a launched game runs, RecompStation releases the controller and resumes after the game's process exits.
- Popups and dialogs own focus while open; Back closes the innermost one first; focus returns to the control that opened them.
- Accessible names on the header tabs, Game Details' back button and mapping chips; every control is reachable in tab order.

## Metadata and library maintenance

Metadata is a background service, not a workflow:
1. The library folder is watched; added and removed games are reconciled automatically, and a manual scan is in Settings › Library for recovery. When new games appear, a centred overlay over the dimmed Library asks first (a count per system, "Do not ask again", Yes / No), then the same overlay carries the import from found to ready (also when Yes is remembered): a spinner, a heading that follows along ("Adding N new games", "Getting covers and game info", "N new games added"), three steps (found, with the count per system; added to your library, with the system being scanned; covers and game info, with "x of N" looked up), a progress bar across both, and Hide (B), which lets it carry on in the background. When done it shows a green tick for about 1.5 s and closes by itself; the Library refreshes once.
2. New games are registered first, then matched: LaunchBox's offline catalog (by file name, then title) and TheGamesDB, in the order chosen in Settings.
3. A match is accepted only when one result clearly fits; uncertain games stay unmatched rather than getting the wrong cover.
4. Games with saved metadata or a finished lookup are not asked again; provider errors are retried an hour later.
5. Covers and up to three gameplay screenshots are cached locally, only for games in the library.

Fixing a wrong or missing match belongs in the game's context (a Fix match action in Game Details is planned), never in a separate metadata page.

## Display and window behaviour

- RecompStation respects the compositor and never changes the monitor-wide display mode.
- Window modes: Windowed, Maximized, Fullscreen. Preferred window sizes (16:9, 4:3, ultrawide presets) apply in Windowed mode and are limited to the available desktop area; the compositor decides placement, particularly on Wayland.
- On Wayland the app identifies itself as `io.github.MetalSJ13.RecompStation`, matching its desktop entry, so the taskbar shows its icon.
- Explicit monitor selection and borderless windowed mode are deferred until they can be validated across compositors.

## Implementation principles

- Business logic in C++, presentation and navigation in QML; reusable components where they remove real duplication.
- Keep changes incremental and buildable; UI changes are mocked up on the design canvas and approved before they are built.
- Every new `.qml` or `.js` file is listed in `QML_FILES` in `CMakeLists.txt`.
