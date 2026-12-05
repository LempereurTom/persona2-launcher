"""Build a playable Persona 2: Eternal Punishment ISO (English or French) from the Japanese one.

usage:
  python -I build_ep.py --iso JP.iso --en-zip p2ep_en_v1.0.zip --out OUT.iso --work DIR [--fr TEXT_DIR]
  python -I build_ep.py --iso JP.iso --en-zip p2ep_en_v1.0.zip --work DIR --fr TEXT_DIR --check

Inputs:
  JP.iso        the user's ULJM-06081 image (never modified)
  en zip        sayucchin's English patch, downloaded from its official repository by the
                launcher (never redistributed). Its dist/ holds VCDIFF patches; the EBOOT
                decryption keys are read from the C sources in its patcher_src.zip.
  TEXT_DIR      French text, one file per event script (see README.md). Without --fr, the
                English ISO is built.

Steps: decrypt the EBOOT, apply the English patch (Python, same result as its patcher), then
for French: compose the missing accented glyphs into the user's font, patch the EBOOT glyph
table and the ENG.BIN metrics, re-encode the translated messages; finally rebuild the CPK and
the ISO. Progress lines on stdout: "progress <0..1> <text>". Exit code 0 on success.
Standard library only, plus Pillow (MSYS2: mingw-w64-ucrt-x86_64-python-pillow) and the Windows
fonts for the French text images: missing, the build prints "missing-pillow" / "missing-fonts".
"""
import argparse
import gzip
import io
import os
import re
import sys
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "p2tools"))
import cpkwrite  # noqa: E402
import eboot_fr  # noqa: E402
import engfr  # noqa: E402
import eventarc  # noqa: E402
import fr_glyphs  # noqa: E402
import fr_images  # noqa: E402
import frtext  # noqa: E402
import gim  # noqa: E402
import isobuild  # noqa: E402
import prxdecrypt  # noqa: E402
from p2lib import ISO, cpk_files, vcdiff_decode  # noqa: E402
from rebuild_event import Script  # noqa: E402

EN_ZIP_SHA256 = "564a15e30f1a10ae99c00600b886064f5a210effac010aa3a3746900602397ae"
SUPPORTED = {"ULJM06081", "NPJH50581"}
LINE_LIMIT = 450  # glyph-box units; EN dialogue lines are <= 412 for 99 %, <= 454 for 99.9 %

T0 = time.time()
STRUCT_JP = set()  # scripts whose messages follow the JP control tags ('#! struct jp' line, e.g. M006C)


def progress(p, msg):
    print(f"progress {p:.3f} {msg}", flush=True)


def log(msg):
    print(f"[{time.time() - T0:6.1f}s] {msg}", flush=True)


# --------------------------------------------------------------------------- French text
def load_text(text_dir):
    """TEXT_DIR/<SCRIPT>.txt -> {"<SCRIPT>.bin": {index: text}} (format: README.md)."""
    out = {}
    for fn in sorted(os.listdir(text_dir)):
        if not fn.lower().endswith(".txt"):
            continue
        script = fn[:-4] + ".bin"
        msgs, cur, buf = {}, None, []

        def flush():
            if cur is not None:
                while buf and buf[-1] == "":
                    buf.pop()
                msgs[cur] = "{br}".join(buf)

        with open(os.path.join(text_dir, fn), encoding="utf-8-sig") as f:
            for n, raw in enumerate(f, 1):
                line = raw.rstrip("\r\n")
                if cur is None and re.match(r"#!\s*struct\s+jp\s*$", line):
                    STRUCT_JP.add(script)
                if line.startswith("#") and cur is None or line.startswith("##"):
                    continue
                m = re.fullmatch(r"@(\d+)\s*", line)
                if m:
                    flush()
                    cur, buf = int(m.group(1)), []
                    if cur in msgs:
                        raise SystemExit(f"{fn}:{n}: message @{cur} defined twice")
                elif cur is None:
                    if line.strip():
                        raise SystemExit(f"{fn}:{n}: text before the first @index line")
                else:
                    buf.append(line)
        flush()
        if msgs:
            out[script] = msgs
    return out


# --------------------------------------------------------------------------- English patch
class EnPatch:
    def __init__(self, path):
        self.z = zipfile.ZipFile(path)
        names = self.z.namelist()
        self.root = next(n[: -len("dist/ENG.BIN")] for n in names if n.endswith("dist/ENG.BIN"))

    def dist(self, rel):
        try:
            return self.z.read(self.root + "dist/" + rel)
        except KeyError:
            return None

    def key_sources(self, work):
        """Extract the two C files that hold the key material, as load_keys expects them."""
        src = zipfile.ZipFile(io.BytesIO(self.z.read(self.root + "patcher_src.zip")))
        csrc = os.path.join(work, "csrc")
        os.makedirs(os.path.join(csrc, "libkirk"), exist_ok=True)
        for want, dst in (("kirk_engine.c", os.path.join(csrc, "libkirk", "kirk_engine.c")),
                          ("PrxDecrypter.cpp", os.path.join(csrc, "PrxDecrypter.cpp"))):
            name = next((n for n in src.namelist() if n.endswith("/" + want) or n == want), None)
            if not name:
                raise SystemExit(f"{want} not found in patcher_src.zip")
            with open(dst, "wb") as f:
                f.write(src.read(name))
        return csrc


def decrypt_eboot(raw, csrc):
    if raw[:4] == b"\x7fELF":
        return raw
    out = prxdecrypt.decrypt_eboot(raw, csrc)
    if out[:2] == b"\x1f\x8b":
        out = gzip.decompress(out)
    assert out[:4] == b"\x7fELF", "EBOOT decryption failed"
    return out


# --------------------------------------------------------------------------- French layer
def install_glyphs(syscg):
    """Compose the French glyphs into free cells of both fonts (images 5/6 and 43)."""
    offs = [m.start() for m in re.finditer(re.escape(gim.MAGIC), syscg)]
    a, b, alt = fr_glyphs.Sheet(syscg, offs[5]), fr_glyphs.Sheet(syscg, offs[6]), fr_glyphs.Sheet(syscg, offs[43])

    class Main:
        def cell(self, i):
            return a.cell(i) if i < 256 else b.cell(i - 256)

        def put(self, i, g):
            (a if i < 256 else b).put(i % 256, g)

    main = Main()
    gm, ga = fr_glyphs.build(main), fr_glyphs.build(alt)
    for k, ch in enumerate(gm):
        code = fr_glyphs.FREE[k]
        main.put(code, gm[ch])
        alt.put(code, ga[ch])
    out = gim.write_indices(syscg, offs[5], a.idx)
    out = gim.write_indices(out, offs[6], b.idx)
    out = gim.write_indices(out, offs[43], alt.idx)
    assert len(out) == len(syscg)
    return out


def encode_script(raw, msgs, name):
    s = Script(raw)
    rep = {}
    for i, txt in msgs.items():
        if i >= len(s.messages):
            raise SystemExit(f"{name}: message @{i} does not exist ({len(s.messages)} messages)")
        old = s.messages[i]
        lead = 0
        while lead < len(old) and old[lead] == 0:
            lead += 1
        try:
            rep[i] = [0] * lead + frtext.encode(txt)
        except ValueError as e:
            raise SystemExit(f"{name} @{i}: {e}")
    # struct jp (M006C): the EN file holds another script's messages past those its code reaches
    new = s.rebuild(rep, allow_moving_unreferenced=name in STRUCT_JP)
    s2 = Script(new)
    for i, toks in rep.items():
        assert s2.messages[i] == toks, (name, i)
    return new, s


def check_text(text, en_events, elf, eng, jp_events=None):
    """Same control tags as the English line (the JP one for struct jp scripts), no line wider than LINE_LIMIT."""
    import struct

    def width(tokens):
        w = 0
        for t in tokens:
            if t >= 0x1100:
                continue
            g = struct.unpack_from("<H", elf, frtext.GLYPH_TABLE + 2 * t)[0]
            w += (eng[frtext.GLYPH_BOX + g] & 15) if g < 0x120 else 12
        return w

    def lines(tokens):
        out, cur, k = [], [], 0
        while k < len(tokens):
            t = tokens[k]
            if t in (0x122E, 0x1208):
                k += 2
                continue
            if t in (0x1101, 0x1106):   # {br}, and {clr} starts a new page
                out.append(cur)
                cur = []
            elif t < 0x1100:
                cur.append(t)
            k += 1
        out.append(cur)
        return out

    def skeleton(tokens):
        return [t for t in tokens if t >= 0x1100 and t not in (0x1131, 0x1101)]

    bad = 0
    for name, msgs in text.items():
        s = Script(en_events[name])
        jp = Script(jp_events[name]) if jp_events and name in STRUCT_JP else None
        for i, txt in msgs.items():
            en = jp.messages[i] if jp is not None and i < len(jp.messages) else s.messages[i]
            lead = 0
            while lead < len(en) and en[lead] == 0:
                lead += 1
            fr = frtext.encode(txt)
            if skeleton(fr) != skeleton(en[lead:]):
                print(f"{name} @{i}: control tags differ from the English line")
                bad += 1
            for ln in lines(fr)[1:]:
                if width(ln) > LINE_LIMIT:
                    print(f"{name} @{i}: line too wide ({width(ln)} > {LINE_LIMIT})")
                    bad += 1
    return bad


# --------------------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--iso", required=True)
    ap.add_argument("--en-zip", required=True)
    ap.add_argument("--out")
    ap.add_argument("--work", required=True)
    ap.add_argument("--fr")
    ap.add_argument("--check", action="store_true", help="only check the French text, build nothing")
    a = ap.parse_args()
    os.makedirs(a.work, exist_ok=True)

    progress(0, "Reading the image")
    iso = ISO(a.iso)
    sfo = iso.read_file("PSP_GAME/PARAM.SFO")
    m = re.search(rb"(ULJM|NPJH)\d{5}", sfo)
    disc = m.group(0).decode() if m else "?"
    if disc not in SUPPORTED:
        print(f"wrong-input {disc} is not Persona 2: Eternal Punishment (ULJM-06081 / NPJH-50581)")
        return 10
    en = EnPatch(a.en_zip)
    text = load_text(a.fr) if a.fr else {}
    if a.fr:
        log(f"French text: {sum(len(v) for v in text.values())} messages in {len(text)} scripts")

    progress(.02, "Decrypting EBOOT")
    csrc = en.key_sources(a.work)
    elf = decrypt_eboot(iso.read_file("PSP_GAME/SYSDIR/EBOOT.BIN"), csrc)
    elf = vcdiff_decode(en.dist("EBOOT.BIN.patch"), elf)
    log(f"EBOOT: {len(elf)} bytes (English)")
    eng = en.dist("ENG.BIN")

    progress(.12, "Applying the English patch")
    base, _ = iso.open_at("PSP_GAME/USRDIR/pack/P2PT_ALL.cpk")
    files = {}
    names = {}
    n_cpk = 0
    for fid, name, data in cpk_files(iso.f, base):
        p = en.dist(f"cpk_dist/{name}.patch")
        if p is not None:
            data = vcdiff_decode(p, data)
            n_cpk += 1
        files[fid], names[fid] = data, name
    members = eventarc.read(files[6000])
    jp_events = {mem[0]: bytes(mem[2]) for mem in members}
    n_ev = 0
    for mem in members:
        p = en.dist(f"event_dist/{mem[0]}.patch")
        if p is not None:
            mem[2] = vcdiff_decode(p, mem[2])
            n_ev += 1
    log(f"English patch: {n_cpk} cpk files, {n_ev} event scripts")

    if text:
        progress(.30, "French layer")
        if fr_images.Image is None:
            print("missing-pillow Pillow is needed for the French text images")
            return 3
        miss = fr_images.fonts_missing()
        if miss:
            print("missing-fonts " + " ".join(miss))
            return 3
        syscg_id = next(k for k, v in names.items() if v == "syscg.bin")
        en_files = {f"{k}_{v}": files[k] for k, v in names.items()}
        by_name = {f"{k}_{v}": k for k, v in names.items()}
        files[syscg_id] = install_glyphs(files[syscg_id])
        progress(.31, "French text images")
        imgs = fr_images.build_files(en_files.__getitem__, lambda f: files[by_name[f]])
        for f, d in imgs.items():
            files[by_name[f]] = d
        en_files = None
        elf = frtext.patch_glyph_table(elf)
        eng = frtext.patch_eng_bin(eng, files[syscg_id])
        menus = engfr.load_text()
        mprobs = engfr.check(eng, elf, menus)
        for p in mprobs:
            print("ENG.BIN " + p)
        sysmsg = eboot_fr.load()
        try:
            eboot_fr.patch(elf, sysmsg)
        except ValueError as e:
            mprobs += [str(e)]
            for p in str(e).splitlines():
                print("EBOOT " + p)
        events = {mem[0]: mem[2] for mem in members}
        unknown = [n for n in text if n not in events]
        if unknown:
            raise SystemExit("unknown event scripts: " + ", ".join(unknown))
        bad = check_text(text, events, elf, eng, jp_events) + len(mprobs)
        if a.check:
            print(f"problems: {bad}")
            return 1 if bad else 0
        eng, elf, mrep = engfr.build(eng, elf, menus)
        elf = eboot_fr.patch(elf, sysmsg)
        log(f"French menus: {len(menus)} ENG.BIN strings {mrep}; {len(sysmsg)} EBOOT system messages; "
            f"{len(imgs)} image files")
        for mem in members:
            if mem[0] in text:
                mem[2], _ = encode_script(mem[2], text[mem[0]], mem[0])
        log(f"French: {len(text)} scripts re-encoded, {bad} warnings")
    elif a.check:
        print("nothing to check without --fr")
        return 2

    progress(.40, "Rebuilding the event archive")
    arc, toc = eventarc.write(members)
    files[6000] = arc
    elf = eventarc.patch_eboot_toc(elf, toc)
    sfo2 = vcdiff_decode(en.dist("PARAM.SFO.patch"), sfo)

    progress(.45, "Writing the CPK")
    out_iso = a.out
    tmp_cpk = out_iso + ".cpk.tmp"
    hdr, tocu, itoc = cpkwrite.read_tables(iso.f, base)
    with open(tmp_cpk, "wb") as o:
        cpk_size = cpkwrite.write_cpk(o, hdr, tocu, itoc, {k: len(v) for k, v in files.items()}, files.__getitem__)
    files = members = None

    progress(.75, "Writing the ISO")
    with open(a.iso, "rb") as f:
        pvd, root = isobuild.read_tree(f)
        for p in ("PSP_GAME/INSDIR/I020.DAT", "PSP_GAME/SYSDIR/UPDATE/DATA.BIN", "PSP_GAME/SYSDIR/UPDATE/EBOOT.BIN",
                  "PSP_GAME/SYSDIR/UPDATE/PARAM.SFO", "PSP_GAME/SYSDIR/BOOT.BIN"):
            isobuild.remove(root, p)
        isobuild.replace(root, "PSP_GAME/SYSDIR/EBOOT.BIN", ("bytes", elf), len(elf))
        isobuild.replace(root, "PSP_GAME/PARAM.SFO", ("bytes", sfo2), len(sfo2))
        isobuild.replace(root, "PSP_GAME/USRDIR/pack/P2PT_ALL.cpk", ("path", tmp_cpk), cpk_size)
        isobuild.add_file(root, "PSP_GAME/USRDIR/ENG.BIN", ("bytes", eng), len(eng),
                          like="PSP_GAME/USRDIR/pack/datapack.bin")
        isobuild.build(f, pvd, root, out_iso, progress=lambda m: None)
    os.remove(tmp_cpk)
    progress(1, "Done")
    log(f"ISO written: {out_iso} ({os.path.getsize(out_iso)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
