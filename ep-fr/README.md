# ep-fr: Persona 2 Eternal Punishment, English and French builds

This folder holds the code and the French text that turn the player's Japanese image
(ULJM-06081 / NPJH-50581) into a playable English or French ISO. It is embedded in
P2Launcher.exe, extracted to `{data}/tools/ep-fr` and run by `--prepare` (catalogue patches
`ep-en` and `ep-fr`, tool `ep-build`) with MSYS2's Python 3 (`python -I -B`, standard library only).

**No Atlus asset lives here**: no EBOOT, syscg, ENG.BIN, CPK or original script. Everything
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
  - each message keeps the control-tag skeleton of the English line;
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
python -I -B ep-fr/sync_text.py --exporter <translation tools>/export_launcher_text.py     --iso JP.iso --en-zip p2ep_en_v1.0.zip --work <temp dir> [--dry-run]
```

With `--iso/--en-zip/--work`, `text/` is only updated when `build_ep.py --check` reports no problem.
Files are only read on the translators' side; removed scripts are removed from `text/` too.

## Licence

Code and French text: MIT (see `LICENSE` at the repository root). The English patch keeps its authors'
terms, and the game data stays the property of Atlus.
