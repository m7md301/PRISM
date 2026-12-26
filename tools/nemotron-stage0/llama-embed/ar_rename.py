#!/usr/bin/env python3
"""Unpack an ar archive duplicate-safe, rename every object's symbols through
objcopy --redefine-syms <renames.txt>, repack it. Used to give llama.cpp's
static libraries an lcx_ symbol prefix before linking them next to the ggml
that stable-diffusion.cpp carries (see README.md).

usage: ar_rename.py <in.a> <out.a> <renames.txt>
"""
import os
import shutil
import subprocess
import sys
import tempfile


def read_ar(path):
    data = open(path, 'rb').read()
    assert data[:8] == b'!<arch>\n', 'not an ar archive'
    pos = 8
    mem = []
    while pos < len(data):
        hdr = data[pos:pos + 60]
        pos += 60
        size = int(hdr[48:58].decode().strip())
        body = data[pos:pos + size]
        pos += size + (size % 2)
        mem.append((hdr[:16].decode('latin1').strip(), body))
    ltab = b''
    for nm, body in mem:
        if nm == '//':
            ltab = body
    out = []
    for nm, body in mem:
        if nm in ('/', '//', '/SYM64/'):
            continue
        if nm.startswith('/') and nm[1:].isdigit():
            off = int(nm[1:])
            nm = ltab[off:ltab.find(b'\n', off)].decode('latin1')
        out.append((nm.rstrip('/'), body))
    return out


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    src, dst, ren = sys.argv[1:4]
    objs = read_ar(src)
    tmp = tempfile.mkdtemp(prefix='ar_rename_')
    try:
        new = []
        for i, (nm, body) in enumerate(objs):
            p = os.path.join(tmp, 'm%03d.o' % i)
            open(p, 'wb').write(body)
            if body[:4] == b'\x7fELF':
                subprocess.run(['objcopy', '--redefine-syms=' + ren, p], check=True)
            new.append(p)
        if os.path.exists(dst):
            os.remove(dst)
        subprocess.run(['ar', 'rcs', dst] + new, check=True)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print('ar_rename: %s: %d members' % (os.path.basename(dst), len(objs)))


if __name__ == '__main__':
    main()
