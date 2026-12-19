# RecompStation — Project Context

Last updated: 2026-12-17. A short overview of the project. The current status, open work and standing decisions live in [`DEVELOPMENT.md`](DEVELOPMENT.md); the product and UI direction in [`docs/UI_DESIGN.md`](docs/UI_DESIGN.md); the record of earlier work in [`docs/development-history.md`](docs/development-history.md).

## Objective

RecompStation is a desktop app for Linux (and Windows) for browsing the user's own game collection and playing it through native recompilation and source ports. It manages the game library and the ports' launchers (download, install, play, update, uninstall). It is not an emulator and not a storefront, and it never supplies, hosts or redistributes game files: players use games they own.

## Technology

- C++20, Qt 6.5+ (Qt Quick / QML, Qt Network, Qt SQL / SQLite, Qt SVG, Qt Shader Tools), SDL2 for controllers and interface sounds, libarchive, xxHash
- CMake and Ninja; a shared `recompstation_core` static library linked by the app and the tests; ccache and mold/lld when available
- 29 CTest suites, run in parallel by `./scripts/build.sh --test`, and by GitHub Actions on every push
- Developed and tested on Linux with KDE Plasma (Wayland) and XFCE (X11)
- License: GPL-3.0

## Releases

- **v0.2.0** (published 2026-12-08) is the latest release and the first with a Windows zip. **v0.1.0**, the first public release, was published 2026-11-24; v0.1.1 was the first that can update itself.
- Each release has `RecompStation-<version>-x86_64.AppImage` and `RecompStation-<version>-linux-x86_64.zip` (Qt 6.10 included, glibc 2.35 or newer), a portable Windows zip (unsigned, no installer yet) and `SHA256SUMS`. 64-bit x86 only; ARM later.
- Built by `.github/workflows/release.yml` on Ubuntu 22.04 with `scripts/package.sh` (linuxdeploy and its Qt plugin) and by `.github/workflows/windows.yml` (MSVC, `windeployqt`). Pushing a tag `v<version>` that matches `CMakeLists.txt` drafts a release; the user reviews and publishes it.
- Third-party notices (Qt under LGPLv3, SDL2, libarchive, xxHash, and the bundled libraries) ship in each download.

## Branches and workflow

- `main` holds the released code and later approved work; `ui/interface-redesign` is the development branch.
- Each change: mocked up on the design canvas when it affects the UI, built on a short-lived branch from `ui/interface-redesign`, built and checked by the user (`./scripts/build.sh --test`, `./scripts/run.sh`), recorded in `DEVELOPMENT.md`, then fast-forward merged. `main` is updated only when the user approves. The user deletes old branches on GitHub.
- Business logic in C++, presentation and navigation in QML; regression tests for backend changes; never delete the user's build directory, app data, games or saves.

## What the app does today

**Library.** One library folder with a subfolder per system. Fourteen systems, listed Nintendo, Sony, then Microsoft, each in release order: Game Boy, SNES, N64, Game Boy Color, Game Boy Advance, GameCube, Nintendo DS, Wii, Nintendo 3DS, Wii U, PS1, PS2, Xbox and Xbox 360. Games are found by recursive scanning and filesystem monitoring. Four views (Shelves, Grid, List, Carousel); covers keep their system's box shape. The header has a single system picker: all systems with games in one grid, LB/RB stepping through them, and a Sort row (A–Z, Z–A, Newest, Oldest, Installed only; one at a time, inside each system's group).

**Adding games.** First-time setup (folder choice, Add games, covers and info) and Settings › Library › Add games, plus drag-and-drop. Systems are identified from file contents, not just extensions: Game Boy headers (GB vs GBC), disc headers (GameCube, Wii, Xbox, Xbox 360), `SYSTEM.CNF` (PS1 vs PS2), CHD metadata (CD vs DVD). Cartridge ROMs are unpacked from `.zip`/`.7z`. Files are copied (or moved) and never overwritten.

**Metadata.** LaunchBox's offline catalog (first by default) and TheGamesDB (user's own key; never bundled). Matching is automatic after scans and only accepts a clear match; region and language tags are removed from file names first, including several regions such as "(Japan, USA)". Covers and screenshots come from either provider.

**Launchers.** A curated catalog (`data/projects.json`) of 227 projects: 68 N64, 48 SNES, 30 GBA, 21 GameCube, 20 PS1, 15 Wii, 14 DS, 7 Xbox 360, 3 Xbox and 1 3DS, plus the shared build tools some launchers use. A project can cover more than one system (SR-Source: GameCube and Wii). At most two launchers per game. Pre-releases are used when a project asks for them (`includePrereleases`); 61 projects publish Windows builds only, which run through the system's Wine on Linux when the player turns it on. Only official release files are used (AppImage, zip, tar.gz; portable Windows downloads), found through the GitHub API; no forks unless the user approves one (Lake Trio), and Flatpak-only projects are installed per user with the system's Flatpak (`flatpak install --user`; Go Go Ackman, Unleashed Recompiled). Each project names the game file it needs (`romFile`).

**Launcher lifecycle.** Downloads are checked against the SHA-256 GitHub publishes for each release file. Each install records its version; Game Details offers "Update to <version>" when a newer release is out. Updates unpack beside the install, swap folders, carry the player's files over and roll back on any failure; an interrupted update is finished or undone at startup. Saves a launcher keeps in its install folder are set aside on uninstall and restored on reinstall. When a release has nothing for this system, Game Details says what it offers instead.

**Seamless play.** Each catalog project has a `launch` recipe, read from the launcher's own source, so Play hands the library's game to the launcher: as an argument, written into the launcher's own settings or ROM file, placed where the launcher looks (every disc of a multi-disc game too), through the project's own `recomplauncher.json`, or, for N64Recomp launchers, checked against the launcher's checksum and copied where it keeps the ROM. Launchers that only take the game from their own window are `manual`: the game page shows the file and copies its path. A GBA BIOS in the library is found by its contents and handed over the same way. The methods are listed in `DEVELOPMENT.md` (Catalog launch recipes). RecompStation never creates a launcher's settings files; it only changes single keys in files the launcher wrote itself.

**Settings.** Appearance (four themes, text size, reduced motion, interface sounds), Display, Background (still: gradient, CRT glow, dithered sunset or circuit board; moving: waves, twinkling stars, floating lights or colour flow; or the player's own image), Library, Metadata, Controller (layout drawing, button test, remapping) and Application (storage, folders, detailed logging, reset).

**Logs.** `runtime.log` opens with a session header (version and commit, system, desktop, display, settings, library and launcher summary) and records one line per event, with the home folder written as `~`. Each launcher's output goes to `logs/launchers/<project>.log`; when a launcher crashes, its last 40 lines are copied into `runtime.log`.

**Identity.** An original logo (pixel d-pad) in `assets/logo/`, used in the header, first-time setup, the README, the desktop entry (`io.github.MetalSJ13.RecompStation`) and as the window icon. The README opens with the no-game-files notice.

## Status and decisions

What is being worked on now, what is open, and the standing decisions (game files, launchers, Wine, interface, process) are in [`DEVELOPMENT.md`](DEVELOPMENT.md). Library candidates and their decisions live only in the Candidates spreadsheet. Which games work is in [`COMPATIBILITY.md`](COMPATIBILITY.md).
