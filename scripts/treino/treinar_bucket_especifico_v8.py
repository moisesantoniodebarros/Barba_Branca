import argparse
import csv
import gc
import math
import os
import struct
import time
from collections import defaultdict

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F
import torch.optim as optim
from tqdm.auto import tqdm

RAW_INPUT_SIZE = 49152
RAW_PADDING_IDX = 49152

KING_BUCKETS = 16
GLOBAL_SIZE = 768
INPUT_SIZE = KING_BUCKETS * GLOBAL_SIZE  # 12288
HIDDEN_SIZE = 1536
OUTPUT_BUCKETS = 8
QA = 255
QB = 256
MAGIC_NUMBER = 0x77332214
PADDING_IDX = INPUT_SIZE
GLOBAL_PADDING_IDX = GLOBAL_SIZE
EXPECTED_NNUE_BYTES = 37800996

KING_BUCKET_MAP_16 = [
     0,  1,  2,  3,   3,  2,  1,  0,
     4,  5,  6,  7,   7,  6,  5,  4,
     8,  8,  9,  9,   9,  9,  8,  8,
    10, 10, 11, 11,  11, 11, 10, 10,
    12, 12, 13, 13,  13, 13, 12, 12,
    12, 12, 13, 13,  13, 13, 12, 12,
    14, 14, 15, 15,  15, 15, 14, 14,
    14, 14, 15, 15,  15, 15, 14, 14,
]

CAMADAS_INFO = {
    "ab_brancas": ("abertura", "brancas", "qualquer"),
    "ab_pretas":  ("abertura", "pretas",  "qualquer"),
    "mj_eq_b":    ("meio_jogo", "brancas", "equilibrado"),
    "mj_eq_p":    ("meio_jogo", "pretas",  "equilibrado"),
    "mj_ds_b":    ("meio_jogo", "brancas", "desequilibrado"),
    "mj_ds_p":    ("meio_jogo", "pretas",  "desequilibrado"),
    "fin_eq_b":   ("final", "brancas", "equilibrado"),
    "fin_eq_p":   ("final", "pretas",  "equilibrado"),
    "fin_ds_b":   ("final", "brancas", "desequilibrado"),
    "fin_ds_p":   ("final", "pretas",  "desequilibrado"),
    "mate":       ("mate", "qualquer", "mate"),
}


def build_remap_lut_v7_to_v8(device):
    lut = np.empty(RAW_INPUT_SIZE + 1, dtype=np.int64)
    for idx in range(RAW_INPUT_SIZE):
        final_ksq = idx // 768
        rem = idx % 768
        c = rem // 384
        rem2 = rem % 384
        pt = rem2 // 64
        final_sq = rem2 % 64
        if final_ksq & 4:
            final_sq ^= 7
        lut[idx] = KING_BUCKET_MAP_16[final_ksq] * 768 + c * 384 + pt * 64 + final_sq
    lut[RAW_PADDING_IDX] = PADDING_IDX
    return torch.from_numpy(lut).to(device)


class FastNetFactorizedV8(nn.Module):
    def __init__(self, ft_bias_init=0.05):
        super().__init__()
        self.ft_global = nn.EmbeddingBag(GLOBAL_SIZE + 1, HIDDEN_SIZE, mode="sum", padding_idx=GLOBAL_PADDING_IDX)
        self.ft = nn.EmbeddingBag(INPUT_SIZE + 1, HIDDEN_SIZE, mode="sum", padding_idx=PADDING_IDX)
        self.ft_bias = nn.Parameter(torch.full((HIDDEN_SIZE,), float(ft_bias_init)))
        self.out_base = nn.Parameter(torch.empty(1, HIDDEN_SIZE * 2))
        self.out_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, HIDDEN_SIZE * 2))
        self.out_bias_base = nn.Parameter(torch.zeros(1))
        self.out_bias_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS))

    def forward(self, stm, nstm):
        piece_count = (stm != PADDING_IDX).sum(dim=1) + 1
        buckets = torch.clamp((piece_count - 2) // 4, 0, OUTPUT_BUCKETS - 1)

        stm_g = torch.where(stm == PADDING_IDX, stm.new_tensor(GLOBAL_PADDING_IDX), stm % GLOBAL_SIZE)
        nstm_g = torch.where(nstm == PADDING_IDX, nstm.new_tensor(GLOBAL_PADDING_IDX), nstm % GLOBAL_SIZE)

        t_stm = torch.clamp(self.ft(stm) + self.ft_global(stm_g) + self.ft_bias, 0.0, 1.0).square()
        t_nstm = torch.clamp(self.ft(nstm) + self.ft_global(nstm_g) + self.ft_bias, 0.0, 1.0).square()
        x = torch.cat([t_stm, t_nstm], dim=1)

        w = self.out_base + self.out_delta[buckets]
        b = self.out_bias_base + self.out_bias_delta[buckets]
        return (x * w).sum(dim=1, keepdim=True) + b.unsqueeze(1)


def export_nnue(model, filename):
    model.eval()
    w_bucket = model.ft.weight.detach()[:INPUT_SIZE, :].cpu().numpy().reshape(KING_BUCKETS, GLOBAL_SIZE, HIDDEN_SIZE)
    w_global = model.ft_global.weight.detach()[:GLOBAL_SIZE, :].cpu().numpy().reshape(1, GLOBAL_SIZE, HIDDEN_SIZE)
    ft_weight = (w_bucket + w_global).reshape(INPUT_SIZE, HIDDEN_SIZE)

    eff_w2 = (model.out_base + model.out_delta).detach().cpu().numpy()
    eff_b2 = (model.out_bias_base + model.out_bias_delta).detach().cpu().numpy()

    w1_raw = np.round(ft_weight * QA)
    w2_raw = np.round(eff_w2 * QB)
    max_w1 = int(np.max(np.abs(w1_raw)))
    max_w2 = int(np.max(np.abs(w2_raw)))

    w1 = np.clip(w1_raw, -32767, 32767).astype(np.int16)
    b1 = np.clip(np.round(model.ft_bias.detach().cpu().numpy() * QA), -32767, 32767).astype(np.int16)
    w2 = np.clip(w2_raw, -32767, 32767).astype(np.int16)

    b2_scale = (QA * QA / 2.0) * QB
    b2 = np.clip(np.round(eff_b2 * b2_scale), -2147483647, 2147483647).astype(np.int32)

    with open(filename, "wb") as f:
        f.write(struct.pack("<I", MAGIC_NUMBER))
        f.write(w1.tobytes())
        f.write(b1.tobytes())
        f.write(w2.tobytes())
        f.write(b2.tobytes())

    sz = os.path.getsize(filename)
    assert sz == EXPECTED_NNUE_BYTES, f"Tamanho inesperado: {sz} != {EXPECTED_NNUE_BYTES}"
    print(f"[NNUE v8-1536 SALVA] {filename} | {sz:,} B | max|w1|={max_w1} max|w2|={max_w2}", flush=True)


def wdl_huber_loss(pred, target, wdl_weight=0.80):
    pred_wdl = torch.sigmoid(pred / 4.0)
    tgt_wdl = torch.sigmoid(target / 4.0)
    return wdl_weight * F.mse_loss(pred_wdl, tgt_wdl) + (1.0 - wdl_weight) * F.smooth_l1_loss(pred, target, beta=1.0)


def carregar_dataset_mmap(path):
    try:
        return torch.load(path, map_location="cpu", weights_only=True, mmap=True)
    except Exception:
        return torch.load(path, map_location="cpu")


def carregar_csv_camadas(csv_path, n_esperado):
    metas = []
    with open(csv_path, "r", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            metas.append({"camada": row["camada"], "fase": row["fase"]})
    if len(metas) != n_esperado:
        raise ValueError(f"CSV tem {len(metas)} linhas, .bin tem {n_esperado}.")
    return metas


def avaliar_validacao(model, remap_lut, valid_stm, valid_nstm, valid_y, metas, device, batch_size):
    model.eval()
    soma_erro = defaultdict(float)
    soma_vies = defaultdict(float)
    cnt = defaultdict(int)
    total = len(valid_y)

    with torch.no_grad():
        for start in tqdm(range(0, total, batch_size), desc="Validando", dynamic_ncols=True, mininterval=1.0):
            end = min(start + batch_size, total)
            stm = remap_lut[valid_stm[start:end].to(device, non_blocking=True).long()]
            nstm = remap_lut[valid_nstm[start:end].to(device, non_blocking=True).long()]
            y = valid_y[start:end].to(device, non_blocking=True).float().reshape(-1, 1)

            out = model(stm, nstm)
            erros = torch.abs(out - y).squeeze(1).cpu()
            vies = (out - y).squeeze(1).cpu()

            for i in range(start, end):
                cam = metas[i]["camada"]
                fase = metas[i]["fase"]
                e = erros[i - start].item()
                v = vies[i - start].item()
                soma_erro[cam] += e; soma_vies[cam] += v; cnt[cam] += 1
                soma_erro[f"_fase_{fase}"] += e; soma_vies[f"_fase_{fase}"] += v; cnt[f"_fase_{fase}"] += 1
                soma_erro["_global"] += e; soma_vies["_global"] += v; cnt["_global"] += 1
                if cam != "mate":
                    soma_erro["_sem_mate"] += e; soma_vies["_sem_mate"] += v; cnt["_sem_mate"] += 1

    return {
        f"mae_{k}": soma_erro[k] / cnt[k] for k in cnt
    } | {
        f"vies_{k}": soma_vies[k] / cnt[k] for k in cnt
    } | {
        f"n_{k}": cnt[k] for k in cnt
    }


def tabela_camadas(result, titulo, ref_anterior=None):
    print(f"\n{'='*95}\n  {titulo}\n{'='*95}")
    print(f"{'Camada':<12} {'Fase':<10} {'Turno':<8} {'Faixa':<15} {'N':>7} {'MAE':>8} {'Δ MAE':>8} {'Viés':>8}")
    print(f"{'-'*95}")
    ordem = ["ab_brancas", "ab_pretas", "mj_eq_b", "mj_eq_p", "mj_ds_b", "mj_ds_p",
             "fin_eq_b", "fin_eq_p", "fin_ds_b", "fin_ds_p", "mate"]
    for cam in ordem:
        n = result.get(f"n_{cam}", 0)
        if n == 0:
            continue
        fase, turno, faixa = CAMADAS_INFO[cam]
        mae = result[f"mae_{cam}"] * 100
        vies = result[f"vies_{cam}"] * 100
        delta = f"{mae - ref_anterior[cam]:+.2f}" if (ref_anterior and cam in ref_anterior) else ""
        print(f"{cam:<12} {fase:<10} {turno:<8} {faixa:<15} {n:>7} {mae:>8.2f} {delta:>8} {vies:>+8.2f}")
    print(f"{'-'*95}")
    for label, key in [("ABERTURA", "_fase_abertura"), ("MEIO_JOGO", "_fase_meio_jogo"),
                       ("FINAIS", "_fase_final"), ("SEM_MATE", "_sem_mate"), ("GLOBAL", "_global")]:
        if result.get(f"n_{key}", 0) > 0:
            print(f"{label:<12} {'':<10} {'':<8} {'':<15} {result[f'n_{key}']:>7} "
                  f"{result[f'mae_{key}']*100:>8.2f} {'':>8} {result[f'vies_{key}']*100:>+8.2f}")
    print(f"{'='*95}\n", flush=True)
    return {cam: result[f"mae_{cam}"] * 100 for cam in ordem if result.get(f"n_{cam}", 0) > 0}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--resume", required=True, help="Checkpoint .pt base da v8")
    ap.add_argument("--dataset", required=True, help="Dataset .bin (formato 49152)")
    ap.add_argument("--buckets", required=True, help="Ex.: 0,1,2 (finais) | 3,4,5 (meio-jogo) | 6,7 (abertura)")
    ap.add_argument("--output", default="/content/barba_branca_v8_1536_ft.nnue")
    ap.add_argument("--epochs", type=int, default=6)
    ap.add_argument("--batch", type=int, default=16384)
    ap.add_argument("--lr", type=float, default=3e-4)
    ap.add_argument("--min-lr", type=float, default=1e-5)
    ap.add_argument("--delta-decay", type=float, default=1e-3)
    ap.add_argument("--wdl-weight", type=float, default=0.80)
    ap.add_argument("--metric", choices=["final", "meio_jogo", "abertura", "sem_mate"], default="sem_mate")
    ap.add_argument("--validar", type=str, default=None)
    ap.add_argument("--validar-csv", type=str, default=None)
    ap.add_argument("--seed", type=int, default=42)
    args = ap.parse_args()

    target_buckets = sorted({int(x.strip()) for x in args.buckets.split(",")})
    frozen_buckets = [b for b in range(OUTPUT_BUCKETS) if b not in target_buckets]
    print(f"[CIRÚRGICO v8] Buckets treináveis: {target_buckets} | Congelados (bit-a-bit): {frozen_buckets}", flush=True)

    torch.manual_seed(args.seed)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    remap_lut = build_remap_lut_v7_to_v8(device)

    bucket_mask = torch.zeros(OUTPUT_BUCKETS, device=device)
    for b in target_buckets:
        bucket_mask[b] = 1.0

    model = FastNetFactorizedV8().to(device)
    model.load_state_dict(torch.load(args.resume, map_location="cpu", weights_only=True))

    # Congela tudo exceto out_delta e out_bias_delta dos buckets escolhidos
    for name, p in model.named_parameters():
        p.requires_grad_(name in ("out_delta", "out_bias_delta"))

    model.out_delta.register_hook(lambda g: g * bucket_mask.unsqueeze(1))
    model.out_bias_delta.register_hook(lambda g: g * bucket_mask)

    orig_out_delta = model.out_delta.detach().clone()
    orig_out_bias_delta = model.out_bias_delta.detach().clone()

    data = carregar_dataset_mmap(args.dataset)
    data_stm, data_nstm, data_y = data["stm"], data["nstm"], data["targets"]
    total_pos = len(data_y)
    num_batches = math.ceil(total_pos / args.batch)

    valid_stm = valid_nstm = valid_y = metas_val = None
    if args.validar:
        vdata = carregar_dataset_mmap(args.validar)
        valid_stm, valid_nstm, valid_y = vdata["stm"], vdata["nstm"], vdata["targets"]
        metas_val = carregar_csv_camadas(args.validar_csv, len(valid_y))

    optimizer = optim.AdamW([
        {"params": [model.out_delta], "weight_decay": args.delta_decay},
        {"params": [model.out_bias_delta], "weight_decay": 0.0},
    ], lr=args.lr)

    total_steps = max(1, args.epochs * num_batches)
    scheduler = optim.lr_scheduler.CosineAnnealingLR(optimizer, T_max=total_steps, eta_min=args.min_lr)

    metric_key = f"mae__fase_{args.metric}" if args.metric != "sem_mate" else "mae__sem_mate"
    best_path = args.output.replace(".nnue", "_best.nnue") if args.output.endswith(".nnue") else f"{args.output}_best.nnue"
    ref_anterior = None
    best_score = float("inf")

    if args.validar:
        res = avaliar_validacao(model, remap_lut, valid_stm, valid_nstm, valid_y, metas_val, device, 32768)
        ref_anterior = tabela_camadas(res, "MAE inicial (antes do fine-tuning cirúrgico)")
        best_score = res.get(metric_key, float("inf")) * 100

    for ep in range(args.epochs):
        model.train()
        perm = torch.randperm(num_batches).tolist()
        sum_mae = used_pos = 0
        t0 = time.time()

        pbar = tqdm(perm, desc=f"Época {ep+1}/{args.epochs}", dynamic_ncols=True, mininterval=1.0)
        for b_idx in pbar:
            s = b_idx * args.batch
            e = min(s + args.batch, total_pos)

            stm = remap_lut[data_stm[s:e].to(device, non_blocking=True).long()]
            nstm = remap_lut[data_nstm[s:e].to(device, non_blocking=True).long()]
            y = data_y[s:e].to(device, non_blocking=True).float().reshape(-1, 1)

            piece_count = (stm != PADDING_IDX).sum(dim=1) + 1
            buckets = torch.clamp((piece_count - 2) // 4, 0, OUTPUT_BUCKETS - 1)
            mask = bucket_mask[buckets].bool()

            if not mask.any():
                scheduler.step()
                continue

            stm, nstm, y = stm[mask], nstm[mask], y[mask]

            optimizer.zero_grad(set_to_none=True)
            out = model(stm, nstm)
            loss = wdl_huber_loss(out, y, wdl_weight=args.wdl_weight)
            loss.backward()
            optimizer.step()
            scheduler.step()

            # Garante bit-a-bit que buckets congelados não sofrem weight decay do AdamW
            if frozen_buckets:
                with torch.no_grad():
                    model.out_delta[frozen_buckets] = orig_out_delta[frozen_buckets]
                    model.out_bias_delta[frozen_buckets] = orig_out_bias_delta[frozen_buckets]

            with torch.no_grad():
                n_b = len(y)
                sum_mae += torch.abs(out - y).sum().item()
                used_pos += n_b

        mae_ep = (sum_mae / max(1, used_pos)) * 100
        print(f"\nÉpoca {ep+1}: MAE treino ({used_pos:,} pos nos buckets {target_buckets}) = {mae_ep:.2f} cp | {(time.time()-t0):.1f}s", flush=True)

        if args.validar:
            res = avaliar_validacao(model, remap_lut, valid_stm, valid_nstm, valid_y, metas_val, device, 32768)
            ref_anterior = tabela_camadas(res, f"Época {ep+1}", ref_anterior)
            cur = res.get(metric_key, float("inf")) * 100
            if cur < best_score:
                best_score = cur
                export_nnue(model, best_path)
                torch.save(model.state_dict(), f"{best_path}.pt")
                print(f"[NOVO MELHOR ({args.metric}) = {best_score:.2f} cp] salvo em {best_path}", flush=True)

        export_nnue(model, args.output)
        torch.save(model.state_dict(), f"{args.output}.pt")

    gc.collect()
    if device.type == "cuda":
        torch.cuda.empty_cache()


if __name__ == "__main__":
    main()