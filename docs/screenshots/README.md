# Screenshots

Images shown in the main README, captured in the app at 3440×1440 and scaled
to 1920 px wide. Metadata (screen name, position, DPI) is removed before
committing; the files hold image data only.

| File | What it shows |
| --- | --- |
| `game-details.png` | Game Details of a game with two launchers to choose from, not installed yet (Super Mario 64) |
| `library-shelves.png` | Library, Shelves view, All systems, spotlight on the selected Game Boy Advance game (Mario & Luigi: Superstar Saga) |
| `library-grid.png` | Library, Grid view, Super Nintendo games with "Launcher available" under them |
| `library-list.png` | Library, List view with the preview pane and screenshots (Super Nintendo, Donkey Kong Country) |
| `library-carousel.png` | Library, Carousel view, Nintendo 64 (Diddy Kong Racing), teal theme |

To add or replace one, strip metadata first, for example:
`convert input.png -strip -resize 1920x output.png` (ImageMagick).

Covers and screenshots of games belong to their publishers and are shown only
to illustrate the app.
