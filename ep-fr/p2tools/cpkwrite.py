"""CRI CPK rewrite, same rules as the EN patcher (zip/src/src/lib/cpk/cpk.rs):

- header: Groups -> zero storage; drop EtocOffset, EtocSize, TocCrc, ItocCrc,
  GtocOffset, GtocSize, GtocCrc; add EnableTocCrc=0, EnableFileCrc=0 (u16 per row)
- every file stored uncompressed (FileSize = ExtractSize), in TOC row order,
  each aligned to 2048; layout = header | TOC | ITOC (each 2048-aligned) | content
- no GTOC, no ETOC
"""
import struct

SIZES = {0: 1, 1: 1, 2: 2, 3: 2, 4: 4, 5: 4, 6: 8, 7: 8, 8: 4, 10: 4}
FMT = {0: ">B", 1: ">b", 2: ">H", 3: ">h", 4: ">I", 5: ">i", 6: ">Q", 7: ">q", 8: ">f"}


def align(x, a=2048):
    return (x + a - 1) // a * a


class UTF:
    def __init__(self, buf):
        assert buf[:4] == b"@UTF"
        size, ro, so, do, tn, nc, rl, nr = struct.unpack_from(">IIIIIHHI", buf, 4)
        ro, so, do = ro + 8, so + 8, do + 8

        def cstr(o):
            return buf[so + o:buf.index(b"\0", so + o)].decode("ascii")

        def val(t, p):
            if t == 10:
                return cstr(struct.unpack_from(">I", buf, p)[0])
            if t == 11:
                raise NotImplementedError("byte array")
            return struct.unpack_from(FMT[t], buf, p)[0]

        self.name = cstr(tn)
        self.cols = []          # [name, storage, type, const]
        p = 32
        for _ in range(nc):
            fl = buf[p]
            name = cstr(struct.unpack_from(">I", buf, p + 1)[0])
            p += 5
            st, t = fl >> 4, fl & 15
            const = None
            if st == 3:
                const = val(t, p)
                p += SIZES[t]
            self.cols.append([name, st, t, const])
        self.rows = []
        for r in range(nr):
            p = ro + r * rl
            row = {}
            for name, st, t, _c in self.cols:
                if st == 5:
                    row[name] = val(t, p)
                    p += SIZES[t]
            self.rows.append(row)

    def col(self, name):
        return next(c for c in self.cols if c[0] == name)

    def remove(self, name):
        self.cols = [c for c in self.cols if c[0] != name]
        for r in self.rows:
            r.pop(name, None)

    def add(self, name, t, value):
        self.cols.append([name, 5, t, None])
        for r in self.rows:
            r[name] = value

    def serialize(self):
        strings = bytearray(b"<NULL>\0")

        def s(x):
            o = len(strings)
            strings.extend(x.encode("ascii") + b"\0")
            return o

        def enc(t, v):
            return struct.pack(">I", s(v)) if t == 10 else struct.pack(FMT[t], v)

        name_off = s(self.name)
        colb = bytearray()
        for name, st, t, const in self.cols:
            colb += bytes([(st << 4) | t]) + struct.pack(">I", s(name))
            if st == 3:
                colb += enc(t, const)
        per_row = [c for c in self.cols if c[1] == 5]
        row_len = sum(SIZES[c[2]] for c in per_row)
        rowb = bytearray()
        for r in self.rows:
            for name, _st, t, _c in per_row:
                rowb += enc(t, r[name])
        row_off = 24 + len(colb)
        str_off = row_off + len(rowb)
        size = align(str_off + len(strings), 4)
        head = b"@UTF" + struct.pack(">IIIIIHHI", size, row_off, str_off, size, name_off,
                                     len(self.cols), row_len, len(self.rows))
        out = head + colb + rowb + strings
        return out + b"\0" * (size + 8 - len(out))


def _packet(tag, utf_bytes):
    return tag + struct.pack("<IQ", 0xFF, len(utf_bytes)) + utf_bytes


def read_tables(f, base=0):
    def packet(off, tag):
        f.seek(base + off)
        h = f.read(16)
        assert h[:4] == tag, (h[:4], tag)
        return UTF(f.read(struct.unpack_from("<Q", h, 8)[0]))
    hdr = packet(0, b"CPK ")
    toc = packet(hdr.rows[0]["TocOffset"], b"TOC ")
    itoc = packet(hdr.rows[0]["ItocOffset"], b"ITOC")
    return hdr, toc, itoc


def write_cpk(out, hdr, toc, itoc, sizes, get_data):
    """sizes: {id: uncompressed size}; get_data(id) -> bytes. Writes to file object `out`."""
    h = hdr
    h.col("Groups")[1] = 1
    h.rows[0].pop("Groups", None)
    for c in ("EtocOffset", "EtocSize", "TocCrc", "ItocCrc", "GtocOffset", "GtocSize", "GtocCrc"):
        h.remove(c)
    h.add("EnableTocCrc", 2, 0)
    h.add("EnableFileCrc", 2, 0)

    content = sum(sizes[r["ID"]] for r in toc.rows)
    padded = sum(align(sizes[r["ID"]]) for r in toc.rows)
    # header length depends only on column layout, not on the numbers: serialize once to measure
    hl = len(h.serialize()) + 16
    tl = len(toc.serialize()) + 16
    il = len(itoc.serialize()) + 16
    toc_off = align(hl)
    itoc_off = toc_off + align(tl)
    content_off = itoc_off + align(il)
    cur = content_off
    for r in toc.rows:
        n = sizes[r["ID"]]
        r["FileSize"] = r["ExtractSize"] = n
        r["FileOffset"] = cur - toc_off
        cur += align(n)
    row = h.rows[0]
    row.update(ContentOffset=content_off, ContentSize=padded, EnabledPackedSize=content,
               EnabledDataSize=content, TocOffset=toc_off, TocSize=tl - 16,
               ItocOffset=itoc_off, ItocSize=il - 16)

    hb, tb, ib = h.serialize(), toc.serialize(), itoc.serialize()
    assert (len(hb), len(tb), len(ib)) == (hl - 16, tl - 16, il - 16)
    head = bytearray(content_off)
    p = _packet(b"CPK ", hb)
    head[0:len(p)] = p
    head[2048 - 6:2048] = b"(c)CRI"
    p = _packet(b"TOC ", tb)
    head[toc_off:toc_off + len(p)] = p
    p = _packet(b"ITOC", ib)
    head[itoc_off:itoc_off + len(p)] = p
    out.write(head)
    for r in toc.rows:
        d = get_data(r["ID"])
        assert len(d) == r["FileSize"]
        out.write(d + b"\0" * (align(len(d)) - len(d)))
    return cur
