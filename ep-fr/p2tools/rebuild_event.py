"""Rebuild an event script with replaced messages.

Script layout (offsets relative to the script block `base`):
  header [0x18, 0x18, nlabels, code_off, data_off, text_off]
  labels (0x48 each), code = (opcode, arg_offset) pairs, data = u32 args,
  text = u16 tokens, messages ending with 0x1103.
File: u32 at 0x24 = end of the script block (base-relative); then zero padding
to a 16-byte boundary, "PSPCHECK\\r\\n" and 6 zero bytes.

Text pointers are argument 0 of opcodes 0x13 (message) and 0x10F (choice
message); verified on every instruction of all 452 Japanese and English
scripts: those slots always hold a message start, no other slot does.
"""
import struct

from evscript import parse

PTR_OPS = (0x13, 0x10F)
FOOTER = b"PSPCHECK\r\n" + b"\0" * 6


class Script:
    def __init__(self, raw):
        self.raw = raw
        p = parse(raw)
        if p is None:
            raise ValueError("no script block")
        self.p = p
        self.base, self.hdr = p["base"], p["hdr"]
        self.size_field = struct.unpack_from("<I", raw, 0x24)[0]
        toks = p["toks"]
        ends = [k for k, t in enumerate(toks) if t == 0x1103]
        self.text_len = (ends[-1] + 1) if ends else 0     # in tokens
        self.messages = []
        s = 0
        for k in ends:
            self.messages.append(list(toks[s:k + 1]))
            s = k + 1
        h = self.hdr
        code = raw[self.base + h[3]:self.base + h[4]]
        cw = struct.unpack("<%dI" % (len(code) // 4), code)
        self.ptr_words = []   # absolute file offsets of pointer words
        for k in range(len(cw) // 2):
            if cw[2 * k] in PTR_OPS:
                self.ptr_words.append(self.base + cw[2 * k + 1])
        self.starts = []
        o = 0
        for m in self.messages:
            self.starts.append(o)
            o += 2 * len(m)
        targets = {struct.unpack_from("<I", raw, w)[0] for w in self.ptr_words}
        bad = targets - set(self.starts)
        if bad:
            raise ValueError("pointer not at a message start: %s" % sorted(bad)[:5])
        self.unreferenced = [i for i, s in enumerate(self.starts) if s not in targets and i > 0]

    def rebuild(self, replace=None, allow_moving_unreferenced=False):
        """replace: {message_index: token list (must end with 0x1103)}"""
        replace = replace or {}
        msgs = []
        for i, m in enumerate(self.messages):
            r = replace.get(i, m)
            if not r or r[-1] != 0x1103 or 0x1103 in r[:-1]:
                raise ValueError("message %d must contain exactly one {end}, at the end" % i)
            msgs.append(r)
        new_starts, o = [], 0
        for m in msgs:
            new_starts.append(o)
            o += 2 * len(m)
        if not allow_moving_unreferenced:
            moved = [i for i in self.unreferenced if new_starts[i] != self.starts[i]]
            if moved:
                raise ValueError("unreferenced messages would move: %s" % moved[:8])
        remap = dict(zip(self.starts, new_starts))

        raw = self.raw
        T = self.p["text"]
        old_end = T + 2 * self.text_len
        block_end = self.base + self.size_field
        out = bytearray(raw[:T])
        for w in self.ptr_words:
            v = struct.unpack_from("<I", raw, w)[0]
            struct.pack_into("<I", out, w, remap[v])
        for m in msgs:
            out += struct.pack("<%dH" % len(m), *m)
        out += raw[old_end:block_end]           # 0-2 bytes kept after the last {end}
        struct.pack_into("<I", out, 0x24, len(out) - self.base)
        out += b"\0" * (-len(out) % 16)
        out += FOOTER
        return bytes(out)
