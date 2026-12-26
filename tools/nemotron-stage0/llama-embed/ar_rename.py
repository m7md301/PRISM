import subprocess, sys, os, shutil

def read_ar(path):
    data = open(path, 'rb').read()
    assert data[:8] == b'!<arch>\n'
    pos = 8; mem = []
    while pos < len(data):
        hdr = data[pos:pos+60]; pos += 60
        size = int(hdr[48:58].decode().strip())
        body = data[pos:pos+size]; pos += size + (size % 2)
        nm = hdr[:16].decode('latin1').strip()
        mem.append((nm, body))
    # long name table
    ltab = b''
    for nm, body in mem:
        if nm == '//': ltab = body
    out = []
    for nm, body in mem:
        if nm in ('/', '//', '/SYM64/'):
            continue
        if nm.startswith('/') and nm[1:].isdigit():
            off = int(nm[1:]); end = ltab.find(b'\n', off); nm = ltab[off:end].decode('latin1').rstrip('/')
        out.append((nm.rstrip('/'), body))
    return out

src, dst, ren = sys.argv[1:4]
objs = read_ar(src)
tmp = '/tmp/prefix_test/_tmp_ar'
shutil.rmtree(tmp, ignore_errors=True); os.makedirs(tmp)
new = []
for i, (nm, body) in enumerate(objs):
    p = os.path.join(tmp, f'm{i:03d}.o')
    open(p, 'wb').write(body)
    if body[:4] == b'\x7fELF':
        subprocess.run(['objcopy', '--redefine-syms=' + ren, p], check=True)
    new.append(p)
if os.path.exists(dst): os.remove(dst)
subprocess.run(['ar', 'rcs', dst] + new, check=True)
print(os.path.basename(dst), len(objs), 'members')
