#!/usr/bin/env python3
"""patch_m3dl.py <libm3dl.a> <outdir>

M3DL loads and stores its fog colour with chnorm set, which clamps red and blue
to 127 in an RGB buffer. This clears the bit in the two objects that do it.
"""

import sys


def members(path):
    d = open(path, 'rb').read()
    p = 8
    names = b''
    assert d[:8] == b'!<arch>\n'
    while p + 60 <= len(d):
        h = d[p : p + 60]
        n = h[:16].decode().strip()
        size = int(h[48:58])
        body = d[p + 60 : p + 60 + size]
        if n == '//':
            names = body
        else:
            if n[0] == '/' and n[1:].isdigit():
                n = names[int(n[1:]) :].split(b'\n')[0].decode()
            yield n.rstrip('/'), body
        p += 60 + size + (size & 1)


old, new = bytes.fromhex('888200109540'), bytes.fromhex('880200109540')
want = {'mprinltb.o': 58, 'mprxtrcl.o': 1}
for n, b in members(sys.argv[1]):
    if n in want:
        c = b.count(old)
        if c != want.pop(n):
            sys.exit(f'{n}: found {c} places to patch, expected a different libm3dl.a')
        open(f'{sys.argv[2]}/{n}', 'wb').write(b.replace(old, new))
if want:
    sys.exit(f'not in the library: {list(want)}')
