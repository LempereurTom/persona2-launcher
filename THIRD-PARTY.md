# Third-party notices

P2Launcher is MIT-licensed (`LICENSE`). It builds on the following work; the licence texts are
in this `licenses/` folder.

## Games and translations (not included)

No game data is shipped: the player provides their own copy of the PSP games. Persona is a
trademark of Atlus / SEGA; this project is neither affiliated with nor endorsed by Atlus.

| Work | Authors | Licence | How it is used |
| --- | --- | --- | --- |
| Persona2-PSP-Recomp | Saumayd (with TeamGDB / Yakumo's research) | MIT (`Persona2-PSP-Recomp-LICENSE.txt`) | Recompilation driven by the launcher. When none is installed, the chosen official release (v1.2 by default, or v1.1) is downloaded into the data folder (SHA-256 checked) and a few host files are replaced by the launcher's fixes for that version, embedded in the exe (`upstream/fixes`, same licence) |
| MSYS2 and its packages (GCC, CMake, Ninja, SDL3, FFmpeg, Python, Pillow, xdelta3…) | MSYS2 project and each package's authors | Each package's own licence | Build tools for the recompilation. When none is found, the official MSYS2 base archive (SHA-256 checked) and the packages from MSYS2's repositories are installed into the data folder; nothing is redistributed |
| *Innocent Sin* French patch | Grimoire du Cœur | CC BY-NC-SA 4.0 | Downloaded from their releases, checked by SHA-256, never redistributed |
| *Eternal Punishment* English patch | sayucchin (eiowlta, Sayucchi, DarTisD) | Their own terms | Downloaded from its official repository, checked by SHA-256, never redistributed |
| *Eternal Punishment* French translation (text) | persona2-launcher contributors, translated from the Japanese with an AI (Claude), following Grimoire du Cœur's glossary | CC BY-NC-SA 4.0 (`ep-fr-text-LICENSE.txt`) | Text embedded in the exe; awaits community proofreading |
| *Eternal Punishment* French build tools | persona2-launcher contributors | MIT | Python code embedded in the exe (`ep-fr-README.md`); text images redrawn from the player's copy |

## Fonts (embedded in the exe)

| Font | Licence | File |
| --- | --- | --- |
| Anton | SIL OFL 1.1 | `OFL-Anton.txt` |
| Barlow, Barlow Condensed | SIL OFL 1.1 | `OFL-Barlow.txt` |
| Dela Gothic One | SIL OFL 1.1 | `OFL-DelaGothicOne.txt` |
| Noto Sans | SIL OFL 1.1 | `OFL-NotoSans.txt` |
| P2Symbols (arrows and button shapes) | MIT, made for this project | `LICENSE` |

## Libraries (linked statically into the exe)

| Library | Licence | File |
| --- | --- | --- |
| SDL3, SDL3_ttf | zlib | `SDL3-*`, `SDL3_ttf-*` |
| SDL_GameControllerDB | zlib | (data, see SDL3) |
| FreeType | FreeType Project Licence | `freetype-*` |
| HarfBuzz | MIT ("Old MIT") | `harfbuzz-*` |
| Brotli, bzip2, Graphite2, libpng, zlib, zstd | MIT, bzip2, LGPL-2.1+ or MPL, libpng, zlib, BSD | `brotli-*`, `bzip2-*`, `graphite2-*`, `libpng-*`, `zlib-*`, `zstd-*` |
| libchdr (with its bundled LZMA SDK, miniz, zstd) | BSD-3-Clause | `libchdr-LICENSE.txt` |
| nlohmann/json | MIT | Copyright (c) Niels Lohmann, MIT licence (same terms as `LICENSE`) |
