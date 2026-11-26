import torch
import argparse
import os
import time


def carregar(path):
    print(f"Carregando {path}...")
    t0 = time.time()
    d = torch.load(path, map_location='cpu')
    if not isinstance(d, dict) or not all(k in d for k in ('stm', 'nstm', 'targets')):
        raise RuntimeError(f"{path}: esperado dict com stm/nstm/targets")
    t = d['targets']
    print(f"  N={len(t):,} | min/max={t.min().item():.2f}/{t.max().item():.2f} | "
          f"media={t.mean().item():.3f} | {time.time()-t0:.1f}s")
    return d


def main():
    ap = argparse.ArgumentParser(description='Combina dois .bin, clampa e balanceia STM.')
    ap.add_argument('--a', required=True, help='.bin antigo (ex.: dataset_30ab_70mj_seed42.bin)')
    ap.add_argument('--b', required=True, help='.bin novo (ex.: dataset_5M_tatico.bin)')
    ap.add_argument('--output', required=True, help='.bin combinado de saída')
    ap.add_argument('--clamp', type=float, default=15.0,
                    help='Clamp de target em peões (default 15.0)')
    ap.add_argument('--seed', type=int, default=42, help='Seed (default 42)')
    args = ap.parse_args()

    torch.manual_seed(args.seed)

    if not os.path.exists(args.a):
        print(f"ERRO: {args.a} não encontrado"); return
    if not os.path.exists(args.b):
        print(f"ERRO: {args.b} não encontrado"); return

    a = carregar(args.a)
    b = carregar(args.b)

    print("\nConcatenando...")
    cat = {k: torch.cat([a[k], b[k]], dim=0) for k in ('stm', 'nstm', 'targets')}
    del a, b
    print(f"  N concatenado: {len(cat['targets']):,}")

    print(f"\nClamp em ±{args.clamp} peões (remove mates e caudas)...")
    antes = (cat['targets'].abs() > args.clamp).sum().item()
    cat['targets'] = torch.clamp(cat['targets'], -args.clamp, args.clamp)
    print(f"  targets clampados: {antes:,} | "
          f"min/max agora: {cat['targets'].min().item():.2f}/{cat['targets'].max().item():.2f}")

    print("\nBalanceando STM 50/50 (positivos = negativos)...")
    t = cat['targets']
    pos = torch.where(t > 0)[0]
    neg = torch.where(t < 0)[0]
    zeros = torch.where(t == 0)[0]
    n_min = min(len(pos), len(neg))
    print(f"  positivos={len(pos):,} | negativos={len(neg):,} | zeros={len(zeros):,}")
    print(f"  n_min={n_min:,}")
    keep = torch.cat([pos[:n_min], neg[:n_min], zeros])
    keep, _ = torch.sort(keep)
    cat = {k: cat[k][keep] for k in ('stm', 'nstm', 'targets')}
    print(f"  N balanceado: {len(cat['targets']):,}")

    t = cat['targets']
    print(f"\nSalvando em {args.output}...")
    torch.save(cat, args.output)
    print(f"Concluído!")
    print(f"  N={len(t):,}")
    print(f"  stm  : {tuple(cat['stm'].shape)} {cat['stm'].dtype}")
    print(f"  nstm : {tuple(cat['nstm'].shape)} {cat['nstm'].dtype}")
    print(f"  tgt  : {tuple(t.shape)} {t.dtype}")
    print(f"  min/max/media: {t.min().item():.2f}/{t.max().item():.2f}/{t.mean().item():.3f}")


if __name__ == '__main__':
    main()