"""Builds launcher/assets/fonts/P2Symbols.ttf: arrows and PlayStation face-button shapes.

The OFL fonts used by the launcher have no arrows (U+2190-2193) and no ✕ ○ □ △, so the
launcher adds this font as the last fallback. Drawn from simple polygons: no third-party
outline, released with the launcher under the MIT licence.

Usage: python tools/make_symbols_font.py launcher/assets/fonts/P2Symbols.ttf
"""
import math
import sys

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

UPM = 1000
ADV = 900
ASC, DESC = 900, -200
MID = 330  # vertical centre of the symbols, about the x-height middle


def poly(pen, pts):
    pen.moveTo(pts[0])
    for p in pts[1:]:
        pen.lineTo(p)
    pen.closePath()


def rot(pts, deg, c=(ADV / 2, MID)):
    a = math.radians(deg)
    out = []
    for x, y in pts:
        dx, dy = x - c[0], y - c[1]
        out.append((round(c[0] + dx * math.cos(a) - dy * math.sin(a)), round(c[1] + dx * math.sin(a) + dy * math.cos(a))))
    return out


def arrow(deg):
    # arrow pointing right, rotated; clockwise outer contour (TrueType)
    cx, cy = ADV / 2, MID
    pts = [(cx - 300, cy - 70), (cx - 300, cy + 70), (cx + 20, cy + 70), (cx + 20, cy + 240), (cx + 320, cy),
           (cx + 20, cy - 240), (cx + 20, cy - 70)]
    return [rot(pts, deg)]


def ring(r_out, r_in, n=48):
    cx, cy = ADV / 2, MID
    outer = [(round(cx + r_out * math.cos(-2 * math.pi * i / n)), round(cy + r_out * math.sin(-2 * math.pi * i / n))) for i in range(n)]
    inner = [(round(cx + r_in * math.cos(2 * math.pi * i / n)), round(cy + r_in * math.sin(2 * math.pi * i / n))) for i in range(n)]
    return [outer, inner]


def square():
    cx, cy, a, b = ADV / 2, MID, 300, 210
    return [[(cx - a, cy - a), (cx - a, cy + a), (cx + a, cy + a), (cx + a, cy - a)],
            [(cx - b, cy - b), (cx + b, cy - b), (cx + b, cy + b), (cx - b, cy + b)]]


def triangle():
    cx, cy = ADV / 2, MID
    o = [(cx - 330, cy - 260), (cx, cy + 320), (cx + 330, cy - 260)]
    i = [(cx - 190, cy - 180), (cx + 190, cy - 180), (cx, cy + 155)]
    return [o, i]


def cross():
    cx, cy, w, l = ADV / 2, MID, 62, 320
    bar = [(cx - l, cy - w), (cx - l, cy + w), (cx + l, cy + w), (cx + l, cy - w)]
    # one 12-point contour (plus shape rotated 45°)
    plus = [(cx - w, cy - l), (cx - w, cy - w), (cx - l, cy - w), (cx - l, cy + w), (cx - w, cy + w), (cx - w, cy + l),
            (cx + w, cy + l), (cx + w, cy + w), (cx + l, cy + w), (cx + l, cy - w), (cx + w, cy - w), (cx + w, cy - l)]
    del bar
    return [rot(plus, 45)]


GLYPHS = {
    "uni2190": (0x2190, arrow(180)),
    "uni2191": (0x2191, arrow(90)),
    "uni2192": (0x2192, arrow(0)),
    "uni2193": (0x2193, arrow(270)),
    "uni2715": (0x2715, cross()),
    "uni25CB": (0x25CB, ring(320, 225)),
    "uni25A1": (0x25A1, square()),
    "uni25B3": (0x25B3, triangle()),
}


def main():
    out = sys.argv[1]
    order = [".notdef"] + list(GLYPHS)
    fb = FontBuilder(UPM, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap({cp: name for name, (cp, _) in GLYPHS.items()})
    glyphs = {".notdef": TTGlyphPen(None).glyph()}
    for name, (_, contours) in GLYPHS.items():
        pen = TTGlyphPen(None)
        for c in contours:
            poly(pen, c)
        glyphs[name] = pen.glyph()
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({n: (ADV if n != ".notdef" else 500, 0) for n in order})
    fb.setupHorizontalHeader(ascent=ASC, descent=DESC)
    fb.setupNameTable({"familyName": "P2 Symbols", "styleName": "Regular"})
    fb.setupOS2(sTypoAscender=ASC, sTypoDescender=DESC, usWinAscent=ASC, usWinDescent=-DESC)
    fb.setupPost()
    fb.save(out)
    print(out)


if __name__ == "__main__":
    main()
