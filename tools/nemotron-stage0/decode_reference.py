import json, sys, types, time
import torch, torch.nn as nn, torch.nn.functional as F

# minimal transformers stub (we only use the plain nn.Module decoder path)
tr = types.ModuleType('transformers')
class PretrainedConfig: pass
class PreTrainedModel(nn.Module):
    def __init__(self, config=None): super().__init__()
tr.PretrainedConfig = PretrainedConfig; tr.PreTrainedModel = PreTrainedModel
sys.modules['transformers'] = tr
sys.path.insert(0, '/tmp/nemodec')
import l24sq.modeling_l24sq_vit as M
from safetensors.torch import load_file
from PIL import Image

tok = json.load(open(sys.argv[1]))
grid = tok['grid']; gh, gw = len(grid), len(grid[0])
out_path = sys.argv[2] if len(sys.argv) > 2 else 'out.png'
print('grid', gh, gw, flush=True)
t0 = time.time()
sd = load_file('/tmp/nemodec/decoder_f32.safetensors')
print('loaded tensors', len(sd), round(time.time()-t0,1), 's', flush=True)
dkeys = {k[len('decoder.'):]: v for k, v in sd.items() if k.startswith('decoder.')}
pkeys = {k[len('post_quant_embed.'):]: v for k, v in sd.items() if k.startswith('post_quant_embed.')}
with torch.device('meta'):
    dec = M.LlamaTransformerDecoder(patch_size=16, width=1024, layers=24, heads=16, mlp_ratio=4.0,
                                    use_ffn_output=True, dim_ffn_output=3072, vit_rope_theta=10000.0,
                                    out_inner_feat=False)
    pq = nn.Linear(24, 1024)
missing1 = dec.load_state_dict(dkeys, assign=True, strict=False)
missing2 = pq.load_state_dict(pkeys, assign=True, strict=False)
print('missing', missing1.missing_keys[:5], missing2.missing_keys, flush=True)
dec.eval(); pq.eval()
codes = torch.tensor([c for r in grid for c in r], dtype=torch.long)
cb = sd['quantize.embedding.weight']
quant = F.normalize(cb[codes], dim=-1)
t0 = time.time()
with torch.inference_mode():
    x = pq(quant).unsqueeze(0)
    img = dec(x, grid_sizes=[(gh, gw)])
print('decoded in', round(time.time()-t0,1), 's', img.shape, flush=True)
px = ((img.float().clamp(-1, 1) + 1) / 2 * 255).round().to(torch.uint8).permute(0, 2, 3, 1)[0].cpu().numpy()
Image.fromarray(px).save(out_path)
print('saved', out_path, flush=True)
