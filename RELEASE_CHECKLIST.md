# Release checklist

The repository is private and nothing is published until every box is ticked **and** the owner
decides to publish. `tools/make_release.sh` only builds a local zip: it tags, pushes and uploads nothing.

## 1. Code and data
- [ ] Every catalogue patch is at its latest release (GitHub API `releases`), and `upstream/upstream.json` at the recomp version to ship.
- [ ] Default optimisation level (`l_optlevel` in `settings.cpp`) and the default compile times (`kCompileEstimate` in `prepare.cpp`) set from measurements.
- [ ] `main` is green on CI (build + single-exe check).
- [ ] Version set in `CMakeLists.txt` (`project(... VERSION x.y.z)`) and matching section in `CHANGELOG.md` (date filled in).
- [ ] `recomplauncher.json` validates against the official RecompLauncher schema (0 errors).
- [ ] `patches/catalogue.json`: every URL reachable, every SHA-256 matches the downloaded file.
- [ ] No Atlus asset or derived file in the tree: `git ls-files | grep -iE "\.(iso|cso|chd|bin|elf|gim|pmf|at3|png)$"` lists nothing unexpected.
- [ ] No personal path, e-mail or token in the tree (`git grep -nE` for the user name, ROM folders, e-mail addresses and `ghp_` tokens).

## 2. Tests (on a machine with no game running)
- [ ] `P2Launcher.exe --prepare` from untouched images: IS FR, EP EN, EP FR; each ends with the recomp's smoke test OK.
- [ ] `--verify=is` and `--verify=ep` report no problem on the prepared folders.
- [ ] Each variant starts from the launcher (controller and keyboard), a save is written and read back.
- [ ] First run with an empty data folder, and with `RECOMPLAUNCHER=1` + `RECOMPLAUNCHER_DATA` (no update check, writes only there).
- [ ] Missing dependencies give a clear message: no MSYS2 Python (`e_nopython`), no Pillow (`e_nopillow`), no Windows fonts (`e_nofonts`).
- [ ] A variant prepared from an older patch shows "Update the translation" (`--check` prints `outdated patch`).
- [ ] The optimisation level chosen in Advanced is the one built (`--check` prints `opt=O…`).

## 3. Package
- [ ] `bash tools/make_release.sh` in an MSYS2 UCRT64 shell (build in `build-release/`) → `dist/P2Launcher-vX.Y.Z-Windows-x64.zip` + `.sha256`.
- [ ] The zip holds `P2Launcher.exe`, `recomplauncher.json` (at the root), `README.md`, `CHANGELOG.md`, `LICENSE`, `licenses/` (THIRD-PARTY.md, OFL texts, SDL3/FreeType/HarfBuzz/…/libchdr licences, ep-fr README).
- [ ] Unzipped into an empty folder, the exe starts and `--version` prints the release version.

## 4. Credits and rights
- [ ] Credits screen and README up to date: Saumayd (MIT), Grimoire du Cœur (CC BY-NC-SA 4.0), sayucchin, TeamGDB / Yakumo, fonts (OFL), libchdr (BSD).
- [ ] Translation teams told before the launcher downloads their patch publicly (Grimoire du Cœur: non-commercial terms respected, no redistribution).
- [ ] Statement in the README: no game included, Persona is a trademark of Atlus / SEGA.

## 5. Publication (owner's decision only)
- [x] README banner changed to "Toujours en développement : le projet évolue selon les retours de la communauté" (kept on purpose).
- [ ] Decide on the repository's visibility (it stays private until then).
- [ ] Tag `vX.Y.Z`, create the GitHub release, attach the zip and its `.sha256`.
- [ ] Check that the launcher's update check sees the new release.

---

## State on 2026-12-04 (v1.0.0, not published)

Checked:
- CI green; `recomplauncher.json` valid against the schema (0 errors).
- Catalogue: both download URLs answer, sizes match; `is-fr` moved to Grimoire **v0.3.3-beta**
  (download + SHA-256 checked by a stage-only prepare); `ep-en` SHA-256 matches.
- No Atlus asset, personal path, e-mail or token in `git ls-files` / `git grep`.
- `--prepare` from untouched images: IS FR, EP FR, EP EN, exit 0 with the smoke test (recomp already
  built for this code, so no recompilation in that run); `--verify=is|ep` OK.
- EP FR: identical byte for byte to the translation work's build with the same Python (3.14, Pillow 12.3).
- `RECOMPLAUNCHER=1` + `RECOMPLAUNCHER_DATA`: writes only there, nothing in `%APPDATA%`.
- Outdated-patch detection (`--check`); a re-prepare into a new folder copies the saves of the
  variant with the same patch (old folder kept).
- Zip built by `tools/make_release.sh`, unzipped into an empty folder: `--version` prints 1.0.0.

Still open:
- Default optimisation level set to -O2 for both games (chantier G, 2026-12-05: IS menus +11 %,
  EP +2-3 %; -O2 build 12 min IS / 15 min EP on 14 jobs), jobs = hardware threads - 2. The IS menu
  lag itself came from the HD texture pack copying its image on every draw: fixed in the recomp
  v1.1 sources used by the launcher ([local P2 FR]). -O1 not measured. Builds made before the level
  was recorded read it from their CMakeCache (the current IS/EP builds are already -O2: no rebuild).
- Never export `P2_DUMP_TEXTURES` (even `=0` turns the texture dump on).
- Recomp **v1.2** (pre-release, 2026-12-03) exists; `upstream.json` still pins v1.1.
- The installed IS FR of the test machine was built from Grimoire v0.3.2 (crash after Ramen
  Shiraishi): prepare it again (Advanced › Update the translation) once the game is closed.
- Not tested by hand: messages for a missing Python / Pillow / fonts, controller play of each
  variant with a save written and read back.
- Owner's steps: tell the translation teams, choose the visibility, publish the draft release v1.0.0
  (tag, zip and SHA-256 already attached).
