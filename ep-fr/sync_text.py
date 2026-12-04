"""Bring the French text written by the translation work (chantier H) into ep-fr/text/.

usage:
  python -I -B ep-fr/sync_text.py --exporter PATH/export_launcher_text.py [--iso JP.iso --en-zip ZIP --work DIR] [--dry-run]
  python -I -B ep-fr/sync_text.py --from EXPORT_DIR [--tools DIR] [--iso ... --en-zip ... --work ...] [--dry-run]

--exporter runs the translators' exporter (it turns their tag-free files into the format of
README.md) into a temporary folder; --from takes an already exported folder. The text is then:
  1. parsed with build_ep.load_text (same reader as the build);
  2. with --iso/--en-zip/--work, checked against the game (build_ep.py --check: tags, widths, characters);
  3. mirrored into ep-fr/text/: changed files rewritten, new ones added, files no longer exported removed.
With the translators' tools folder (--tools, implied by --exporter), the scripts written on the JP
tags ('#! struct jp', M006C), which their exporter skips, are exported here too, and their menu
strings (ep_fr_eng/ -> ep-fr/menus/) and image specs (ep_fr_img/ -> ep-fr/images/) are mirrored.
The translators' own files are only read. Nothing from the game is written into the repository.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_ep  # noqa: E402

DEST = os.path.join(HERE, "text")
MIRRORS = (("ep_fr_eng", "menus"), ("ep_fr_img", "images"))

# Run in the translators' tools folder: their scripts written on the JP tags, in the text/ format.
STRUCT_JP_EXPORT = r"""
import os, sys
sys.path.insert(0, sys.argv[1])
import epfr
text = epfr.load_all()
for name in sorted(epfr.STRUCT_JP):
    lines = ["# " + name[:-4] + " - Persona 2: Eternal Punishment, texte francais (format : ep-fr/README.md)",
             "# Ecrit sur les balises du script JP : controle contre le JP.", "#! struct jp", ""]
    for i in sorted(text[name]):
        parts = text[name][i].split("{br}")
        assert parts[-1] != "" and not any(p.startswith("@") or p.startswith("##") for p in parts), (name, i)
        lines += ["@%d" % i, *parts, ""]
    with open(os.path.join(sys.argv[2], name[:-4] + ".txt"), "w", encoding="utf-8", newline=chr(10)) as f:
        f.write(chr(10).join(lines))
    print("struct jp:", name, len(text[name]), "messages")
"""


def mirror(src, dest, dry):
    new = {f for f in os.listdir(src) if f.lower().endswith(".txt")}
    old = {f for f in os.listdir(dest) if f.lower().endswith(".txt")} if os.path.isdir(dest) else set()
    changed = []
    for f in sorted(new):
        data = open(os.path.join(src, f), "rb").read()
        p = os.path.join(dest, f)
        if not os.path.exists(p) or open(p, "rb").read() != data:
            changed.append(f)
            if not dry:
                os.makedirs(dest, exist_ok=True)
                with open(p, "wb") as out:
                    out.write(data)
    gone = sorted(old - new)
    if not dry:
        for f in gone:
            os.remove(os.path.join(dest, f))
    return changed, gone


def main():
    ap = argparse.ArgumentParser()
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--exporter", help="export_launcher_text.py of the translation work")
    src.add_argument("--from", dest="src", help="folder already in the ep-fr/text format")
    ap.add_argument("--tools", help="the translators' tools folder (default: the exporter's folder)")
    ap.add_argument("--iso")
    ap.add_argument("--en-zip")
    ap.add_argument("--work")
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()

    tmp = None
    if a.exporter:
        tmp = tempfile.mkdtemp(prefix="epfr_sync_")
        r = subprocess.run([sys.executable, "-I", "-B", a.exporter, tmp, HERE])
        if r.returncode:
            raise SystemExit(f"exporter failed ({r.returncode})")
        a.src = tmp
        a.tools = a.tools or os.path.dirname(os.path.abspath(a.exporter))
    if a.tools:
        if tmp is None:   # never write into the translators' folder: work on a copy
            tmp = tempfile.mkdtemp(prefix="epfr_sync_")
            for f in os.listdir(a.src):
                if f.lower().endswith(".txt"):
                    shutil.copy(os.path.join(a.src, f), tmp)
            a.src = tmp
        r = subprocess.run([sys.executable, "-I", "-B", "-c", STRUCT_JP_EXPORT, a.tools, a.src])
        if r.returncode:
            raise SystemExit(f"struct jp export failed ({r.returncode})")
    try:
        text = build_ep.load_text(a.src)
        print(f"{sum(len(m) for m in text.values())} messages in {len(text)} scripts")
        if a.iso and a.en_zip and a.work:
            if a.tools and not a.dry_run:   # the check reads ep-fr/menus and ep-fr/images
                for s, d in MIRRORS:
                    mirror(os.path.join(a.tools, s), os.path.join(HERE, d), False)
            r = subprocess.run([sys.executable, "-I", "-B", os.path.join(HERE, "build_ep.py"), "--iso", a.iso,
                                "--en-zip", a.en_zip, "--work", a.work, "--fr", a.src, "--check"])
            if r.returncode:
                raise SystemExit("check failed: ep-fr/text left unchanged")
        else:
            print("not checked against the game (give --iso, --en-zip and --work)")

        pairs = [(a.src, DEST)] + ([(os.path.join(a.tools, s), os.path.join(HERE, d)) for s, d in MIRRORS]
                                   if a.tools else [])
        for src, dest in pairs:
            changed, gone = mirror(src, dest, a.dry_run)
            verb = "would change" if a.dry_run else "changed"
            where = os.path.basename(dest)
            print(f"{where}: {verb} {len(changed)} file(s) {' '.join(changed[:20])}{' ...' if len(changed) > 20 else ''}")
            if gone:
                print(f"{where}: {'would remove' if a.dry_run else 'removed'} {' '.join(gone)}")
    finally:
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
