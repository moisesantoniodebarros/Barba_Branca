import torch
import argparse
import os

ap = argparse.ArgumentParser()
ap.add_argument('--ancora', required=True)
ap.add_argument('--cirurgico', required=True)
ap.add_argument('--output', required=True)
ap.add_argument('--ratio-cirurgico', type=float, default=0.20)
ap.add_argument('--clamp', type=float, default=15.0)
ap.add_argument('--seed', type=int, default=42)
args = ap.parse_args()

torch.manual_seed(args.seed)

print(f"Carregando {args.ancora}...")
a = torch.load(args.ancora, map_location='cpu')
print(f"  N={len(a['targets']):,}")
print(f"Carregando {args.cirurgico}...")
b = torch.load(args.cirurgico, map_location='cpu')
print(f"  N={len(b['targets']):,}")

n_cir = len(b['targets'])
n_anc = int(n_cir * (1 - args.ratio_cirurgico) / args.ratio_cirurgico)
n_anc = min(n_anc, len(a['targets']))
print(f"Mix alvo: {n_anc:,} âncora + {n_cir:,} cirúrgico "
      f"(ratio cirúrgico real = {n_cir/(n_anc+n_cir):.3f})")

idx_anc = torch.randperm(len(a['targets']))[:n_anc]
anc = {k: a[k][idx_anc] for k in ('stm','nstm','targets')}

cat = {k: torch.cat([anc[k], b[k]], dim=0) for k in ('stm','nstm','targets')}
cat['targets'] = torch.clamp(cat['targets'], -args.clamp, args.clamp)

t = cat['targets']
pos = torch.where(t > 0)[0]; neg = torch.where(t < 0)[0]; zeros = torch.where(t == 0)[0]
n_min = min(len(pos), len(neg))
keep = torch.cat([pos[:n_min], neg[:n_min], zeros])
keep, _ = torch.sort(keep)
cat = {k: cat[k][keep] for k in ('stm','nstm','targets')}

print(f"N final: {len(cat['targets']):,}")
print(f"min/max/media: {cat['targets'].min().item():.2f}/{cat['targets'].max().item():.2f}/{cat['targets'].mean().item():.3f}")
torch.save(cat, args.output)
print(f"Salvo: {args.output}")