"""Persona 2 EP (PSP, NPJH-50581) file-format helpers.

Pure-Python re-implementation of what sayucchin's English patcher does
(ISO9660 read, CRI CPK + CRILAYLA, gzip event archive, VCDIFF/xdelta3 decode),
so the patch can be applied and inspected without running third-party code.
"""
import gzip
import io
import struct
import zlib

SECTOR = 2048


# ---------------------------------------------------------------- ISO9660
class ISO:
    def __init__(self, path):
        self.f = open(path, "rb")
        pvd = self._read(16 * SECTOR, SECTOR)
        assert pvd[1:6] == b"CD001", "not an ISO9660 image"
        self.root = self._dirent(pvd[156:156 + 34])

    def _read(self, off, n):
        self.f.seek(off)
        return self.f.read(n)

    @staticmethod
    def _dirent(b):
        lba = struct.unpack_from("<I", b, 2)[0]
        size = struct.unpack_from("<I", b, 10)[0]
        flags = b[25]
        nlen = b[32]
        name = b[33:33 + nlen].decode("ascii", "replace").split(";")[0]
        return {"lba": lba, "size": size, "dir": bool(flags & 2), "name": name}

    def listdir(self, ent):
        data = self._read(ent["lba"] * SECTOR, ent["size"])
        out, pos = [], 0
        while pos < len(data):
            ln = data[pos]
            if ln == 0:
                pos = (pos // SECTOR + 1) * SECTOR
                continue
            e = self._dirent(data[pos:pos + ln])
            if data[pos + 32] == 1 and data[pos + 33] in (0, 1):
                pos += ln
                continue
            out.append(e)
            pos += ln
        return out

    def find(self, path):
        ent = self.root
        for part in [p for p in path.replace("\\", "/").split("/") if p]:
            match = [e for e in self.listdir(ent) if e["name"].upper() == part.upper()]
            if not match:
                raise FileNotFoundError(path)
            ent = match[0]
        return ent

    def walk(self, ent=None, prefix=""):
        ent = ent or self.root
        for e in self.listdir(ent):
            p = prefix + "/" + e["name"]
            if e["dir"]:
                yield from self.walk(e, p)
            else:
                yield p, e

    def read_file(self, path):
        e = self.find(path)
        return self._read(e["lba"] * SECTOR, e["size"])

    def open_at(self, path):
        e = self.find(path)
        return e["lba"] * SECTOR, e["size"]


# ---------------------------------------------------------------- CRI @UTF
def _utf_table(buf):
    assert buf[:4] == b"@UTF", buf[:4]
    (size, rows_off, str_off, data_off, name_off, ncol, row_len, nrows) = struct.unpack_from(
        ">IIIIIHHI", buf, 4)
    base = 8
    rows_off += base; str_off += base; data_off += base

    def cstr(off):
        o = str_off + off
        return buf[o:buf.index(b"\0", o)].decode("ascii", "replace")

    def val(t, pos):
        if t in (0, 1): return buf[pos], 1
        if t in (2, 3): return struct.unpack_from(">H", buf, pos)[0], 2
        if t in (4, 5): return struct.unpack_from(">I", buf, pos)[0], 4
        if t in (6, 7): return struct.unpack_from(">Q", buf, pos)[0], 8
        if t == 8: return struct.unpack_from(">f", buf, pos)[0], 4
        if t == 10: return cstr(struct.unpack_from(">I", buf, pos)[0]), 4
        if t == 11:
            o, n = struct.unpack_from(">II", buf, pos)
            return bytes(buf[data_off + o:data_off + o + n]), 8
        raise ValueError(t)

    cols, pos = [], 32
    for _ in range(ncol):
        flags = buf[pos]; pos += 1
        name = cstr(struct.unpack_from(">I", buf, pos)[0]); pos += 4
        storage, t = flags >> 4, flags & 0xF
        const = None
        if storage == 3:
            const, n = val(t, pos); pos += n
        cols.append((name, storage, t, const))
    rows = []
    for r in range(nrows):
        p = rows_off + r * row_len
        row = {}
        for name, storage, t, const in cols:
            if storage == 5:
                row[name], n = val(t, p); p += n
            elif storage == 3:
                row[name] = const
            else:
                row[name] = None
        rows.append(row)
    return rows


def crilayla_decompress(src):
    assert src[:8] == b"CRILAYLA"
    uncomp, hdr_off = struct.unpack_from("<II", src, 8)
    out = bytearray(uncomp + 0x100)
    out[:0x100] = src[hdr_off + 0x10:hdr_off + 0x110]
    in_end = len(src) - 0x100 - 1
    pos, bitpool, bits_left = in_end, 0, 0
    out_end = 0x100 + uncomp - 1
    written = 0

    def getbits(n):
        nonlocal pos, bitpool, bits_left
        v = 0
        produced = 0
        while produced < n:
            if bits_left == 0:
                bitpool = src[pos]; bits_left = 8; pos -= 1
            take = min(bits_left, n - produced)
            v <<= take
            v |= (bitpool >> (bits_left - take)) & ((1 << take) - 1)
            bits_left -= take
            produced += take
        return v

    vle = (2, 3, 5, 8)
    while written < uncomp:
        if getbits(1):
            backref = out_end - written + getbits(13) + 3
            length = 3
            lvl = 0
            while True:
                b = getbits(vle[lvl]) if lvl < 4 else getbits(8)
                length += b
                if lvl < 3:
                    if b != (1 << vle[lvl]) - 1:
                        break
                    lvl += 1
                else:
                    if b != 0xFF:
                        break
                    lvl = 4
            for _ in range(length):
                out[out_end - written] = out[backref]
                backref -= 1
                written += 1
        else:
            out[out_end - written] = getbits(8)
            written += 1
    return bytes(out)


def cpk_files(f, base=0):
    """Yield (id, name, bytes) for every file of a CPK starting at `base` in f."""
    def packet(off, tag):
        f.seek(base + off)
        h = f.read(16)
        assert h[:4] == tag, (h[:4], tag)
        size = struct.unpack_from("<Q", h, 8)[0]
        return _utf_table(f.read(size))

    hdr = packet(0, b"CPK ")[0]
    toc = packet(hdr["TocOffset"], b"TOC ")
    content = hdr["TocOffset"]
    for row in toc:
        f.seek(base + content + row["FileOffset"])
        data = f.read(row["FileSize"])
        if row["ExtractSize"] != row["FileSize"]:
            data = crilayla_decompress(data)
        yield row["ID"], row["FileName"], data


# ---------------------------------------------------------------- events
def event_archive(data):
    """cpk file 6000: list of (name, contents) gzip members."""
    out, p = [], 0
    while True:
        start, end = struct.unpack_from("<II", data, p); p += 8
        if start == 0:
            break
        member = data[start:end]
        name = _gzip_name(member)
        out.append((name, gzip.decompress(member)))
    return out


def _gzip_name(b):
    flg = b[3]
    p = 10
    if flg & 4:
        p += 2 + struct.unpack_from("<H", b, p)[0]
    if flg & 8:
        return b[p:b.index(b"\0", p)].decode("ascii")
    return None


# ---------------------------------------------------------------- VCDIFF
def _build_code_table():
    t = []
    t.append((3, 0, 0, 0, 0, 0))  # RUN
    for s in range(18):
        t.append((1, s, 0, 0, 0, 0))  # ADD size s
    for mode in range(9):
        t.append((0, 0, 0, 2, 0, mode))
        for s in range(4, 19):
            t.append((0, 0, 0, 2, s, mode))
    for mode in range(6):
        for a in range(1, 5):
            for c in range(4, 7):
                t.append((1, a, 0, 2, c, mode))
    for mode in range(6, 9):
        for a in range(1, 5):
            t.append((1, a, 0, 2, 4, mode))
    for mode in range(9):
        t.append((2, 4, mode, 1, 1, 0))
    # entries: (type1,size1,mode1,type2,size2,mode2) ; types 0 NOOP 1 ADD 2 RUN 3 COPY
    fixed = []
    for e in t:
        fixed.append(e)
    return fixed


def _code_table():
    # RFC 3284 default table, built explicitly (types: 0 NOOP,1 ADD,2 RUN,3 COPY)
    tbl = [None] * 256
    i = 0
    tbl[i] = ((2, 0, 0), (0, 0, 0)); i += 1
    for s in range(0, 18):
        tbl[i] = ((1, s, 0), (0, 0, 0)); i += 1
    for mode in range(9):
        tbl[i] = ((3, 0, mode), (0, 0, 0)); i += 1
        for s in range(4, 19):
            tbl[i] = ((3, s, mode), (0, 0, 0)); i += 1
    for mode in range(6):
        for a in range(1, 5):
            for c in range(4, 7):
                tbl[i] = ((1, a, 0), (3, c, mode)); i += 1
    for mode in range(6, 9):
        for a in range(1, 5):
            tbl[i] = ((1, a, 0), (3, 4, mode)); i += 1
    for mode in range(9):
        tbl[i] = ((3, 4, mode), (1, 1, 0)); i += 1
    assert i == 256
    return tbl


_TABLE = _code_table()


def _varint(b, p):
    v = 0
    while True:
        c = b[p]; p += 1
        v = (v << 7) | (c & 0x7F)
        if not c & 0x80:
            return v, p


def vcdiff_decode(patch, source):
    b = patch
    assert b[:3] == b"\xd6\xc3\xc4", "not VCDIFF"
    hdr = b[4]
    p = 5
    assert not hdr & 1, "secondary compression unsupported"
    assert not hdr & 2, "custom code table unsupported"
    if hdr & 4:
        n, p = _varint(b, p); p += n
    out = bytearray()
    while p < len(b):
        win = b[p]; p += 1
        src_seg = None
        if win & 3:
            seg_len, p = _varint(b, p)
            seg_pos, p = _varint(b, p)
            src_seg = (source if win & 1 else out)[seg_pos:seg_pos + seg_len]
            src_seg = bytes(src_seg)
        _dlen, p = _varint(b, p)
        tgt_len, p = _varint(b, p)
        delta_ind = b[p]; p += 1
        assert delta_ind == 0, "compressed sections unsupported"
        data_len, p = _varint(b, p)
        inst_len, p = _varint(b, p)
        addr_len, p = _varint(b, p)
        if win & 4:
            adler = struct.unpack_from(">I", b, p)[0]; p += 4
        else:
            adler = None
        data = b[p:p + data_len]; p += data_len
        inst = b[p:p + inst_len]; p += inst_len
        addr = b[p:p + addr_len]; p += addr_len

        S = src_seg or b""
        slen = len(S)
        tgt = bytearray()
        near = [0] * 4; near_i = 0
        same = [0] * (3 * 256)
        dp = ip = ap = 0

        def decode_addr(here, mode):
            nonlocal ap, near_i
            if mode == 0:
                a, ap = _varint(addr, ap)
            elif mode == 1:
                v, ap = _varint(addr, ap); a = here - v
            elif 2 <= mode < 6:
                v, ap = _varint(addr, ap); a = near[mode - 2] + v
            else:
                m = mode - 6
                a = same[m * 256 + addr[ap]]; ap += 1
            near[near_i] = a; near_i = (near_i + 1) % 4
            same[a % (3 * 256)] = a
            return a

        while ip < len(inst):
            op = inst[ip]; ip += 1
            for typ, size, mode in _TABLE[op]:
                if typ == 0:
                    continue
                if size == 0:
                    size, ip = _varint(inst, ip)
                if typ == 1:
                    tgt += data[dp:dp + size]; dp += size
                elif typ == 2:
                    tgt += data[dp:dp + 1] * size; dp += 1
                else:
                    here = slen + len(tgt)
                    a = decode_addr(here, mode)
                    for k in range(size):
                        x = a + k
                        tgt.append(S[x] if x < slen else tgt[x - slen])
        assert len(tgt) == tgt_len, (len(tgt), tgt_len)
        if adler is not None:
            assert zlib.adler32(bytes(tgt)) == adler, "adler32 mismatch"
        out += tgt
    return bytes(out)
