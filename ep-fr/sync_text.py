"""Bring the French text written by the translation work (chantier H) into ep-fr/text/.

usage:
  python -I -B ep-fr/sync_text.py --exporter PATH/export_launcher_text.py [--iso JP.iso --en-zip ZIP --work DIR] [--dry-run]
  python -I -B ep-fr/sync_text.py --from EXPORT_DIR [--iso ... --en-zip ... --work ...] [--dry-run]

--exporter runs the translators' exporter (it turns their tag-free files into the format of
README.md) into a temporary folder; --from takes an already exported folder. The text is then:
  1. parsed with build_ep.load_text (same reader as the build);
  2. with --iso/--en-zip/--work, checked against the game (build_ep.py --check: tags, widths, characters);
  3. mirrored into ep-fr/text/: changed files rewritten, new ones added, files no longer exported removed.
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


def main():
    ap = argparse.ArgumentParser()
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--exporter", help="export_launcher_text.py of the translation work")
    src.add_argument("--from", dest="src", help="folder already in the ep-fr/text format")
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
    try:
        text = build_ep.load_text(a.src)
        print(f"{sum(len(m) for m in text.values())} messages in {len(text)} scripts")
        if a.iso and a.en_zip and a.work:
            r = subprocess.run([sys.executable, "-I", "-B", os.path.join(HERE, "build_ep.py"), "--iso", a.iso,
                                "--en-zip", a.en_zip, "--work", a.work, "--fr", a.src, "--check"])
            if r.returncode:
                raise SystemExit("check failed: ep-fr/text left unchanged")
        else:
            print("not checked against the game (give --iso, --en-zip and --work)")

        new = {f for f in os.listdir(a.src) if f.lower().endswith(".txt")}
        old = {f for f in os.listdir(DEST) if f.lower().endswith(".txt")} if os.path.isdir(DEST) else set()
        changed = []
        for f in sorted(new):
            data = open(os.path.join(a.src, f), "rb").read()
            p = os.path.join(DEST, f)
            if not os.path.exists(p) or open(p, "rb").read() != data:
                changed.append(f)
                if not a.dry_run:
                    os.makedirs(DEST, exist_ok=True)
                    with open(p, "wb") as out:
                        out.write(data)
        gone = sorted(old - new)
        for f in gone:
            if not a.dry_run:
                os.remove(os.path.join(DEST, f))
        verb = "would change" if a.dry_run else "changed"
        print(f"{verb}: {len(changed)} file(s) {' '.join(changed)}")
        if gone:
            print(f"{'would remove' if a.dry_run else 'removed'}: {' '.join(gone)}")
    finally:
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
