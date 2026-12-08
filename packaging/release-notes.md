## Downloads (64-bit, x86_64)

| File | What it is |
| --- | --- |
| `RecompStation-VERSION-x86_64.AppImage` | Linux, one file: make it executable and run it. |
| `RecompStation-VERSION-linux-x86_64.zip` | Linux, portable folder: unzip anywhere and run `./RecompStation`. |
| `RecompStation-VERSION-windows-x86_64.zip` | Windows 10 and 11, portable folder: unzip anywhere and run `RecompStation.exe`. |

Each includes Qt, so nothing else needs installing. Each file's SHA-256 is listed in `SHA256SUMS` and shown next to the file on this page.

The Windows version is new and less tested than Linux. It isn't signed yet, so SmartScreen may warn the first time you start it (choose More info, then Run anyway), and it doesn't update itself yet: download the next release from this page.

If the AppImage doesn't start, your system may be missing FUSE 2 (`libfuse2`, or `libfuse2t64` on Ubuntu 24.04); install it, run the AppImage with `--appimage-extract-and-run`, or use the zip.

> [!IMPORTANT]
> RecompStation does not include, host or distribute any game files, ROMs or copyrighted assets. You need your own legally obtained copies of the games.

## Changes

The catalog grows from 119 to 203 projects and adds the Nintendo DS and Nintendo 3DS as library systems. [COMPATIBILITY.md](https://github.com/MetalSJ13/RecompStation/blob/main/COMPATIBILITY.md) lists the 116 games tested so far (61 in 0.1.2) and the ones waiting for a test or a launcher.

### Windows
- The first Windows version, as a portable zip. Launchers install their Windows builds, and computers without OpenGL draw with Direct3D.

### Playing
- Games on several discs are one game in the library, and Play hands every disc to the launcher, placed where it looks for them (Final Fantasy VII, Valkyrie Profile).
- Launchers that need a BIOS get your own Game Boy Advance BIOS file from your library. RecompStation never supplies one.
- Launchers that set themselves up from your disc, through the project's own `recomplauncher.json`, are given the disc on first start (Crash Bandicoot).
- Launchers that build their game on first start get their build tools installed for them; Play waits until the tools are ready.
- Flatpak-only launchers (Unleashed Recompiled, Go Go Ackman) install just for you, with no administrator rights, and uninstall cleanly.
- More launchers get the game straight away: ROMs placed where they look, discs passed with the right option, `{gameFolder}` for launchers that read a folder, and Windows settings written for launchers under Wine.
- Wine settings can be set per launcher, and launchers that only run on Windows say so instead of failing.

### Installing launchers
- A project can cover more than one system, and Game Details shows the others.
- Install again works over a broken launcher folder, keeping your files.
- Projects that publish Linux and Windows in separate releases find the right one (Wario Land 4).
- Installed launchers no longer always offer an update.

### Library
- New games found by the folder watcher or at startup are counted first; RecompStation asks before adding them and fetches their info behind a progress overlay.
- **Installed only** in the system picker shows the games with a launcher installed, and Settings › Storage lists every installed launcher with its size, to uninstall several at once.
- Add games finds every supported file type, including dropped files and DS and 3DS games, and looks inside hidden folders you choose.
- Zipped GameCube and Wii images are unpacked like cartridge ROMs; archives go to the trash so you can restore them.
- Better LaunchBox matching: alternate titles, titles with extra words or a different word order, and Japanese titles (GoldenEye 007, Final Fantasy VII).
- Faster views and fewer reloads: Grid builds only the cards near the screen, Shelves speeds up when a direction is held, card size changes animate in every view, and the folder watcher backs off while a folder keeps changing.

### Looks
- New backgrounds: moving scenes (Waves, Twinkling stars, Floating lights, Color flow) and still retro patterns (CRT glow, dithered sunset, circuit board).
- DS and 3DS covers keep their own shape, and covers keep their real shape as they load.
- Game Details opens the system menu on top, switches games more smoothly, and its questions (uninstall, Linux or Windows build) stay controller-friendly.
