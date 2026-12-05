"""French system messages of EBOOT.ELF (UTF-8 strings shown in the PSP message dialog).

Text in tools/ep_fr_eboot/*.txt: "@ 0xFILEOFFSET" then one line ("\n" = new line).
Each string is rewritten in place: same start, the rest of its slot (up to the next string)
filled with zeros, so whatever points to it still does.
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TEXT_DIR = os.path.join(HERE, "..", "eboot")   # ep-fr/eboot (tools/ep_fr_eboot of the translation work)


def load():
    out = {}
    for path in sorted(glob.glob(os.path.join(TEXT_DIR, "*.txt"))):
        cur = None
        for line in open(path, encoding="utf-8").read().split("\n"):
            if line.startswith("#") or not line.strip():
                continue
            m = re.fullmatch(r"@ (0x[0-9a-fA-F]+)", line)
            if m:
                cur = int(m.group(1), 16)
                continue
            out[cur] = line.replace(chr(92) + "n", chr(10))
            cur = None
    return out


def slot(elf, off):
    """Bytes available at off: the string, its NUL and the zeros after it."""
    end = elf.index(b"\0", off)
    while end < len(elf) and elf[end] == 0:
        end += 1
    return end - off


def patch(elf, fr=None):
    fr = load() if fr is None else fr
    elf = bytearray(elf)
    errs = []
    for off, txt in sorted(fr.items()):
        data = txt.encode("utf-8") + b"\0"
        n = slot(elf, off)
        if off and elf[off - 1] not in (0, 0xFF):
            errs.append(f"{off:#x}: not a string start")
        elif len(data) > n:
            errs.append(f"{off:#x}: too long ({len(data)} > {n} bytes)")
        else:
            elf[off:off + n] = data + bytes(n - len(data))
    if errs:
        raise ValueError("\n".join(errs))
    return bytes(elf)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    elf = open(sys.argv[1], "rb").read()
    fr = load()
    patch(elf, fr)
    for off, txt in sorted(fr.items()):
        print(f"{off:#x} {len(txt.encode('utf-8')) + 1}/{slot(elf, off)} OK")
