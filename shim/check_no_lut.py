#!/usr/bin/env python3
"""Build check: the shim must not contain the stock Bigme 3D LUT data (they are loaded from files at run time).

  check_no_lut.py <so> [<so> ...]

Fails (exit 1) when a binary is bigger than 1 MB, exports/defines a kLutC00x symbol, or contains any of 48 byte
windows sampled from the stock LUTs. The windows come from lut/g_c001.bmp and g_c002.bmp when those exist next to this
script (the private tree); a build from other firmware has no such files and gets the size and symbol checks only.
"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
MAX_SIZE = 1000 * 1000


def decode_bmp(path):
    b = open(path, "rb").read()
    off = struct.unpack_from("<I", b, 10)[0]
    w, h = struct.unpack_from("<ii", b, 18)
    bpp = struct.unpack_from("<H", b, 28)[0]
    if (w, abs(h), bpp) != (512, 512, 32):
        return b""
    d = b[off:off + 512 * 512 * 4]
    out = bytearray()
    for y in range(512):
        row = d[(511 - y) * 2048:(512 - y) * 2048] if h > 0 else d[y * 2048:(y + 1) * 2048]
        for x in range(512):
            out += bytes((row[4 * x + 2], row[4 * x + 1], row[4 * x]))
    return bytes(out)


def windows():
    for name in ("g_c001", "g_c002"):
        p = os.path.join(HERE, "lut", name + ".bmp")
        if not os.path.isfile(p):
            continue
        raw = decode_bmp(p)
        for i in range(48):
            off = 4000 + i * (len(raw) - 8000) // 48
            w = raw[off:off + 48]
            if len(set(w)) > 12:            # skip flat runs that could occur anywhere
                yield name, off, w


def main(paths):
    bad = 0
    ws = list(windows())
    if not ws:
        print("check_no_lut: no lut/*.bmp here, size and symbol checks only")
    for p in paths:
        data = open(p, "rb").read()
        if len(data) > MAX_SIZE:
            print("FAIL %s: %d bytes (> %d): LUT data linked?" % (p, len(data), MAX_SIZE)); bad += 1
        if b"kLutC001" in data or b"kLutC002" in data:
            print("FAIL %s: symbol kLutC00x present" % p); bad += 1
        hits = [(n, o) for n, o, w in ws if w in data]
        if hits:
            print("FAIL %s: %d LUT byte windows found, e.g. %s@%d" % (p, len(hits), hits[0][0], hits[0][1])); bad += 1
        if not bad:
            print("ok %s: %d bytes, %d LUT windows searched, none found" % (os.path.basename(p), len(data), len(ws)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
