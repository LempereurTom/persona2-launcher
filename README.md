# Persona 2 Launcher

**Français** · [English](#english)

> **Statut : en développement.** Rien n'est encore publié ; ne pas distribuer.

Un launcher PC pour les deux recompilations PSP de Persona 2 réalisées par Saumayd,
*Innocent Sin* et *Eternal Punishment*, dans une seule application.

- Un écran d'accueil avec les deux jeux, chacun avec son thème. On passe de l'un à l'autre avec une transition animée.
- Une configuration **indépendante par jeu** : version et patch, graphismes, audio, contrôles, sauvegardes.
- Un assistant de premier lancement. Vous donnez votre image (ISO, CSO ou CHD) ; il détecte le jeu et l'édition, choisit le patch et compile le jeu en affichant la progression.
- Un catalogue de patchs de traduction (`patches/catalogue.json`). Chaque patch est téléchargé depuis sa release officielle, vérifié par empreinte SHA-256, puis appliqué à une **copie** de votre image. Quand un patch change de version, le launcher le signale et prépare à nouveau le jeu.
  - *Innocent Sin* en français : Grimoire du Cœur.
  - *Eternal Punishment* en anglais (patch de sayucchin) et en français (bêta, `ep-fr/`), reconstruits depuis l'image japonaise. Il faut Python 3 et Pillow de MSYS2 : `pacman -S mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-pillow`.
- Vérification des fichiers du jeu, recherche de mises à jour, niveau d'optimisation du code recompilé (-Og à -O2) par jeu.
- Entièrement utilisable **à la manette** (SDL3 + SDL_GameControllerDB), au clavier et à la souris.
- Interface traduite en 6 langues (FR, EN, IT, ES, DE, PT-BR) : `launcher/i18n/*.json`.
- Compatible RecompLauncher :
  - un seul exe ;
  - `--prepare` sans fenêtre ;
  - `--play=is|ep` ;
  - aucune mise à jour automatique si `RECOMPLAUNCHER=1` ;
  - écriture uniquement dans `RECOMPLAUNCHER_DATA`.
  - manifeste `recomplauncher.json` (à la racine du zip de release), validé contre le schéma officiel : une case par traduction, réglages par jeu dans `p2_config.ini` (`[is]` / `[ep]`).

- Les visuels officiels (illustration `PIC1.PNG`, icône `ICON0.PNG`) sont lus **dans votre propre image** au premier lancement, puis mis en cache dans le dossier de données. À défaut, le launcher affiche un titre typographique.

**Aucun jeu n'est fourni.** Le dépôt ne contient ni ISO, ni EBOOT, ni asset Atlus (logo, jaquette, police du jeu). Il vous faut votre propre copie des jeux PSP.

### Compiler

Il faut MSYS2 dans l'environnement UCRT64 :

```sh
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,sdl3,sdl3-ttf,nlohmann-json,zlib}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Le résultat est `build/bin/P2Launcher.exe`, un exe autonome lié en statique (environ 12 Mo). Les polices, les traductions, les thèmes et le catalogue y sont embarqués. Un fichier placé à côté de l'exe (`i18n/<langue>.json`, `patches/catalogue.json`) remplace la version embarquée.

### Ligne de commande

| Option | Effet |
|---|---|
| *(aucune)* | ouvre l'interface |
| `--prepare --is=<image> [--patch-is=fr] --ep=<image> [--patch-ep=fr]` | prépare et compile, sans fenêtre (progression sur stdout) ; chaque jeu est facultatif |
| `--play=is\|ep` | lance le jeu préparé, sans fenêtre |
| `--prepare ... --patch-ep=en` | *Eternal Punishment* en anglais |
| `--prepare ... --force` | recompile même si le code n'a pas changé |
| `--prepare ... --stage-only` | prépare seulement le dossier du jeu, sans compiler (tests) |
| `--verify=is\|ep` | vérifie les fichiers du jeu préparé |
| `--check [--updates]` | affiche l'état : dossiers, recomp, variantes, niveau d'optimisation, patch périmé (et les mises à jour) |
| `--data=<dossier>` | dossier de données (sinon `RECOMPLAUNCHER_DATA`, puis `portable.txt`, puis `%APPDATA%`) |

### Crédits

- Recompilation PSP de Persona 2 : **Saumayd** (licence MIT).
- Patch FR d'Innocent Sin : **Grimoire du Cœur** (CC BY-NC-SA 4.0). Il est téléchargé depuis leurs releases, jamais redistribué ici.
- Patch anglais d'Eternal Punishment : **sayucchin** (eiowlta, Sayucchi, DarTisD). Il est téléchargé depuis son dépôt, jamais redistribué ici.
- Traduction française d'Eternal Punishment (bêta) : contributeurs du projet (MIT, `ep-fr/`).
- Travaux de traduction et de rétro-ingénierie de la communauté : **TeamGDB / Yakumo**.
- Polices sous licence SIL OFL 1.1 : Anton, Barlow, Barlow Condensed, Dela Gothic One, Noto Sans (`launcher/assets/fonts/OFL-*.txt`).
- SDL3, SDL3_ttf, SDL_GameControllerDB (zlib), nlohmann/json (MIT), libchdr (BSD-3-Clause, images CHD).

Persona est une marque d'Atlus / SEGA. Ce projet n'est ni affilié à Atlus ni approuvé par Atlus.

Licence du launcher : [MIT](LICENSE).

---

## English

> **Status: in development.** Nothing is released yet; do not distribute.

A PC launcher for Saumayd's two Persona 2 PSP recompilations, *Innocent Sin* and *Eternal Punishment*, in a single application.

- A home screen with both games, each with its own theme, and an animated transition between them.
- **Separate settings per game**: version and patch, graphics, audio, controls, saves.
- A first-run wizard. You provide your image (ISO, CSO or CHD); it detects the game and edition, picks the patch and builds the game with a progress screen.
- A catalogue of translation patches (`patches/catalogue.json`). Each patch is downloaded from its official release, checked by SHA-256 and applied to a **copy** of your image. When a patch gets a new version, the launcher says so and prepares the game again.
  - *Innocent Sin* in French: Grimoire du Cœur.
  - *Eternal Punishment* in English (sayucchin's patch) and French (beta, `ep-fr/`), rebuilt from the Japanese image. Needs MSYS2's Python 3 and Pillow: `pacman -S mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-pillow`.
- Game file verification, update check, optimisation level of the recompiled code (-Og to -O2) per game.
- Fully usable with a **controller** (SDL3 + SDL_GameControllerDB), keyboard and mouse.
- UI in 6 languages (FR, EN, IT, ES, DE, PT-BR): `launcher/i18n/*.json`.
- RecompLauncher-compatible:
  - a single exe;
  - windowless `--prepare`;
  - `--play=is|ep`;
  - no auto-update when `RECOMPLAUNCHER=1`;
  - writes only to `RECOMPLAUNCHER_DATA`.
  - `recomplauncher.json` manifest (at the root of the release zip), validated against the official schema: one tick per translation, per-game settings in `p2_config.ini` (`[is]` / `[ep]`).

- Official artwork (`PIC1.PNG` illustration, `ICON0.PNG` icon) is read **from your own image** on first run and cached in the data folder. Without it, the launcher shows a typographic title.

**No game is included.** The repository holds no ISO, EBOOT or Atlus asset (logo, cover art, game font). You need your own copy of the PSP games.

### Building

You need MSYS2 with the UCRT64 environment:

```sh
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,sdl3,sdl3-ttf,nlohmann-json,zlib}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

This produces `build/bin/P2Launcher.exe`, a standalone static exe (about 12 MB). Fonts, translations, themes and the catalogue are embedded in it. A file next to the exe (`i18n/<lang>.json`, `patches/catalogue.json`) overrides the embedded copy.

### Command line

| Option | Effect |
|---|---|
| *(none)* | opens the UI |
| `--prepare --is=<image> [--patch-is=fr] --ep=<image> [--patch-ep=fr]` | prepares and builds, no window (progress on stdout); each game is optional |
| `--play=is\|ep` | starts the prepared game, no window |
| `--prepare ... --patch-ep=en` | *Eternal Punishment* in English |
| `--prepare ... --force` | recompiles even if the code did not change |
| `--prepare ... --stage-only` | prepares the game folder only, no compilation (tests) |
| `--verify=is\|ep` | checks the files of the prepared game |
| `--check [--updates]` | prints the state: folders, recomp, variants, optimisation level, outdated patch (and updates) |
| `--data=<folder>` | data folder (otherwise `RECOMPLAUNCHER_DATA`, then `portable.txt`, then `%APPDATA%`) |

### Credits

- Persona 2 PSP recompilation: **Saumayd** (MIT).
- Innocent Sin French patch: **Grimoire du Cœur** (CC BY-NC-SA 4.0). It is downloaded from their releases and never redistributed here.
- Eternal Punishment English patch: **sayucchin** (eiowlta, Sayucchi, DarTisD). It is downloaded from its repository and never redistributed here.
- Eternal Punishment French translation (beta): project contributors (MIT, `ep-fr/`).
- Community translation and reverse-engineering work: **TeamGDB / Yakumo**.
- Fonts under the SIL OFL 1.1: Anton, Barlow, Barlow Condensed, Dela Gothic One, Noto Sans.
- SDL3, SDL3_ttf, SDL_GameControllerDB (zlib), nlohmann/json (MIT), libchdr (BSD-3-Clause, CHD images).

Persona is a trademark of Atlus / SEGA. This project is not affiliated with or endorsed by Atlus.

Launcher licence: [MIT](LICENSE).
