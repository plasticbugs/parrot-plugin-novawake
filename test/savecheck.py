#!/usr/bin/env python3
# test/savecheck.py SAVE.bin -- Nova Wake's save, read as src/main.c reads
# it: two copies at 0 and 256, the newer good one counts. Prints what it
# holds, or fails with why.
import struct
import sys

d = open(sys.argv[1], "rb").read()
if len(d) != 512:
    sys.exit(f"{len(d)} bytes, not 512")


def fnv(b):
    h = 2166136261
    for x in b:
        h = ((h ^ x) * 16777619) & 0xFFFFFFFF
    return h


CHARS = b"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.- "
best = None
for at in (0, 256):
    c = d[at:at + 68]
    if c[:8] != b"NOVAWAK1" or struct.unpack_from("<I", c, 64)[0] != fnv(c[:64]):
        continue
    count = struct.unpack_from("<I", c, 8)[0]
    table = [struct.unpack_from("<I3sB", c, 12 + 8 * i) for i in range(6)]
    reached, invert = c[60], c[61]
    ok = 1 <= reached <= 4 and invert <= 1 and all(all(ch in CHARS for ch in n) and st <= 4 for _, n, st in table)
    ok = ok and all(table[i][0] >= table[i + 1][0] for i in range(5))
    if ok and (best is None or count > best[0]):
        best = (count, table, reached, invert)
if best is None:
    sys.exit("no good copy")
count, table, reached, invert = best
print(f"save {count}, furthest stage {reached}, best {table[0][1].decode()} {table[0][0]}, yoke {'inverted' if invert else 'normal'}")
