"""French text encoding for event scripts + EBOOT text-code -> glyph table patch.

Text codes reused (EN text never uses them as characters):
  low  : 0x04 0x08 0x0B 0x0D 0x0E were á ã ó õ í ; '[' ']' were plain ASCII
  high : 0xA07 0xA08 0xA0A 0xA0E 0xA10 0xA11 were ú Á Ã Ó Õ Í (mapped by the EN team)
Kept as the EN patch has them: 0x06 à, 0x07 â, 0x09 é, 0x0A ê, 0x0C ô,
0xA09 À, 0xA0B Â, 0xA0C É, 0xA0D Ê, 0xA0F Ô, 0xA13 ç, 0xA14 Ç.
New glyphs live in syscg free cells (see install_glyphs.py / work/fr/glyphs.json).
"""
import re
import struct

GLYPH_TABLE = 0x47962C   # u16 per text code, decrypted ELF file offset

# text code -> glyph code (new assignments only)
NEW_CODES = {
    0x04: 0x95,   # è
    0x08: 0x96,   # ë
    0x0B: 0x97,   # î
    0x0D: 0x98,   # ï
    0x0E: 0x99,   # ù
    0x5B: 0xC0,   # û  ('[')
    0x5D: 0xC1,   # ü  (']')
    0xA07: 0xC2,  # È
    0xA08: 0xC3,  # Ë
    0xA0A: 0xC4,  # Î
    0xA0E: 0xC5,  # Ï
    0xA10: 0xC6,  # Ù
    0xA11: 0xC7,  # Û
    0x5E: 0xC8,   # short hyphen ('^'); '-' (0x2D) stays the long dash
}

CHARS = {
    "è": 0x04, "ë": 0x08, "î": 0x0B, "ï": 0x0D, "ù": 0x0E, "û": 0x5B, "ü": 0x5D,
    "È": 0xA07, "Ë": 0xA08, "Î": 0xA0A, "Ï": 0xA0E, "Ù": 0xA10, "Û": 0xA11,
    "à": 0x06, "â": 0x07, "é": 0x09, "ê": 0x0A, "ô": 0x0C,
    "À": 0xA09, "Â": 0xA0B, "É": 0xA0C, "Ê": 0xA0D, "Ô": 0xA0F, "ç": 0xA13, "Ç": 0xA14,
    "œ": None, "Œ": None,  # written as oe / OE
    "-": 0x5E, "—": 0x2D, "–": 0x2D,
    "’": 0x27, "«": 0x22, "»": 0x22, "…": None, " ": 0x20,
}
EXPAND = {"œ": "oe", "Œ": "OE", "…": "..."}

TAGS = {"br": [0x1101], "ind": [0x1131], "wait": [0x1102], "end": [0x1103], "clr": [0x1106],
        "tatsuya": [0x1120]}


def encode(s):
    """Rendered-style text ({br}, {name:11}, {1107}, ...) -> u16 tokens."""
    out = []
    for part in re.split(r"(\{[^}]*\})", s):
        if not part:
            continue
        if part.startswith("{") and part.endswith("}"):
            tag = part[1:-1]
            if tag in TAGS:
                out += TAGS[tag]
            elif tag.startswith("name:"):
                out += [0x122E, int(tag[5:])]
            elif re.fullmatch(r"[0-9a-fA-F]{4}", tag):
                out.append(int(tag, 16))
            else:
                raise ValueError("unknown tag " + part)
            continue
        for ch in part:
            ch2 = EXPAND.get(ch, ch)
            for c in ch2:
                if c in CHARS and CHARS[c] is not None:
                    out.append(CHARS[c])
                elif 0x20 <= ord(c) < 0x7F and c not in "[]^":
                    out.append(ord(c))
                else:
                    raise ValueError(f"character not encodable: {c!r} in {s!r}")
    return out


def patch_glyph_table(elf):
    out = bytearray(elf)
    for code, glyph in NEW_CODES.items():
        struct.pack_into("<H", out, GLYPH_TABLE + 2 * code, glyph)
    return bytes(out)


# ---------------------------------------------------------------------------
# ENG.BIN (the EN patch's module) holds the variable-width font metrics:
#   ADVANCE_MAIN : u8 advance per text code 0x20-0x7F (main font)
#   ADVANCE_SMALL: same for the small font
#   GLYPH_BOX    : u8 per glyph code 0x000-0x11F, (left << 4) | width, the
#                  columns of the 16x16 cell that are drawn (main font)
# Cells we reuse for new letters still carry the box of the placeholder dot,
# so the new glyphs came out cropped. Box rule fitted on existing glyphs:
# left = bbox_left - 1, width = bbox_width + 1.
ADVANCE_MAIN = 0x5BDFC
ADVANCE_SMALL = 0x5BF7C
GLYPH_BOX = 0x5BE7C
GLYPH_BOX_ALT = 0x5BFFC   # same for the menu font (syscg image 43), found by fitting its cells


def _bbox(cell, floor=0):
    xs = [x for row in cell for x, a in enumerate(row) if a > floor]
    return min(xs), max(xs)


# i-based letters: their accent is wider than the stem; boxing every faint
# pixel made "maî tre" look spaced, so box only the solid pixels (like 'i').
NARROW = {0x97, 0x98, 0xC4, 0xC5}   # î ï Î Ï


def patch_eng_bin(eng, syscg):
    """Fix the metrics of the new glyphs. syscg = the French syscg.bin."""
    import os
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import fr_glyphs as F
    import gim
    out = bytearray(eng)
    offs = [m.start() for m in re.finditer(re.escape(gim.MAGIC), syscg)]
    sheet = F.Sheet(syscg, offs[5])
    alt = F.Sheet(syscg, offs[43])
    for glyph in sorted(set(NEW_CODES.values())):
        for sh, table in ((sheet, GLYPH_BOX), (alt, GLYPH_BOX_ALT)):
            l, r = _bbox(sh.cell(glyph), 150 if glyph in NARROW else 0)
            left, width = max(l - 1, 0), min(r - l + 2, 15)
            out[table + glyph] = (left << 4) | width
    # ASCII codes reused for new glyphs: advance = drawn width (as for 'A', 'I', 'e'...)
    for code in (0x5B, 0x5D, 0x5E):
        out[ADVANCE_MAIN + code] = out[GLYPH_BOX + NEW_CODES[code]] & 15
    # small font: û / ü like 'u', short hyphen one less than its long dash
    for code in (0x5B, 0x5D):
        out[ADVANCE_SMALL + code] = out[ADVANCE_SMALL + ord("u")]
    out[ADVANCE_SMALL + 0x5E] = max(out[ADVANCE_SMALL + ord("-")] - 1, 2)
    return bytes(out)
