#!/usr/bin/env python3
"""Run l24sq_ggml on the saved 64x64 grid and compare with torch reference samples.

usage: compare.py <l24sq_ggml binary> <weights.bin> <weights.txt>
Reference: 512 random pixels from the torch fp32 decode of the same grid
(1024x1024 apple prompt, seed 42). F32 weights path -> uint8 must match within 2.
"""
import json, os, subprocess, sys

binary, wbin, wtxt = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join('/tmp', 'l24sq_out.ppm')
subprocess.run([binary, wtxt, wbin, os.path.join(here, 'codes.bin'), '64', '64', out], check=True)

f = open(out, 'rb')
assert f.readline().strip() == b'P6'
w, h = map(int, f.readline().split())
assert f.readline().strip() == b'255'
data = f.read(w * h * 3)
ref = json.load(open(os.path.join(here, 'ref_samples.json')))
diffs = []
for x, y, r, g, b in ref:
    i = (y * w + x) * 3
    a = (data[i], data[i + 1], data[i + 2])
    diffs.append(max(abs(a[0] - r), abs(a[1] - g), abs(a[2] - b)))
mx = max(diffs)
print(f'samples={len(diffs)} mean_abs={sum(diffs)/len(diffs):.3f} max_abs={mx} <=2: {sum(d <= 2 for d in diffs)}/{len(diffs)}')
sys.exit(0 if mx <= 2 else 1)
