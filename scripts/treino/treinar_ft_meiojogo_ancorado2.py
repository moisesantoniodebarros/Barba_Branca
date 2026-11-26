#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
treinar_ft_meiojogo_ancorado.py

Fine-tuning cirúrgico da rede Barba Branca (HalfKP 49152/1024) para meio-jogo
tático, com âncora por batch e early stopping por fase.

Integração:
  - Reusa FastNet e export_nnue de treinar_colab_barba_branca_validacao.py.
  - Reusa get_indices_into_array de converter_para_binario.py para avaliação.
  - Carrega .bin no formato {stm, nstm, targets} (int32 [N,32] / float32 [N]).
  - Target em peões; inferência ×100 para cp.
"""

import argparse
import json
import sys
import time
from pathlib import Path

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F
from torch.utils.data import DataLoader, TensorDataset

from converter_para_binario import get_indices_into_array, PADDING_IDX
from treinar_colab_barba_branca_validacao import FastNet, export_nnue

# ---------------------------------------------------------------------------
# Constantes do pipeline (NÃO MUDAR)
# ---------------------------------------------------------------------------
INPUT_SIZE   = 49152
HIDDEN_SIZE  = 1024
QA, QB       = 255, 64

MAT_ABERTURA_MIN = 40
MAT_MEIOJOGO_MIN = 14
PECE_VALOR = {'p':1,'n':3,'b':3,'r':5,'q':9,'k':0,
              'P':1,'N':3,'B':3,'R':5,'Q':9,'K':0}


# ---------------------------------------------------------------------------
# Loaders
# ---------------------------------------------------------------------------
def carregar_bin(path: Path):
    """Carrega {stm, nstm, targets}. stm/nstm: int32 [N,32]; targets: float32 [N]."""
    obj = torch.load(str(path), map_location='cpu', mmap=True)
    if not isinstance(obj, dict):
        raise RuntimeError(f'{path}: esperado dict com stm/nstm/targets')
    stm = obj['stm'].long()
    nstm = obj['nstm'].long()
    tgt = obj['targets'].float()
    if tgt.dim() > 1:
        tgt = tgt.view(-1)
    return TensorDataset(stm, nstm, tgt)


def iter_ciclico(loader):
    while True:
        for batch in loader:
            yield batch


# ---------------------------------------------------------------------------
# Avaliação por fase — reusa get_indices_into_array
# ---------------------------------------------------------------------------
def material_total(fen_board: str) -> int:
    return sum(PECE_VALOR.get(c, 0) for c in fen_board)


def classify_phase(mat: int) -> str:
    if mat > MAT_ABERTURA_MIN: return 'abertura'
    if mat > MAT_MEIOJOGO_MIN: return 'meiojogo'
    return 'final'


def features_de_fen(fen: str):
    """(stm_idx, nstm_idx) como np.int32 [32] via get_indices_into_array."""
    stm = np.full((1, 32), PADDING_IDX, dtype=np.int32)
    nstm = np.full((1, 32), PADDING_IDX, dtype=np.int32)
    get_indices_into_array(fen, stm, nstm, 0)
    return stm[0], nstm[0]


@torch.no_grad()
def avaliar_por_fase(model, epd_path, device, limite=None):
    """Streaming no EPD. Ignora mates (|score|>=10000) no MAE."""
    model.eval()
    somas = {'abertura':[0.0,0], 'meiojogo':[0.0,0], 'final':[0.0,0]}
    n = 0
    with open(epd_path, 'r', encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            parts = line.split(';')
            if len(parts) < 2:
                continue
            fen = parts[0].strip()
            try:
                ev_cp = int(parts[1].split()[1])
            except (IndexError, ValueError):
                continue
            if abs(ev_cp) >= 10000:
                continue

            campos = fen.split()
            if len(campos) < 4:
                continue
            mat = material_total(campos[0])
            fase = classify_phase(mat)

            stm_np, nstm_np = features_de_fen(fen)
            stm_t  = torch.from_numpy(stm_np).long().unsqueeze(0).to(device)
            nstm_t = torch.from_numpy(nstm_np).long().unsqueeze(0).to(device)
            # FastNet devolve [B,1]; target em peões -> ×100 para cp
            pred_cp = model(stm_t, nstm_t).squeeze().item() * 100.0

            erro = abs(pred_cp - ev_cp)
            somas[fase][0] += erro
            somas[fase][1] += 1
            n += 1
            if limite and n >= limite:
                break

    res = {k: (v[0]/v[1] if v[1] else float('nan')) for k,v in somas.items()}
    res['global'] = sum(s[0] for s in somas.values()) / max(1, sum(s[1] for s in somas.values()))
    res['n'] = n
    return res


# ---------------------------------------------------------------------------
# Treino
# ---------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--base', required=True, type=Path)
    ap.add_argument('--novo', required=True, type=Path)
    ap.add_argument('--ancora', required=True, type=Path)
    ap.add_argument('--val-epd', type=Path, default=None)
    ap.add_argument('--output-pt', required=True, type=Path)
    ap.add_argument('--output-nnue', required=True, type=Path)
    ap.add_argument('--lr', type=float, default=2e-7)
    ap.add_argument('--batch', type=int, default=2048)
    ap.add_argument('--epochs', type=int, default=1)
    ap.add_argument('--anchor-ratio', type=float, default=0.30)
    ap.add_argument('--warmup', type=int, default=200)
    ap.add_argument('--eval-every', type=int, default=500)
    ap.add_argument('--tol-fase', type=float, default=1.0)
    ap.add_argument('--tol-mj-melhora', type=float, default=0.5)
    ap.add_argument('--device', default='cuda' if torch.cuda.is_available() else 'cpu')
    ap.add_argument('--seed', type=int, default=42)
    ap.add_argument('--resume', type=Path, default=None)
    ap.add_argument('--max-steps', type=int, default=None)
    args = ap.parse_args()

    torch.manual_seed(args.seed)
    device = torch.device(args.device)

    # ---- Modelo base (FastNet do pipeline) ----
    model = FastNet().to(device)
    ckpt_path = args.resume or args.base
    ckpt = torch.load(str(ckpt_path), map_location=device)
    if isinstance(ckpt, dict) and 'state_dict' in ckpt:
        model.load_state_dict(ckpt['state_dict'])
    elif isinstance(ckpt, dict) and 'model' in ckpt:
        model.load_state_dict(ckpt['model'])
    else:
        model.load_state_dict(ckpt)
    model.train()
    print(f'[info] base carregada: {ckpt_path}', file=sys.stderr)

    # ---- Loaders ----
    ds_novo = carregar_bin(args.novo)
    ds_anc  = carregar_bin(args.ancora)
    print(f'[info] novo={len(ds_novo)} ancora={len(ds_anc)}', file=sys.stderr)

    dl_novo = DataLoader(ds_novo, batch_size=args.batch, shuffle=True,
                         drop_last=True, num_workers=0)
    dl_anc  = DataLoader(ds_anc,  batch_size=args.batch, shuffle=True,
                         drop_last=True, num_workers=0)
    it_novo = iter_ciclico(dl_novo)
    it_anc  = iter_ciclico(dl_anc)

    # ---- Otimizador + warmup ----
    opt = torch.optim.Adam(model.parameters(), lr=args.lr)
    def lr_lambda(step):
        if step < args.warmup:
            return (step + 1) / max(1, args.warmup)
        return 1.0
    sched = torch.optim.lr_scheduler.LambdaLR(opt, lr_lambda)

    # ---- Baseline por fase ----
    base_fases = None
    if args.val_epd:
        print('[info] calculando baseline por fase...', file=sys.stderr)
        base_fases = avaliar_por_fase(model, args.val_epd, device)
        print(f'[baseline] {json.dumps(base_fases, indent=2)}', file=sys.stderr)
    else:
        print('[aviso] sem --val-epd: early stopping por fase desativado', file=sys.stderr)

    # ---- Loop ----
    n_novo = int(args.batch * (1 - args.anchor_ratio))
    n_anc  = args.batch - n_novo
    total_steps = args.epochs * len(dl_novo)
    print(f'[info] steps totais ~ {total_steps} (n_novo={n_novo}, n_anc={n_anc})',
          file=sys.stderr)

    melhor_mj = float('inf')
    melhor_step = -1
    step = 0
    t0 = time.time()
    abortado = False

    for epoch in range(args.epochs):
        for _ in range(len(dl_novo)):
            step += 1
            x_novo, y_novo, tgt_novo = next(it_novo)   # y_novo = nstm
            x_anc,  y_anc,  tgt_anc  = next(it_anc)

            # mix 70/30 por batch
            stm_idx  = torch.cat([x_novo[:n_novo], x_anc[:n_anc]], dim=0).to(device).long()
            nstm_idx = torch.cat([y_novo[:n_novo], y_anc[:n_anc]], dim=0).to(device).long()
            tgt      = torch.cat([tgt_novo[:n_novo], tgt_anc[:n_anc]], dim=0).to(device).float().reshape(-1, 1)

            pred = model(stm_idx, nstm_idx)            # [B, 1]
            loss = F.mse_loss(pred, tgt)
            opt.zero_grad(set_to_none=True)
            loss.backward()
            opt.step()
            sched.step()

            if step % 100 == 0:
                print(f'[step {step}/{total_steps}] loss={loss.item():.4f} '
                      f'lr={sched.get_last_lr()[0]:.2e} '
                      f'({time.time()-t0:.0f}s)', file=sys.stderr)

            # ---- Avaliação + early stopping por fase ----
            if base_fases and step % args.eval_every == 0:
                fases = avaliar_por_fase(model, args.val_epd, device)
                print(f'[eval step {step}] {json.dumps(fases)}', file=sys.stderr)

                piorou_ab  = fases['abertura'] > base_fases['abertura'] + args.tol_fase
                piorou_fin = fases['final']    > base_fases['final']    + args.tol_fase
                melhorou_mj = fases['meiojogo'] < base_fases['meiojogo'] - args.tol_mj_melhora

                if piorou_ab or piorou_fin:
                    print(f'[early-stop] step {step}: ab/fin pioraram; abortando.',
                          file=sys.stderr)
                    abortado = True
                    break

                if melhorou_mj and not piorou_ab and not piorou_fin:
                    if fases['meiojogo'] < melhor_mj:
                        melhor_mj = fases['meiojogo']
                        melhor_step = step
                        torch.save(model.state_dict(), str(args.output_pt))
                        print(f'[save] step {step} (mj={melhor_mj:.2f}) -> {args.output_pt}',
                              file=sys.stderr)

            if args.max_steps and step >= args.max_steps:
                print(f'[sanity] max-steps={args.max_steps} atingido; parando.',
                      file=sys.stderr)
                abortado = True
                break
        if abortado:
            break

    # ---- Export final (.nnue) ----
    if melhor_step == -1:
        print('[fim] nenhum checkpoint passou nos critérios; .nnue NÃO exportado.',
              file=sys.stderr)
        return
    model.load_state_dict(torch.load(str(args.output_pt), map_location=device))
    model.eval()
    export_nnue(model, str(args.output_nnue))
    print(f'[fim] melhor step={melhor_step} mj={melhor_mj:.2f} -> {args.output_nnue}',
          file=sys.stderr)


if __name__ == '__main__':
    main()