"""Decrypt the game's EBOOT.BIN (~PSP, tag 0xD91613F0, "type 2"), in pure Python.

Port of PPSSPP's PrxDecrypter pspDecryptType2 + KIRK cmd1/cmd7. The key
material is read from the reference C sources shipped with the English patcher
(kirk_engine.c keyvault / kirk1_key, PrxDecrypter.cpp tag key), as data.
usage: python -I prxdecrypt.py EBOOT.BIN OUT.ELF C_SRC_DIR
"""
import gzip
import hashlib
import os
import re
import struct
import sys

# ---------------------------------------------------------------- AES-128
SBOX = [0] * 256
INV = [0] * 256


def _init_sbox():
    p = q = 1
    while True:
        p = p ^ ((p << 1) & 0xFF) ^ (0x1B if p & 0x80 else 0)
        q ^= q << 1; q ^= q << 2; q ^= q << 4; q &= 0xFF
        if q & 0x80:
            q ^= 0x09
        x = q ^ ((q << 1) | (q >> 7)) ^ ((q << 2) | (q >> 6)) ^ ((q << 3) | (q >> 5)) ^ ((q << 4) | (q >> 4))
        x = (x ^ 0x63) & 0xFF
        SBOX[p] = x
        if p == 1:
            break
    SBOX[0] = 0x63
    for i, v in enumerate(SBOX):
        INV[v] = i


_init_sbox()


def _xt(a):
    return ((a << 1) ^ 0x1B) & 0xFF if a & 0x80 else a << 1


def _mul(a, b):
    r = 0
    while b:
        if b & 1:
            r ^= a
        a = _xt(a); b >>= 1
    return r


MUL9 = [_mul(i, 9) for i in range(256)]
MUL11 = [_mul(i, 11) for i in range(256)]
MUL13 = [_mul(i, 13) for i in range(256)]
MUL14 = [_mul(i, 14) for i in range(256)]


def _expand(key):
    w = [list(key[i:i + 4]) for i in range(0, 16, 4)]
    rcon = 1
    for i in range(4, 44):
        t = list(w[i - 1])
        if i % 4 == 0:
            t = t[1:] + t[:1]
            t = [SBOX[b] for b in t]
            t[0] ^= rcon
            rcon = _xt(rcon)
        w.append([a ^ b for a, b in zip(w[i - 4], t)])
    return [sum(w[r * 4:r * 4 + 4], []) for r in range(11)]


def _dec_block(rk, blk):
    s = [a ^ b for a, b in zip(blk, rk[10])]
    for rnd in range(9, -1, -1):
        # inv shift rows
        s = [s[(i + 4 * (-(i % 4))) % 16 if False else ((i // 4 - i % 4) % 4) * 4 + i % 4] for i in range(16)]
        s = [INV[b] for b in s]
        s = [a ^ b for a, b in zip(s, rk[rnd])]
        if rnd:
            o = []
            for c in range(4):
                a0, a1, a2, a3 = s[c * 4:c * 4 + 4]
                o += [MUL14[a0] ^ MUL11[a1] ^ MUL13[a2] ^ MUL9[a3],
                      MUL9[a0] ^ MUL14[a1] ^ MUL11[a2] ^ MUL13[a3],
                      MUL13[a0] ^ MUL9[a1] ^ MUL14[a2] ^ MUL11[a3],
                      MUL11[a0] ^ MUL13[a1] ^ MUL9[a2] ^ MUL14[a3]]
            s = o
    return bytes(s)


def _enc_block(rk, blk):   # used only by the self-test
    s = [a ^ b for a, b in zip(blk, rk[0])]
    for rnd in range(1, 11):
        s = [SBOX[b] for b in s]
        s = [s[((i // 4 + i % 4) % 4) * 4 + i % 4] for i in range(16)]
        if rnd < 10:
            o = []
            for c in range(4):
                a0, a1, a2, a3 = s[c * 4:c * 4 + 4]
                o += [_xt(a0) ^ _xt(a1) ^ a1 ^ a2 ^ a3, a0 ^ _xt(a1) ^ _xt(a2) ^ a2 ^ a3,
                      a0 ^ a1 ^ _xt(a2) ^ _xt(a3) ^ a3, _xt(a0) ^ a0 ^ a1 ^ a2 ^ _xt(a3)]
            s = o
        s = [a ^ b for a, b in zip(s, rk[rnd])]
    return bytes(s)


def cbc_decrypt(key, data):
    rk = _expand(key)
    out = bytearray()
    prev = bytes(16)
    for i in range(0, len(data) // 16 * 16, 16):
        blk = data[i:i + 16]
        out += bytes(a ^ b for a, b in zip(_dec_block(rk, blk), prev))
        prev = blk
    return bytes(out)


def _selftest():
    # FIPS-197 C.1
    k = bytes(range(16))
    pt = bytes.fromhex("00112233445566778899aabbccddeeff")
    ct = bytes.fromhex("69c4e0d86a7b0430d8cdb78070b4c55a")
    rk = _expand(k)
    assert _enc_block(rk, pt) == ct, "AES encrypt self-test"
    assert _dec_block(rk, ct) == pt, "AES decrypt self-test"


# ---------------------------------------------------------------- keys
def load_keys(csrc):
    kc = open(os.path.join(csrc, "libkirk", "kirk_engine.c"), encoding="latin-1").read()
    body = kc[kc.index("keyvault[0x80][0x10] ="):]
    body = body[body.index("{"):body.index("};")]
    nums = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})\b", body)]
    vault = [bytes(nums[i * 16:(i + 1) * 16]) for i in range(0x80)]
    m = re.search(r"kirk1_key\[\]\s*=\s*\{([^}]*)\}", kc)
    kirk1 = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1)))
    pc = open(os.path.join(csrc, "PrxDecrypter.cpp"), encoding="latin-1").read()
    m = re.search(r"key_D91613F0\[\]\s*=\s*\{([^}]*)\}", pc)
    tagkey = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1)))
    assert len(vault[0x5D]) == 16 and len(kirk1) == 16 and len(tagkey) == 16
    return vault, kirk1, tagkey


# ---------------------------------------------------------------- type 2
def decrypt_eboot(inbuf, csrc):
    _selftest()
    vault, kirk1, tagkey = load_keys(csrc)
    tag = struct.unpack_from("<I", inbuf, 0xD0)[0]
    assert tag == 0xD91613F0, hex(tag)
    code = 0x5D

    def kirk7(data):
        return cbc_decrypt(vault[code], data)

    decrypt_size = struct.unpack_from("<i", inbuf, 0xB0)[0]
    assert not any(inbuf[0xD4:0xD4 + 0x58])
    seed = bytearray()
    for i in range(0, 0x90, 0x10):
        b = bytearray(tagkey); b[0] = i // 0x10; seed += b
    xorbuf = kirk7(bytes(seed))

    # PRXType2 layout: tag[4] empty[0x58] id[0x10] sha1[0x14] kirkHeader[0x40] kirkMetadata[0x10] prxHeader[0x80]
    t = bytearray()
    t += inbuf[0xD0:0xD4]
    t += bytes(0x58)
    t += inbuf[0x140:0x150]
    t += inbuf[0x12C:0x140]
    t += inbuf[0x80:0xB0] + inbuf[0xC0:0xD0]
    t += inbuf[0xB0:0xC0]
    t += inbuf[0:0x80]
    assert len(t) == 0x150
    ID = 4 + 0x58
    t[ID:ID + 0x60] = kirk7(bytes(t[ID:ID + 0x60]))
    tag_b = t[0:4]; empty = t[4:ID]; id_ = t[ID:ID + 0x10]; sha = t[ID + 0x10:ID + 0x24]
    kh = t[ID + 0x24:ID + 0x64]; meta = t[ID + 0x64:ID + 0x74]; prxh = t[ID + 0x74:]
    h = hashlib.sha1(bytes(tag_b) + xorbuf[:0x10] + bytes(empty) + bytes(id_) + bytes(kh) + bytes(meta) + bytes(prxh)).digest()
    if h != bytes(sha):
        raise ValueError("SHA1 check failed: wrong key or file")

    # kirk header: xor, kirk7, xor
    xb = xorbuf[0x10:]
    k = bytes(a ^ b for a, b in zip(kh, xb[:0x40]))
    k = kirk7(k)
    k = bytes(a ^ b for a, b in zip(k, xb[0x40:0x80]))
    # KIRK cmd1 header (0x90): [0:0x40]=decrypted kirk header, 0x60 mode, 0x70 metadata, 0x90.. prx header
    offset = 0x150 - 0x90 - 0x80     # sizeof(PSP_Header) - sizeof(CMD1 header) - sizeof(prxHeader)
    hdr = bytearray(0x90)
    hdr[0:0x40] = k
    hdr[0x70:0x80] = meta
    struct.pack_into("<I", hdr, 0x60, 1)
    keys = cbc_decrypt(kirk1, bytes(hdr[0:0x20]))
    data_size, data_offset = struct.unpack_from("<II", hdr, 0x70)
    body = bytes(hdr) + bytes(prxh) + inbuf[0x150:]
    # data begins after the 0x90 header + data_offset (the prx header occupies data_offset bytes)
    start = 0x90 + data_offset
    enc = body[start:start + ((data_size + 15) // 16) * 16]
    out = cbc_decrypt(keys[:16], enc)[:data_size]
    return out[:decrypt_size] if decrypt_size > 0 else out


if __name__ == "__main__":
    src, dst, csrc = sys.argv[1:4]
    data = open(src, "rb").read()
    out = decrypt_eboot(data, csrc)
    if out[:2] == b"\x1f\x8b":
        out = gzip.decompress(out)
    open(dst, "wb").write(out)
    print("written", dst, len(out), out[:4])
