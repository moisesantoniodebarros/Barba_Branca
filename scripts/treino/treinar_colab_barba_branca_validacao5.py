"""
treinar_colab_barba_branca_validacao5.py

Mudanças em relação ao validacao4.py:
  - --validar-csv: lê o CSV do validador (7 camadas) e mostra tabela detalhada
    por camada e sub-camada com MAE e viés.
  - Economia de RAM: carrega dataset de treino em chunks (não tudo de uma vez),
    usa mmap quando possível. Validação em streaming.
  - Ctrl+C seguro: captura KeyboardInterrupt, salva checkpoint e sai limpo.
  - Resto idêntico ao v4 (mesmos args, mesma lógica de treino, scheduler).

Uso (FT na v30 com o validador novo):
  !python treinar_colab_barba_branca_validacao5.py \
    --dataset /content/dataset_unificado.bin \
    --validar validador_novo.bin \
    --validar-epd validador_novo.epd \
    --validar-csv validador_novo.csv \
    --output barba_branca_do_zero_v31.nnue \
    --resume barba_branca_do_zero_v30.nnue.pt \
    --epochs 10 --batch 65536 \
    --lr 8e-6 --min-lr 5e-7 --warmup 20 \
    --scheduler cosine
"""

import argparse
import csv
import gc
import math
import os
import struct
import sys
import time
from collections import defaultdict

import chess
import numpy as np
import torch
import torch.nn as nn
import torch.optim as optim
from tqdm.auto import tqdm

INPUT_SIZE = 49152
HIDDEN_SIZE = 1024
QA, QB = 255, 64
MAGIC_NUMBER = 0x77332211
PADDING_IDX = 49152

# Mapeamento de camada -> (fase, turno, faixa) para a tabela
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


class FastNet(nn.Module):
    def __init__(self):
        super().__init__()
        self.ft = nn.EmbeddingBag(
            INPUT_SIZE + 1, HIDDEN_SIZE,
            mode='sum', padding_idx=PADDING_IDX
        )
        self.ft_bias = nn.Parameter(torch.zeros(HIDDEN_SIZE))
        self.out = nn.Linear(HIDDEN_SIZE * 2, 1)

    def forward(self, stm, nstm):
        t_stm = torch.clamp(self.ft(stm) + self.ft_bias, 0.0, 2.5)
        t_nstm = torch.clamp(self.ft(nstm) + self.ft_bias, 0.0, 2.5)
        combined = torch.cat([t_stm, t_nstm], dim=1)
        return self.out(combined)


def export_nnue(model, filename):
    model.eval()
    ft_weight = model.ft.weight.detach()[:-1, :].cpu().numpy()
    w1 = (ft_weight * QA).astype(np.int16)
    b1 = (model.ft_bias.detach().cpu().numpy() * QA).astype(np.int16)
    w2 = (model.out.weight.detach().cpu().numpy().flatten() * QB).astype(np.int16)
    b2 = int(max(-32767, min(32767, model.out.bias.detach().item() * QA * QB)))

    with open(filename, "wb") as f:
        f.write(struct.pack("<I", MAGIC_NUMBER))
        f.write(w1.tobytes())
        f.write(b1.tobytes())
        f.write(w2.tobytes())
        f.write(struct.pack("<h", b2))

    print(f"[NNUE SALVA] {filename}", flush=True)


def carregar_csv_camadas(csv_path, n_esperado):
    """Lê o CSV e retorna lista de dicts (camada, fase, turno, eval_cp, mate_n)."""
    metas = []
    with open(csv_path, "r", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for row in reader:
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
    """Carrega o .bin com mmap (economia de RAM). Fallback para RAM se falhar."""
    try:
        data = torch.load(path, map_location="cpu", mmap=True)
        print(f"  mmap ativado para {path}", flush=True)
        return data
    except Exception as e:
        print(f"  mmap falhou ({e}), carregando em RAM...", flush=True)
        return torch.load(path, map_location="cpu")


def avaliar_validacao_detalhada(model, valid_stm, valid_nstm, valid_y, metas,
                                device, batch_size):
    """Validação em streaming (não carrega tudo). Retorna dict com MAE e viés por camada."""
    model.eval()
    # Acumuladores
    soma_erro = defaultdict(float)
    soma_vies = defaultdict(float)
    cnt = defaultdict(int)
    total = len(valid_y)

    with torch.no_grad():
        pbar = tqdm(range(0, total, batch_size), desc="Validando", dynamic_ncols=True,
                    mininterval=1.0)
        for start in pbar:
            end = min(start + batch_size, total)
            stm = valid_stm[start:end].to(device).long()
            nstm = valid_nstm[start:end].to(device).long()
            y = valid_y[start:end].to(device).float().reshape(-1, 1)

            out = model(stm, nstm)
            erros = torch.abs(out - y).squeeze(1).cpu()
            vies = (out - y).squeeze(1).cpu()

            for i in range(start, end):
                cam = metas[i]["camada"]
                e = erros[i - start].item()
                v = vies[i - start].item()
                soma_erro[cam] += e
                soma_vies[cam] += v
                cnt[cam] += 1
                soma_erro["_global"] += e
                soma_vies["_global"] += v
                cnt["_global"] += 1

    result = {}
    for k in cnt:
        result[f"mae_{k}"] = soma_erro[k] / cnt[k] if cnt[k] else float('nan')
        result[f"vies_{k}"] = soma_vies[k] / cnt[k] if cnt[k] else float('nan')
        result[f"n_{k}"] = cnt[k]
    return result


def tabela_camadas(result, titulo, ref_anterior=None):
    """Mostra tabela por camada e sub-camada."""
    print(f"\n{'='*95}")
    print(f"  {titulo}")
    print(f"{'='*95}")
    print(f"{'Camada':<12} {'Fase':<10} {'Turno':<8} {'Faixa':<15} {'N':>7} "
          f"{'MAE':>8} {'Δ MAE':>8} {'Viés':>8}")
    print(f"{'-'*95}")

    ordem = [
        "ab_brancas", "ab_pretas",
        "mj_eq_b", "mj_eq_p", "mj_ds_b", "mj_ds_p",
        "fin_eq_b", "fin_eq_p", "fin_ds_b", "fin_ds_p",
        "mate",
    ]
    for cam in ordem:
        if cam not in CAMADAS_INFO:
            continue
        fase, turno, faixa = CAMADAS_INFO[cam]
        n = result.get(f"n_{cam}", 0)
        if n == 0:
            continue
        mae = result[f"mae_{cam}"] * 100
        vies = result[f"vies_{cam}"] * 100
        delta = ""
        if ref_anterior and cam in ref_anterior:
            delta = f"{mae - ref_anterior[cam]:+.2f}"
        print(f"{cam:<12} {fase:<10} {turno:<8} {faixa:<15} {n:>7} "
              f"{mae:>8.2f} {delta:>8} {vies:>+8.2f}")

    print(f"{'-'*95}")
    mae_global = result.get("mae__global", float('nan')) * 100
    vies_global = result.get("vies__global", float('nan')) * 100
    print(f"{'GLOBAL':<12} {'':<10} {'':<8} {'':<15} {result.get('n__global', 0):>7} "
          f"{mae_global:>8.2f} {'':>8} {vies_global:>+8.2f}")
    print(f"{'='*95}\n", flush=True)

    # Retorna dict para comparação na próxima época
    return {cam: result[f"mae_{cam}"] * 100 for cam in ordem
            if result.get(f"n_{cam}", 0) > 0}


def main():
    parser = argparse.ArgumentParser(
        description="Treinador v5 — tabela por camada, economia de RAM, Ctrl+C seguro"
    )
    parser.add_argument("--dataset", default=None)
    parser.add_argument("--output", default="barba_branca_do_zero.nnue")
    parser.add_argument("--epochs", type=int, default=10)
    parser.add_argument("--resume", type=str, default=None)
    parser.add_argument("--batch", type=int, default=65536)
    parser.add_argument("--lr", type=float, default=8e-6)
    parser.add_argument("--min-lr", type=float, default=5e-7)
    parser.add_argument("--warmup", type=int, default=20)
    parser.add_argument("--scheduler", choices=["cosine", "plateau", "none"],
                        default="cosine")
    parser.add_argument("--log-every", type=int, default=10)
    parser.add_argument("--validar", type=str, default=None,
                        help="Dataset de validação (.bin)")
    parser.add_argument("--validar-epd", type=str, default=None,
                        help="EPD do validador (para compatibilidade)")
    parser.add_argument("--validar-csv", type=str, default=None,
                        help="CSV do validador (7 camadas) — obrigatório se --validar")
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    if args.validar and not args.validar_csv:
        parser.error("--validar-csv é obrigatório quando --validar é usado.")
    if args.epochs > 0 and not args.dataset:
        parser.error("--dataset é obrigatório quando --epochs > 0.")

    torch.manual_seed(args.seed)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}", flush=True)
    if device.type == "cuda":
        print(f"GPU: {torch.cuda.get_device_name(0)}", flush=True)
        print(f"RAM GPU: {torch.cuda.memory_allocated() / 1024**3:.2f} GB", flush=True)

    # 1. Dataset de treino (mmap para economia de RAM)
    data_stm = data_nstm = data_y = None
    total_posicoes = 0
    num_batches = 0
    if args.epochs > 0:
        print(f"\n[1/4] Carregando dataset de treino: {args.dataset}", flush=True)
        t0 = time.time()
        data = carregar_dataset_mmap(args.dataset)
        data_stm = data["stm"]
        data_nstm = data["nstm"]
        data_y = data["targets"]
        total_posicoes = len(data_y)
        num_batches = math.ceil(total_posicoes / args.batch)
        print(f"  Dataset pronto em {time.time() - t0:.1f}s | "
              f"Posições: {total_posicoes:,} | Batches/época: {num_batches:,}", flush=True)
    else:
        print("\n[1/4] --epochs 0: pulando dataset de treino.", flush=True)

    # 2. Validação (streaming, com mmap)
    valid_stm = valid_nstm = valid_y = metas_val = None
    if args.validar:
        print(f"\nCarregando validação: {args.validar}", flush=True)
        try:
            valid_data = torch.load(args.validar, map_location="cpu", mmap=True)
            print("  mmap ativado para validação.", flush=True)
        except Exception:
            valid_data = torch.load(args.validar, map_location="cpu")
            print("  validação em RAM.", flush=True)
        valid_stm = valid_data["stm"]
        valid_nstm = valid_data["nstm"]
        valid_y = valid_data["targets"]
        n_valid = len(valid_y)
        print(f"  Validação: {n_valid:,} posições", flush=True)

        print(f"Carregando metadados do CSV: {args.validar_csv}", flush=True)
        metas_val = carregar_csv_camadas(args.validar_csv, n_valid)
        dist = defaultdict(int)
        for m in metas_val:
            dist[m["camada"]] += 1
        print(f"  Camadas: {dict(dist)}", flush=True)

    # 3. Modelo
    print("\n[2/4] Inicializando modelo...", flush=True)
    model = FastNet().to(device)
    if args.resume:
        if not os.path.exists(args.resume):
            raise FileNotFoundError(f"Checkpoint não encontrado: {args.resume}")
        print(f"  Carregando pesos: {args.resume}", flush=True)
        ck = torch.load(args.resume, map_location="cpu")
        model.load_state_dict(ck)
        del ck
        gc.collect()

    optimizer = optim.Adam(model.parameters(), lr=args.lr)
    scheduler = None
    if args.scheduler == "cosine":
        total_steps = max(1, args.epochs * num_batches)
        def lr_lambda(step):
            if step < args.warmup:
                return (step + 1) / max(1, args.warmup)
            p = min(1.0, max(0.0, (step - args.warmup) / max(1, total_steps - args.warmup)))
            return (args.min_lr / args.lr) + (1 - args.min_lr / args.lr) * 0.5 * (1 + math.cos(math.pi * p))
        scheduler = optim.lr_scheduler.LambdaLR(optimizer, lr_lambda)
        print(f"Scheduler: cosine (warmup={args.warmup}, total_steps={total_steps})", flush=True)
    elif args.scheduler == "plateau":
        scheduler = optim.lr_scheduler.ReduceLROnPlateau(
            optimizer, mode="min", factor=0.7, patience=4, threshold=0.001, min_lr=args.min_lr
        )
        print("Scheduler: plateau", flush=True)
    criterion = nn.L1Loss()

    ref_anterior = None
    if args.validar:
        print("\n[VALIDAÇÃO INICIAL] Medindo antes do treino...", flush=True)
        t_val = time.time()
        res = avaliar_validacao_detalhada(model, valid_stm, valid_nstm, valid_y,
                                          metas_val, device, args.batch)
        ref_anterior = tabela_camadas(res, "MAE inicial (antes do treino)")
        print(f"Tempo: {time.time() - t_val:.1f}s", flush=True)

    if args.epochs == 0:
        print("\n[4/4] --epochs 0: saindo.", flush=True)
        return

    print(f"\n[3/4] Iniciando treino | batch={args.batch} | lr={args.lr:g} | "
          f"épocas={args.epochs} | scheduler={args.scheduler}", flush=True)

    interrompido = False
    try:
        for ep in range(args.epochs):
            model.train()
            sum_loss = 0.0
            count = 0
            ordem = torch.randperm(num_batches).tolist()
            pbar = tqdm(ordem, desc=f"Época {ep+1}/{args.epochs}", dynamic_ncols=True,
                        mininterval=1.0)
            epoch_start = time.time()

            for b_idx in pbar:
                start_idx = b_idx * args.batch
                end_idx = min(start_idx + args.batch, total_posicoes)
                stm = data_stm[start_idx:end_idx].to(device, non_blocking=True).long()
                nstm = data_nstm[start_idx:end_idx].to(device, non_blocking=True).long()
                y = data_y[start_idx:end_idx].to(device, non_blocking=True).float().reshape(-1, 1)

                optimizer.zero_grad(set_to_none=True)
                out = model(stm, nstm)
                loss = criterion(out, y)
                loss.backward()
                optimizer.step()

                if scheduler is not None and args.scheduler == "cosine":
                    scheduler.step()

                sum_loss += loss.item()
                count += 1
                if count % args.log_every == 0 or count == num_batches:
                    cur_lr = optimizer.param_groups[0]["lr"]
                    pbar.set_postfix_str(f"Treino: {(sum_loss/count)*100:.2f} cp | LR: {cur_lr:.2e}")

            avg = sum_loss / count
            print(f"\nÉpoca {ep+1}: Loss treino = {avg*100:.2f} cp | "
                  f"Tempo = {(time.time()-epoch_start)/60:.1f} min", flush=True)

            if args.validar:
                t_val = time.time()
                res = avaliar_validacao_detalhada(model, valid_stm, valid_nstm, valid_y,
                                                  metas_val, device, args.batch)
                ref_anterior = tabela_camadas(res, f"Época {ep+1}", ref_anterior)
                print(f"Tempo validação: {time.time() - t_val:.1f}s", flush=True)
                if scheduler is not None and args.scheduler == "plateau":
                    scheduler.step(res.get("mae__global", avg))

            pt_path = f"{args.output}.pt"
            print(f"Salvando checkpoint: {pt_path}", flush=True)
            export_nnue(model, args.output)
            torch.save(model.state_dict(), pt_path)

    except KeyboardInterrupt:
        print("\n[Ctrl+C] Interrompido — salvando checkpoint antes de sair...", flush=True)
        interrompido = True
    finally:
        # Salva sempre (mesmo se interrompido)
        pt_path = f"{args.output}.pt"
        try:
            export_nnue(model, args.output)
            torch.save(model.state_dict(), pt_path)
            print(f"[SALVO] {args.output} + {pt_path}", flush=True)
        except Exception as e:
            print(f"[ERRO] Falha ao salvar: {e}", flush=True)
        if interrompido:
            print("AVISO: treino interrompido. Use --resume para continuar.", flush=True)
        gc.collect()
        if device.type == "cuda":
            torch.cuda.empty_cache()


if __name__ == "__main__":
    main()