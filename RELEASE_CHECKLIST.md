# Release checklist

The repository is private and nothing is published until every box is ticked **and** the owner
decides to publish. `tools/make_release.sh` only builds a local zip: it tags, pushes and uploads nothing.

## 1. Code and data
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
- [ ] Missing dependencies give a clear message: no MSYS2 Python (`e_nopython`), no Pillow (`e_nopillow`).

## 3. Package
- [ ] `bash tools/make_release.sh` in an MSYS2 UCRT64 shell (build in `build-release/`) → `dist/P2Launcher-vX.Y.Z-win64.zip` + `.sha256`.
- [ ] The zip holds `P2Launcher.exe`, `recomplauncher.json` (at the root), `README.md`, `CHANGELOG.md`, `LICENSE`, `licenses/` (THIRD-PARTY.md, OFL texts, SDL3/FreeType/HarfBuzz/…/libchdr licences, ep-fr README).
- [ ] Unzipped into an empty folder, the exe starts and `--version` prints the release version.

## 4. Credits and rights
- [ ] Credits screen and README up to date: Saumayd (MIT), Grimoire du Cœur (CC BY-NC-SA 4.0), sayucchin, TeamGDB / Yakumo, fonts (OFL), libchdr (BSD).
- [ ] Translation teams told before the launcher downloads their patch publicly (Grimoire du Cœur: non-commercial terms respected, no redistribution).
- [ ] Statement in the README: no game included, Persona is a trademark of Atlus / SEGA.

## 5. Publication (owner's decision only)
- [ ] Remove the "en développement / ne pas distribuer" banner from the README.
- [ ] Decide on the repository's visibility (it stays private until then).
- [ ] Tag `vX.Y.Z`, create the GitHub release, attach the zip and its `.sha256`.
- [ ] Check that the launcher's update check sees the new release.
