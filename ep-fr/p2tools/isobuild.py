"""Rebuild a PSP ISO9660 image from an original one with files removed, replaced or added.

Keeps the original system area, PVD fields, record dates/flags/system-use bytes;
new files copy the record metadata of a sibling. Layout like the EN patcher:
sectors 0-15 system area, 16 PVD, 17 terminator, 18-21 path tables (L, L opt, M, M opt),
directories from 22, then files (depth-first), volume padded to a multiple of 16 sectors.
"""
import os
import struct

S = 2048


def both32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)


def both16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)


class Node:
    def __init__(self, name, is_dir, rec, src=None, size=0):
        self.name, self.is_dir, self.rec = name, is_dir, rec   # rec: original raw record (meta source)
        self.src, self.size = src, size                       # src: ('iso', lba) | ('path', p) | ('bytes', b)
        self.children = []
        self.lba = 0

    def child(self, name):
        for c in self.children:
            if c.name.upper() == name.upper():
                return c
        raise KeyError(name)


def _records(f, lba, size):
    f.seek(lba * S)
    data = f.read(size)
    pos = 0
    while pos < len(data):
        ln = data[pos]
        if ln == 0:
            pos = (pos // S + 1) * S
            continue
        yield data[pos:pos + ln]
        pos += ln


def read_tree(f):
    f.seek(16 * S)
    pvd = f.read(S)
    rootrec = pvd[156:190]

    def load(rec, name):
        lba, size = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0]
        n = Node(name, True, rec)
        for r in _records(f, lba, size):
            nl = r[32]
            ident = r[33:33 + nl]
            if nl == 1 and ident in (b"\0", b"\1"):
                if ident == b"\0":
                    n.self_rec = r
                else:
                    n.parent_rec = r
                continue
            cname = ident.decode("ascii").split(";")[0]
            if r[25] & 2:
                n.children.append(load(r, cname))
            else:
                n.children.append(Node(cname, False, r, ("iso", struct.unpack_from("<I", r, 2)[0]),
                                       struct.unpack_from("<I", r, 10)[0]))
        return n
    return pvd, load(rootrec, "")


def find(root, path):
    n = root
    for p in [x for x in path.split("/") if x]:
        n = n.child(p)
    return n


def remove(root, path):
    d, name = path.rsplit("/", 1)
    parent = find(root, d)
    parent.children.remove(parent.child(name))


def replace(root, path, src, size):
    n = find(root, path)
    n.src, n.size = src, size


def add_file(root, path, src, size, like):
    d, name = path.rsplit("/", 1)
    parent = find(root, d)
    n = Node(name, False, find(root, like).rec, src, size)
    parent.children.append(n)


def _sort_key(n):
    return (n.name if n.is_dir else n.name + ";1").encode("ascii")


def _record(n, ident, lba, size, meta):
    """Directory record with `meta`'s date, flags and system-use field."""
    nl = meta[32]
    pad = 1 if nl % 2 == 0 else 0
    sys_use = meta[33 + nl + pad:]
    il = len(ident)
    ipad = 1 if il % 2 == 0 else 0
    body = bytes([0]) + both32(lba) + both32(size) + meta[18:25] + bytes([meta[25], 0, 0]) + both16(1) \
        + bytes([il]) + ident + b"\0" * ipad + sys_use
    return bytes([len(body) + 1]) + body


def _dir_size(n):
    recs = [len(n.self_rec), len(n.parent_rec)]
    size, used = S, 0
    for ln in recs + [len(_record(c, _ident(c), 0, 0, c.rec)) for c in n.children]:
        if used + ln > S:
            size += S
            used = 0
        used += ln
    return size


def _ident(c):
    return (c.name if c.is_dir else c.name + ";1").encode("ascii")


def build(src_f, pvd, root, out_path, progress=print):
    # sort and allocate
    def sort(n):
        n.children.sort(key=_sort_key)
        for c in n.children:
            if c.is_dir:
                sort(c)
    sort(root)

    def alloc_dirs(n, nxt):
        n.lba = nxt
        n.size = _dir_size(n)
        nxt += n.size // S
        for c in n.children:
            if c.is_dir:
                nxt = alloc_dirs(c, nxt)
        return nxt

    def alloc_files(n, nxt):
        for c in n.children:
            if c.is_dir:
                nxt = alloc_files(c, nxt)
            else:
                c.lba = nxt
                nxt += max(1, (c.size + S - 1) // S) if c.size else 0
        return nxt
    first_file = alloc_dirs(root, 22)
    last = alloc_files(root, first_file)
    vol = (last + 15) // 16 * 16

    # path tables
    dirs, level = [], [(root, 0)]
    while level:
        nxt = []
        for d, parent_idx in level:
            dirs.append((d, parent_idx))
            me = len(dirs)
            for c in d.children:
                if c.is_dir:
                    nxt.append((c, me))
        level = nxt

    def path_table(endian):
        out = bytearray()
        for d, parent in dirs:
            ident = b"\0" if d is root else d.name.encode("ascii")
            out += bytes([len(ident), 0]) + struct.pack(endian + "I", d.lba) \
                + struct.pack(endian + "H", max(parent, 1)) + ident + (b"\0" if len(ident) % 2 else b"")
        return bytes(out)
    lpt, mpt = path_table("<"), path_table(">")
    assert len(lpt) <= S

    # PVD
    p = bytearray(pvd)
    p[80:88] = both32(vol)
    p[132:140] = both32(len(lpt))
    struct.pack_into("<I", p, 140, 18)
    struct.pack_into("<I", p, 144, 19)
    struct.pack_into(">I", p, 148, 20)
    struct.pack_into(">I", p, 152, 21)
    p[156:190] = _record(root, b"\0", root.lba, root.size, root.rec)
    assert len(p) == S

    with open(out_path, "wb") as o:
        src_f.seek(0)
        o.write(src_f.read(16 * S))
        o.write(bytes(p))
        src_f.seek(17 * S)
        term = src_f.read(S)
        assert term[:6] == b"\xffCD001"
        o.write(term)
        for t in (lpt, lpt, mpt, mpt):
            o.write(t + b"\0" * (S - len(t)))

        def write_dirs(n, parent):
            buf = bytearray()
            recs = [_record(n, b"\0", n.lba, n.size, n.self_rec),
                    _record(parent, b"\1", parent.lba, parent.size, n.parent_rec)]
            recs += [_record(c, _ident(c), c.lba, c.size, c.rec) for c in n.children]
            used = 0
            for r in recs:
                if used + len(r) > S:
                    buf += b"\0" * (S - used)
                    used = 0
                buf += r
                used += len(r)
            buf += b"\0" * (n.size - len(buf))
            assert o.tell() == n.lba * S
            o.write(buf)
            for c in n.children:
                if c.is_dir:
                    write_dirs(c, n)
        write_dirs(root, root)

        def write_files(n, path):
            for c in n.children:
                cp = path + "/" + c.name
                if c.is_dir:
                    write_files(c, cp)
                    continue
                assert o.tell() == c.lba * S, cp
                kind, v = c.src
                left = c.size
                if kind == "bytes":
                    o.write(v)
                elif kind == "path":
                    with open(v, "rb") as fi:
                        while left:
                            b = fi.read(min(left, 1 << 24))
                            o.write(b)
                            left -= len(b)
                    assert os.path.getsize(v) == c.size
                else:
                    src_f.seek(v * S)
                    while left:
                        b = src_f.read(min(left, 1 << 24))
                        o.write(b)
                        left -= len(b)
                pad = (-c.size) % S
                o.write(b"\0" * pad)
                progress(f"  {cp} ({c.size} bytes) @ {c.lba}")
        write_files(root, "")
        o.write(b"\0" * (vol * S - o.tell()))
    return vol
