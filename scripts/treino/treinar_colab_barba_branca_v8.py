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

# Formato bruto dos datasets .bin v4/v5/finais (64 King Buckets sem HM)
RAW_INPUT_SIZE = 49152
RAW_PADDING_IDX = 49152

# Arquitetura v8: 16 King Buckets (HM) x 768 -> 1536x2 SCReLU -> 8 Output Buckets
KING_BUCKETS = 16
GLOBAL_SIZE = 768
INPUT_SIZE = KING_BUCKETS * GLOBAL_SIZE  # 12288
HIDDEN_SIZE = 1536
OUTPUT_BUCKETS = 8
QA = 255
QB = 256
MAGIC_NUMBER = 0x77332214
PADDING_IDX = INPUT_SIZE                 # 12288
GLOBAL_PADDING_IDX = GLOBAL_SIZE         # 768
EXPECTED_NNUE_BYTES = 37800996

# Idêntico ao kKingBucketMap16 em Nnue.cpp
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
    """Cria LUT [49153] na GPU para converter índices 49152 -> 12288 (16 King Buckets + HM) em tempo real."""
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
        kb = KING_BUCKET_MAP_16[final_ksq]
        lut[idx] = kb * 768 + c * 384 + pt * 64 + final_sq

    lut[RAW_PADDING_IDX] = PADDING_IDX

    # Autoteste exaustivo de simetria horizontal (49.152 combinações)
    for ksq in range(64):
        assert KING_BUCKET_MAP_16[ksq] == KING_BUCKET_MAP_16[ksq ^ 7]
        for c in range(2):
            for pt in range(6):
                for sq in range(64):
                    i1 = ksq * 768 + c * 384 + pt * 64 + sq
                    i2 = (ksq ^ 7) * 768 + c * 384 + pt * 64 + (sq ^ 7)
                    assert lut[i1] == lut[i2], f"Falha HM em ksq={ksq}, sq={sq}"

    assert int(lut[:RAW_INPUT_SIZE].min()) == 0
    assert int(lut[:RAW_INPUT_SIZE].max()) == INPUT_SIZE - 1
    assert int(lut[RAW_PADDING_IDX]) == PADDING_IDX
    return torch.from_numpy(lut).to(device)


class FastNetFactorizedV8(nn.Module):
    def __init__(self, ft_bias_init=0.05):
        super().__init__()
        self.ft_global = nn.EmbeddingBag(
            GLOBAL_SIZE + 1, HIDDEN_SIZE, mode="sum", padding_idx=GLOBAL_PADDING_IDX
        )
        self.ft = nn.EmbeddingBag(
            INPUT_SIZE + 1, HIDDEN_SIZE, mode="sum", padding_idx=PADDING_IDX
        )
        self.ft_bias = nn.Parameter(torch.full((HIDDEN_SIZE,), float(ft_bias_init)))

        # 8 Output Buckets fatorizados: base compartilhada + delta por fase
        self.out_base = nn.Parameter(torch.empty(1, HIDDEN_SIZE * 2))
        self.out_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, HIDDEN_SIZE * 2))
        self.out_bias_base = nn.Parameter(torch.zeros(1))
        self.out_bias_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS))

        nn.init.zeros_(self.ft.weight)
        nn.init.normal_(self.ft_global.weight[:-1], mean=0.0, std=0.02)
        nn.init.zeros_(self.ft_global.weight[GLOBAL_PADDING_IDX])
        nn.init.normal_(self.out_base, mean=0.0, std=0.02)

    def forward(self, stm, nstm):
        # piece_count = peças no acumulador + próprio rei (omitido do STM)
        piece_count = (stm != PADDING_IDX).sum(dim=1) + 1
        # 8 Output Buckets: 2..5->0, 6..9->1, ..., 30..32->7 (igual a >> 2 no C++)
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

    if max_w2 > 4000:
        print(f"[AVISO] max|w2|={max_w2} próximo do limite de int32 em blocos AVX2!", flush=True)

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


def wdl_huber_loss(pred, target, wdl_weight=0.75):
    pred_wdl = torch.sigmoid(pred / 4.0)
    tgt_wdl = torch.sigmoid(target / 4.0)
    loss_wdl = F.mse_loss(pred_wdl, tgt_wdl)
    loss_cp = F.smooth_l1_loss(pred, target, beta=1.0)
    return wdl_weight * loss_wdl + (1.0 - wdl_weight) * loss_cp


def carregar_csv_camadas(csv_path, n_esperado):
    metas = []
    with open(csv_path, "r", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            metas.append({
                "camada": row["camada"],
                "fase": row["fase"],
                "turno": row["turno"],
                "eval_cp": int(row["eval_cp"]) if row["eval_cp"] else 0,
                "mate_n": row["mate_n"] if row["mate_n"] else "",
            })
    if len(metas) != n_esperado:
        raise ValueError(f"CSV tem {len(metas)} linhas, .bin tem {n_esperado}.")
    return metas


def carregar_dataset_mmap(path):
    try:
        return torch.load(path, map_location="cpu", weights_only=True, mmap=True)
    except Exception:
        return torch.load(path, map_location="cpu")


def avaliar_validacao_detalhada(model, remap_lut, valid_stm, valid_nstm, valid_y, metas, device, batch_size):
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
                e = erros[i - start].item()
                v = vies[i - start].item()
                soma_erro[cam] += e; soma_vies[cam] += v; cnt[cam] += 1
                soma_erro["_global"] += e; soma_vies["_global"] += v; cnt["_global"] += 1
                if cam != "mate":
                    soma_erro["_sem_mate"] += e; soma_vies["_sem_mate"] += v; cnt["_sem_mate"] += 1

    result = {}
    for k in cnt:
        result[f"mae_{k}"] = soma_erro[k] / cnt[k] if cnt[k] else float("nan")
        result[f"vies_{k}"] = soma_vies[k] / cnt[k] if cnt[k] else float("nan")
        result[f"n_{k}"] = cnt[k]
    return result


def tabela_camadas(result, titulo, ref_anterior=None):
    print(f"\n{'='*95}\n  {titulo}\n{'='*95}")
    print(f"{'Camada':<12} {'Fase':<10} {'Turno':<8} {'Faixa':<15} {'N':>7} {'MAE':>8} {'Δ MAE':>8} {'Viés':>8}")
    print(f"{'-'*95}")
    ordem = ["ab_brancas", "ab_pretas", "mj_eq_b", "mj_eq_p", "mj_ds_b", "mj_ds_p",
             "fin_eq_b", "fin_eq_p", "fin_ds_b", "fin_ds_p", "mate"]
    for cam in ordem:
        n = result.get(f"n_{cam}", 0)
        if n == 0 or cam not in CAMADAS_INFO:
            continue
        fase, turno, faixa = CAMADAS_INFO[cam]
        mae = result[f"mae_{cam}"] * 100
        vies = result[f"vies_{cam}"] * 100
        delta = f"{mae - ref_anterior[cam]:+.2f}" if (ref_anterior and cam in ref_anterior) else ""
        print(f"{cam:<12} {fase:<10} {turno:<8} {faixa:<15} {n:>7} {mae:>8.2f} {delta:>8} {vies:>+8.2f}")
    print(f"{'-'*95}")
    print(f"{'SEM_MATE':<12} {'':<10} {'':<8} {'':<15} {result.get('n__sem_mate', 0):>7} "
          f"{result.get('mae__sem_mate', float('nan'))*100:>8.2f} {'':>8} "
          f"{result.get('vies__sem_mate', float('nan'))*100:>+8.2f}")
    print(f"{'GLOBAL':<12} {'':<10} {'':<8} {'':<15} {result.get('n__global', 0):>7} "
          f"{result.get('mae__global', float('nan'))*100:>8.2f} {'':>8} "
          f"{result.get('vies__global', float('nan'))*100:>+8.2f}")
    print(f"{'='*95}\n", flush=True)
    return {cam: result[f"mae_{cam}"] * 100 for cam in ordem if result.get(f"n_{cam}", 0) > 0}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dataset", default=None)
    parser.add_argument("--output", default="barba_branca_v8_1536.nnue")
    parser.add_argument("--epochs", type=int, default=10)
    parser.add_argument("--resume", type=str, default=None)
    parser.add_argument("--batch", type=int, default=8192)
    parser.add_argument("--lr", type=float, default=1.5e-3)
    parser.add_argument("--min-lr", type=float, default=1e-5)
    parser.add_argument("--warmup", type=int, default=300)
    parser.add_argument("--bucket-decay", type=float, default=5e-4)
    parser.add_argument("--delta-decay", type=float, default=1e-3)
    parser.add_argument("--wdl-weight", type=float, default=0.75)
    parser.add_argument("--ft-bias-init", type=float, default=0.05)
    parser.add_argument("--scheduler", choices=["cosine", "plateau", "none"], default="cosine")
    parser.add_argument("--log-every", type=int, default=20)
    parser.add_argument("--validar", type=str, default=None)
    parser.add_argument("--validar-csv", type=str, default=None)
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    if args.validar and not args.validar_csv:
        parser.error("--validar-csv é obrigatório quando --validar é usado.")
    if args.epochs > 0 and not args.dataset:
        parser.error("--dataset é obrigatório quando --epochs > 0.")

    torch.manual_seed(args.seed)
    if torch.cuda.is_available():
        torch.backends.cuda.matmul.allow_tf32 = True
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}", flush=True)

    remap_lut = build_remap_lut_v7_to_v8(device)
    print(f"[LUT OK] Remapeamento GPU v7 (49152) -> v8 ({KING_BUCKETS} King Buckets + HM = {INPUT_SIZE}) validado!", flush=True)

    data_stm = data_nstm = data_y = None
    total_posicoes = num_batches = 0
    if args.epochs > 0:
        data = carregar_dataset_mmap(args.dataset)
        data_stm, data_nstm, data_y = data["stm"], data["nstm"], data["targets"]
        total_posicoes = len(data_y)
        num_batches = math.ceil(total_posicoes / args.batch)
        print(f"Treino v8-1536 (16KB-HM + 8OB): {total_posicoes:,} posições | {num_batches:,} batches/época", flush=True)

    valid_stm = valid_nstm = valid_y = metas_val = None
    if args.validar:
        vdata = carregar_dataset_mmap(args.validar)
        valid_stm, valid_nstm, valid_y = vdata["stm"], vdata["nstm"], vdata["targets"]
        metas_val = carregar_csv_camadas(args.validar_csv, len(valid_y))

    model = FastNetFactorizedV8(ft_bias_init=args.ft_bias_init).to(device)
    if args.resume:
        model.load_state_dict(torch.load(args.resume, map_location="cpu", weights_only=True))
        print(f"[RESUME] Pesos carregados de {args.resume}", flush=True)

    optimizer = optim.AdamW([
        {"params": [model.ft_bias, model.out_bias_base, model.out_bias_delta], "weight_decay": 0.0},
        {"params": list(model.ft_global.parameters()) + [model.out_base], "weight_decay": 1e-5},
        {"params": [model.out_delta], "weight_decay": args.delta_decay},
        {"params": list(model.ft.parameters()), "weight_decay": args.bucket_decay},
    ], lr=args.lr)

    scheduler = None
    if args.scheduler == "cosine":
        total_steps = max(1, args.epochs * num_batches)
        def lr_lambda(step):
            if step < args.warmup:
                return (step + 1) / max(1, args.warmup)
            p = min(1.0, max(0.0, (step - args.warmup) / max(1, total_steps - args.warmup)))
            return (args.min_lr / args.lr) + (1 - args.min_lr / args.lr) * 0.5 * (1 + math.cos(math.pi * p))
        scheduler = optim.lr_scheduler.LambdaLR(optimizer, lr_lambda)
    elif args.scheduler == "plateau":
        scheduler = optim.lr_scheduler.ReduceLROnPlateau(
            optimizer, mode="min", factor=0.7, patience=2, min_lr=args.min_lr
        )

    ref_anterior = None
    best_sem_mate = float("inf")
    best_path = args.output.replace(".nnue", "_best.nnue") if args.output.endswith(".nnue") else f"{args.output}_best.nnue"

    if args.validar:
        res = avaliar_validacao_detalhada(
            model, remap_lut, valid_stm, valid_nstm, valid_y, metas_val, device, max(args.batch, 32768)
        )
        ref_anterior = tabela_camadas(res, "MAE inicial (antes do treino)")

    if args.epochs == 0:
        return

    precisa_salvar_final = True
    try:
        for ep in range(args.epochs):
            model.train()
            sum_loss = sum_mae = count = 0

            # Rotaciona fronteira dos batches a partir da época 2 sem perder leitura sequencial do mmap
            offset = 0 if ep == 0 else int(torch.randint(0, min(args.batch, total_posicoes), (1,)).item())
            starts = list(range(offset, total_posicoes, args.batch))
            if offset > 0:
                starts.insert(0, 0)
            perm = torch.randperm(len(starts)).tolist()

            pbar = tqdm(perm, desc=f"Época {ep+1}/{args.epochs}", dynamic_ncols=True, mininterval=1.0)
            t0 = time.time()

            for p_idx in pbar:
                s = starts[p_idx]
                e = offset if (offset > 0 and s == 0) else min(s + args.batch, total_posicoes)

                stm = remap_lut[data_stm[s:e].to(device, non_blocking=True).long()]
                nstm = remap_lut[data_nstm[s:e].to(device, non_blocking=True).long()]
                y = data_y[s:e].to(device, non_blocking=True).float().reshape(-1, 1)

                optimizer.zero_grad(set_to_none=True)
                out = model(stm, nstm)
                loss = wdl_huber_loss(out, y, wdl_weight=args.wdl_weight)
                loss.backward()
                optimizer.step()

                if scheduler is not None and args.scheduler == "cosine":
                    scheduler.step()

                with torch.no_grad():
                    mae_b = torch.abs(out - y).mean().item()
                sum_loss += loss.item()
                sum_mae += mae_b
                count += 1
                if count % args.log_every == 0 or count == len(starts):
                    pbar.set_postfix_str(f"MAE: {(sum_mae/count)*100:.2f} cp | LR: {optimizer.param_groups[0]['lr']:.2e}")

            print(f"\nÉpoca {ep+1}: MAE treino = {(sum_mae/count)*100:.2f} cp | {(time.time()-t0)/60:.1f} min", flush=True)

            if args.validar:
                res = avaliar_validacao_detalhada(
                    model, remap_lut, valid_stm, valid_nstm, valid_y, metas_val, device, max(args.batch, 32768)
                )
                ref_anterior = tabela_camadas(res, f"Época {ep+1}", ref_anterior)
                cur_sem_mate = res.get("mae__sem_mate", float("inf")) * 100
                if cur_sem_mate < best_sem_mate:
                    best_sem_mate = cur_sem_mate
                    export_nnue(model, best_path)
                    torch.save(model.state_dict(), f"{best_path}.pt")
                    print(f"[NOVO MELHOR SEM_MATE = {best_sem_mate:.2f} cp] salvo em {best_path}", flush=True)
                if scheduler is not None and args.scheduler == "plateau":
                    scheduler.step(res.get("mae__sem_mate", sum_mae / count))

            export_nnue(model, args.output)
            torch.save(model.state_dict(), f"{args.output}.pt")
            precisa_salvar_final = False
    except KeyboardInterrupt:
        print("\n[Ctrl+C] Salvando antes de sair...", flush=True)
        precisa_salvar_final = True
    finally:
        if precisa_salvar_final:
            export_nnue(model, args.output)
            torch.save(model.state_dict(), f"{args.output}.pt")
        gc.collect()
        if device.type == "cuda":
            torch.cuda.empty_cache()


if __name__ == "__main__":
    main()