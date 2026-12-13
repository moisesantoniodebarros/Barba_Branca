import argparse
import gc
import math
import os
import sys
import time

import torch
import torch.optim as optim
from tqdm.auto import tqdm

sys.path.insert(0, os.getcwd())
sys.path.insert(0, "/content/drive/MyDrive/AIChess")

try:
    from treinar_colab_barba_branca_v72 import (
        FastNetFactorizedV7, PADDING_IDX, GLOBAL_PADDING_IDX, GLOBAL_SIZE,
        OUTPUT_BUCKETS, export_nnue, wdl_huber_loss, carregar_csv_camadas,
        carregar_dataset_mmap, avaliar_validacao_detalhada, tabela_camadas
    )
except ImportError:
    from treinar_colab_barba_branca_v7 import (
        FastNetFactorizedV7, PADDING_IDX, GLOBAL_PADDING_IDX, GLOBAL_SIZE,
        OUTPUT_BUCKETS, export_nnue, wdl_huber_loss, carregar_csv_camadas,
        carregar_dataset_mmap, avaliar_validacao_detalhada, tabela_camadas
    )


def filtrar_bucket(data, target_bucket):
    stm_all, nstm_all, y_all = data["stm"], data["nstm"], data["targets"]
    n = len(y_all)

    # Passo 1: conta sem duplicar memoria RAM
    total_b = 0
    for i in tqdm(range(0, n, 1_000_000), desc=f"1/2 Contando Bucket {target_bucket}"):
        sb = stm_all[i:i + 1_000_000]
        pc = (sb != PADDING_IDX).sum(dim=1) + 1
        bk = torch.clamp((pc - 2) // 8, 0, OUTPUT_BUCKETS - 1)
        total_b += int((bk == target_bucket).sum().item())

    print(f"Bucket {target_bucket} encontrado: {total_b:,} de {n:,} posicoes ({total_b/n*100:.1f}%)", flush=True)
    if total_b == 0:
        raise RuntimeError(f"Nenhuma posicao do Bucket {target_bucket} encontrada neste dataset!")

    # Passo 2: pre-aloca uma unica vez sem pico de torch.cat
    stm_b = torch.empty((total_b, 32), dtype=torch.int32)
    nstm_b = torch.empty((total_b, 32), dtype=torch.int32)
    y_b = torch.empty((total_b,), dtype=torch.float32)

    pos = 0
    for i in tqdm(range(0, n, 1_000_000), desc=f"2/2 Extraindo Bucket {target_bucket}"):
        sb = stm_all[i:i + 1_000_000]
        nb = nstm_all[i:i + 1_000_000]
        yb = y_all[i:i + 1_000_000]
        pc = (sb != PADDING_IDX).sum(dim=1) + 1
        bk = torch.clamp((pc - 2) // 8, 0, OUTPUT_BUCKETS - 1)
        m = (bk == target_bucket)
        k = int(m.sum().item())
        if k > 0:
            stm_b[pos:pos + k] = sb[m]
            nstm_b[pos:pos + k] = nb[m]
            y_b[pos:pos + k] = yb[m]
            pos += k

    return stm_b, nstm_b, y_b


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--bucket", type=int, default=1, choices=[0, 1, 2, 3])
    parser.add_argument("--dataset", required=True)
    parser.add_argument("--resume", required=True)
    parser.add_argument("--output", default="barba_branca_v7_1024_b1.nnue")
    parser.add_argument("--validar", required=True)
    parser.add_argument("--validar-csv", required=True)
    parser.add_argument("--epochs", type=int, default=12)
    parser.add_argument("--batch", type=int, default=16384)
    parser.add_argument("--lr", type=float, default=5e-2)
    parser.add_argument("--min-lr", type=float, default=5e-4)
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    torch.manual_seed(args.seed)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device} | Treinando apenas Bucket {args.bucket}", flush=True)

    data = carregar_dataset_mmap(args.dataset)
    data_stm, data_nstm, data_y = filtrar_bucket(data, args.bucket)
    del data
    gc.collect()

    total_pos = len(data_y)
    num_batches = math.ceil(total_pos / args.batch)

    vdata = carregar_dataset_mmap(args.validar)
    valid_stm, valid_nstm, valid_y = vdata["stm"], vdata["nstm"], vdata["targets"]
    metas_val = carregar_csv_camadas(args.validar_csv, len(valid_y))

    model = FastNetFactorizedV7().to(device)
    try:
        state = torch.load(args.resume, map_location="cpu", weights_only=True)
    except Exception:
        state = torch.load(args.resume, map_location="cpu")
    model.load_state_dict(state)

    # Congela TUDO exceto out_delta e out_bias_delta (protegendo os outros 3 buckets)
    for p in model.parameters():
        p.requires_grad = False
    model.out_delta.requires_grad = True
    model.out_bias_delta.requires_grad = True

    b_target = args.bucket
    other_buckets = [i for i in range(OUTPUT_BUCKETS) if i != b_target]
    saved_delta = model.out_delta.detach().clone()
    saved_bdelta = model.out_bias_delta.detach().clone()

    optimizer = optim.AdamW([
        {"params": [model.out_delta, model.out_bias_delta], "weight_decay": 0.0}
    ], lr=args.lr)

    total_steps = max(1, args.epochs * num_batches)
    scheduler = optim.lr_scheduler.CosineAnnealingLR(optimizer, T_max=total_steps, eta_min=args.min_lr)

    res0 = avaliar_validacao_detalhada(model, valid_stm, valid_nstm, valid_y, metas_val, device, 32768)
    ref_anterior = tabela_camadas(res0, f"MAE inicial (antes do ajuste Bucket {b_target})", None)
    best_sem_mate = res0.get("mae__sem_mate", float("inf")) * 100
    best_path = args.output.replace(".nnue", "_best.nnue") if args.output.endswith(".nnue") else f"{args.output}_best.nnue"

    for ep in range(args.epochs):
        model.train()
        sum_mae = count = 0
        ordem = torch.randperm(num_batches).tolist()
        pbar = tqdm(ordem, desc=f"Época {ep+1}/{args.epochs} (Bucket {b_target})", dynamic_ncols=True, mininterval=1.0)
        t0 = time.time()

        for b_idx in pbar:
            s = b_idx * args.batch
            e = min(s + args.batch, total_pos)
            stm = data_stm[s:e].to(device, non_blocking=True).long()
            nstm = data_nstm[s:e].to(device, non_blocking=True).long()
            y = data_y[s:e].to(device, non_blocking=True).float().reshape(-1, 1)

            with torch.no_grad():
                stm_g = torch.where(stm == PADDING_IDX, stm.new_tensor(GLOBAL_PADDING_IDX), stm % GLOBAL_SIZE)
                nstm_g = torch.where(nstm == PADDING_IDX, nstm.new_tensor(GLOBAL_PADDING_IDX), nstm % GLOBAL_SIZE)
                t_stm = torch.clamp(model.ft(stm) + model.ft_global(stm_g) + model.ft_bias, 0.0, 1.0).square()
                t_nstm = torch.clamp(model.ft(nstm) + model.ft_global(nstm_g) + model.ft_bias, 0.0, 1.0).square()
                x = torch.cat([t_stm, t_nstm], dim=1)

            wb = model.out_base.detach()[0] + model.out_delta[b_target]
            bb = model.out_bias_base.detach()[0] + model.out_bias_delta[b_target]
            out = (x * wb).sum(dim=1, keepdim=True) + bb

            loss = wdl_huber_loss(out, y)
            optimizer.zero_grad(set_to_none=True)
            loss.backward()
            optimizer.step()
            scheduler.step()

            # Garante 0 alteracao nos demais buckets
            with torch.no_grad():
                for ob in other_buckets:
                    model.out_delta.data[ob].copy_(saved_delta[ob])
                    model.out_bias_delta.data[ob].copy_(saved_bdelta[ob])

            with torch.no_grad():
                sum_mae += torch.abs(out - y).mean().item()
                count += 1
            if count % 20 == 0 or count == num_batches:
                pbar.set_postfix_str(f"MAE: {(sum_mae/count)*100:.2f} cp | LR: {optimizer.param_groups[0]['lr']:.2e}")

        print(f"\nÉpoca {ep+1}: MAE treino Bucket {b_target} = {(sum_mae/count)*100:.2f} cp | {(time.time()-t0)/60:.1f} min", flush=True)

        res = avaliar_validacao_detalhada(model, valid_stm, valid_nstm, valid_y, metas_val, device, 32768)
        ref_anterior = tabela_camadas(res, f"Época {ep+1}", ref_anterior)
        cur_sem_mate = res.get("mae__sem_mate", float("inf")) * 100
        if cur_sem_mate < best_sem_mate:
            best_sem_mate = cur_sem_mate
            export_nnue(model, best_path)
            torch.save(model.state_dict(), f"{best_path}.pt")
            print(f"[NOVO MELHOR SEM_MATE = {best_sem_mate:.2f} cp] salvo em {best_path}", flush=True)

    export_nnue(model, args.output)
    torch.save(model.state_dict(), f"{args.output}.pt")
    gc.collect()


if __name__ == "__main__":
    main()