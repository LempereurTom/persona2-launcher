# Persona 2 Launcher

**Français** · [English](#english)

> [!NOTE]
> **Toujours en développement : le projet évolue selon les retours de la communauté.**
> Un bug, une faute de traduction, une idée ? [Ouvrez une issue](../../issues/new/choose) ou passez par les [Discussions](../../discussions).
> Version 1.1 : menus d'*Eternal Punishment* en français. Prochaine étape : les corrections de la relecture, voir la [feuille de route](ROADMAP.md).

Un launcher PC pour les deux recompilations PSP de *Persona 2* réalisées par **Saumayd**,
*Innocent Sin* et *Eternal Punishment*, réunies dans une seule application jouable à la manette.
Vous donnez votre propre image du jeu ; le launcher applique la traduction choisie sur une copie,
compile le jeu pour Windows et le lance.

![Accueil d'Innocent Sin](docs/screenshots/launcher-accueil-is.png)

## Sommaire

- [Captures](#captures)
- [Fonctionnalités](#fonctionnalités)
- [Prérequis](#prérequis)
- [Installation pas à pas](#installation-pas-à-pas)
- [Utilisation : manette et clavier](#utilisation--manette-et-clavier)
- [Patchs disponibles](#patchs-disponibles)
- [Textures HD (facultatif)](#textures-hd-facultatif)
- [FAQ et dépannage](#faq-et-dépannage)
- [Signaler un bug ou une faute de traduction](#signaler-un-bug-ou-une-faute-de-traduction)
- [Compiler le launcher](#compiler-le-launcher)
- [Ligne de commande](#ligne-de-commande)
- [Crédits](#crédits)
- [Mentions légales](#mentions-légales)

## Captures

| | |
|---|---|
| ![Accueil d'Eternal Punishment](docs/screenshots/launcher-accueil-ep.png) | ![Transition entre les deux jeux](docs/screenshots/launcher-transition.png) |
| Accueil d'*Eternal Punishment* | Passage d'un jeu à l'autre |
| ![Réglages du jeu](docs/screenshots/launcher-hub.png) | ![Version et patch](docs/screenshots/launcher-traductions.png) |
| Réglages du jeu | Version et patch |
| ![Graphismes](docs/screenshots/launcher-graphismes.png) | ![Avancé](docs/screenshots/launcher-avance.png) |
| Graphismes | Avancé : mise à jour de la traduction, optimisation, vérification |
| ![Assistant de premier lancement](docs/screenshots/launcher-assistant.png) | ![Préparation en cours](docs/screenshots/launcher-preparation.png) |
| Assistant de premier lancement | Préparation et compilation |

En jeu, *Innocent Sin* (patch du Grimoire du Cœur) et *Eternal Punishment* (traduction française bêta du projet) :

| | |
|---|---|
| ![Dialogue d'Innocent Sin en français](docs/screenshots/jeu-is-dialogue-1.png) | ![Dialogue d'Innocent Sin en français](docs/screenshots/jeu-is-dialogue-2.png) |
| ![Menu d'Innocent Sin en français](docs/screenshots/jeu-is-menu.png) | ![Dialogue d'Eternal Punishment en français](docs/screenshots/jeu-ep-dialogue-1.png) |
| ![Dialogue d'Eternal Punishment en français](docs/screenshots/jeu-ep-dialogue-2.png) | ![Dialogue d'Eternal Punishment en français](docs/screenshots/jeu-ep-dialogue-3.png) |
| ![Menu d'Eternal Punishment en français](docs/screenshots/jeu-ep-menu.png) | ![Réglages d'Eternal Punishment en français](docs/screenshots/jeu-ep-reglages.png) |

## Fonctionnalités

- **Les deux jeux dans une seule application**, chacun avec son thème, et une transition animée pour passer de l'un à l'autre.
- **Réglages indépendants par jeu** : version et patch, graphismes, audio, contrôles, sauvegardes.
- **Assistant de premier lancement** : vous donnez votre image (ISO, CSO ou CHD), il reconnaît le jeu et l'édition, propose le patch adapté et compile le jeu en affichant la progression.
- **Catalogue de traductions** : chaque patch est téléchargé depuis sa release officielle, vérifié par empreinte SHA-256, puis appliqué à une **copie** de votre image. L'original n'est jamais modifié.
- **Mises à jour des traductions** : quand un patch sort en nouvelle version, le launcher le signale (« Mettre à jour la traduction ») et prépare le jeu à nouveau en gardant vos sauvegardes.
- **Vérification des fichiers** du jeu préparé, avec réparation (recompiler ou préparer à nouveau).
- **Niveau d'optimisation** du code recompilé, par jeu (-Og, -O1, -O2 ; -O2 par défaut, menus plus fluides).
- **Manette, clavier et souris** partout (SDL3 et SDL_GameControllerDB), avec le choix des icônes de boutons.
- **Interface en 6 langues** : français, anglais, italien, espagnol, allemand, portugais du Brésil.
- **Un seul exe** autonome, sans DLL à installer.
- Compatible **RecompLauncher** (manifeste `recomplauncher.json`, préparation sans fenêtre, aucune mise à jour automatique dans ce mode).

## Prérequis

- **Windows 10 ou 11**, 64 bits.
- **Votre propre copie des jeux PSP**, sous forme d'image ISO, CSO ou CHD :
  - *Innocent Sin* : ULES-01557 (Europe) pour le français ; ULUS-10584 (USA) ou les éditions japonaises en version originale ;
  - *Eternal Punishment* : ULJM-06081 (Japon) ; les traductions anglaise et française sont construites à partir de cette image.
- **La recompilation de Saumayd**, [Persona2-PSP-Recomp](https://github.com/Saumayd/Persona2-PSP-Recomp/releases) : **v1.2** (préversion, par défaut) ou **v1.1** (stable), au choix dans *Avancé › Version de la recompilation* (en changer recompile les jeux), et la chaîne de compilation **MSYS2 UCRT64** qu'elle demande (voir son README). Le launcher cherche MSYS2 dans `C:\msys64` ou dans un dossier `msys64` placé à côté de la recompilation.
  - **Sinon, rien à installer à la main** : la première préparation télécharge la release officielle choisie (vérifiée par SHA-256, avec les correctifs du launcher, voir [upstream/fixes](upstream/fixes/README.md)), puis installe MSYS2 et ses paquets dans le dossier de données (environ 3 Go, quelques minutes). Si elle est interrompue, elle reprend où elle s'était arrêtée. Une recompilation ou un MSYS2 déjà installés ne sont jamais modifiés.
- **Pour *Eternal Punishment* en français seulement** : Python 3 et Pillow de MSYS2. Dans le terminal *MSYS2 UCRT64* :
  ```sh
  pacman -S mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-pillow
  ```
- Une connexion internet au premier lancement, pour télécharger les patchs.
- Environ 20 à 30 minutes par jeu pour la première compilation avec la v1.2 (15 avec la v1.1), selon le processeur.

## Installation pas à pas

1. *(Facultatif, sinon le launcher s'en charge.)* Téléchargez la recompilation de Saumayd et décompressez-la dans un dossier fixe, par exemple `C:\Jeux\Persona2-Recompiler-v1.2` (ou `-v1.1`). Installez MSYS2 comme l'explique son README.
2. Téléchargez `P2Launcher-vX.Y.Z-Windows-x64.zip` depuis les [releases](../../releases) et, si vous le souhaitez, vérifiez son empreinte (`.sha256`).
3. Décompressez-le **à côté** de la recompilation, par exemple dans `C:\Jeux\P2Launcher\`. Le launcher trouve seul un dossier `Persona2-Recompiler-v1.2` (ou `-v1.1`, selon la version choisie) placé jusqu'à quatre niveaux au-dessus de lui ; sinon, indiquez son dossier dans *Paramètres › Recompilateur*.
4. Lancez `P2Launcher.exe`. L'assistant s'ouvre :
   - choisissez votre image d'*Innocent Sin* et/ou d'*Eternal Punishment* ;
   - choisissez la langue du jeu (le patch correspondant est proposé) ;
   - validez : le launcher télécharge le patch, l'applique à une copie de l'image et compile le jeu.
5. À la fin, choisissez **Jouer**. Les réglages de chaque jeu se trouvent dans *Réglages du jeu*.

Vos données (configuration, cache, jeux préparés, sauvegardes) sont dans `%APPDATA%\Persona2Launcher\Launcher`. Pour une installation portable, placez un fichier `portable.txt` à côté de l'exe.

## Utilisation : manette et clavier

| Action | Manette | Clavier |
|---|---|---|
| Naviguer | croix directionnelle, stick gauche | flèches (ou W A S D), Tab |
| Valider | A / Croix | Entrée, Espace |
| Retour | B / Rond | Échap, Retour arrière |
| Changer de jeu, de rubrique | LB / RB (L1 / R1) | touches Q / E |
| Paramètres | Start / Options | P |
| Plein écran | | F11, Alt+Entrée |

La souris fonctionne aussi partout. Dans *Paramètres*, vous pouvez mettre Valider à droite (disposition Nintendo) et choisir les icônes de boutons.

**En jeu**, les touches se règlent dans *Réglages du jeu › Contrôles*. La touche **F1** ouvre le menu de la recompilation (affichage, graphismes, audio).

## Patchs disponibles

| Jeu | Langue | Patch | Image demandée | État |
|---|---|---|---|---|
| *Innocent Sin* | Français | [Grimoire du Cœur](https://github.com/Grimoire-du-Coeur/P2-IS-FR-PSP) v0.3.3-beta | ULES-01557 (Europe) | bêta de l'équipe |
| *Innocent Sin* | Anglais / japonais | version originale | ULUS-10584, ULJM-05759, NPJH-50329 | |
| *Eternal Punishment* | Anglais | [sayucchin](https://github.com/sayucchin/P2-EP-PSP) v1.0 | ULJM-06081 (Japon) | stable |
| *Eternal Punishment* | Français | traduction du projet (`ep-fr/`) : dialogues, menus, polices accentuées, images à texte | ULJM-06081 (Japon) | **bêta**, à relire |
| *Eternal Punishment* | Japonais | version originale | ULJM-06081, NPJH-50581 | |

> [!IMPORTANT]
> **La traduction française d'*Eternal Punishment* a été faite avec une IA (Claude)**, directement d'après le texte japonais, en suivant le glossaire de la traduction d'*Innocent Sin* du Grimoire du Cœur (noms, termes, sorts). Elle n'a pas encore été relue par des humains : elle **attend la relecture de la communauté**. Signalez toute faute ou maladresse (voir [CONTRIBUTING.md](CONTRIBUTING.md)).
>
> Ce texte (`ep-fr/text/`) est sous licence **CC BY-NC-SA 4.0**, comme le glossaire qu'il reprend ; le code du projet reste sous MIT.

## Textures HD (facultatif)

Le launcher ne fournit ni ne télécharge aucun pack de textures. Pour *Innocent Sin*, vous pouvez installer vous-même :

1. le pack **HD UI for Persona 2 - Innocent Sin** de **Karasu** ([GameBanana](https://gamebanana.com/mods/308752), licence CC BY-NC-ND : à télécharger depuis sa page, pas de redistribution) ;
2. puis, pour le français, la surcouche HD du **Grimoire du Cœur** (release v0.3.0-beta de leur dépôt), qui remplace les images à texte.

Copiez les fichiers dans `Documents\Persona2\textures\ULES01557\` (la base de Karasu d'abord, la surcouche ensuite), puis activez *Réglages du jeu › Graphismes › Textures HD*.

## FAQ et dépannage

**Le launcher dit « Recompilateur introuvable ».**
Placez le dossier de la recompilation à côté du launcher, ou indiquez son dossier dans *Paramètres › Recompilateur*. Il doit contenir `source\profiles\p2_common`.

**« MSYS2 est introuvable ».**
Installez MSYS2 dans `C:\msys64` (ou dans un dossier `msys64` à côté de la recompilation) avec les paquets demandés par le README de Saumayd.

**« Python 3 (MSYS2) » ou « Pillow (MSYS2) » est introuvable.**
Ils ne servent qu'à *Eternal Punishment* en français. Lancez la commande `pacman` de la section [Prérequis](#prérequis) dans le terminal *MSYS2 UCRT64*.

**Mon image n'est pas reconnue.**
Vérifiez l'édition (tableau ci-dessus) et donnez l'image d'origine, non patchée.

**La compilation est longue.**
La première compilation prend 10 à 15 minutes par jeu en -O2. *Avancé › Optimisation du code* permet de choisir -Og, plus rapide à compiler mais moins fluide en jeu.

**« Nouvelle version de la traduction ».**
*Avancé › Mettre à jour la traduction* prépare le jeu à nouveau depuis votre image ; vos sauvegardes sont gardées.

**Le jeu plante ou un fichier semble abîmé.**
*Avancé › Vérifier les fichiers* contrôle le jeu préparé et propose la réparation. *Avancé › Ouvrir le dernier journal* donne le journal à joindre à un rapport de bug.

**Où sont mes sauvegardes ?**
Dans le dossier de chaque jeu préparé (`ms0\PSP\SAVEDATA`). *Réglages du jeu › Sauvegardes* permet d'ouvrir ce dossier, d'importer une sauvegarde PSP et de faire une sauvegarde de secours.

## Signaler un bug ou une faute de traduction

Le projet avance avec vos retours :

- **Bug** du launcher ou du jeu : [modèle « Bug »](../../issues/new?template=bug.yml). Joignez le journal (*Avancé › Ouvrir le dernier journal*) et la sortie de `P2Launcher.exe --check`.
- **Faute de traduction** (*Eternal Punishment* en français, ou interface du launcher) : [modèle « Erreur de traduction »](../../issues/new?template=traduction.yml), avec une capture si possible. Les fautes du patch d'*Innocent Sin* sont à signaler au [Grimoire du Cœur](https://github.com/Grimoire-du-Coeur/P2-IS-FR-PSP/issues).
- **Idée ou suggestion** : [modèle « Suggestion »](../../issues/new?template=suggestion.yml) ou les [Discussions](../../discussions).

Pour participer (traduction de l'interface, relecture d'*Eternal Punishment*), voir [CONTRIBUTING.md](CONTRIBUTING.md).

## Compiler le launcher

Il faut MSYS2 dans l'environnement UCRT64 :

```sh
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,sdl3,sdl3-ttf,nlohmann-json,zlib}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Le résultat est `build/bin/P2Launcher.exe`, un exe autonome lié en statique (environ 12 Mo). Les polices, les traductions, les thèmes et le catalogue y sont embarqués. Un fichier placé à côté de l'exe (`i18n/<langue>.json`, `patches/catalogue.json`) remplace la version embarquée. `tools/make_release.sh` construit le zip de release.

## Ligne de commande

| Option | Effet |
|---|---|
| *(aucune)* | ouvre l'interface |
| `--prepare --is=<image> [--patch-is=fr] --ep=<image> [--patch-ep=fr\|en]` | prépare et compile, sans fenêtre (progression sur stdout) ; chaque jeu est facultatif |
| `--prepare ... --force` | recompile même si le code n'a pas changé |
| `--prepare ... --stage-only` | prépare seulement le dossier du jeu, sans compiler (tests) |
| `--play=is\|ep` | lance le jeu préparé, sans fenêtre |
| `--verify=is\|ep` | vérifie les fichiers du jeu préparé |
| `--check [--updates]` | affiche l'état : dossiers, recomp, variantes, niveau d'optimisation, patch périmé (et les mises à jour) |
| `--data=<dossier>` | dossier de données (sinon `RECOMPLAUNCHER_DATA`, puis `portable.txt`, puis `%APPDATA%`) |
| `--version` | affiche la version |

## Crédits

- **Saumayd** : recompilation PSP de *Persona 2* ([Persona2-PSP-Recomp](https://github.com/Saumayd/Persona2-PSP-Recomp), MIT), sans laquelle rien de tout cela n'existerait.
- **TeamGDB / Yakumo** : travaux de rétro-ingénierie et de traduction sur lesquels s'appuie la recompilation.
- **Grimoire du Cœur** : traduction française d'*Innocent Sin* (CC BY-NC-SA 4.0) et sa surcouche HD. Téléchargée depuis leurs releases, jamais redistribuée ici.
- **sayucchin** (eiowlta, Sayucchi, DarTisD) : traduction anglaise d'*Eternal Punishment*. Téléchargée depuis leur dépôt, jamais redistribuée ici.
- **Karasu** : pack *HD UI for Persona 2* (CC BY-NC-ND), à télécharger soi-même sur GameBanana ; non fourni par le launcher.
- **Traduction française d'*Eternal Punishment*** (bêta) : faite avec une IA (Claude) d'après le japonais, en suivant le glossaire du Grimoire du Cœur ; texte sous CC BY-NC-SA 4.0 (`ep-fr/text/LICENSE`), outils sous MIT. Relecture humaine attendue.
- **Contributeurs du projet** : traductions de l'interface et relectures.
- **Polices** (SIL OFL 1.1) : Anton, Barlow, Barlow Condensed, Dela Gothic One, Noto Sans.
- **Bibliothèques** : SDL3, SDL3_ttf et SDL_GameControllerDB (zlib), FreeType, HarfBuzz, libpng, zlib, Brotli, bzip2, Graphite2, zstd, nlohmann/json (MIT), libchdr (BSD-3-Clause). Détail et licences : [THIRD-PARTY.md](THIRD-PARTY.md).
- **Sons** : les sons de l'interface sont synthétisés par le projet. Des sons de Pixabay n'ont servi qu'au prototype et ne sont pas inclus.

## Mentions légales

**Aucun fichier du jeu n'est fourni.** Le dépôt et les releases ne contiennent ni ISO, ni EBOOT, ni asset d'Atlus (logo, jaquette, police, musique). Il vous faut votre propre copie des jeux PSP. Les visuels officiels affichés par le launcher sont lus dans **votre** image et restent sur votre machine.

*Persona*, *Shin Megami Tensei* et les noms associés sont des marques d'Atlus / SEGA. Ce projet est un travail de fans, non commercial, **non affilié à Atlus ni à SEGA** et non approuvé par eux. Les captures d'écran du jeu ne servent qu'à illustrer le projet.

Licence du launcher et du code : [MIT](LICENSE). Texte français d'*Eternal Punishment* : [CC BY-NC-SA 4.0](ep-fr/text/LICENSE). Les patchs de traduction téléchargés gardent leurs propres licences.

---

## English

> [!NOTE]
> **Still in development: the project evolves with community feedback.**
> Found a bug, a translation mistake, have an idea? [Open an issue](../../issues/new/choose) or use the [Discussions](../../discussions).
> Version 1.1: *Eternal Punishment* menus in French. Next: fixes from proofreading, see the [roadmap](ROADMAP.md#english).

A PC launcher for **Saumayd**'s two *Persona 2* PSP recompilations, *Innocent Sin* and
*Eternal Punishment*, in a single controller-friendly app. You provide your own game image; the
launcher applies the chosen translation to a copy, builds the game for Windows and starts it.

Screenshots: see the [French section](#captures) above (the launcher is shown in French; it also runs in English and four other languages).

### Features

- **Both games in one app**, each with its own theme, and an animated switch between them.
- **Separate settings per game**: version and patch, graphics, audio, controls, saves.
- **First-run wizard**: give your image (ISO, CSO or CHD); it detects the game and edition, offers the matching patch and builds the game with a progress screen.
- **Translation catalogue**: each patch is downloaded from its official release, checked by SHA-256 and applied to a **copy** of your image. The original is never modified.
- **Translation updates**: when a patch gets a new version, the launcher says so ("Update the translation") and prepares the game again, keeping your saves.
- **File verification** of the prepared game, with a fix (recompile or prepare again).
- **Optimisation level** of the recompiled code, per game (-Og, -O1, -O2; -O2 by default, smoother menus).
- **Controller, keyboard and mouse** everywhere (SDL3 and SDL_GameControllerDB), with a choice of button icons.
- **UI in 6 languages**: French, English, Italian, Spanish, German, Brazilian Portuguese.
- **A single standalone exe**, no DLL to install.
- **RecompLauncher**-compatible (`recomplauncher.json` manifest, windowless prepare, no auto-update in that mode).

### Requirements

- **Windows 10 or 11**, 64-bit.
- **Your own copy of the PSP games**, as an ISO, CSO or CHD image:
  - *Innocent Sin*: ULES-01557 (Europe) for French; ULUS-10584 (USA) or the Japanese editions untranslated;
  - *Eternal Punishment*: ULJM-06081 (Japan); the English and French translations are built from that image.
- **Saumayd's recompilation**, [Persona2-PSP-Recomp](https://github.com/Saumayd/Persona2-PSP-Recomp/releases): **v1.2** (prerelease, default) or **v1.1** (stable), picked in *Advanced › Recompilation version* (switching recompiles the games), and the **MSYS2 UCRT64** toolchain it needs (see its README). The launcher looks for MSYS2 in `C:\msys64` or in an `msys64` folder next to the recompilation.
  - **Otherwise, nothing to install by hand**: the first preparation downloads the chosen official release (SHA-256 checked, with the launcher's fixes, see [upstream/fixes](upstream/fixes/README.md)), then installs MSYS2 and its packages in the data folder (about 3 GB, a few minutes). If interrupted, it resumes where it stopped. An existing recompilation or MSYS2 is never modified.
- **For *Eternal Punishment* in French only**: MSYS2's Python 3 and Pillow. In the *MSYS2 UCRT64* terminal:
  ```sh
  pacman -S mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-pillow
  ```
- An internet connection on first run, to download the patches.
- About 20 to 30 minutes per game for the first build with v1.2 (15 with v1.1), depending on the CPU.

### Step-by-step installation

1. *(Optional, the launcher does it otherwise.)* Download Saumayd's recompilation and unzip it into a permanent folder, e.g. `C:\Games\Persona2-Recompiler-v1.2` (or `-v1.1`). Install MSYS2 as its README explains.
2. Download `P2Launcher-vX.Y.Z-Windows-x64.zip` from the [releases](../../releases) and check its hash (`.sha256`) if you like.
3. Unzip it **next to** the recompilation, e.g. into `C:\Games\P2Launcher\`. The launcher finds a `Persona2-Recompiler-v1.2` (or `-v1.1`, per the chosen version) folder up to four levels above itself; otherwise set it in *Settings › Recompiler*.
4. Start `P2Launcher.exe`. The wizard opens:
   - pick your *Innocent Sin* and/or *Eternal Punishment* image;
   - pick the game language (the matching patch is offered);
   - confirm: the launcher downloads the patch, applies it to a copy of the image and builds the game.
5. When it is done, choose **Play**. Each game's settings are under *Game settings*.

Your data (settings, cache, prepared games, saves) lives in `%APPDATA%\Persona2Launcher\Launcher`. For a portable install, put a `portable.txt` file next to the exe.

### Controls: controller and keyboard

| Action | Controller | Keyboard |
|---|---|---|
| Navigate | D-pad, left stick | arrows (or WASD), Tab |
| Confirm | A / Cross | Enter, Space |
| Back | B / Circle | Esc, Backspace |
| Switch game, switch tab | LB / RB (L1 / R1) | Q / E |
| Settings | Start / Options | P |
| Fullscreen | | F11, Alt+Enter |

The mouse works everywhere too. In *Settings* you can put Confirm on the right (Nintendo layout) and choose the button icons.

**In game**, keys are set in *Game settings › Controls*. **F1** opens the recompilation's menu (display, graphics, audio).

### Available patches

| Game | Language | Patch | Image needed | Status |
|---|---|---|---|---|
| *Innocent Sin* | French | [Grimoire du Cœur](https://github.com/Grimoire-du-Coeur/P2-IS-FR-PSP) v0.3.3-beta | ULES-01557 (Europe) | team's beta |
| *Innocent Sin* | English / Japanese | original game | ULUS-10584, ULJM-05759, NPJH-50329 | |
| *Eternal Punishment* | English | [sayucchin](https://github.com/sayucchin/P2-EP-PSP) v1.0 | ULJM-06081 (Japan) | stable |
| *Eternal Punishment* | French | this project's translation (`ep-fr/`): dialogue, menus, accented fonts, text images | ULJM-06081 (Japan) | **beta**, needs proofreading |

> [!IMPORTANT]
> **The *Eternal Punishment* French translation was made with an AI (Claude)**, straight from the Japanese script, following the glossary of Grimoire du Cœur's *Innocent Sin* translation (names, terms, spells). It has not been proofread by humans yet and **awaits community proofreading**. Please report any mistake (see [CONTRIBUTING.md](CONTRIBUTING.md)).
>
> This text (`ep-fr/text/`) is under **CC BY-NC-SA 4.0**, like the glossary it follows; the project's code stays under MIT.
| *Eternal Punishment* | Japanese | original game | ULJM-06081, NPJH-50581 | |

### HD textures (optional)

The launcher neither ships nor downloads any texture pack. For *Innocent Sin* you can install yourself:

1. **Karasu**'s **HD UI for Persona 2 - Innocent Sin** ([GameBanana](https://gamebanana.com/mods/308752), CC BY-NC-ND licence: download it from its page, no redistribution);
2. then, for French, the **Grimoire du Cœur** HD overlay (v0.3.0-beta release of their repository), which replaces the text images.

Copy the files into `Documents\Persona2\textures\ULES01557\` (Karasu's base first, then the overlay) and turn on *Game settings › Graphics › HD textures*.

### FAQ and troubleshooting

- **"Recompiler not found"**: put the recompilation folder next to the launcher or set it in *Settings › Recompiler*. It must contain `source\profiles\p2_common`.
- **"MSYS2 not found"**: install MSYS2 in `C:\msys64` (or an `msys64` folder next to the recompilation) with the packages listed in Saumayd's README.
- **"Python 3 (MSYS2)" or "Pillow (MSYS2)" not found**: only needed for *Eternal Punishment* in French; run the `pacman` command from [Requirements](#requirements).
- **My image is not recognised**: check the edition (table above) and give the untouched original image.
- **The build is long**: the first build takes 10 to 15 minutes per game at -O2. *Advanced › Code optimisation* offers -Og, faster to build but less smooth in game.
- **"New translation version"**: *Advanced › Update the translation* prepares the game again from your image; saves are kept.
- **The game crashes or a file looks broken**: *Advanced › Verify files* checks the prepared game and offers a fix; *Advanced › Open the last log* gives the log to attach to a bug report.
- **Where are my saves?** In each prepared game's folder (`ms0\PSP\SAVEDATA`); *Game settings › Saves* opens that folder, imports a PSP save and makes a backup.

### Reporting a bug or a translation mistake

- **Bug**: [Bug template](../../issues/new?template=bug.yml), with the log and the output of `P2Launcher.exe --check`.
- **Translation mistake** (*Eternal Punishment* French, or the launcher UI): [Translation template](../../issues/new?template=traduction.yml). Mistakes in the *Innocent Sin* patch go to [Grimoire du Cœur](https://github.com/Grimoire-du-Coeur/P2-IS-FR-PSP/issues).
- **Idea**: [Suggestion template](../../issues/new?template=suggestion.yml) or the [Discussions](../../discussions).

To help (UI translation, *Eternal Punishment* proofreading), see [CONTRIBUTING.md](CONTRIBUTING.md).

### Building the launcher

You need MSYS2 with the UCRT64 environment:

```sh
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,sdl3,sdl3-ttf,nlohmann-json,zlib}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

This produces `build/bin/P2Launcher.exe`, a standalone static exe (about 12 MB) with fonts, translations, themes and the catalogue embedded. A file next to the exe (`i18n/<lang>.json`, `patches/catalogue.json`) overrides the embedded copy. `tools/make_release.sh` builds the release zip.

### Command line

| Option | Effect |
|---|---|
| *(none)* | opens the UI |
| `--prepare --is=<image> [--patch-is=fr] --ep=<image> [--patch-ep=fr\|en]` | prepares and builds, no window (progress on stdout); each game is optional |
| `--prepare ... --force` | recompiles even if the code did not change |
| `--prepare ... --stage-only` | prepares the game folder only, no compilation (tests) |
| `--play=is\|ep` | starts the prepared game, no window |
| `--verify=is\|ep` | checks the files of the prepared game |
| `--check [--updates]` | prints the state: folders, recomp, variants, optimisation level, outdated patch (and updates) |
| `--data=<folder>` | data folder (otherwise `RECOMPLAUNCHER_DATA`, then `portable.txt`, then `%APPDATA%`) |
| `--version` | prints the version |

### Credits

- **Saumayd**: the *Persona 2* PSP recompilation ([Persona2-PSP-Recomp](https://github.com/Saumayd/Persona2-PSP-Recomp), MIT), without which none of this would exist.
- **TeamGDB / Yakumo**: reverse-engineering and translation work the recompilation builds on.
- **Grimoire du Cœur**: *Innocent Sin* French translation (CC BY-NC-SA 4.0) and its HD overlay. Downloaded from their releases, never redistributed here.
- **sayucchin** (eiowlta, Sayucchi, DarTisD): *Eternal Punishment* English translation. Downloaded from their repository, never redistributed here.
- **Karasu**: *HD UI for Persona 2* pack (CC BY-NC-ND), to download yourself from GameBanana; not provided by the launcher.
- ***Eternal Punishment* French translation** (beta): made with an AI (Claude) from the Japanese, following Grimoire du Cœur's glossary; text under CC BY-NC-SA 4.0 (`ep-fr/text/LICENSE`), tools under MIT. Human proofreading wanted.
- **Project contributors**: UI translations and proofreading.
- **Fonts** (SIL OFL 1.1): Anton, Barlow, Barlow Condensed, Dela Gothic One, Noto Sans.
- **Libraries**: SDL3, SDL3_ttf and SDL_GameControllerDB (zlib), FreeType, HarfBuzz, libpng, zlib, Brotli, bzip2, Graphite2, zstd, nlohmann/json (MIT), libchdr (BSD-3-Clause). Details and licences: [THIRD-PARTY.md](THIRD-PARTY.md).
- **Sounds**: the UI sounds are synthesised by the project. Pixabay sounds were only used for the prototype and are not included.

### Legal

**No game file is included.** The repository and releases hold no ISO, EBOOT or Atlus asset (logo, cover art, font, music). You need your own copy of the PSP games. The official artwork the launcher shows is read from **your** image and stays on your machine.

*Persona*, *Shin Megami Tensei* and related names are trademarks of Atlus / SEGA. This is a non-commercial fan project, **not affiliated with or endorsed by Atlus or SEGA**. Game screenshots are only used to illustrate the project.

Launcher and code licence: [MIT](LICENSE). *Eternal Punishment* French text: [CC BY-NC-SA 4.0](ep-fr/text/LICENSE). Downloaded translation patches keep their own licences.
