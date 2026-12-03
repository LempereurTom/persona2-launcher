"""Event script (.bin from cpk 6000) text section parser."""
import struct

CTRL = {
    0x1101: "{br}",      # line break / box line
    0x1131: "{ind}",     # line start (indent)
    0x1102: "{wait}",
    0x1103: "{end}",
    0x1106: "{clr}",
    0x1120: "{tatsuya}",  # player's name variable (assumed)
}


def find_header(e):
    best = None
    for i in range(0, len(e) - 24, 4):
        h = struct.unpack_from("<6I", e, i)
        if (h[0] == 0x18 and h[1] == 0x18 and h[3] == 0x18 + h[2] * 0x48
                and h[3] < h[4] <= h[5] and i + h[5] <= len(e)):
            best = (i, h)
    return best


def u16s(b):
    return list(struct.unpack("<%dH" % (len(b) // 2), b[: len(b) // 2 * 2]))


def render(tokens):
    out = []
    k = 0
    while k < len(tokens):
        t = tokens[k]
        if t == 0x122E and k + 1 < len(tokens):
            out.append("{name:%d}" % tokens[k + 1]); k += 2; continue
        if 0x20 <= t < 0x7F:
            out.append("\\{" if t == 0x7B else chr(t))
        elif t in CTRL:
            out.append(CTRL[t])
        else:
            out.append("{%04x}" % t)
        k += 1
    return "".join(out)


def parse(e):
    """Return dict with header info, text tokens and message pointer refs."""
    found = find_header(e)
    if not found:
        return None
    i, h = found
    T = i + h[5]
    data_off = i + h[4]
    dw = struct.unpack("<%dI" % ((T - data_off) // 4), e[data_off:data_off + (T - data_off) // 4 * 4])
    toks = u16s(e[T:])
    refs = []  # (word index in data section, byte offset in text)
    for k in range(len(dw) - 2):
        if dw[k] == 0x1E and dw[k + 1] == 0 and dw[k + 2] < len(toks) * 2 and dw[k + 2] % 2 == 0:
            refs.append((k + 2, dw[k + 2]))
    return {"base": i, "hdr": h, "text": T, "data": data_off, "dw": dw, "toks": toks, "refs": refs}


def message_at(toks, off):
    k = off // 2
    j = k
    while j < len(toks) and toks[j] != 0x1103:
        j += 1
    return toks[k:j + 1]
