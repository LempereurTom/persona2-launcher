# Contribuer / Contributing

**Français** · [English](#english)

Le projet est **toujours en développement** et évolue selon les retours de la communauté. Toute aide est bienvenue, même une seule faute signalée.

## Règle d'or

**Aucun fichier du jeu dans le dépôt** : ni ISO, ni EBOOT, ni texte japonais ou anglais d'origine, ni image, police ou son extraits du jeu. Les captures d'écran normales dans une issue sont bienvenues.

## Signaler

- **Bug** : modèle « Bug » des issues, avec la sortie de `P2Launcher.exe --check` et le journal (*Avancé › Ouvrir le dernier journal*).
- **Faute de traduction** : modèle « Erreur de traduction ». Pour *Innocent Sin* en français, écrivez au [Grimoire du Cœur](https://github.com/Grimoire-du-Coeur/P2-IS-FR-PSP/issues), c'est leur patch.
- **Question, aide, idée** : les [Discussions](../../discussions) ou le modèle « Suggestion ».

## Traduire l'interface du launcher

Les textes sont dans `launcher/i18n/<langue>.json` (fr, en, it, es, de, pt-BR). Le français et l'anglais font référence.

1. Copiez `en.json` sous le code de la langue (par exemple `nl.json`) ou corrigez un fichier existant.
2. Traduisez les **valeurs** seulement. Gardez les clés, les variables entre accolades (`{g}`, `{t}`, `{n}`…) et les retours à la ligne `\n`.
3. Testez sans recompiler : placez le fichier dans un dossier `i18n\` à côté de `P2Launcher.exe` ; il remplace la version embarquée. Choisissez la langue dans *Paramètres*.
4. Vérifiez que rien ne déborde (les titres des rubriques sont courts), puis ouvrez une pull request.

Une nouvelle langue doit aussi être ajoutée à la liste des langues du launcher : signalez-le dans la PR, on s'en occupe.

## Relire la traduction française d'*Eternal Punishment*

La traduction est en **bêta** : elle a été faite avec une IA (Claude) d'après le japonais, en suivant le glossaire du Grimoire du Cœur, et n'a pas encore été relue par des humains. Le texte est sous **CC BY-NC-SA 4.0** (`ep-fr/text/LICENSE`) : en proposant une correction, vous acceptez qu'elle soit publiée sous cette licence. Le plus utile : jouer, noter les fautes, contresens, répliques coupées ou non traduites, et les signaler avec le modèle « Erreur de traduction » (lieu, personnage, capture).

Pour proposer directement une correction :

- **Dialogues** : `ep-fr/text/<script>.txt` (360 fichiers, un par script du jeu). Chaque bloc `@<n>` est un message. Ne touchez qu'au texte : gardez les balises (`{name:…}`, `{ind}`, `{clr}`, `{wait}`, `{end}`, codes entre accolades) et le nombre de lignes par boîte (trois lignes au plus).
- **Menus, objets, compétences** : `ep-fr/menus/*.txt` (chaînes de `ENG.BIN`, une entrée `@ <adresse>` par chaîne). La place est limitée : restez proche de la longueur actuelle.
- **Images à texte** : `ep-fr/images/*.txt` (texte et mise en page des 26 images redessinées).

Les fichiers de `ep-fr/text` sont produits par un outil de traduction : une PR qui les modifie est relue puis reportée à la source. Pour vérifier une modification, avec votre image japonaise et le patch anglais :

```sh
python -I -B ep-fr/build_ep.py --iso JP.iso --en-zip p2ep_en_v1.0.zip --work tmp --fr ep-fr/text --check
```

`--check` contrôle les balises, la largeur des lignes et la taille des menus sans rien écrire. Voir [ep-fr/README.md](ep-fr/README.md).

### Conventions de la traduction

- Typographie : espace avant `?` et `!`, points de suspension en trois points `...`, guillemets français `« »` de préférence (le texte actuel mélange encore `« »` et `"` : l'harmonisation fait partie de la relecture).
- Les noms propres suivent la version anglaise officielle (Maya Amano, Ulala Serizawa, Katsuya Suou…), les noms de Persona et de sorts aussi.
- Le tutoiement et le vouvoiement suivent la relation entre les personnages ; en cas de doute, ouvrez une discussion.

## Code

- Build : voir le README (MSYS2 UCRT64, CMake, Ninja). La CI compile chaque push et vérifie que l'exe reste autonome.
- Style : C++20, celui du fichier modifié. Pas de nouvelle dépendance dynamique.
- Une PR par sujet, avec une description courte de ce qui change et comment c'est testé.

---

## English

The project is **still in development** and evolves with community feedback. Any help is welcome, even a single reported typo.

### Golden rule

**No game file in the repository**: no ISO, EBOOT, original Japanese or English script, nor any image, font or sound extracted from the game. Normal screenshots in an issue are fine.

### Reporting

- **Bug**: the "Bug" issue template, with the output of `P2Launcher.exe --check` and the log (*Advanced › Open the last log*).
- **Translation mistake**: the "Translation mistake" template. For *Innocent Sin* in French, write to [Grimoire du Cœur](https://github.com/Grimoire-du-Coeur/P2-IS-FR-PSP/issues): it is their patch.
- **Questions, help, ideas**: the [Discussions](../../discussions) or the "Suggestion" template.

### Translating the launcher UI

Strings live in `launcher/i18n/<lang>.json` (fr, en, it, es, de, pt-BR). French and English are the reference.

1. Copy `en.json` to your language code (e.g. `nl.json`) or fix an existing file.
2. Translate the **values** only. Keep the keys, the variables in braces (`{g}`, `{t}`, `{n}`…) and the `\n` line breaks.
3. Test without rebuilding: put the file in an `i18n\` folder next to `P2Launcher.exe`; it overrides the embedded copy. Pick the language in *Settings*.
4. Check nothing overflows (section titles are short), then open a pull request.

A new language also has to be added to the launcher's language list: mention it in the PR and we will do it.

### Proofreading the *Eternal Punishment* French translation

The translation is a **beta**: it was made with an AI (Claude) from the Japanese, following Grimoire du Cœur's glossary, and has not been proofread by humans yet. The text is under **CC BY-NC-SA 4.0** (`ep-fr/text/LICENSE`): by suggesting a fix you agree to its publication under that licence. Most useful: play, note typos, mistranslations, cut or untranslated lines, and report them with the "Translation mistake" template (place, character, screenshot).

To suggest a fix directly:

- **Dialogue**: `ep-fr/text/<script>.txt` (360 files, one per game script). Each `@<n>` block is one message. Change the text only: keep the tags (`{name:…}`, `{ind}`, `{clr}`, `{wait}`, `{end}`, codes in braces) and at most three lines per box.
- **Menus, items, skills**: `ep-fr/menus/*.txt` (`ENG.BIN` strings, one `@ <address>` entry per string). Space is tight: stay close to the current length.
- **Text images**: `ep-fr/images/*.txt` (text and layout of the 26 redrawn images).

The files in `ep-fr/text` come from a translation tool: a PR changing them is reviewed and carried over to the source. To check a change, with your Japanese image and the English patch:

```sh
python -I -B ep-fr/build_ep.py --iso JP.iso --en-zip p2ep_en_v1.0.zip --work tmp --fr ep-fr/text --check
```

`--check` validates tags, line widths and menu sizes and writes nothing. See [ep-fr/README.md](ep-fr/README.md).

### Code

- Build: see the README (MSYS2 UCRT64, CMake, Ninja). CI builds every push and checks the exe stays standalone.
- Style: C++20, matching the file you change. No new dynamic dependency.
- One PR per topic, with a short description of what changes and how it was tested.
