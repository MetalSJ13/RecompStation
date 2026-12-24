# RecompStation Development

The current status, open work and standing decisions for RecompStation. Finished work, with the details of how and why it was built, is in [`docs/development-history.md`](docs/development-history.md); which games work is in [`COMPATIBILITY.md`](COMPATIBILITY.md); the interface specification is [`docs/UI_DESIGN.md`](docs/UI_DESIGN.md).

When an item here is finished and confirmed by the user, move its entry to the matching chapter of the history and keep only open work here.

## Contents

- [Status](#status)
- [Open work](#open-work)
- [Later](#later)
- [Catalog launch recipes (reference)](#catalog-launch-recipes-reference)
- [Key decisions](#key-decisions)
- [Build and development workflow](#build-and-development-workflow)
- [Development principles](#development-principles)
- [Definition of done](#definition-of-done)

## Status

- **Branches:** `main` holds v0.2.1. `ui/interface-redesign` is the development branch: work happens on short-lived branches from it, is fast-forward merged after the user validates it, and reaches `main` when the user approves a release. The user deletes old branches.
- **Releases:** v0.2.1 (tagged 2026-12-19) is the latest, with an AppImage, a portable Linux zip and a portable Windows zip. Pushing a tag `v<version>` matching `CMakeLists.txt` drafts a GitHub release with the AppImage, the Linux zip and `SHA256SUMS`; the Windows workflow adds its zip when the repository variable `WINDOWS_RELEASES` is `true`, or when started by hand on the tag (`gh workflow run windows.yml --ref v<version>`). Before each release: raise the version in `CMakeLists.txt`, write `packaging/release-notes.md`, and run the regression pass.
- **Build:** C++20 / Qt 6.5+ / QML, 29 CTest suites (`./scripts/build.sh --test`), run on every push by GitHub Actions (Linux; Windows with `[windows]` in the commit message, and always on merges).
- **Catalog:** 227 projects (68 N64, 48 SNES, 30 GBA, 21 GameCube, 20 PS1, 15 Wii, 14 DS, 7 Xbox 360, 3 Xbox, 1 3DS) plus the shared build tools; 61 publish Windows builds only.
- **Now:** testing the launchers approved on 2026-12-13 (the "Not tested yet" list in `COMPATIBILITY.md`) and fixing their hand-overs as results come in.

## Open work

### Every release
- [ ] **Regression pass** across pages and backend workflows before each release, in a sheet like "RecompStation 0.2.1 regression pass" (Linux, plus a Windows VM for the interface only). Done for 0.2.0 and 0.2.1.
- [ ] **Launcher tests:** install, play and uninstall each catalog project; results go to `COMPATIBILITY.md` (move a game up to Supported games once it works), and the README's Supported systems table follows it. The table's Status column is In progress, Unsupported or Complete; a system is marked Complete only when the user says so.

### Game support
Goal: every game in the player's library that has an official launcher installs from Play and receives the player's game file wherever the launcher allows it. Candidates and their decisions live in the Candidates spreadsheet.

- [ ] **Test the launchers added 2026-12-13 and 12-14** (listed under "Not tested yet" in `COMPATIBILITY.md`). Background for each is in the history, chapter 7.
- [ ] **Building the game through Wine** (low priority). Windows-only launchers that compile the game on first start stall under Wine. Cause found 2026-12-16: snesrecomp's setup host builds through a `.cmd` script that pipes the build into PowerShell, and Wine's PowerShell is a stub that never reads it. Reported upstream: https://github.com/RetroPortingToolKit/snesrecomp/issues/458. Fixed on snesrecomp main by PR #450 (merged 2026-12-22): the rebuild script now appends the build output to `snesrecomp_rebuild.log` instead of piping it into PowerShell (mstan asked for a test under Wine). Existing setup packs still have the old script: each launcher needs a pack built from current main before it can be tested. Affected: mpolizel's launchers (fixed: since 2026-12-23 their regular releases build through Wine, tested by the user with Battletoads, Super Castlevania IV and Yoshi's Island, and they also download and unpack their build tools without curl or tar) and Looney Tunes B-Ball; Strike Gunner probably never builds; The Incredible Crash Dummies is probably unaffected; Yoshi's Island fails earlier. Asked the launcher authors for a Linux download (and the fix): mpolizel, for all seven of their launchers that build on first start, https://github.com/mpolizel/BTTSNESRecomp/issues/3 (2026-12-17). Still to post: Looney Tunes B-Ball, Strike Gunner (its patch runs the whole build in PowerShell) and The Incredible Crash Dummies (Linux request only; its patch already removed the pipe). Record each link here. RecompStation doesn't take over the build (decided 2026-12-16). Full investigation in the history, chapter 8.
- [ ] **Hand-overs still to confirm:**
  - ActRaiser on Linux: its launch file passes `--rom=`, but the player had to pick the ROM; check RecompStation's log.
  - Kirby's Epic Yarn: starting through Kirby Setup's bridge and `installedStart` (2026-12-09).
  - Final Fantasy VII: switching to disc 2 during play.
  - Zipped PS1 discs through Add games (2026-12-09).
  - Lordingard's Sacred Stones with the GBA BIOS.
- [ ] **Launchers that still pick the game themselves.** They have no option or settings file for it in their source; recheck when they update: NSMB Wii and New Super Paper Bros. (their setups install out of sight), Lost Odyssey (`--game` takes the installed folder), Wario Land: Shake It!, Golden Sun, both Tactics Advance launchers, Diddy Kong Racing, Open Nectar, Dusklight, BlueWake, Dragon Quest IX, both Pokémon Platinum launchers, Second Hunt, Bloody Roar II, Shadow the Hedgehog, The Simpsons Game, G-Diffuser, Hamtaro, Super Bomberman 5, Mega Man 7, Space Animals, msr2ds, Perfect Dark Remaster, Plethron, Condemned 2, Asura's Wrath, Vandal Hearts, Roll Away, Simpsons Wrestling and lain. Syphon Filter PC takes `--game <cue>` but that skips its launcher and settings: it stays this way until the user decides.
- [ ] **Launcher problems:** Mario Party 4 (partyboard) has no sound through Wine; Wario World stops compiling shaders through Wine; Star Wars: Shadows of the Empire closes about a second after starting (USA Rev 2 ROM only; the user will look later); Kirby's Return to Dream Land's Linux build can't start Vulkan on the user's computer (recheck with its next release; Windows through Wine works); Sonic Colors' Linux AppImage needs a newer CPU until its next release.
- [ ] **Suikoden II:** its setup gets the disc (confirmed 2026-12-17); still to see: that it gets the player's PS1 BIOS (SCPH-1001, found in the PS1 folder by its SHA-256) and that the game boots after Generate & rebuild. Untested until then.
- [ ] **More systems:** Sega Genesis, Saturn, Dreamcast and PSP, one at a time, once the DS and 3DS launchers are done. Each needs a library folder, file types, detection, metadata names and a cover shape.
- [ ] **Releases outside GitHub:** GitLab (Extreme-G), GameJolt and a project's own site (Foxhollow). Project Reignition is on hold: a fan remake that doesn't use the player's copy.
- [ ] **Launchers that compile the game on first start** with a large downloaded compiler (The Wind Waker HD, God of War, Boktai, Aladdin, Gundam Wing): list them with a "builds on first start" note, or keep skipping them. Decide when those games come up.
- [ ] **Launcher settings presets** — on hold (user, 2026-12-07): a preset for launchers that share an interface (recomp-ui), such as fullscreen and the widest aspect ratio, changing only keys the launcher already wrote.

### Launcher files and disk space
Raised by the user 2026-12-22: uninstalling keeps every file a launcher made in its folder (set aside under `launcher-data/<project>`), so extracted game data, built code and copies of the player's game piled up to about 80 GB.

- [ ] **Save locations for more launchers.** "Keep my saves" is offered only where they're known (`saveFiles`, or `savesOutsideFolder`; see the history, chapter 5, "Uninstall asks what to keep", done 2026-12-22). Fill them in as launchers are tested, from `tools/catalog/launcher_files.py` and the launcher's source. Not known yet: Mother 3, Umbrella Chronicles, and the `~/.local/share/soh` folder's launcher.
- [ ] **Keep launcher data in RecompStation's `launcher-data` folder** (after the uninstall work; added to the plan 2026-12-22). Launchers that aren't told where to keep their data write to their own default folders (`~/.local/share/<name>`, `%APPDATA%\<name>`): Recomp Force, A Link Between Worlds (`albw-port`), the 3DS launchers' recompiled code, and others. Where a launcher has a way to be told (an option like `--data <folder>`, a variable such as `RECOMPLAUNCHER_DATA`, or a portable mode), the catalog records it and RecompStation passes it when starting the game; launchers with no way stay as they are. Existing saves: on the first start after the change, RecompStation moves the launcher's existing folder into `launcher-data`, only after showing the player what it moves. Interface (that confirmation) to be mocked up first. Also: some launchers add their own menu entries to `~/.local/share/applications` (Halo, MKDSrust, Super Mario Sunshine and Melee Unlocked seen 2026-12-22), which uninstalling leaves behind pointing at a launcher that's gone.

### Launchers with a setup program
Raised by the user 2026-12-24: some launchers ship only a setup program (Mario Kart Wii, PokéPark 2, the Windows builds of MLB Power Pros 2008 and Super Mario Galaxy, Dragon Quest VIII 3DS, Wii Sports, Mario Party 9). As with the Flatpak exception, RecompStation could hand the install over to that program and then play the launcher it installed. Approved as a direction, not built: every case below is to be settled first, so the process is seamless. Kept apart from the catalog batches. Mockup on the Design canvas ("Launchers with a setup program" row, 2026-12-24): install prompt, waiting for its setup, not found, ready, uninstall.
- [ ] **A new package format, `installer`**, which each launcher opts into: the setup's kind and where its program ends up. Nothing runs for a launcher without it.
- [ ] **Knowing where it installs.** RecompStation pre-fills the folder (its launchers folder, as for portable downloads): Inno Setup takes `/DIR=`, NSIS `/D=`. The player still sees the setup's own pages. After it closes, RecompStation checks the program is there; if not, nothing is marked installed ("Run its setup again"). No picking the program by hand: a launcher in a folder RecompStation didn't choose couldn't be updated or uninstalled properly. Setups that can't be pointed at a folder: left out, or looked at one by one.
- [ ] **Uninstalling** with the launcher's own uninstaller, so its Start menu shortcuts and registry entries go too; Keep my saves sets the saves aside before it runs. Through Wine on Linux, those shortcuts become menu entries (see the `.desktop` leftovers above).
- [ ] **Updates**: the newer setup runs over the same folder.
- [ ] **Admin rights on Windows**: a setup pointed at RecompStation's folder usually doesn't ask; one that asks anyway needs a decision.
- [ ] **Setups that also build the game** (Alola PC): to be decided how they're handled before building any of this.
- [ ] Downloads are checked as today (checksum) before the setup runs.

### Interface
- [ ] **Find a game with a controller** (after 0.2.1). Search needs a keyboard; the regression pass of 0.2.1 found it the one thing a controller can't do. Decided 2026-12-18: no on-screen keyboard overlay (a lot of work, and it has to hold the controller until closed). Instead, jump by letter: a button in the Library steps through A–Z, as in Steam's Big Picture. Mock it up first. The system's own on-screen keyboard (Steam, KDE, Windows' touch keyboard) can still be used with the search field where it exists.

### Windows version
- [ ] **Installer** for a future release: Program Files, Start menu entry and desktop shortcut, an uninstaller in Settings › Apps, upgrade in place. No first-time setup in the installer; data stays in `%LOCALAPPDATA%\RecompStation`. The portable zip stays alongside it.
- [ ] **Code signing** for a future release (decided 2026-11-26). Options checked: Azure Artifact Signing (USD 9.99 a month) or SignPath Foundation (free for open source, needs a fully automated CI build and a prior release). Without it SmartScreen warns on every download.
- [ ] **Testing cost:** every feature needs checking on both systems.

## Later

Ideas kept for when there is time; not planned yet.
- Extra content from another game's ROM: MKSC Neo can import the player's Mario Kart DS and Mario Kart 64 ROMs as mods; Super Circuit's Game Details could offer that when those ROMs are in the library.
- A start option for Wheel Wizard's disc, to ask its authors for.
- AppStream metadata (`.metainfo.xml`), once RecompStation is published to a software centre or AppImageHub.
- Fix match: a Game Details action to search either provider and pick the right game.
- Bounded retry and backoff for HTTP 429/5xx on metadata and artwork requests.
- Regression tests for match-confidence rules and monitoring duplicate events.
- Launchers that come as setup programs (One Piece: Grand Adventure's setup AppImage and .exe, Alola PC's `Instalador.exe`): test how the setup works and where it keeps the game it builds, launcher by launcher, before deciding whether RecompStation can hand over to them. Raised by the user 2026-12-20; for consideration, not planned.
- The nvd123-YT 3DS launchers' games folder on first start (3D Classics, Angry Birds Trilogy, BIT.TRIP SAGA, Chibi-Robo! Zip Lash, Mario Kart 7, Super Smash Bros. for 3DS, WarioWare Gold). Today the player chooses the folder once in each launcher; after that RecompStation keeps each launcher's `games` setting in `settings.toml` pointed at the game's folder. These launchers have no option or variable for the folder, and each creates `settings.toml` on its first start without a `games` line. Options for skipping that first pick, to decide on later:
  1. Keep it as it is (the current choice; no exceptions to the settings-file rules).
  2. Add the `games` line when `settings.toml` is there but the line isn't. No file is created, but a setting the launcher didn't write is added; the very first start still needs the pick.
  3. Also create `settings.toml` with only the `games` line when the launcher has never been opened. Automatic from the first start; needs both exceptions (adding a key and creating a settings file).
  4. Ask nvd123-YT for a `--games <folder>` option, so RecompStation passes the folder when starting the launcher and changes no files.
  Options 2 and 3 would be limited to this one setting for these launchers. The launchers only list games at the top of the chosen folder, with updates and DLC beside the game, so the folder written is the game's own folder. Raised by the user 2026-12-21; for a later decision.
- fuseport (Dragon Ball Fusions, 3DS): its download is a builder (FuseportBuilder) that builds the game into its own `fuseport/` folder, and the game then starts from `fuseport/fuseport.exe` or `fuseport.sh`. Its recomplauncher.json hands the game over in variables (`FUSEPORT_GAME`, `FUSEPORT_UPDATE`) to a setup program with no arguments, which RecompStation's launch recipes can't express yet (a prepare step with its own program and variables). Left out of 3DS batch 2 (2026-12-21); approved in the Candidates sheet.
- Left out of 3DS batch 3 (2026-12-22), all approved in the Candidates sheet:
  - **Professor Layton and the Miracle Mask** (joao-rab): added 2026-12-23 (`catalog/layton-miracle-mask`), Linux only (its Windows download is a setup program). Its build step rebuilt the game every time and left its done file in `~/.local/share`; RecompStation now points its `RECOMPLAUNCHER_DATA` at `player-data/` in its own folder (the new `dataFolder` recipe option), so the done file is found there and it builds only the first time.
  - **Pokémon Alpha Sapphire (BlueOrb)**: its app picks the ROM in its own window (no option or remembered setting found yet) and replaces its own AppImage when it updates. Could go in as a launcher that picks the game itself, once checked.
  - **Woohoo! Flight School on Windows**: its Windows kit starts through a `.bat` (which puts its build tools on PATH and passes no arguments); RecompStation only starts `.exe` programs on Windows, so only its Linux build is in the catalog.
  - **Shin Megami Tensei IV (smt4-recomp)**, left out of 3DS batch 4 (2026-12-23): its launcher builds the game from source with Rust, MinGW and git that it installs through winget, and its README says that can't work under Wine; there's no prebuilt game. Approved in the sheet.
  - **Kirby: Triple Deluxe (Okxmir)**, left out of 3DS batch 4: its only download is a .rar, and it builds from source with build.cmd. Approved in the sheet.
  - **Launchers only in another language** (ACNL-Recomp's launcher is Portuguese only; raised by the user 2026-12-23): an English version would need a fork (forks only with the user's approval) or, better, an English translation offered to the author upstream. Asked the author for an English option in the launcher (in Portuguese, with an English summary): https://github.com/Lucas4411/ACNL-Recomp/issues/1 (2026-12-23; his last commit was a month earlier, so check back around 2026-12-30).
- **Zakuro under Wine** (Superstar Saga + Bowser's Minions, Sonic Generations): building fails, as Zakuro downloads its Zig compiler with curl or wget, and Zig's cache file locks don't work in Wine. Reported upstream: https://github.com/fearkov/zakuro/issues/44 (2026-12-24). When it's fixed, retest both and move them off Known problems.
  - **Project Oración Seis through `--prepare --game=`**: through Wine its window opened with "--prepare" as the chosen ROM and said it was the wrong one (user, 2026-12-23), so for now the player picks the copy in its window. To look into: whether its `lancador.c` passes the arguments on to `jogar.py` the same way under Wine.
  - **Monster Hunter 4 Ultimate (MH4UltimateDC)**: builds from the v1.3.0 update's CIA with Python and the port's Azahar build, in several manual steps; not a hand-over RecompStation can do.

## Catalog launch recipes (reference)

Each project in `data/projects.json` has a `launch` recipe, read from the launcher's own source, never guessed. Methods:

- `n64recomp`: the ROM is checked against the launcher's XXH3-64 `rom_hash` and copied, big-endian, to `~/.config/<program_id>/<game_id>.z64` (the install folder when `portable.txt` is there).
- `harbourmasters`: `SHIP_HOME` is set to `~/.local/share/<name>`; the ROM is placed there.
- `romfolder`: the ROM goes into the launcher's data folder.
- `fileargument` / `discargument`: the game is passed as arguments (`{gamePath}`, `{gameFolder}`), or in a variable with `gameVariable`; `windowsArguments` replace them for a Windows build.
- `selectfile`: the game's path is written into a file the launcher reads (`selectFiles`: formats `whole`, `firstline`, `listline`, `quotedkey`, `inikey` with an optional `section`, `jsonkey` with an optional `section` object, `jsonlist`), in the launcher's folder or a user folder (`userdata` with `appName`, `linuxBase`, `windowsBase`). `existingOnly` changes the file only once the launcher has written it.
- `placefile`: the game is put where the launcher looks (`placeFile.file` with `{name}`, `{ext}`, `{n}` for each disc; a `.cue`'s tracks come along); a hard link, or a copy with `"copy": true`.
- `recomplauncher`: the project's own `recomplauncher.json` (prepare once, then start); `{game}`, `{install}` and the game's input are filled, other inputs are left out; `leaveOutArguments` drops arguments such as `--skip-launcher`.
- `manual`: the launcher picks the game itself; Game Details shows Show file, Copy path and any `firstStartNote`.

Shared entries: `prepare` (a step run once, done when its `done` file exists), `setUpFile` (stop handing the game over once the launcher has set it up), `bios` (GBA BIOS found by its SHA-1 and handed over), `gameProcess` and `installedStart` (the program to start or wait for once the game is installed), `wineSettings` (SDL controller settings through Wine only), `windowsRegistry`, `beforeUninstall` (the launcher's own cleanup before uninstall; not through Wine), `toolchain` (shared build tools; the Windows copy through Wine), `needsWindows` (shows "May not work through Wine"), `alsoPlatforms`, `includePrereleases`. Arguments are flags or placeholders only, never `..` or an absolute path; environment values never touch `PATH`, `LD_*`, `XDG_*`, `QT_*`, `SDL_*` or `WINE*`.

## Key decisions

**Game files**
- RecompStation never supplies, hosts or redistributes game files, and never supplies a BIOS. It never overwrites or deletes the player's games; uninstalling a launcher keeps ROMs and saves. One exception, at the user's request: an archive in a system folder whose only file is a game is moved to the trash after the game was unpacked beside it and checked.
- It never extracts game files from discs for a launcher (2026-12-09).

**Launchers**
- Only official releases of curated projects; no forks unless the user approves one (Lake Trio). Portable downloads only: installers are never run. Flatpak-only projects are installed per user with the system's Flatpak (2026-12-03).
- At most two launchers per game (2026-11-26).
- Launchers are programs with their own window; one that runs as a local web service isn't added (2026-12-03).
- Seamless play: the game is handed to its launcher wherever the launcher allows it (an option, a settings file or `recomplauncher.json`); its own picker is the last resort (2026-12-03). The user prefers launchers to open their own window with their settings rather than going straight into the game.
- RecompStation never creates a launcher's settings files; it changes single keys in files the launcher wrote itself. A marker file or a redirected data folder to change where a launcher keeps things was declined (Wheel Wizard, 2026-12-13).
- RecompStation doesn't build games for launchers that compile on first start; build problems are reported to their authors, with requests for Linux builds (2026-12-16).
- A project's `recomplauncher.json` is read by RecompStation's own reader (no RecompLauncher code) and never named to players (2026-12-03).
- Launcher updates replace the installed version only after the new one is unpacked and checked, keep the player's files, and roll back on failure; downloads are checked against the SHA-256 GitHub publishes (2026-11-24).
- Launchers that only install themselves elsewhere wait for a portable download; there is no "I installed it myself" option (2026-12-03).

**Systems and Wine**
- Launchers match the system RecompStation runs on. On Linux the Linux build comes first; Windows builds run through the system's own Wine only when the player turns on the Wine switch, by choice or when there's no Linux build. RecompStation never bundles, installs or manages Wine (2026-11-25).
- Launchers that need Windows tools to build can still be installed through Wine, with a "May not work through Wine" note (2026-12-14).
- Settings a Windows launcher needs only through Wine come from a short fixed list in the catalog (`wineSettings`) (2026-12-04).
- Must work on other computers and distributions: nothing depends on the user's own setup. The Windows virtual machine is for interface tests only.

**Interface and metadata**
- Controller-first, library-first, fullscreen by default; RecompStation keeps its own visual identity (RecompLauncher was only a reference).
- Interface changes are mocked up on the design canvas and approved before they are built.
- Text is written for players in plain language: say what a setting does and what it keeps, without internals (2026-11-25). No settings without real behaviour.
- Artwork comes from LaunchBox and TheGamesDB; no other provider is planned. Metadata is matched only when one result clearly fits. TheGamesDB keys are each player's own; the app never ships one (2026-11-24).

**Process**
- Decisions about library candidates (approve, skip, which launcher) live only in the Candidates spreadsheet and are the user's; this repository records what was added and why (2026-11-28).
- Dependency removal never guesses: only packages the installer added are candidates, and nothing happens if the package manager's simulation would touch anything else (2026-11-25).
- Releases: an AppImage and portable zips for 64-bit Linux and Windows, Qt included, built by GitHub Actions; ARM later.

## Build and development workflow

Dependencies:
- Qt 6.5 or newer, including Qt SVG and Qt Shader Tools (`qt6-shadertools` on Arch Linux, `qt6-shadertools-dev` on Debian); Debian 12 and Ubuntu 24.04 are too old
- A C++20 compiler and CMake; Ninja is recommended
- Optional, for faster builds: ccache and mold (or lld), picked up automatically
- libarchive (`libarchive` on Arch Linux, `libarchive-dev` on Debian)
- SDL2 for controller support (optional at build time)

From the repository root:

```bash
./scripts/setup.sh                  # new computer: dependencies, build, tests
./scripts/install_dependencies.sh   # dependencies only (Arch, or Debian 13+ / Ubuntu 25.04+)
./scripts/uninstall_dependencies.sh # remove what the installer added (--dry-run to preview)
./scripts/build.sh                  # Debug build
./scripts/build.sh --test           # build and run the CTest suites in parallel
./scripts/run.sh                    # start the app
```

`install_dependencies.sh` records the packages it adds in `~/.local/state/recompstation-dev/installed-packages`; `uninstall_dependencies.sh` removes only those, keeps anything still needed, and stops if the package manager's simulated removal would take anything else. Without the record it rebuilds it from apt's or pacman's history, using only installs made by the installer's own command line; with none found it removes nothing.

Choose a configuration with `./scripts/build.sh Release` or `./scripts/build.sh RelWithDebInfo`. The build script reuses the configured generator and build directory; keep the build directory and prefer incremental builds. Every new `.qml` or `.js` file must be listed in `QML_FILES` in `CMakeLists.txt` (the QML tests read from the source tree and will not catch a missing entry).

The CMake `WrapVulkanHeaders` warning is harmless. On Debian and openSUSE, configuring also prints many "The qml plugin '…' is a dependency of 'RecompStationApp', but the link target it defines … does not exist" warnings: those distributions leave out the CMake files for Qt's QML plugins, which only matter for static Qt builds, so these are harmless too.

## Development principles

1. Keep `main` stable; develop on the development branch and short feature branches.
2. Keep the application buildable and runnable after each focused change.
3. Application logic in C++, presentation and navigation in QML; small reusable components over one large file.
4. Automate backend chores (scanning, matching, artwork) rather than exposing them as tasks.
5. Add tests whenever backend behaviour changes; run the full suite before merging.
6. Never delete the user's build directory, application data, games or saves during routine work.

## Definition of done

An item is done when its checklist is satisfied, the application builds, all CTest suites pass, the user has validated it at runtime, and this document, the history and `docs/UI_DESIGN.md` describe what was actually built.
