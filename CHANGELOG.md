# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/). Versions: [SemVer](https://semver.org/).

## [1.1.1] - 2026-12-07

### Added
- **Choice of the recompilation version** in *Advanced › Recompilation version*: Saumayd's
  **v1.2** (prerelease, now the default: bug fixes, built-in cheats, and our fixes merged upstream)
  or **v1.1** (stable). Both are pinned by tag and SHA-256 in `upstream/upstream.json`. Switching
  warns, shows the compile time, downloads the release if needed and recompiles; saves are kept.
  `--prepare` (RecompLauncher) uses the default.
- If the pinned v1.2 prerelease zip is replaced upstream (hash mismatch), the first setup falls back
  to v1.1 instead of failing.

### Changed
- Launcher fixes are now per recomp version (`upstream/fixes/v1.1`, `upstream/fixes/v1.2`). For v1.2
  only the F1-menu d-pad auto-repeat remains; the others are in v1.2.
- Existing installs keep the version their games were compiled with (no rebuild on update).

## [1.1.0] - 2026-12-05

### Eternal Punishment, French
- Title menu in French (NEW GAME, LOAD GAME, QUEST MENU, GALLERY, CONFIG, difficulty, extra
  dungeon…) and the *Innocent Sin* save import notice, redrawn from the player's own image.
- 14 more ENG.BIN strings that sat after pointer tables (save import, music player, Mutation help…).
- The 16 system messages of the PSP dialog (saving, loading, Memory Stick, install, sleep mode,
  quest data), Japanese in the English patch too, now in French.
- Theater Quest editor (labels left in Japanese by the English patch) and its six pages of terms
  of use, redrawn in French.

## [1.0.1] - 2026-12-05

### Added
- **Automatic first setup** (RecompLauncher and standalone): when no recompilation or MSYS2 is
  found, `--prepare` and the wizard download the official Persona2-PSP-Recomp v1.1 release
  (pinned in `upstream/upstream.json`, SHA-256 checked), apply the launcher's fixes
  (`upstream/fixes`, each original file checked first), then install MSYS2 from its official base
  archive with the build packages, all inside the data folder (about 3 GB). Progress is shown, an
  interrupted setup resumes (downloads continue, steps run again), and an existing recompilation or
  MSYS2 is never modified.
- Exit code 14 with a clear message when this setup fails (network, disk space, unexpected file).

### Fixed
- Build tools (`cmake`) are now taken from the MSYS2 the launcher found, even when MSYS2 is not in
  the Windows `PATH`: the preparation used to fail with "cannot start cmake" on such PCs.

## [1.0.0] - 2026-12-05

> Still in development: the project evolves with community feedback.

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
  - *Innocent Sin*, French: Grimoire du Cœur, v0.3.3-beta (fixes the crash when leaving Ramen Shiraishi).
  - *Eternal Punishment*, English: sayucchin's patch, rebuilt from the Japanese image by our pipeline.
  - *Eternal Punishment*, French (beta): dialogue (360 scripts), menus (2 905 ENG.BIN strings),
    accented glyphs in both fonts, and the 26 text images, redrawn from the player's own image.
    Needs Python 3 and Pillow from MSYS2. Translated with an AI (Claude) from the Japanese, following
    Grimoire du Cœur's glossary; awaits community proofreading. Text under CC BY-NC-SA 4.0, code under MIT.
- File verification (`.p2manifest`), with a fix: recompile or prepare again.
- New patch versions are detected: a game prepared from an older patch (or older French layer)
  shows "Update the translation", which prepares it again and keeps the saves.
- Optimisation level of the recompiled code per game (Advanced: -Og, -O1, -O2; default -O2, smoother
  menus); changing it recompiles, on every CPU thread but two, and the compile time shown is the
  last measured one.
- Update check for the launcher and the recompilation (GitHub releases, once a day, never with
  `RECOMPLAUNCHER=1`).

### RecompLauncher
- `recomplauncher.json` manifest validated against the official schema: one option per translation,
  per-game settings in `p2_config.ini`, documented exit codes.
- Command line: `--prepare` (no window, `--force`, `--stage-only`), `--play=is|ep`, `--verify=is|ep`,
  `--check [--updates]` (also shows the optimisation level and outdated patches); with
  `RECOMPLAUNCHER=1`, writes only to `RECOMPLAUNCHER_DATA` and never checks for updates.

### Documentation and community
- README rewritten in French and English: screenshots, requirements, step-by-step install,
  controls, patches per game and language, optional HD textures, FAQ, credits and legal notice.
- Issue templates (bug, translation mistake, suggestion), `CONTRIBUTING.md` (UI translation,
  *Eternal Punishment* French proofreading), GitHub Discussions.
- `--shots=<dir>` (development): renders the launcher screens used in the README.
