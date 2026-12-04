# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/). Versions: [SemVer](https://semver.org/).

## [1.0.0] - unreleased

First public version of the launcher for Saumayd's PSP recompilations of Persona 2
(*Innocent Sin* and *Eternal Punishment*).

### Launcher
- One app for both games: home screen with each game's theme and an animated switch between them.
- Independent settings per game: version and patch, graphics, audio, controls, saves (per variant).
- Fully usable with a controller (SDL3 + SDL_GameControllerDB), keyboard or mouse.
- Interface in 6 languages: French, English, Italian, Spanish, German, Brazilian Portuguese.
- Official artwork (`PIC1.PNG`, `ICON0.PNG`) read from the player's own image, never shipped.
- Single static `P2Launcher.exe`, only Windows system DLLs.

### Preparing a game
- First-run wizard: give an image, the launcher detects the game and its edition, picks the
  patch and compiles the game with a progress screen.
- Images: ISO, CSO and CHD (libchdr).
- Translation catalogue (`patches/catalogue.json`): each patch is downloaded from its official
  release, checked by SHA-256 and applied to a **copy** of the image.
  - *Innocent Sin*, French: Grimoire du Cœur.
  - *Eternal Punishment*, English: sayucchin's patch, rebuilt from the Japanese image by our pipeline.
  - *Eternal Punishment*, French (beta): dialogue (360 scripts), menus (2 905 ENG.BIN strings),
    accented glyphs in both fonts, and the 26 text images, redrawn from the player's own image.
    Needs Python 3 and Pillow from MSYS2.
- File verification (`.p2manifest`), with a fix: recompile or prepare again.
- Update check for the launcher and the recompilation (GitHub releases, once a day, never with
  `RECOMPLAUNCHER=1`).

### RecompLauncher
- `recomplauncher.json` manifest validated against the official schema: one option per translation,
  per-game settings in `p2_config.ini`, documented exit codes.
- Command line: `--prepare` (no window), `--play=is|ep`, `--verify=is|ep`, `--check`,
  `--stage-only`; writes only to `RECOMPLAUNCHER_DATA`.
