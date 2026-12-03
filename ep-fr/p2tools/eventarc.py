"""Event script archive (cpk file 6000): read with gzip headers, rebuild like the EN patcher.

Layout: n pairs of u32 LE (start, end), then each member gzip-compressed at an
offset aligned to 0x800, end = start + aligned size. The same n pairs are written
into the EBOOT at TOC_OFFSET (file offset in the decrypted ELF).
"""
import struct
import zlib

TOC_OFFSET = 0x8C570C4 + 0xC0 - 0x8804000


def _parse_gzip(b):
    assert b[:3] == b"\x1f\x8b\x08", b[:4]
    flg, mtime, xfl, os_ = b[3], struct.unpack_from("<I", b, 4)[0], b[8], b[9]
    p = 10
    extra = name = comment = None
    if flg & 4:
        n = struct.unpack_from("<H", b, p)[0]
        extra = b[p + 2:p + 2 + n]
        p += 2 + n
    if flg & 8:
        e = b.index(b"\0", p)
        name = b[p:e]
        p = e + 1
    if flg & 16:
        e = b.index(b"\0", p)
        comment = b[p:e]
        p = e + 1
    if flg & 2:
        p += 2
    d = zlib.decompressobj(-15)
    data = d.decompress(b[p:])
    tail = d.unused_data
    crc, isize = struct.unpack_from("<II", tail, 0)
    assert crc == zlib.crc32(data) and isize == len(data) & 0xFFFFFFFF
    return dict(mtime=mtime, xfl=xfl, os=os_, extra=extra, name=name, comment=comment), data


def _make_gzip(h, data, level=6):
    flg = (4 if h["extra"] is not None else 0) | (8 if h["name"] is not None else 0) \
        | (16 if h["comment"] is not None else 0)
    out = bytearray(b"\x1f\x8b\x08" + bytes([flg]) + struct.pack("<I", h["mtime"]) + bytes([0, h["os"]]))
    if h["extra"] is not None:
        out += struct.pack("<H", len(h["extra"])) + h["extra"]
    if h["name"] is not None:
        out += h["name"] + b"\0"
    if h["comment"] is not None:
        out += h["comment"] + b"\0"
    c = zlib.compressobj(level, zlib.DEFLATED, -15)
    out += c.compress(data) + c.flush()
    out += struct.pack("<II", zlib.crc32(data), len(data) & 0xFFFFFFFF)
    return bytes(out)


def read(arc):
    """-> list of [name(str), header(dict), contents(bytes)] in archive order."""
    out, p = [], 0
    while True:
        start, end = struct.unpack_from("<II", arc, p)
        p += 8
        if start == 0:
            break
        h, data = _parse_gzip(arc[start:end])
        out.append([h["name"].decode("ascii"), h, data])
    return out


def write(members):
    """members as returned by read() -> (archive bytes, toc bytes)."""
    n = len(members)
    start = (8 * n + 0x7FF) & ~0x7FF
    if 8 * n == start:
        raise ValueError("no room for the terminating zero pair")
    arc = bytearray(start)
    toc = bytearray()
    ptr = start
    for i, (_name, h, data) in enumerate(members):
        g = _make_gzip(h, data)
        size = (len(g) + 0x7FF) & ~0x7FF
        arc += g + b"\0" * (size - len(g))
        struct.pack_into("<II", arc, 8 * i, ptr, ptr + size)
        toc += struct.pack("<II", ptr, ptr + size)
        ptr += size
    assert len(arc) == ptr
    return bytes(arc), bytes(toc)


def patch_eboot_toc(elf, toc):
    """Write the archive TOC into the decrypted EBOOT (must keep the same entry count)."""
    old = struct.unpack_from("<%dI" % (len(toc) // 4), elf, TOC_OFFSET)
    assert all(old[i] <= old[i + 1] for i in range(len(old) - 1)) and old[0] == 4096, "unexpected TOC in EBOOT"
    out = bytearray(elf)
    out[TOC_OFFSET:TOC_OFFSET + len(toc)] = toc
    return bytes(out)
