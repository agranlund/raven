#!/usr/bin/env python3
#
# nologo.py <xaaes.rsc>   blank the XaAES desktop logo (cicon 9, 192x61)
#
import struct
import sys

LOGO = 9

path = sys.argv[1]
d = bytearray(open(path, "rb").read())

rssize = struct.unpack(">H", d[34:36])[0]
ctab = struct.unpack(">I", d[rssize + 4:rssize + 8])[0]
n = 0
while struct.unpack(">i", d[ctab + 4 * n:ctab + 4 * n + 4])[0] != -1:
    n += 1
if n <= LOGO:
    sys.exit(f"nologo: only {n} cicons in {path}")

p = ctab + 4 * n + 4
for i in range(n):
    w, h = struct.unpack(">hh", d[p + 22:p + 26])
    nres = struct.unpack(">I", d[p + 34:p + 38])[0]
    mono = (w + 15) // 16 * 2 * h
    if i == LOGO and (w, h) != (192, 61):
        sys.exit(f"nologo: cicon {LOGO} is {w}x{h}, expected 192x61")
    p += 38
    if i == LOGO:
        d[p:p + 2 * mono] = bytes(2 * mono)
    p += 2 * mono + 12
    for r in range(nres):
        planes = struct.unpack(">h", d[p:p + 2])[0]
        sel = struct.unpack(">I", d[p + 10:p + 14])[0]
        size = (mono * planes + mono) * (2 if sel else 1)
        p += 22
        if i == LOGO:
            d[p:p + size] = bytes(size)
        p += size
    if i == LOGO:
        break

open(path, "wb").write(d)
print(f"nologo: blanked cicon {LOGO} in {path}")
