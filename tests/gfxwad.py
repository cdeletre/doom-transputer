#!/usr/bin/env python3
"""gfxwad.py IWAD OUT_SPRITES OUT_WALLS: two PWADs with the IWAD's graphics
only, for DOOM -gfxwad (src/d_main.c):
  OUT_SPRITES  S_START ... S_END (sprites)
  OUT_WALLS    P_START ... P_END (wall patches), F_START ... F_END (flats)
The lumps and their markers in the IWAD's order, so that the sprite, flat
and patch numbers stay the same. The WADs hold the IWAD's data: made for
a test, never in git."""
import struct
import sys


def lumps(path):
    data = open(path, 'rb').read()
    n, off = struct.unpack('<ii', data[4:12])
    out = []
    for i in range(n):
        pos, size, name = struct.unpack('<ii8s', data[off + 16*i:off + 16*i + 16])
        out.append((name, data[pos:pos + size]))
    return out


def between(ls, first, last):
    names = [n.rstrip(b'\0') for n, _ in ls]
    i = names.index(first)
    j = names.index(last)
    return ls[i:j + 1]


def write(path, ls):
    body = b''.join(d for _, d in ls)
    dirpos = 12 + len(body)
    out = [b'PWAD', struct.pack('<ii', len(ls), dirpos), body]
    pos = 12
    for name, d in ls:
        out.append(struct.pack('<ii8s', pos, len(d), name))
        pos += len(d)
    open(path, 'wb').write(b''.join(out))


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    ls = lumps(sys.argv[1])
    write(sys.argv[2], between(ls, b'S_START', b'S_END'))
    write(sys.argv[3], between(ls, b'P_START', b'P_END')
          + between(ls, b'F_START', b'F_END'))


main()
