#!/usr/bin/env python3
"""Stage 0 first-image probe: PS5LM (llama-server on the PS5) -> visual token grid.

Adapted from shefowl/Nemotron-Labs-Image-30B-A3B-GGUF tools/generate.py (same recipe).
Writes JSON: {grid: [[code,...],...], tokens: [...], timings: {...}} for a host-side decode.
"""
import argparse, json, sys, time, urllib.request

SYSTEM = ("Generate an image matching the requested resolution by detailing the color, "
          "quantity, text, shape, size, texture, spatial relationships of the objects and background.")
IMG_START, IMG_END, VIS_ROW = 131072, 131073, 131074
VIS0, VIS1 = 131075, 327635
PATCH = 16


def post(server, path, body, timeout=7200):
    req = urllib.request.Request(server.rstrip('/') + path, json.dumps(body).encode(),
                                 {"Content-Type": "application/json", "Host": "localhost:7860"})
    return json.load(urllib.request.urlopen(req, timeout=timeout))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("prompt")
    ap.add_argument("--size", default="512x512")
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--temp", type=float, default=0.9)
    ap.add_argument("--server", default="http://100.67.205.82:7860")
    ap.add_argument("-o", "--out", default="tokens.json")
    ap.add_argument("--extra", type=int, default=64)
    a = ap.parse_args()
    W, H = map(int, a.size.lower().split("x"))
    assert W % PATCH == 0 and H % PATCH == 0
    gw, gh = W // PATCH, H // PATCH

    msgs = [{"role": "system", "content": SYSTEM},
            {"role": "user", "content": f"Generate a {W}x{H} image.\n\n{a.prompt}"}]
    text = post(a.server, "/apply-template", {"messages": msgs, "chat_template_kwargs": {"enable_thinking": False}})["prompt"]
    ids = post(a.server, "/tokenize", {"content": text, "add_special": False, "parse_special": True})["tokens"]
    print(f"prompt tokens: {len(ids)}", file=sys.stderr)

    t = time.time()
    o = post(a.server, "/completion", dict(prompt=ids, n_predict=gh * (gw + 1) + a.extra if a.extra else 4352, temperature=a.temp,
                                           top_p=1.0, top_k=0, min_p=0.0, typical_p=1.0, repeat_penalty=1.0,
                                           seed=a.seed, return_tokens=True, cache_prompt=False))
    dt = time.time() - t
    toks = o.get("tokens") or []
    print(f"{len(toks)} tokens in {dt:.1f} s, timings={json.dumps(o.get('timings', {}))}", file=sys.stderr)

    grid = None
    try:
        s = toks.index(IMG_START)
        e = toks.index(IMG_END, s + 1)
        rows, cur = [], None
        for tk in toks[s + 1:e]:
            if tk == VIS_ROW:
                if cur is not None:
                    rows.append(cur)
                cur = []
            elif VIS0 <= tk < VIS1 and cur is not None:
                cur.append(tk - VIS0)
            elif cur is not None:
                raise ValueError(f"non-visual token {tk} inside grid")
        if cur is not None:
            rows.append(cur)
        grid = rows
        print(f"grid: {len(rows)} rows, widths {sorted(set(len(r) for r in rows))}", file=sys.stderr)
    except ValueError as ex:
        print(f"no clean grid: {ex}; first tokens {toks[:24]}", file=sys.stderr)

    json.dump({"tokens": toks, "grid": grid, "size": [W, H], "seed": a.seed,
               "seconds": dt, "timings": o.get("timings", {}), "stop_type": o.get("stop_type"),
               "first": toks[:64]}, open(a.out, "w"))
    print("saved", a.out, file=sys.stderr)


if __name__ == "__main__":
    main()
