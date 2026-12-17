#!/usr/bin/env python3
# mister/ttcface.py TTC INDEX OUT: one face of a font collection (.ttc) as a font file of its own, its tables copied
# byte for byte (no glyph is dropped or changed; only the file's own checksums are worked out again). Standard library
# only. mkzip.sh takes the game's font, Noto Sans Mono CJK JP, out of Noto Sans CJK's collection with it.
import struct
import sys


def checksum(data):
    data += b"\0" * (-len(data) % 4)
    return sum(struct.unpack(">%dI" % (len(data) // 4), data)) & 0xFFFFFFFF


def main():
    src, index, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    with open(src, "rb") as f:
        ttc = f.read()
    tag, _, count = struct.unpack_from(">4sII", ttc, 0)
    if tag != b"ttcf" or not 0 <= index < count:
        sys.exit("ttcface: %s is not a collection with a face %d" % (src, index))
    base = struct.unpack_from(">I", ttc, 12 + 4 * index)[0]
    version, n = struct.unpack_from(">IH", ttc, base)
    tables = []
    for i in range(n):
        t, _, off, length = struct.unpack_from(">4sIII", ttc, base + 12 + 16 * i)
        data = bytearray(ttc[off:off + length])
        if t == b"head":
            data[8:12] = b"\0\0\0\0"  # checksumAdjustment: set below, for this file
        tables.append((t, data))
    tables.sort()
    es = max(i for i in range(17) if 1 << i <= n)
    head = struct.pack(">IHHHH", version, n, 16 << es, es, 16 * n - (16 << es))
    pos = 12 + 16 * n
    records, body = b"", b""
    for t, data in tables:
        records += struct.pack(">4sIII", t, checksum(bytes(data)), pos, len(data))
        body += bytes(data) + b"\0" * (-len(data) % 4)
        pos += len(data) + (-len(data) % 4)
    font = bytearray(head + records + body)
    adj = (0xB1B0AFBA - checksum(bytes(font))) & 0xFFFFFFFF
    at = 12 + 16 * n + sum(len(d) + (-len(d) % 4) for t, d in tables[:[t for t, _ in tables].index(b"head")])
    font[at + 8:at + 12] = struct.pack(">I", adj)
    with open(out, "wb") as f:
        f.write(font)


main()
