"""French text in the images the EN patch translated (cpk GIM sheets).

The game reads these sheets by sub-rectangles set by the EN patch, so every French
word is drawn inside the rectangle of the English word it replaces: same row band,
squeezed horizontally when longer, colour taken from the English word, then mapped
back onto the image's own palette (palette and rectangles unchanged, no code touched).

Specs: tools/ep_fr_img/<cpkfile>_<gim index>.txt
  # comment
  font FILE SIZE_MODE        optional: font file in C:/Windows/Fonts (default segoeuib.ttf);
                             SIZE_MODE 'hg' (default: band = ascender..descender) or 'caps' (band = capitals)
  R.W[-W2] | TEXT            row R, words W..W2 of tools/img_words segmentation (gap 3) -> TEXT
  R.W[-W2] | =               keep the English word
  box X0 Y0 X1 Y1 | TEXT     explicit rectangle (inclusive)

usage:
  python fr_images.py show CPKFILE K OUT.png      numbered word boxes (x4)
  python fr_images.py build WORK                   all specs -> WORK/fr/cpk/<file> (from WORK/en/cpk)
  python fr_images.py preview WORK OUTDIR          EN/FR side by side for every spec
Needs Pillow (not run with -I's isolation issues: plain python).
"""
import os
import re
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:   # the launcher reports it (missing-pillow)
    Image = None

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gim  # noqa: E402

SPEC_DIR = os.path.join(HERE, "..", "images")   # ep-fr/images (tools/ep_fr_img of the translation work)
FONTS = os.path.join(os.environ.get("WINDIR", "C:/Windows"), "Fonts")


def offsets(d):
    return [m.start() for m in re.finditer(re.escape(gim.MAGIC), d)]


def palette(d, at):
    g = gim.parse(d, at)
    pl = g["palette"]
    import struct
    pbits = 32 if pl["fmt"] == 3 else 16
    n = pl["w"] * max(pl["h"], 1)
    return [gim._color(pl["fmt"], struct.unpack_from("<I" if pbits == 32 else "<H", d, pl["data"] + k * pbits // 8)[0])
            for k in range(n)]


def to_image(d, at):
    w, h, px, _ = gim.decode(d, at)
    im = Image.new("RGBA", (w, h))
    im.putdata(px)
    return im


def write_image(d, at, im):
    """Indexed GIM (4 or 8 bpp): each pixel -> nearest palette colour (premultiplied RGBA distance)."""
    g = gim.parse(d, at)["image"]
    fmt, w, h = g["fmt"], g["w"], g["h"]
    assert fmt in (4, 5), fmt
    pal = palette(d, at)
    n = 16 if fmt == 4 else 256
    pal = pal[:n]

    def pm(c):
        a = c[3] / 255
        return (c[0] * a, c[1] * a, c[2] * a, c[3])
    ppm = [pm(c) for c in pal]
    cache = {}

    def near(c):
        if c not in cache:
            p = pm(c)
            cache[c] = min(range(len(ppm)), key=lambda i: sum((p[j] - ppm[i][j]) ** 2 for j in range(4)))
        return cache[c]
    bits = 4 if fmt == 4 else 8
    w_bytes = ((w * bits + 7) // 8 + 15) // 16 * 16
    hh = (h + 7) // 8 * 8
    orig = d[g["data"]: g["data"] + w_bytes * hh]
    raw = bytearray(gim._unswizzle(orig, w_bytes, hh) if g["order"] == 1 else orig)
    px = list(im.get_flattened_data())
    for y in range(h):
        for x in range(w):
            v = near(px[y * w + x])
            if bits == 8:
                raw[y * w_bytes + x] = v
            else:
                o = y * w_bytes + x // 2
                raw[o] = (raw[o] & 0x0F) | (v << 4) if x & 1 else (raw[o] & 0xF0) | v
    if g["order"] == 1:
        raw = gim._swizzle(bytes(raw), w_bytes, hh)
    out = bytearray(d)
    out[g["data"]: g["data"] + len(raw)] = raw
    return bytes(out)


def words(im, gap=3, thr=40):
    """[((y0, y1), [(x0, x1), ...]), ...] row bands, then words split on column gaps > gap."""
    W, H = im.size
    a = im.split()[3].load()
    rows = [y for y in range(H) if any(a[x, y] > thr for x in range(W))]
    bands, start, prev = [], None, None
    for y in rows:
        if start is None:
            start = y
        elif y != prev + 1:
            bands.append((start, prev))
            start = y
        prev = y
    if start is not None:
        bands.append((start, prev))
    out = []
    for y0, y1 in bands:
        cols = [x for x in range(W) if any(a[x, y] > thr for y in range(y0, y1 + 1))]
        ws, s, p = [], None, None
        for x in cols:
            if s is None:
                s = x
            elif x - p > gap:
                ws.append((s, p))
                s = x
            p = x
        if s is not None:
            ws.append((s, p))
        out.append(((y0, y1), ws))
    return out


def show(d, at, path, scale=4):
    im = to_image(d, at)
    big = Image.new("RGBA", im.size, (90, 0, 90, 255))
    big.alpha_composite(im)
    big = big.resize((im.size[0] * scale, im.size[1] * scale), Image.NEAREST)
    dr = ImageDraw.Draw(big)
    for r, ((y0, y1), ws) in enumerate(words(im)):
        for k, (x0, x1) in enumerate(ws):
            dr.rectangle([x0 * scale, y0 * scale, (x1 + 1) * scale - 1, (y1 + 1) * scale - 1], outline=(0, 255, 0, 255))
            dr.text((x0 * scale + 1, y0 * scale - 1), f"{r}.{k}", fill=(255, 255, 0, 255))
    big.save(path)


def two_colors(region):
    """(fill, outline) of an outlined label: brightest and darkest frequent opaque colours."""
    from collections import Counter
    px = [c for c in region.get_flattened_data() if c[3] > 200]
    common = [c for c, n in Counter(px).most_common(8)]
    lum = lambda c: c[0] * 3 + c[1] * 6 + c[2]
    return max(common, key=lum), min(common, key=lum)


def ink_color(region):
    """Most opaque colour of the English word (flat-coloured labels)."""
    px = [c for c in region.get_flattened_data() if c[3] > 200]
    if not px:
        px = [max(region.get_flattened_data(), key=lambda c: c[3])]
    from collections import Counter
    return Counter(px).most_common(1)[0][0]


def load_font(path, size):
    """path may end with @Variation_Name (variable fonts, e.g. bahnschrift.ttf@Bold_Condensed)."""
    path, _, var = path.partition("@")
    f = ImageFont.truetype(path, size)
    if var:
        f.set_variation_by_name(var.replace("_", " "))
    return f


def render(text, font_path, band_h, mode, color, max_w, stroke=None):
    """Text image with ink exactly band_h high (mode hg) or caps = band_h (mode caps).
    stroke: colour of a 1-pixel outline (outlined labels), the band then includes it."""
    ref = "Hg" if mode == "hg" else "H"
    inner = band_h - (2 if stroke else 0)
    size = inner * 2
    for _ in range(3):
        f = load_font(font_path, size)
        bb = f.getbbox(ref)
        size = max(4, round(size * inner / (bb[3] - bb[1])))
    big = 8
    sw = big if stroke else 0
    f = load_font(font_path, size * big)
    rb = f.getbbox(ref)
    tb = f.getbbox(text, stroke_width=sw)
    W = tb[2] - tb[0] + 2 * big
    H = (rb[3] - rb[1] + 2 * sw) if mode == "hg" else round((rb[3] - rb[1]) * 1.3 + 2 * sw)
    pad = 0      # room above the band for the accent of a capital (É, À...)
    if any(c in "ÉÈÊÀÂÎÔÛÇ" for c in text):
        pad = round((rb[1] - f.getbbox("É")[1]) / big) * big
    canvas = Image.new("RGBA", (W, H + pad), color[:3] + (0,))
    ImageDraw.Draw(canvas).text((big - tb[0], -rb[1] + sw + pad), text, font=f, fill=color,
                                stroke_width=sw, stroke_fill=stroke)
    w = min(max(1, round(W / big)), max_w)
    h = band_h if mode == "hg" else round(band_h * 1.3)
    out = canvas.resize((w, h + pad // big), Image.LANCZOS)
    out.info["pad"] = pad // big
    return out


def load_spec(path):
    font, mode, items, caps = os.path.join(FONTS, "segoeuib.ttf"), "hg", [], set()
    global OUTLINE
    OUTLINE = False
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if not line.strip() or line.startswith("#"):
            continue
        if line.strip() == "outline":
            OUTLINE = True
            continue
        m = re.match(r"caps\s+([\d\s]+)$", line)
        if m:
            caps |= {int(x) for x in m.group(1).split()}
            continue
        m = re.match(r"font\s+(\S+)(?:\s+(hg|caps))?\s*$", line)
        if m:
            font = os.path.join(FONTS, m.group(1))
            mode = m.group(2) or mode
            continue
        if line.startswith("erase "):
            items.append((line, None))
            continue
        ref, text = [x.strip() for x in line.split("|", 1)]
        items.append((ref, text))
    return font, mode, items, caps


def apply(d, at, spec):
    font, mode0, items, caps = load_spec(spec)
    im = to_image(d, at)
    ws = words(im)
    out = im.copy()
    for ref, text in items:
        if text == "=":
            continue
        if ref.startswith("erase "):
            erase(out, ref.split()[1:])
            continue
        if ref.startswith("text "):
            draw_text(out, ref.split()[1:], text, font)
            continue
        m = re.fullmatch(r"(\d+)\.(\d+)(?:-(\d+))?", ref)
        mode = mode0
        if m:
            (y0, y1), row = ws[int(m.group(1))]
            if int(m.group(1)) in caps:
                mode = "caps"
            x0, x1 = row[int(m.group(2))][0], row[int(m.group(3) or m.group(2))][1]
        else:
            x0, y0, x1, y1 = map(int, ref.split()[1:5])
            if ref.split()[5:] == ["caps"]:
                mode = "caps"
        region = im.crop((x0, y0, x1 + 1, y1 + 1))
        stroke = None
        if OUTLINE:
            col, stroke = two_colors(region)
        else:
            col = ink_color(region)
        clear = Image.new("RGBA", (x1 - x0 + 1, y1 - y0 + 1), (0, 0, 0, 0))
        out.paste(clear, (x0, y0))
        t = render(text, font, y1 - y0 + 1, mode, col, x1 - x0 + 1, stroke)
        top = y0 - t.info.get("pad", 0)
        layer = Image.new("RGBA", out.size, (0, 0, 0, 0))
        layer.paste(t, (x0, top))
        # keep inside the band
        layer = layer.crop((0, 0, out.size[0], out.size[1]))
        mask = Image.new("L", out.size, 0)
        below = y1 + 1 + (3 if mode == "caps" else 0)   # caps rows: room for descenders
        mask.paste(255, (x0, max(0, top), x1 + 1, min(below, out.size[1])))
        clipped = Image.new("RGBA", out.size, (0, 0, 0, 0))
        clipped.paste(layer, (0, 0), mask)
        out.alpha_composite(clipped)
    return out


def erase(im, args):
    """erase X0 Y0 X1 Y1 [black|clear|mode|interp|light|RRGGBBAA]: interp (dark text) / light (light text) rebuild
    the background along each row from the pixels near the row's background level."""
    x0, y0, x1, y1 = map(int, args[:4])
    how = args[4] if len(args) > 4 else "interp"
    px = im.load()
    for y in range(y0, y1 + 1):
        if re.fullmatch(r"[0-9A-Fa-f]{8}", how):     # flat RGBA fill
            for x in range(x0, x1 + 1):
                px[x, y] = tuple(int(how[i:i + 2], 16) for i in (0, 2, 4, 6))
            continue
        if how == "mode":     # fill with the rect's most common colour (box interiors)
            if y == y0:
                from collections import Counter
                fill = Counter(im.crop((x0, y0, x1 + 1, y1 + 1)).get_flattened_data()).most_common(1)[0][0]
            for x in range(x0, x1 + 1):
                px[x, y] = fill
            continue
        if how in ("black", "clear"):
            for x in range(x0, x1 + 1):
                px[x, y] = (0, 0, 0, 255 if how == "black" else 0)
            continue
        row = [px[x, y] for x in range(x0, x1 + 1)]
        lum = [c[0] * 3 + c[1] * 6 + c[2] for c in row]
        srt = sorted(lum)
        if how == "light":     # light text on a darker background
            ref = srt[len(srt) * 15 // 100]
            bad = [v > ref + 200 for v in lum]
        else:                  # dark text (default 'interp')
            ref = srt[len(srt) * 85 // 100]
            bad = [v < ref - 200 for v in lum]
        bad = [bad[i] or (i > 0 and bad[i - 1]) or (i + 1 < len(bad) and bad[i + 1]) for i in range(len(bad))]
        good = [i for i, b in enumerate(bad) if not b]
        if not good:
            continue
        for i, b in enumerate(bad):
            if not b:
                continue
            lo = max((g for g in good if g < i), default=None)
            hi = min((g for g in good if g > i), default=None)
            if lo is None or hi is None:
                c = row[lo if hi is None else hi]
            else:
                f = (i - lo) / (hi - lo)
                c = tuple(round(row[lo][k] * (1 - f) + row[hi][k] * f) for k in range(4))
            px[x0 + i, y] = c


def draw_text(im, args, text, font_path):
    """text X0 Y0 X1 Y1 SIZE ALIGN RRGGBB [STROKE]: one line at pixel size SIZE, squeezed to the box width."""
    x0, y0, x1, y1, size = map(int, args[:5])
    align, col = args[5], args[6]
    hexc = lambda s: tuple(int(s[i:i + 2], 16) for i in (0, 2, 4)) + (255,)
    color = hexc(col)
    stroke = hexc(args[7]) if len(args) > 7 else None
    big = 8
    sw = big if stroke else 0
    f = load_font(font_path, size * big)
    tb = f.getbbox(text, stroke_width=sw)
    asc, desc = f.getmetrics()
    W, H = tb[2] - tb[0] + 2 * big, asc + desc + 2 * sw
    canvas = Image.new("RGBA", (W, H), color[:3] + (0,))
    ImageDraw.Draw(canvas).text((big - tb[0], sw), text, font=f, fill=color, stroke_width=sw, stroke_fill=stroke)
    w = min(round(W / big), x1 - x0 + 1)
    h = round(H / big)
    t = canvas.resize((w, h), Image.LANCZOS)
    if align == "s":     # staggered: first letter high, the others lower (status ailment cells)
        drop = max(3, (y1 - y0 + 1) - h)
        parts = []
        for i, ch in enumerate(text):
            g = load_font(font_path, size * big)
            bb = g.getbbox(ch)
            c = Image.new("RGBA", (bb[2] - bb[0] + big, H), color[:3] + (0,))
            ImageDraw.Draw(c).text((-bb[0], 0), ch, font=g, fill=color)
            parts.append((c, 0 if i == 0 else drop * big))
        W2 = sum(c.width for c, _ in parts)
        strip = Image.new("RGBA", (W2, H + drop * big), color[:3] + (0,))
        xx = 0
        for c, dy in parts:
            strip.alpha_composite(c, (xx, dy))
            xx += c.width
        w = min(round(W2 / big), x1 - x0 + 1)
        t = strip.resize((w, round(strip.height / big)), Image.LANCZOS)
        im.alpha_composite(t, ((x0 + x1 + 1 - w) // 2, y0))
        return
    x = x0 if align == "l" else (x0 + x1 + 1 - w) // 2 if align == "c" else x1 + 1 - w
    y = y0 + (y1 - y0 + 1 - h) // 2
    im.alpha_composite(t, (x, y))


def specs():
    for fn in sorted(os.listdir(SPEC_DIR)):
        m = re.fullmatch(r"(.+)_(\d+)\.txt", fn)
        if m:
            yield m.group(1), int(m.group(2)), os.path.join(SPEC_DIR, fn)


def build_files(get_en, get_base):
    """Launcher build: every spec, drawn from the English file (get_en(name)) into get_base(name)
    (the file as it is so far, e.g. syscg with the French glyphs). -> {name: new bytes}."""
    files = {}
    for f, k, sp in specs():
        files.setdefault(f, []).append((k, sp))
    out = {}
    for f, lst in files.items():
        d = get_base(f)
        try:
            en = get_en(f)
        except KeyError:      # file left alone by the English patch (2_edit, 11001_kiyaku): Japanese one
            en = d
        for k, sp in lst:
            d = write_image(d, offsets(d)[k], apply(en, offsets(en)[k], sp))
        out[f] = d
    return out


def fonts_missing():
    names = {"segoeuib.ttf"}
    for _, _, sp in specs():
        for line in open(sp, encoding="utf-8"):
            m = re.match(r"font\s+(\S+)", line)
            if m:
                names.add(m.group(1).partition("@")[0])
    return sorted(n for n in names if not os.path.exists(os.path.join(FONTS, n)))


def source(work, f):
    """The English file, or the Japanese one for files the English patch left alone."""
    p = os.path.join(work, "en", "cpk", f)
    return p if os.path.exists(p) else os.path.join(work, "jp", "cpk", f)


def main():
    cmd = sys.argv[1]
    if cmd == "show":
        f, k, outp = sys.argv[2], int(sys.argv[3]), sys.argv[4]
        d = open(source(os.path.join(HERE, "..", "work"), f), "rb").read()
        show(d, offsets(d)[k], outp)
    elif cmd in ("build", "preview"):
        work = sys.argv[2]
        files = {}
        for f, k, sp in specs():
            files.setdefault(f, []).append((k, sp))
        for f, lst in files.items():
            src = os.path.join(work, "fr", "cpk", f)
            if not os.path.exists(src) or cmd == "preview":
                src = source(work, f)
            d = open(src, "rb").read()
            en = open(source(work, f), "rb").read()
            for k, sp in lst:
                at = offsets(en)[k]
                fr = apply(en, at, sp)
                if cmd == "preview":
                    a = to_image(en, at)
                    d2 = write_image(en, at, fr)
                    b = to_image(d2, at)
                    W, H = a.size
                    c = Image.new("RGBA", (W, H * 2 + 2), (90, 0, 90, 255))
                    c.alpha_composite(a, (0, 0))
                    c.alpha_composite(b, (0, H + 2))
                    c = c.resize((W * 3, (H * 2 + 2) * 3), Image.NEAREST)
                    c.save(os.path.join(sys.argv[3], f"{f}_{k}.png"))
                else:
                    d = write_image(d, offsets(d)[k], fr)
            if cmd == "build":
                os.makedirs(os.path.join(work, "fr", "cpk"), exist_ok=True)
                open(os.path.join(work, "fr", "cpk", f), "wb").write(d)
                print("written", f, [k for k, _ in lst])


if __name__ == "__main__":
    main()
