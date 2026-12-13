# RecompStation — Project Context

Last updated: 2026-12-05. The detailed status, open checks and roadmap live in [`DEVELOPMENT.md`](DEVELOPMENT.md); the product and UI direction in [`docs/UI_DESIGN.md`](docs/UI_DESIGN.md); the record of earlier work in [`docs/development-history.md`](docs/development-history.md).

## Objective

RecompStation is a native Linux desktop app for browsing the user's own game collection and playing it through native recompilation and source ports. It manages the game library and the ports' launchers (download, install, play, update, uninstall). It is not an emulator and not a storefront, and it never supplies, hosts or redistributes game files: players use games they own.

## Technology

- C++20, Qt 6.5+ (Qt Quick / QML, Qt Network, Qt SQL / SQLite, Qt SVG, Qt Shader Tools), SDL2 for controllers and interface sounds, libarchive, xxHash
- CMake and Ninja; a shared `recompstation_core` static library linked by the app and the tests; ccache and mold/lld when available
- 28 CTest suites, run in parallel by `./scripts/build.sh --test`, and on GitHub Actions for every release
- Developed and tested on Linux with KDE Plasma (Wayland) and XFCE (X11)
- License: GPL-3.0

## Releases

- **v0.2.0** (published 2026-12-08) is the latest release and the first with a Windows zip (DS/3DS, multi-disc games, BIOS hand-over, Flatpak launchers, 203 projects); v0.1.2 came out 2026-11-27; v0.1.1 was the first that can update itself. **v0.1.0**, the first public release, was published 2026-11-24: `RecompStation-<version>-x86_64.AppImage` and `RecompStation-<version>-linux-x86_64.zip`, both with Qt 6.10 included, plus `SHA256SUMS`, for 64-bit Linux (glibc 2.35 or newer).
- Built by `.github/workflows/release.yml` on Ubuntu 22.04 with `scripts/package.sh` (linuxdeploy and its Qt plugin). Pushing a tag `v<version>` that matches `CMakeLists.txt` drafts a release; the user reviews and publishes it.
- Third-party notices (Qt under LGPLv3, SDL2, libarchive, xxHash, and the bundled libraries) ship in each download.
- Releases are Linux only for now: a Windows zip is built by `.github/workflows/windows.yml` and added to a tagged release only when the repository variable `WINDOWS_RELEASES` is `true` (it isn't signed and has no installer yet). ARM later.

## Branches and workflow

- `main` holds the released code and later approved work; `ui/interface-redesign` is the development branch.
- Each change: mocked up on the design canvas when it affects the UI, built on a short-lived branch from `ui/interface-redesign`, built and checked by the user (`./scripts/build.sh --test`, `./scripts/run.sh`), recorded in `DEVELOPMENT.md`, then fast-forward merged. `main` is updated only when the user approves. The user deletes old branches on GitHub.
- Business logic in C++, presentation and navigation in QML; regression tests for backend changes; never delete the user's build directory, app data, games or saves.

## What the app does today

**Library.** One library folder with a subfolder per system. Fourteen systems, listed Nintendo, Sony, then Microsoft, each in release order: Game Boy, SNES, N64, Game Boy Color, Game Boy Advance, GameCube, Nintendo DS, Wii, Nintendo 3DS, Wii U, PS1, PS2, Xbox and Xbox 360. Games are found by recursive scanning and filesystem monitoring. Four views (Shelves, Grid, List, Carousel); covers keep their system's box shape. The header has a single system picker: all systems with games in one grid, LB/RB stepping through them, and a Sort row (A–Z, Z–A, Newest, Oldest, Installed only; one at a time, inside each system's group).

**Adding games.** First-time setup (folder choice, Add games, covers and info) and Settings › Library › Add games, plus drag-and-drop. Systems are identified from file contents, not just extensions: Game Boy headers (GB vs GBC), disc headers (GameCube, Wii, Xbox, Xbox 360), `SYSTEM.CNF` (PS1 vs PS2), CHD metadata (CD vs DVD). Cartridge ROMs are unpacked from `.zip`/`.7z`. Files are copied (or moved) and never overwritten.

**Metadata.** LaunchBox's offline catalog (first by default) and TheGamesDB (user's own key; never bundled). Matching is automatic after scans and only accepts a clear match; region and language tags are removed from file names first, including several regions such as "(Japan, USA)". Covers and screenshots come from either provider.

**Launchers.** A curated catalog (`data/projects.json`) of 224 projects: 68 N64, 48 SNES, 30 GBA, 21 GameCube, 20 PS1, 15 Wii, 11 DS, 7 Xbox 360, 3 Xbox and 1 3DS, plus the shared build tools some launchers use. A project can cover more than one system (SR-Source: GameCube and Wii). At most two launchers per game. Pre-releases are used when a project asks for them (`includePrereleases`); 58 projects publish Windows builds only, which run through the system's Wine on Linux when the player turns it on. Only official release files are used (AppImage, zip, tar.gz; portable Windows downloads), found through the GitHub API; no forks unless the user approves one (Lake Trio), and Flatpak-only projects are installed per user with the system's Flatpak (`flatpak install --user`; Go Go Ackman, Unleashed Recompiled). Each project names the game file it needs (`romFile`).

**Launcher lifecycle.** Downloads are checked against the SHA-256 GitHub publishes for each release file. Each install records its version; Game Details offers "Update to <version>" when a newer release is out. Updates unpack beside the install, swap folders, carry the player's files over and roll back on any failure; an interrupted update is finished or undone at startup. Saves a launcher keeps in its install folder are set aside on uninstall and restored on reinstall. When a release has nothing for this system, Game Details says what it offers instead.

**Seamless play.** Catalog `launch` recipes let Play hand the library's game to the launcher:
- `n64recomp` (38 projects): the ROM is checked against the launcher's own XXH3 checksum and copied to `~/.config/<program_id>/<game_id>.z64`.
- `harbourmasters` (8): saves are kept outside the install folder via `SHIP_HOME`.
- `fileargument` (38) and `discargument` (13): the game file itself is passed as an argument.
- `selectfile` (32): the game's path is written into the launcher's own settings or ROM file (a first line, an INI or JSON key), then the launcher starts with it selected.
- `placefile` (17): the game is put where the launcher looks (hard-linked, or copied when the launcher changes the file), every disc of a multi-disc game too; `romfolder` (5): placed in the launcher's data folder.
- `recomplauncher` (5): the project's own `recomplauncher.json` says how to prepare the game once and start it.
- `manual` (34): the game page shows the game file and copies its path. 11 projects have no recipe yet and open as they are.
RecompStation never creates a launcher's settings files; it only changes the window-mode key in a `graphics.json` the launcher wrote itself.

**Settings.** Appearance (four themes, text size, reduced motion, interface sounds), Display, Background (still: gradient, CRT glow, dithered sunset or circuit board; moving: waves, twinkling stars, floating lights or colour flow; or the player's own image), Library, Metadata, Controller (layout drawing, button test, remapping) and Application (storage, folders, detailed logging, reset).

**Logs.** `runtime.log` opens with a session header (version and commit, system, desktop, display, settings, library and launcher summary) and records one line per event, with the home folder written as `~`. Each launcher's output goes to `logs/launchers/<project>.log`; when a launcher crashes, its last 40 lines are copied into `runtime.log`.

**Identity.** An original logo (pixel d-pad) in `assets/logo/`, used in the header, first-time setup, the README, the desktop entry (`io.github.MetalSJ13.RecompStation`) and as the window icon. The README opens with the no-game-files notice.

## Current focus and next steps

- Next (agreed 2026-12-05): BIOS files (GBA launchers that ask for one), then Flatpak-only projects; then a round of interface adjustments the user will describe.
- Testing launchers from the "Not tested yet" list in [`COMPATIBILITY.md`](COMPATIBILITY.md); problems are listed there under Known problems.
- Library candidates and their decisions live only in the Candidates spreadsheet.
- Decided: no "I installed it myself" option (2026-12-03); Project Reignition on hold; virtual machines aren't used for testing (2026-12-02).
- Later: a signed Windows version with an installer, Fix match in Game Details, request retry and backoff.

## Key decisions

- Controller-first, library-first, fullscreen by default; RecompStation keeps its own visual identity (RecompLauncher was only a reference).
- Metadata is matched only when one result clearly fits.
- Never supply game files; never overwrite or delete the user's games; uninstalling a launcher keeps ROMs and saves.
- Never create a launcher's settings files; change only single documented keys in files the launcher wrote.
- Official releases only: no unofficial ports and no forks built by this project (2026-11-25). Portable Windows downloads only; installers are never run; Wine only from the system.
- Decisions about library candidates live only in the Candidates spreadsheet (2026-11-28).
- No settings without real behaviour; no "Add to application menu" option for now (2026-11-24).
- Screenshots committed to the repository have their metadata removed.
