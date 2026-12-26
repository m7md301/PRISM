#!/usr/bin/env python3
"""Fetch the decode-side tensors of the L24SQ tokenizer from HF and write
weights.bin (raw F32) + weights.txt (manifest for l24sq_ggml).

manifest line: name ne0 ne1 offset_bytes n_bytes   (ggml dims: ne0 fastest)
"""
import json, struct, sys, time, urllib.request

URL = "https://huggingface.co/nvidia/Nemotron-Labs-Image-30B-A3B/resolve/main/Nemotron-Labs-Image-Tokenizer/model.safetensors"
OUT_BIN = sys.argv[1] if len(sys.argv) > 1 else "weights.bin"
OUT_TXT = sys.argv[2] if len(sys.argv) > 2 else "weights.txt"


def get_range(a, b):
    for attempt in range(5):
        req = urllib.request.Request(URL, headers={'Range': f'bytes={a}-{b}', 'User-Agent': 'curl/8'})
        try:
            return urllib.request.urlopen(req, timeout=300)
        except Exception as e:  # noqa
            print('retry', a, b, e, file=sys.stderr)
            time.sleep(3)
    raise SystemExit('range fetch failed')


n0 = struct.unpack('<Q', get_range(0, 7).read(8))[0]
hdr = json.loads(get_range(8, 8 + n0 - 1).read(n0))
DATA0 = 8 + n0

keys = [k for k in hdr if k != '__metadata__' and
        (k.startswith('decoder.') or k.startswith('post_quant_embed.') or k == 'quantize.embedding.weight')]
print(f'{len(keys)} tensors', file=sys.stderr)

fo = open(OUT_BIN, 'wb')
fl = open(OUT_TXT, 'w')
off = 0
t0 = time.time()
for k in keys:
    e = hdr[k]
    assert e['dtype'] in ('F32', 'F16'), e['dtype']
    a, b = e['data_offsets']
    n = b - a
    r = get_range(DATA0 + a, DATA0 + b - 1)
    got = 0
    while got < n:
        chunk = r.read(8 << 20)
        if not chunk:
            break
        fo.write(chunk)
        got += len(chunk)
    if got != n:
        raise SystemExit(f'short read {k}: {got}/{n}')
    shp = e['shape']
    if len(shp) == 1:
        ne0, ne1 = shp[0], 1
    elif len(shp) == 2:
        ne0, ne1 = shp[1], shp[0]  # torch [out,in] -> ggml [in,out]
    else:
        raise SystemExit(f'bad shape {k} {shp}')
    fl.write(f'{k} {ne0} {ne1} {off} {n}\n')
    off += n
fo.close()
fl.close()
print(f'wrote {off/1e6:.1f} MB in {time.time()-t0:.0f}s', file=sys.stderr)
