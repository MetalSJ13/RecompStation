<div align="center">

<img src="assets/logo/recompstation-mark.svg" alt="RecompStation logo: a d-pad whose left arm breaks up into pixels" width="128">

# RecompStation

**A controller-first launcher for Linux and Windows for native PC ports of classic console games.**

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
![Platform: Linux | Windows](https://img.shields.io/badge/Platform-Linux%20%7C%20Windows-informational)
![Qt 6.5+](https://img.shields.io/badge/Qt-6.5%2B-41cd52)
![Status: in development](https://img.shields.io/badge/Status-in%20development-orange)

</div>

> [!IMPORTANT]
> **RecompStation does not include, supply, host or distribute any games, ROMs, disc images, BIOS files or other copyrighted game data, and it never downloads them.**
> It works only with game files you provide yourself, which must come from games you legally own (for example, your own dumps of your own cartridges and discs).
> The recompilation projects RecompStation installs are downloaded directly from their authors' official GitHub releases. They also contain no game data, and they need your own copy of each game.
> RecompStation is an independent project. It is not affiliated with, endorsed by or sponsored by Nintendo, Sony, Microsoft or any other publisher, or by the authors of the recompilation projects. All trademarks belong to their respective owners.

## Summary

Native recompilation projects, such as *Zelda64Recomp*, *Banjo: Recompiled* and *Ship of Harkinian*, turn classic console games into native PC programs with modern features: high frame rates, widescreen, modern controls and mod support. Each one is a separate download with its own launcher, and each asks for your game file in its own way.

RecompStation brings them together in a single library that you can use from the couch with a controller. Point it at your games, and it identifies each system, fetches covers and descriptions, and finds the recompilation projects that support each game. It then installs a project's latest release for your system with one button, and when you press Play it gives your game file to the launcher, so the game opens straight away.

## Contents

- [Features](#features)
- [Screenshots](#screenshots)
- [Supported systems and projects](#supported-systems-and-projects)
- [Download and installation](#download-and-installation)
- [First start](#first-start)
- [Windows-only launchers on Linux (Wine)](#windows-only-launchers-on-linux-wine)
- [Where RecompStation keeps its files](#where-recompstation-keeps-its-files)
- [Uninstalling](#uninstalling)
- [Contributing](#contributing)
- [License](#license)
- [Acknowledgements](#acknowledgements)

## Features

**A library built for the couch**
- Four views: Shelves, Grid, List with a preview, and a full-screen Carousel. Covers keep the box shape of their system.
- Complete controller, keyboard and mouse navigation. On-screen button hints match your controller (Xbox, PlayStation or Nintendo layouts) and your own button mapping.
- A system picker (LB / RB step through your systems), sorting (A–Z, Z–A, newest or oldest first), search, adjustable sizes, and a fullscreen interface with adjustable scale.
- Backgrounds: moving scenes drawn on the GPU (waves, twinkling stars, floating lights, color flow) in a color you choose, still retro patterns (CRT glow, dithered sunset, circuit board), your own wallpaper, or the theme's gradient. Four themes: Electric Blue, Midnight Violet, Aurora and Carbon.

**Your games, organised for you**
- First-time setup creates a library folder with one folder per system.
- **Add games** finds games in any folder you point it at, or files you drag onto the window. It identifies the system from each file's contents, not just its extension. It keeps multi-track `.cue` games together and unpacks zipped cartridge ROMs.
- **Zipped games and multi-disc games.** Zipped cartridge ROMs (N64, GB, GBC, GBA, SNES) and zipped PS1 discs copied straight into a system's folder are unpacked, and the archive goes to your system's trash, so you can restore it. Each PS1 disc is unpacked into a folder named after the game, so a game's discs end up together. A game on several discs ("Final Fantasy VII (USA) (Disc 1)", "(Disc 2)" and so on) is one game in the library, wherever its discs are; a `.m3u` playlist works too, for discs named differently. Your files are copied (or moved, if you choose) into the right folder, and existing files are never overwritten.
- The library is watched for changes. Removed games disappear right away; when new games turn up, RecompStation asks before adding them and fetches their covers behind a progress overlay.
- **Installed only**, one of the sort choices, shows just the games with a launcher installed; Grid, List and Shelves mark them "Installed". Settings can uninstall several launchers at once.

**Covers, descriptions and screenshots**
- The [LaunchBox Games Database](https://gamesdb.launchbox-app.com/) works offline: one download, no account. [TheGamesDB](https://thegamesdb.net/) works online with your own free API key, entered in the app.
- Games are matched automatically, and only when one result clearly fits. A wrong cover is worse than none.

**One-button installs and one-button play**
- A curated catalog of recompilation projects. RecompStation shows which projects support each game, installs the latest Linux release (AppImage, ZIP, TAR.GZ or a Flatpak bundle installed just for you), shows the installed version, and offers updates when a new release is out.
- **Seamless play:** RecompStation checks your game file against the exact version each launcher needs, then gives it to the launcher, so most games open straight to the title screen.
  - If your copy is the wrong version or region, it tells you before you press Play.
  - Games on several discs hand every disc to the launcher, and launchers that need a BIOS get your own GBA BIOS file from your library.
  - Windows-only launchers can run through the Wine already on your system, if you turn it on in Settings (see [Windows-only launchers on Linux](#windows-only-launchers-on-linux-wine)).
  - Fullscreen can be switched on for every launcher, or chosen per game.
- Updating or uninstalling a launcher never deletes your saves. Saves kept in the launcher's own settings folder are never touched; saves and settings a launcher writes inside its install folder move to the new version when it updates, or are set aside when it is uninstalled and put back if you install it again. If an update fails, the previous version is restored.

**Careful by design**
- Downloads come only from each project's official GitHub releases and are checked against the SHA-256 checksum the release publishes; a download that doesn't match is refused. Archives are unpacked with checks against path traversal, absolute paths and links.
- Your game files are only read. RecompStation never modifies, deletes or uploads them.
- RecompStation keeps itself up to date: it checks for new versions once a day and always asks before updating (the AppImage and the portable zip update in place; your library and settings are kept).

## Screenshots

**Game Details:** cover, description, screenshots, and the recompilation projects for the game (up to two to choose from), with the game file it needs, ready to install and play.

![Game Details](docs/screenshots/game-details.png)

| Library: Shelves | Library: Grid |
| :---: | :---: |
| ![Shelves view](docs/screenshots/library-shelves.png) | ![Grid view](docs/screenshots/library-grid.png) |
| **Library: List** | **Library: Carousel** |
| ![List view](docs/screenshots/library-list.png) | ![Carousel view](docs/screenshots/library-carousel.png) |

## Supported systems and projects

**Library systems:** Game Boy, Game Boy Color, Game Boy Advance, Nintendo DS, Nintendo 3DS (decrypted games), Super Nintendo, Nintendo 64, GameCube, Wii, Wii U, PlayStation, PlayStation 2, Xbox and Xbox 360. Each has its own folder in your library.

**Recompilation projects:** the catalog currently lists 227 projects for Nintendo 64, Super Nintendo, Game Boy Advance, Nintendo DS, Nintendo 3DS, GameCube, Wii, PlayStation, Xbox and Xbox 360. They include Zelda64Recomp, Banjo: Recompiled, Ship of Harkinian, Star Fox 64 Recompiled, Mario Kart 64 Recompiled, DKR-R (Diddy Kong Racing), Super Metroid Recompiled, Luigi's Mansion Recompiled, MediEvil, Bloody Roar II, Shadow the Hedgehog, Ninja Gaiden Black, Lost Odyssey and The Simpsons Game. Which games have been tested and which have a launcher waiting to be tried is in [COMPATIBILITY.md](COMPATIBILITY.md). Each game's page in the app names the projects that support it. The game version each project needs is in [`data/projects.json`](data/projects.json) and on each game's page in the app.

A system appears in your library even if no recompilation project supports it yet, so you can keep your whole collection in one place.

## Download and installation

> [!NOTE]
> RecompStation is in active development. Prebuilt downloads for 64-bit Linux and Windows (x86_64) are on the [Releases page](https://github.com/MetalSJ13/RecompStation/releases); you can also build it from source (it takes a few minutes).

### Prebuilt downloads (64-bit Linux)

Each release has two files with the same contents; both include Qt, so nothing else needs installing:

- **AppImage** (`RecompStation-<version>-x86_64.AppImage`): one file. Make it executable (`chmod +x RecompStation-*.AppImage`, or Properties › Permissions in your file manager) and run it. If it doesn't start, your system may be missing FUSE 2: install `libfuse2` (`libfuse2t64` on Ubuntu 24.04), or use the zip.
- **Portable zip** (`RecompStation-<version>-linux-x86_64.zip`): unzip it anywhere and run `./RecompStation` inside the folder.

They run on Debian 12, Ubuntu 22.04, Fedora 36 and newer distributions (glibc 2.35 or newer). Each file's SHA-256 is listed in `SHA256SUMS` on the release page. ARM computers need to build from source for now.

### Prebuilt download (64-bit Windows)

**Portable zip** (`RecompStation-<version>-windows-x86_64.zip`), for Windows 10 and 11: unzip it anywhere and run `RecompStation.exe`. Qt and everything else it needs is included. Your settings, library and installed launchers are kept in `%LOCALAPPDATA%\RecompStation`, so a newer version can replace the folder. The Windows version is newer and less tested than Linux; it isn't signed yet, so SmartScreen may warn the first time (More info › Run anyway), and it doesn't update itself yet.

### Building from source

#### Requirements

- Linux on x86_64 or ARM64
- Qt 6.5 or newer: Base (with the SQLite driver), Declarative, Svg and ShaderTools, plus Qt Wayland on Wayland sessions
- CMake 3.21+, Ninja and a C++20 compiler (GCC or Clang)
- libarchive
- SDL2 2.0.14+ (optional, for controller support and interface sounds; keyboard and mouse work without it)

#### Arch Linux, Debian 13+, Ubuntu 25.04+ and their derivatives

```bash
git clone https://github.com/MetalSJ13/RecompStation.git
cd RecompStation
./scripts/setup.sh                  # installs the packages, builds, runs the tests
./scripts/run.sh                    # starts RecompStation
```

`setup.sh` uses `./scripts/install_dependencies.sh`, which installs the requirements with pacman or apt and checks that your Qt is new enough. Debian 12 and Ubuntu 24.04 ship Qt 6.4, which is too old: use a prebuilt download there.

When you are finished building, `./scripts/uninstall_dependencies.sh` removes the packages the installer added (add `--dry-run` to only see the list). It never removes packages you had before, or anything your system or other programs still need, and it asks before removing anything.

#### Other distributions

Install the requirements above with your package manager, then run `./scripts/build.sh Release` and `./scripts/run.sh`.

#### Updating

```bash
cd RecompStation
git pull
./scripts/build.sh Release
```

To run the regression tests while building, add `--test`: `./scripts/build.sh Release --test`.

To build the two release files yourself (x86_64): `./scripts/package.sh` (they only run on systems as new as yours; the published ones are built on Ubuntu 22.04).

With a prebuilt download, RecompStation checks for new versions and offers to update itself (Settings › Application › Updates); you can also download the new release and replace the AppImage or the unzipped folder yourself. Your settings, library and installed launchers are kept either way.

## First start

1. **Choose a library folder.** RecompStation suggests `~/Games/RecompStation` (or `~/RecompStation` if you have no `~/Games` folder) and creates one folder per system inside it.
2. **Add games.** Point it at folders that already contain your games, or skip this and drag files onto the window later.
3. **Covers and information.** Download the LaunchBox catalog (once; about 500 MB on disk), and optionally add a TheGamesDB API key.
4. **Play.** Open a game, press **Install** for its recompilation project, then **Play**.

## Windows-only launchers on Linux (Wine)

About a quarter of the recompilation projects in the catalog only publish a Windows launcher. On Linux, these can't be installed until two things are in place:

1. **Wine is installed.** Install it with your distribution's package manager (for example `sudo apt install wine` or `sudo dnf install wine`). RecompStation uses the Wine on your system as it is; it doesn't install Wine or change its settings.
2. **The option is on.** Turn on **Windows launchers through Wine** in Settings › Library. The option shows up once RecompStation finds Wine, and it's off until you turn it on.

Until then, a game whose only launcher is for Windows says **Only made for Windows** on its page, with what's missing.

Once it's on:

- **Linux launchers still come first.** When a project has both, Play installs the Linux one; you can pick the Windows build with the **Build** switch on the game's page.
- **Some launchers may not work through Wine.** A few build the game with Windows tools the first time they start, and those tools often fail through Wine. Their page says **May not work through Wine**; you can still install them and try. Known cases are listed under Known problems in [COMPATIBILITY.md](COMPATIBILITY.md).
- **A launcher that does run** gets your game file the same way as on Windows, where the launcher allows it.

If you're running the Windows version of RecompStation under Wine, switch to the Linux version: it installs Linux launchers natively and can still use Wine for the rest.

## Where RecompStation keeps its files

| What | Where |
| --- | --- |
| Settings, database, covers, logs, installed launchers | `~/.local/share/RecompStation/RecompStation/` |
| Your games | The library folder you chose (never modified) |
| Saves and settings of each launcher | The launcher's own folder, for example `~/.config/BanjoRecompiled/` or `~/.local/share/soh/` |
| Saves a launcher kept in its install folder, set aside when it was uninstalled | `~/.local/share/RecompStation/RecompStation/launcher-data/<project>/` |

On Windows, all of RecompStation's own files are in `%LOCALAPPDATA%\RecompStation`.

Logs are in `~/.local/share/RecompStation/RecompStation/logs/` (Settings › Application › Open log folder):
- `runtime.log`: what RecompStation did. Each session starts with a summary of your system, display, settings and library, and your home folder is written as `~`.
- `launchers/<project>.log`: the output of a game's launcher from its last run (the run before is kept as `.previous.log`).

Please attach both when reporting a problem. For a hard-to-reproduce problem, turn on **Detailed logging** in Settings › Application first, or start RecompStation with `RECOMPSTATION_DEBUG=1`.

## Uninstalling

Delete the AppImage, the unzipped folder or the folder you cloned, and `~/.local/share/RecompStation/`. That folder also holds the installed launchers and any saves set aside in `launcher-data`, so copy those first if you want to keep them. Your library folder and saves in the launchers' own settings folders (such as `~/.config/BanjoRecompiled/`) are left untouched; delete those yourself if you no longer want them.

## Contributing

Bug reports and suggestions are welcome in [Issues](https://github.com/MetalSJ13/RecompStation/issues). Please include your distribution, desktop environment and the runtime log.

To suggest a recompilation project for the catalog, open an issue with a link to its repository. Projects are added when their GitHub releases have a native Linux build (AppImage, archive or Flatpak bundle) or a portable Windows build.

The current status, open work and decisions are in [`DEVELOPMENT.md`](DEVELOPMENT.md); finished work is recorded in [`docs/development-history.md`](docs/development-history.md).

Please do not share or link to game files, ROMs or disc images in issues or pull requests.

## License

RecompStation is free software, released under the [GNU General Public License v3.0 or later](LICENSE). That includes the logo and the interface sounds, which were made for RecompStation; the sounds are synthesized by [`tools/sounds/generate.py`](tools/sounds/generate.py).

Third-party components:
- [xxHash](https://github.com/Cyan4973/xxHash), BSD 2-Clause License. See [`third_party/xxhash/LICENSE`](third_party/xxhash/LICENSE).
- Built with [Qt](https://www.qt.io/) (LGPL v3), [libarchive](https://www.libarchive.org/) (BSD) and [SDL2](https://www.libsdl.org/) (zlib). The release files include these libraries unmodified; their notices are in [`packaging/THIRD_PARTY_NOTICES.md`](packaging/THIRD_PARTY_NOTICES.md) and, in each download, in `THIRD_PARTY_NOTICES.md` with the LGPL text.

Each recompilation project installed through RecompStation is a separate program under its own license.

## Acknowledgements

RecompStation exists because of the people who build the recompilation projects and the tools behind them, including [N64Recomp](https://github.com/N64Recomp/N64Recomp), [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime), [RT64](https://github.com/rt64/rt64), [Harbour Masters](https://github.com/HarbourMasters) and the decompilation communities. Game information and artwork come from the [LaunchBox Games Database](https://gamesdb.launchbox-app.com/) and [TheGamesDB](https://thegamesdb.net/).
