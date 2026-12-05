"""French menu strings of ENG.BIN (the EN patch module).

ENG.BIN is read by EBOOT code to 0x08F43710, 0x5CB34 bytes (constants baked in
the recompiled code, so neither can change). Its menu strings are big-endian
u16 glyph codes (via EBOOT's text-code -> glyph table) ending with 0xFFFF,
padded with zeros to 4 bytes; {ff03} is a line break. They are reached by
absolute u32 pointers in EBOOT data and ENG.BIN data tables.

A French string that fits in its EN slot (up to the next string) is written in
place. A longer one goes to the spare bss the EN patch reserved after ENG.BIN
(0x08FA0244-0x08FC0704, referenced by no code constant), loaded from a new
PT_LOAD segment appended to EBOOT.ELF, and every pointer to it is redirected.
Strings also reached by code constants (lui/addiu) must fit in place.

Text files: tools/ep_fr_eng/*.txt, entries
    @ OFFSET            (decimal byte offset in ENG.BIN)
    French text          ({n} = line break, {xxxx} = raw glyph code)

usage: python -I engfr.py WORK dump OUT.tsv      (offset, EN text)
       python -I engfr.py WORK check              (encode + layout, no write)
"""
import glob
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import frtext  # noqa: E402

BASE = 0x08F43710
SIZE = 0x5CB34
TAIL0 = 0x08FA0250
TAIL1 = 0x08FC0700
LOAD_BASE = 0x08804000
HERE = os.path.dirname(os.path.abspath(__file__))
TEXT_DIR = os.path.join(HERE, "..", "menus")   # ep-fr/menus (tools/ep_fr_eng of the translation work)


def strings(eng):
    """[(start, end_after_ffff, next_start)] byte offsets."""
    v = struct.unpack(">%dH" % (len(eng) // 2), eng)
    out, cur, k = [], 0, 0
    while k < len(v):
        if v[k] == 0xFFFF:
            end = (k + 1) * 2
            k += 1
            while k < len(v) and v[k] == 0:
                k += 1
            out.append((cur * 2, end, k * 2))
            cur = k
            continue
        k += 1
    return out


def inner_targets(eng, elf):
    """ENG.BIN offsets reached by a pointer (ENG.BIN, EBOOT data) or by code that are not
    string starts: strings that begin after pointer tables or other data inside a block."""
    starts = {s for s, e, n in strings(eng)}
    out = set()
    for buf, lo in ((eng, 0), (elf, 0x440000)):   # EBOOT below 0x440000 is code
        for i in range(lo, len(buf) - 3, 4):
            v = struct.unpack_from("<I", buf, i)[0] - BASE
            if 0 <= v < SIZE and v not in starts:
                out.add(v)
    return out | {v for v in code_refs(elf) if v not in starts}


def split_strings(eng, elf, keep=()):
    """strings() with blocks cut at their inner targets (blocks whose start is in keep stay whole)."""
    inner = sorted(inner_targets(eng, elf))
    out = []
    for s, e, n in strings(eng):
        cuts = [v for v in inner if s < v < e - 2 and v % 2 == 0] if s not in keep else []
        pts = [s] + cuts
        for a, b in zip(pts, pts[1:]):
            out.append((a, b, b))
        out.append((pts[-1], e, n))
    return out


def glyph_maps(elf):
    """glyph -> char and char -> glyph, from the (French) EBOOT glyph table."""
    tab = lambda c: struct.unpack_from("<H", elf, frtext.GLYPH_TABLE + 2 * c)[0]  # noqa: E731
    g2c, c2g = {}, {}
    for ch in [chr(c) for c in range(0x20, 0x7F) if chr(c) not in "[]^{}"]:
        g = tab(ord(ch))
        c2g[ch] = g
        g2c.setdefault(g, ch)
    for ch, code in frtext.CHARS.items():
        if code is None or ch in ("-",):
            continue
        g = tab(code)
        c2g[ch] = g
        g2c.setdefault(g, ch)
    c2g["-"] = tab(ord("-"))   # menus keep the EN hyphen glyph
    c2g["'"] = c2g["’"] = 0x25   # the EN menus' apostrophe
    g2c[tab(ord("-"))] = "-"
    return g2c, c2g


def render(toks, g2c):
    out = []
    for t in toks:
        if t == 0xFF03:
            out.append("{n}")
        elif t in g2c and g2c[t] not in "{}":
            out.append(g2c[t])
        else:
            out.append("{%04x}" % t)
    return "".join(out)


def encode(s, c2g):
    out = []
    for part in re.split(r"(\{[^}]*\})", s):
        if not part:
            continue
        if part == "{n}":
            out.append(0xFF03)
        elif re.fullmatch(r"\{[0-9a-fA-F]{4}\}", part):
            out.append(int(part[1:-1], 16))
        else:
            for ch in part:
                for c in frtext.EXPAND.get(ch, ch):
                    if c not in c2g:
                        raise ValueError(f"character not encodable: {c!r} in {s!r}")
                    out.append(c2g[c])
    return out


WIDTH_OK = {}   # "@ N w=PIXELS": width checked in game for this string


def load_text():
    fr = {}
    for path in sorted(glob.glob(os.path.join(TEXT_DIR, "*.txt"))):
        cur = None
        for line in open(path, encoding="utf-8").read().split("\n"):
            if line.startswith("#") or (not line.strip() and cur is None):
                continue
            m = re.fullmatch(r"@ (\d+)(?: w=(\d+))?", line)
            if m:
                cur = int(m.group(1))
                if m.group(2):
                    WIDTH_OK[cur] = int(m.group(2))
                if cur in fr:
                    raise ValueError(f"{path}: @ {cur} given twice")
                fr[cur] = None
                continue
            if cur is None:
                raise ValueError(f"{path}: text before any @: {line!r}")
            if fr[cur] is None:
                fr[cur] = line
            elif line.strip():
                raise ValueError(f"{path}: @ {cur} has more than one line")
    return {k: v for k, v in fr.items() if v is not None}


def code_refs(elf):
    """ENG.BIN offsets reached by lui + addiu/ori constants in EBOOT code."""
    refs, lui = set(), {}
    for i in range(0, 0x4727E0, 4):
        w = struct.unpack_from("<I", elf, 0xC0 + i)[0]
        op = w >> 26
        if op == 0x0F:
            lui[(w >> 16) & 31] = (w & 0xFFFF) << 16
        elif op in (0x09, 0x0D):
            rs = (w >> 21) & 31
            if rs in lui:
                imm = w & 0xFFFF
                if op == 0x09 and imm & 0x8000:
                    imm -= 0x10000
                v = lui[rs] + imm - BASE
                if 0 <= v < SIZE:
                    refs.add(v)
    return refs


def ptr_sites(buf, targets):
    """{offset: [word positions in buf holding BASE+offset]}"""
    sites = {}
    for i in range(0, len(buf) - 3, 4):
        v = struct.unpack_from("<I", buf, i)[0] - BASE
        if v in targets:
            sites.setdefault(v, []).append(i)
    return sites


def build(eng, elf, fr=None):
    """-> (new ENG.BIN, new EBOOT.ELF, report dict). elf = glyph-patched EBOOT."""
    fr = load_text() if fr is None else fr
    g2c, c2g = glyph_maps(elf)
    blocks = strings(eng)
    keep = {s for s, e, n in blocks if s in fr}      # translated blocks are never cut
    split = split_strings(eng, elf, keep)
    slots = {s: (e, n) for s, e, n in split}
    bad = [o for o in fr if o not in slots]
    if bad:
        raise ValueError(f"not a string start: {bad[:10]}")
    # strings also reached by a pointer inside them cannot be rewritten
    inner = {}
    for buf, lo in ((eng, 0), (elf, 0x440000)):   # EBOOT below 0x440000 is code
        for i in range(lo, len(buf) - 3, 4):
            v = struct.unpack_from("<I", buf, i)[0] - BASE
            if 0 <= v < SIZE and v not in slots:
                inner[v] = True
    bad = sorted(o for o in fr if any(o < v < slots[o][0] - 2 for v in inner))
    if bad:
        raise ValueError(f"pointed to inside, keep in English: {bad}")
    eng2, elf2 = bytearray(eng), bytearray(elf)
    fixed = code_refs(elf)
    moved = {}
    for off, txt in sorted(fr.items()):
        data = b"".join(struct.pack(">H", t) for t in encode(txt, c2g) + [0xFFFF])
        end, nxt = slots[off]
        if len(data) <= nxt - off:
            eng2[off:nxt] = data + bytes(nxt - off - len(data))
        else:
            moved[off] = data
    report = {"in_place": len(fr) - len(moved), "moved": len(moved), "tail_bytes": 0}
    if not moved:
        return bytes(eng2), bytes(elf2), report
    order = [s for s, e, n in split]
    s_elf = ptr_sites(elf2, set(order))
    s_eng = ptr_sites(eng2, set(order))
    refd = set(s_elf) | set(s_eng)
    follow = {a for a, b in zip(order, order[1:]) if b not in refd and b not in fixed}
    errs = []
    for off, data in sorted(moved.items()):
        why = ("reached by code" if off in fixed else "followed by an unreferenced string"
               if off in follow else None if off in refd else "no pointer found")
        if why:
            errs.append(f"@ {off}: too long ({len(data)} > {slots[off][1] - off} bytes), {why}")
    if errs:
        raise ValueError(chr(10).join(errs))
    # free space: the EN slots of moved strings (adjacent ones merged), then the spare bss
    free = []
    for off in sorted(moved):
        nxt = slots[off][1]
        if free and free[-1][1] == off:
            free[-1][1] = nxt
        else:
            free.append([off, nxt])
        eng2[off:nxt] = bytes(nxt - off)
    tail = bytearray()
    for off, data in sorted(moved.items(), key=lambda kv: -len(kv[1])):
        size = len(data) + (-len(data)) % 4
        fits = [f for f in free if f[1] - f[0] >= size]
        if fits:
            f = min(fits, key=lambda f: f[1] - f[0])
            eng2[f[0]:f[0] + len(data)] = data
            addr = BASE + f[0]
            f[0] += size
        else:
            addr = TAIL0 + len(tail)
            tail += data + bytes(size - len(data))
        for i in s_elf.get(off, []):
            struct.pack_into("<I", elf2, i, addr)
        for i in s_eng.get(off, []):
            struct.pack_into("<I", eng2, i, addr)
    if TAIL0 + len(tail) > TAIL1:
        errs.append(f"spare memory full: {len(tail)} bytes > {TAIL1 - TAIL0}")
    if errs:
        raise ValueError("\n".join(errs))
    report["tail_bytes"] = len(tail)
    return bytes(eng2), add_segment(bytes(elf2), TAIL0, bytes(tail)), report


def add_segment(elf, addr, data):
    """Append a PT_LOAD segment (PRX: vaddr relative to the load base)."""
    out = bytearray(elf)
    phoff = struct.unpack_from("<I", out, 0x1C)[0]
    phnum = struct.unpack_from("<H", out, 0x2C)[0]
    first_data = min(struct.unpack_from("<I", out, phoff + 32 * k + 4)[0] for k in range(phnum)
                     if struct.unpack_from("<I", out, phoff + 32 * k + 16)[0])
    assert phoff + 32 * (phnum + 1) <= first_data, "no room for one more program header"
    out += bytes((-len(out)) % 64)
    off = len(out)
    out += data
    struct.pack_into("<8I", out, phoff + 32 * phnum, 1, off, addr - LOAD_BASE, 0, len(data), len(data), 6, 4)
    struct.pack_into("<H", out, 0x2C, phnum + 1)
    return bytes(out)


def widths_fn(eng):
    box = eng[frtext.GLYPH_BOX:frtext.GLYPH_BOX + 0x120]

    def lines(toks):
        out, w = [], 0
        for g in toks:
            if g == 0xFF03:
                out.append(w)
                w = 0
            elif g < 0x120:
                w += (box[g] & 15) + 1
            elif g == 0x8140:
                w += 5
            elif g < 0xFF00:
                w += 8
        out.append(w)
        while len(out) > 1 and out[-1] == 0:
            out.pop()
        return out
    return lines


def check(eng, elf, fr):
    """Width / line-count problems: FR lines vs EN, with the neighbours' box size for text boxes."""
    g2c, c2g = glyph_maps(elf)
    lines = widths_fn(eng)
    order = split_strings(eng, elf, {s for s, e, n in strings(eng) if s in fr})
    en = {}
    for s, e, n in order:
        en[s] = lines(struct.unpack(">%dH" % ((e - s) // 2 - 1), eng[s:e - 2]))
    idx = {s: k for k, (s, e, n) in enumerate(order)}
    probs = []
    for off, txt in sorted(fr.items()):
        try:
            w = lines(encode(txt, c2g))
        except ValueError as x:
            probs.append(f"@ {off}: {x}")
            continue
        k = idx[off]
        nb = [en[order[j][0]] for j in range(max(0, k - 8), min(len(order), k + 9))]
        own_w, own_n = max(en[off]), len(en[off])
        nb_w = max(max(x) for x in nb)
        nb_n = max(len(x) for x in nb)
        lim_w = nb_w if own_w >= 0.6 * nb_w else own_w
        lim_n = nb_n if own_w >= 0.6 * nb_w else own_n
        if own_w >= 100:   # sentences: boxes are wider than the EN text
            lim_w = max(lim_w, int(own_w * 1.15))
        else:              # labels: a little room is left after the EN word
            lim_w = max(lim_w, int(own_w * 1.2) + 6)
        lim_w = max(lim_w, WIDTH_OK.get(off, 0))
        if max(w) > lim_w:
            probs.append(f"@ {off}: too wide ({max(w)} > {lim_w}): {txt}")
        if len(w) > lim_n:
            probs.append(f"@ {off}: {len(w)} lines (max {lim_n}): {txt}")
    return probs


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    work, cmd = sys.argv[1:3]
    eng = open(os.path.join(work, "en", "ENG.BIN"), "rb").read()
    elf = frtext.patch_glyph_table(open(os.path.join(work, "en", "EBOOT.ELF"), "rb").read())
    if cmd == "dump":
        g2c, _ = glyph_maps(elf)
        with open(sys.argv[3], "w", encoding="utf-8") as f:
            for s, e, n in split_strings(eng, elf):
                if eng[e - 2:e] != bytes([255, 255]):
                    continue        # data before an inner string
                toks = struct.unpack(">%dH" % ((e - s) // 2 - 1), eng[s:e - 2])
                f.write(f"{s}\t{render(toks, g2c)}\n")
    elif cmd == "check":
        fr = load_text()
        eng = frtext.patch_eng_bin(eng, open(os.path.join(work, "fr", "cpk", "14_syscg.bin"), "rb").read())
        probs = check(eng, elf, fr)
        for p in probs:
            print(p)
        print(len(fr), "strings;", build(eng, elf, fr)[2], "problems:", len(probs))
