"""Minimal PSP GIM decoder/encoder (MIG.00.1PSP) + PNG writer."""
import struct
import zlib

MAGIC = b"MIG.00.1PSP\0"


def _chunks(d, start, end):
    p = start
    while p + 16 <= end:
        cid, _, size, nxt, data_off = struct.unpack_from("<HHIII", d, p)
        yield p, cid, size, nxt, data_off
        if nxt == 0:
            break
        p += nxt


def parse(d, at=0):
    """Return list of dicts for image/palette blocks of the GIM at `at`."""
    assert d[at:at + 12] == MAGIC
    out = {}

    def walk(start, end):
        for p, cid, size, nxt, data_off in _chunks(d, start, end):
            if cid in (0x02, 0x03):            # root / picture
                walk(p + data_off, p + size)
            elif cid in (0x04, 0x05):           # image / palette
                h = p + data_off
                (hlen, _r, fmt, order, w, hgt, bpp, pw, ph) = struct.unpack_from("<HHHHHHHHH", d, h)
                plane_off = struct.unpack_from("<I", d, h + 0x1C)[0]
                out["image" if cid == 4 else "palette"] = dict(
                    fmt=fmt, order=order, w=w, h=hgt, bpp=bpp, pw=pw, ph=ph,
                    data=h + plane_off, end=p + size, chunk=p)
    walk(at + 16, len(d))
    return out


def _unswizzle(buf, w_bytes, h):
    out = bytearray(len(buf))
    rowblocks = w_bytes // 16
    src = 0
    for by in range((h + 7) // 8):
        for bx in range(rowblocks):
            for y in range(8):
                yy = by * 8 + y
                if yy >= h:
                    src += 16
                    continue
                dst = yy * w_bytes + bx * 16
                out[dst:dst + 16] = buf[src:src + 16]
                src += 16
    return bytes(out)


def _color(fmt, v):
    if fmt == 3:   # 8888
        return (v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF, v >> 24)
    if fmt == 2:   # 4444
        return tuple(((v >> s) & 0xF) * 17 for s in (0, 4, 8, 12))
    if fmt == 1:   # 5551
        return (((v) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, ((v >> 10) & 31) * 255 // 31, 255 if v >> 15 else 0)
    if fmt == 0:   # 565
        return (((v) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, ((v >> 11) & 31) * 255 // 31, 255)
    raise ValueError(fmt)


def decode(d, at=0):
    """-> (width, height, list of RGBA tuples, info)"""
    g = parse(d, at)
    im = g["image"]
    w, h, fmt = im["w"], im["h"], im["fmt"]
    bits = {0: 16, 1: 16, 2: 16, 3: 32, 4: 4, 5: 8}[fmt]
    w_bytes = ((w * bits + 7) // 8 + 15) // 16 * 16   # pitch aligned to 16 bytes
    hh = (h + 7) // 8 * 8
    raw = d[im["data"]: im["data"] + w_bytes * hh]
    if im["order"] == 1:
        raw = _unswizzle(raw, w_bytes, hh)
    pal = None
    if fmt in (4, 5):
        pl = g["palette"]
        pbits = 32 if pl["fmt"] == 3 else 16
        n = pl["w"] * max(pl["h"], 1)
        pal = []
        for k in range(n):
            o = pl["data"] + k * pbits // 8
            v = struct.unpack_from("<I" if pbits == 32 else "<H", d, o)[0]
            pal.append(_color(pl["fmt"], v))
    px = []
    for y in range(h):
        row = raw[y * w_bytes:(y + 1) * w_bytes]
        for x in range(w):
            if fmt == 4:
                b = row[x // 2]
                px.append(pal[(b >> 4) if x & 1 else (b & 15)])
            elif fmt == 5:
                px.append(pal[row[x]])
            elif fmt == 3:
                px.append(_color(3, struct.unpack_from("<I", row, x * 4)[0]))
            else:
                px.append(_color(fmt, struct.unpack_from("<H", row, x * 2)[0]))
    return w, h, px, im


def write_png(path, w, h, px, scale=1):
    rows = []
    for y in range(h * scale):
        r = bytearray(b"\0")
        for x in range(w * scale):
            r += bytes(px[(y // scale) * w + x // scale])
        rows.append(bytes(r))

    def chunk(t, b):
        c = struct.pack(">I", len(b)) + t + b
        return c + struct.pack(">I", zlib.crc32(t + b) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def _swizzle(buf, w_bytes, h):
    out = bytearray(len(buf))
    rowblocks = w_bytes // 16
    dst = 0
    for by in range((h + 7) // 8):
        for bx in range(rowblocks):
            for y in range(8):
                yy = by * 8 + y
                if yy < h:
                    src = yy * w_bytes + bx * 16
                    out[dst:dst + 16] = buf[src:src + 16]
                dst += 16
    return bytes(out)


def read_indices(d, at=0):
    """4bpp images only -> (w, h, list of palette indices, info)"""
    im = parse(d, at)["image"]
    assert im["fmt"] == 4
    w, h = im["w"], im["h"]
    w_bytes = ((w * 4 + 7) // 8 + 15) // 16 * 16
    hh = (h + 7) // 8 * 8
    raw = d[im["data"]: im["data"] + w_bytes * hh]
    if im["order"] == 1:
        raw = _unswizzle(raw, w_bytes, hh)
    idx = []
    for y in range(h):
        row = raw[y * w_bytes:(y + 1) * w_bytes]
        for x in range(w):
            b = row[x // 2]
            idx.append((b >> 4) if x & 1 else (b & 15))
    return w, h, idx, im


def write_indices(d, at, idx):
    """Return a copy of d with the 4bpp image at `at` replaced by idx."""
    im = parse(d, at)["image"]
    w, h = im["w"], im["h"]
    w_bytes = ((w * 4 + 7) // 8 + 15) // 16 * 16
    hh = (h + 7) // 8 * 8
    orig = d[im["data"]: im["data"] + w_bytes * hh]
    raw = bytearray(_unswizzle(orig, w_bytes, hh) if im["order"] == 1 else orig)  # keeps padding bytes
    for y in range(h):
        for x in range(w):
            v = idx[y * w + x] & 15
            o = y * w_bytes + x // 2
            raw[o] = (raw[o] & 0x0F) | (v << 4) if x & 1 else (raw[o] & 0xF0) | v
    if im["order"] == 1:
        raw = _swizzle(bytes(raw), w_bytes, hh)
    out = bytearray(d)
    out[im["data"]: im["data"] + len(raw)] = raw
    return bytes(out)
