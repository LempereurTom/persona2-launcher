"""Compose the French accented glyphs missing from the game's fonts.

Fonts (cpk file 14, syscg.bin, 4bpp GIM sheets of 16x16 cells, 16 per row):
  image 5..36 : main font, glyph code g -> image 5 + g // 256, cell g % 256
  image 43    : alternate font for glyph codes 0x000-0x11F
Free cells (placeholder dot in image 5, empty in image 43): 0x95-0x99,
0xC0-0xCE, 0xD9-0xDD, 0xDF, 0xFA-0xFF, 0x11B-0x11F.

New glyphs are built from existing ones: base letter + accent lifted from an
accented glyph the font already has (mirrored for grave from acute).
"""
import re

import gim

CELL = 16
FREE = [0x95, 0x96, 0x97, 0x98, 0x99] + list(range(0xC0, 0xCF)) + [0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDF] \
    + list(range(0xFA, 0x100)) + list(range(0x11B, 0x120))

# existing glyph codes (system font order, Shift-JIS like)
G = {c: 0xE0 + i for i, c in enumerate("ABCDEFGHIJKLMNOPQRSTUVWXYZ")}
G.update({c: 0x101 + i for i, c in enumerate("abcdefghijklmnopqrstuvwxyz")})
G.update({"á": 0x6D, "à": 0x6E, "â": 0x6F, "ã": 0x70, "é": 0x71, "ê": 0x72, "ó": 0x73, "ô": 0x74,
          "õ": 0x75, "í": 0x76, "ú": 0x77, "Á": 0x80, "À": 0x81, "Â": 0x82, "Ã": 0x83, "É": 0x84,
          "Ê": 0x85, "Ó": 0x86, "Ô": 0x87, "Õ": 0x90, "Í": 0x91, "Ú": 0x92, "ç": 0x93, "Ç": 0x94,
          "¨": 0x0E, "-": 0x3C})

# new glyph: (base letter, accent kind)
NEW = [
    ("è", "e", "grave"), ("ë", "e", "diaer"), ("î", "ı", "circ"), ("ï", "ı", "diaer"),
    ("ù", "u", "grave"), ("û", "u", "circ"), ("ü", "u", "diaer"),
    ("È", "E", "grave"), ("Ë", "E", "diaer"), ("Î", "I", "circ"), ("Ï", "I", "diaer"),
    ("Ù", "U", "grave"), ("Û", "U", "circ"),
]


class Sheet:
    """A 4bpp font sheet seen as alpha values (0-255): palettes differ per sheet."""
    def __init__(self, data, at):
        import struct
        import collections
        self.at = at
        self.w, self.h, self.idx, _ = gim.read_indices(data, at)
        pl = gim.parse(data, at)["palette"]
        assert pl["fmt"] == 3
        self.alpha = [struct.unpack_from("<I", data, pl["data"] + 4 * i)[0] >> 24 for i in range(16)]
        use = collections.Counter(self.idx)
        clear = [i for i in range(16) if self.alpha[i] == 0]
        self.clear = max(clear, key=lambda i: use[i])

    def cell(self, i):
        cols = self.w // CELL
        cx, cy = (i % cols) * CELL, (i // cols) * CELL
        return [[self.alpha[self.idx[(cy + y) * self.w + cx + x]] for x in range(CELL)] for y in range(CELL)]

    def to_index(self, a):
        if a == 0:
            return self.clear
        return min((i for i in range(16) if self.alpha[i] > 0), key=lambda i: abs(self.alpha[i] - a))

    def put(self, i, g):
        cols = self.w // CELL
        cx, cy = (i % cols) * CELL, (i // cols) * CELL
        for y in range(CELL):
            for x in range(CELL):
                self.idx[(cy + y) * self.w + cx + x] = self.to_index(g[y][x])


def rows_used(g):
    return [y for y in range(CELL) if any(g[y])]


def blank():
    return [[0] * CELL for _ in range(CELL)]


def rows_of(g, ys):
    out = blank()
    for y in ys:
        out[y] = g[y][:]
    return out


def lower_accent(accented, plain):
    """Accent of a lowercase glyph: everything above the plain letter's top row."""
    top = rows_used(plain)[0]
    return rows_of(accented, range(0, top))


def mirror(a):
    xs = [x for y in range(CELL) for x in range(CELL) if a[y][x]]
    lo, hi = min(xs), max(xs)
    out = blank()
    for y in range(CELL):
        for x in range(lo, hi + 1):
            out[y][lo + hi - x] = a[y][x]
    return out


def bbox_x(g):
    xs = [x for y in range(CELL) for x in range(CELL) if g[y][x]]
    return min(xs), max(xs)


def shift(a, dy, dx):
    out = blank()
    for y in range(CELL):
        for x in range(CELL):
            if a[y][x] and 0 <= y + dy < CELL and 0 <= x + dx < CELL:
                out[y + dy][x + dx] = a[y][x]
    return out


def combine(body, acc, acc_bottom):
    """Accent centred on the body's horizontal extent, its last row at acc_bottom."""
    ar = rows_used(acc)
    bl, bh = bbox_x(body)
    al, ah = bbox_x(acc)
    a = shift(acc, acc_bottom - ar[-1], round(((bl + bh) - (al + ah)) / 2))
    out = [r[:] for r in body]
    for y in range(CELL):
        for x in range(CELL):
            if a[y][x]:
                out[y][x] = max(out[y][x], a[y][x])
    return out


def dotless_i(sheet):
    i = sheet.cell(G["i"])
    r = rows_used(i)
    # dot = rows from the top down to the first weak-only row (antialiasing gap)
    # (some fonts start the dot with a faint row: skip it first)
    y = r[0]
    while y < CELL and max(i[y]) <= 100:
        y += 1
    while y < CELL and max(i[y]) > 100:
        y += 1
    return rows_of(i, range(y + 1, CELL))


def build(sheet):
    c = sheet.cell
    e_top = rows_used(c(G["e"]))[0]
    acute = lower_accent(c(G["é"]), c(G["e"]))
    grave = lower_accent(c(G["à"]), c(G["a"]))
    circ = lower_accent(c(G["â"]), c(G["a"]))
    diaer = rows_of(c(G["¨"]), range(CELL))
    low_bottom = rows_used(acute)[-1]            # where the font puts a lowercase accent
    up_acute = rows_of(c(G["É"]), range(0, 2))   # capitals: accent on rows 0-1
    up_circ = rows_of(c(G["Ê"]), range(0, 2))
    up_grave = mirror(up_acute)
    acc = {("grave", 0): grave, ("circ", 0): circ, ("diaer", 0): diaer,
           ("grave", 1): up_grave, ("circ", 1): up_circ, ("diaer", 1): diaer}
    out = {}
    for ch, base, kind in NEW:
        if base.isupper():
            plain = c(G[base])
            r = rows_used(plain)
            body = rows_of(plain, range(r[0] + 1, CELL))     # like É: capital minus its top row
            out[ch] = combine(body, acc[(kind, 1)], 1)
        else:
            body = dotless_i(sheet) if base == "ı" else c(G[base])
            out[ch] = combine(body, acc[(kind, 0)], low_bottom)
    # short hyphen: the font's '-' is a long dash (drawn wider than its advance)
    dash = c(G["-"])
    l, r = bbox_x(dash)
    keep = max(2, round((r - l + 1) * 0.4))
    out["‐"] = [[v if l <= x < l + keep else 0 for x, v in enumerate(row)] for row in dash]
    return out


def preview(sheets_glyphs, path):
    import gim as g
    n = max(len(v) for v in sheets_glyphs)
    W, H = n * (CELL + 2), len(sheets_glyphs) * (CELL + 2)
    px = [(30, 30, 30, 255)] * (W * H)
    for r, glyphs in enumerate(sheets_glyphs):
        for k, gl in enumerate(glyphs):
            for y in range(CELL):
                for x in range(CELL):
                    a = gl[y][x]
                    px[(r * (CELL + 2) + y) * W + k * (CELL + 2) + x] = (a, a, a, 255)
    g.write_png(path, W, H, px, scale=4)
