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

A fixes-and-launchers release. The catalog grows from 203 to 227 projects, and [COMPATIBILITY.md](https://github.com/MetalSJ13/RecompStation/blob/main/COMPATIBILITY.md) lists 165 games tested so far (116 in 0.2.0) and the ones waiting for a test or a launcher.

### Playing
- More launchers get your game without you picking it: PlayStation discs for MediEvil, Resident Evil 3 (Project RE: Visited), Syphon Filter, Roll Away, Vandal Hearts and The Simpsons Wrestling; Xbox discs for Halo and Ninja Gaiden Black; Wii and GameCube discs for Super Smash Bros. Brawl, Sonic and the Black Knight, Sonic Colors and Red Two; Metroid: Samus Returns on 3DS. A disc's track files now come along with its `.cue`.
- Launchers that keep the game in a settings file they create themselves are left to ask for it the first time; from then on, RecompStation selects your copy for them.
- Suikoden II's setup is given your own PlayStation BIOS (SCPH-1001) from your PS1 folder, like the Game Boy Advance BIOS. RecompStation never supplies one.
- MOTHER 3: its launcher is handed your ROM only when it's the version it takes; another version, such as the Japanese original, is left for the launcher's own picker, which can patch it.
- Teenage Mutant Ninja Turtles IV: Turtles in Time now has a Windows launcher too.
- A launcher download can be cancelled from Game Details while it downloads.
- Mario Kart Wii through Wheel Wizard. Uninstalling it also removes the game it built, keeping your saves.
- RecompStation follows every program a launcher starts, so it knows when the game itself is running and closed, and stops reacting to the controller while a game's window is in front.
- Windows launchers that build their game on first start can now be installed through Wine, with a "May not work through Wine" note instead of a block, and get the Windows copy of the build tools.
- A launcher built for newer processors than yours says so in plain words, and download failures while offline are explained plainly.

### Library
- Add games takes zipped PlayStation discs.
- A BIOS file kept in a disc system's folder is no longer listed as a game.
- Game Details says which file of a disc is missing, such as a `.bin` its `.cue` names.
- Better game info for regional titles, matched through their recompilation's names, and for duplicate LaunchBox entries.

### Looks
- The system picker is one grid of systems with a Sort row; Installed only is one of the sort choices.
- Shelves: the banner's colors come from the focused cover, the cover sits beside its text, and installed games say "Installed" under their cover.
- Grid and List say "Installed" or "Launcher available" under each game; Grid titles stay level on focus.
- Game Details: the buttons beside Play match it, the text sits on a darker wash, and the version is shown once.
- The Install button's progress fills smoothly inside its rounded shape.
- First-time setup: Back on every step, finished steps can be clicked to return to them, and the step line fills as you move on.
- The default background is Gradient, as in first-time setup.

### Controller and keyboard
- The controller reaches the Library and Settings buttons at the top, from Settings too.
- The button hints switch to mouse only when the mouse actually moves.
- Enter selects in Game Details and in the system menu, including the quit question; left and right change the build switch.
- In List view, left and right work in the top bar and the system picker.
- In Settings, left and right stay in the row; left reaches the section list only from the first control.

### Reporting problems
- GitHub issue forms for bug reports, launcher requests, feature requests and Wine questions.
