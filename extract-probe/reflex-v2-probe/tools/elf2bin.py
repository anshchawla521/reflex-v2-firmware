#!/usr/bin/env python3
"""elf2bin.py in.elf out.bin - keep only the flash contents (0x08000000, 64K)."""
import struct, sys
e = open(sys.argv[1], 'rb').read()
phoff, = struct.unpack_from('<I', e, 28); phsz, phn = struct.unpack_from('<HH', e, 42)
out = bytearray()
for i in range(phn):
    typ, off, _, pa, fsz = struct.unpack_from('<5I', e, phoff + i * phsz)
    if typ == 1 and fsz and 0x08000000 <= pa < 0x08010000:
        a = pa - 0x08000000
        out.extend(b'\xff' * (a + fsz - len(out))); out[a:a + fsz] = e[off:off + fsz]
open(sys.argv[2], 'wb').write(out)
