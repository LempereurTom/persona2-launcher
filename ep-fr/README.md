# ep-fr: Persona 2 Eternal Punishment, English and French builds

This folder holds the code and the French text that turn the player's Japanese image
(ULJM-06081 / NPJH-50581) into a playable English or French ISO. It is embedded in
P2Launcher.exe, extracted to `{data}/tools/ep-fr` and run by `--prepare` (catalogue patches
`ep-en` and `ep-fr`, tool `ep-build`) with MSYS2's Python 3 (`python -I -B`): standard library, plus Pillow
(`pacman -S mingw-w64-ucrt-x86_64-python-pillow`) and the Windows fonts (Tahoma, Segoe UI, Georgia) for the French
text images.

**No Atlus asset lives here**: no EBOOT, syscg, ENG.BIN, CPK, image or original script. Everything
from the game is read from the player's own image at build time. The English patch
(eiowlta, Sayucchi, DarTisD) is downloaded by the launcher from its official repository,
checked against its SHA-256, and never redistributed.

## Pipeline (`build_ep.py`)

```
python -I -B build_ep.py --iso JP.iso --en-zip p2ep_en_v1.0.zip --work DIR --out OUT.iso [--fr text]
python -I -B build_ep.py --iso JP.iso --en-zip p2ep_en_v1.0.zip --work DIR --fr text --check
```

1. Read the image, refuse any disc other than EP (`wrong-input`, exit 10).
2. Decrypt `EBOOT.BIN` (`p2tools/prxdecrypt.py`, keys read from the C sources in the English
   zip's `patcher_src.zip`).
3. Apply the English patch: the VCDIFF files in its `dist/` (EBOOT, CPK files, event scripts,
   PARAM.SFO) plus its `ENG.BIN`. This gives the same files as the official patcher (checked file by file).
4. French only:
   - compose the missing accented glyphs into the player's font (`fr_glyphs.py`, syscg images 5/6/43);
   - point the EBOOT text codes at them (`frtext.patch_glyph_table`) and set their widths in ENG.BIN;
   - redraw the 38 images with English or Japanese words (12 CPK files: title menu, quest editor and its terms of use included) in French, from the player's own images
     (`fr_images.py`, one spec per image in `images/`: rectangles, font, French word);
   - write the French menu strings into ENG.BIN (`engfr.py`, `menus/`: 2 919 strings; a string longer than
     its English slot moves to a new EBOOT segment);
   - rewrite in place the 16 Japanese system messages of the EBOOT shown in the PSP message dialog
     (saving, Memory Stick, install, sleep mode, quest data) (`eboot_fr.py`, `eboot/`);
   - re-encode every message of `text/` into its event script (`rebuild_event.py`).
5. Rebuild the event archive and its table in the EBOOT, then the CPK, then the ISO
   (`isobuild.py`; `UPDATE/`, `BOOT.BIN` and the I020 movie are dropped as the English patch does).

Progress goes to stdout as `progress <0..1> <text>`; the launcher shows it in its "patch" step.
`--check` only validates the text and writes nothing.

## French text format (`text/<SCRIPT>.txt`)

One UTF-8 file per event script: `E0000.txt` replaces messages of `E0000.bin`. Only the
messages listed are changed; all the others keep the English text.

```
# E0000 - free comments before the first @ line
@0
{name:11}Vieille femme{name:1}
{ind}Ma foi, en voilà un dos bien solitaire...
{1107}{clr}{wait}{end}

## a line starting with ## is a comment anywhere
@1
...
```

- A `#! struct jp` line before the first message marks a script written on the Japanese control tags
  (M006C, whose English file holds another script's messages): its tags are checked against the JP script.
- `@<n>` starts message `n` (0-based index in the script, as in the English dump). Each index appears only once.
- Each following line becomes one line in the game: lines are joined with `{br}`, and trailing blank lines are dropped.
- Tags (same as the English text):

  | Tag | Meaning |
  | --- | --- |
  | `{name:N}` | speaker box: `{name:11}` opens it, `{name:1}` closes it |
  | `{ind}` | indent |
  | `{br}` | line break |
  | `{wait}` | wait for a button press |
  | `{clr}` | clear the box |
  | `{end}` | end of message |
  | `{tatsuya}` | the hero's name |
  | `{XXXX}` | any other 4-digit hex control code, copied as is (`{1107}` …) |

- Characters:
  - ASCII plus the French accents à â ç é è ê ë î ï ô ù û ü and their capitals;
  - `œ` is written `oe`;
  - `’ « »` become `' "`, and `…` becomes `...`;
  - `-` is the short hyphen; `—` and `–` give the game's long dash.
- Checks (`--check`, also run on every build):
  - each message keeps the control-tag skeleton of the English line (JP line for `#! struct jp`);
  - the menu strings fit their boxes (`engfr.check`);
  - no line is wider than 450 font units (the English text stays under 412 for 99 % of lines);
  - unsupported characters and unknown tags are errors.

To test new text without rebuilding the launcher, put an `ep-fr/text/` folder next to
P2Launcher.exe: it is used instead of the embedded one. Then run
`P2Launcher.exe --prepare --ep=<image> --patch-ep=fr --stage-only`: this builds the game
folder only, with nothing compiled, run or registered.

## Syncing from the translation work

The translators write tag-free files (speaker, then lines; the tags come from the English
script). Their exporter turns them into the format above. `sync_text.py` runs it, checks the
result and mirrors it into `text/`:

```
python -I -B ep-fr/sync_text.py --exporter <translation tools>/export_launcher_text.py --iso JP.iso --en-zip p2ep_en_v1.0.zip --work <temp dir> [--dry-run]
```

With the translators' tools folder (`--tools`, implied by `--exporter`), the `#! struct jp` scripts their
exporter skips are exported too, and `menus/` and `images/` are mirrored from their `ep_fr_eng/` and `ep_fr_img/`.
With `--iso/--en-zip/--work`, `text/` is only updated when `build_ep.py --check` reports no problem.
Files are only read on the translators' side; removed scripts are removed from `text/` too.

Byte for byte, the result also depends on the Python used: the event archive is gzip-compressed
with its zlib, and the images are antialiased by its Pillow/FreeType. With the same versions as the
translation work (Python 3.14, Pillow 12.3), the ISO is identical to theirs; with MSYS2's, the game
data is the same and only the compression and the edge pixels of the French words differ.

## Licence

Code (`*.py`, `p2tools/`): MIT (see `LICENSE` at the repository root). French text (`text/*.txt`):
**CC BY-NC-SA 4.0** (`text/LICENSE`), because it follows the glossary of Grimoire du Cœur's
*Innocent Sin* translation, under the same licence. The text was translated from the Japanese script
with an AI (Claude) and awaits human proofreading by the community. The English patch keeps its
authors' terms, and the game data stays the property of Atlus.
