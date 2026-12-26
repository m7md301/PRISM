# Nemotron-Labs-Image — Stage 0 probe tools

Reference scripts that produced the numbers in `docs/NEMOTRON-LABS.md`.
They talk to a llama-server (llama.cpp `nemotron_h_moe`, `--moe-stream`) running
`Nemotron-Labs-Image-30B-A3B-*-pad.gguf`, and decode the token grid on a host
with torch using the upstream L24SQ decoder.

- `gen.py <prompt> --size 1024x1024 --seed 42 --server http://<host>:7860 -o tokens.json`
  builds the chat prompt through /apply-template + /tokenize, sends the token id
  array to /completion (temp 0.9, top-p 1, top-k 0), and writes the parsed grid.
- `decode_reference.py tokens.json out.png` needs the decoder half of
  `nvidia/Nemotron-Labs-Image-30B-A3B/Nemotron-Labs-Image-Tokenizer`
  (fetched by HTTP range: decoder.* + post_quant_embed.* + quantize.embedding.weight,
  1.35 GB F32) and `modeling_l24sq_vit.py` on sys.path (torch CPU works; ~60 s).

These are probe tools, not shipped code: the feature lives in PRISM (see the
design doc for M1–M4).
