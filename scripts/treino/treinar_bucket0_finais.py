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
        export_nnue, wdl_huber_loss, carregar_csv_camadas,
        carregar_dataset_mmap, avaliar_validacao_detalhada, tabela_camadas
    )
except ImportError:
    from treinar_colab_barba_branca_v7 import (
        FastNetFactorizedV7, PADDING_IDX, GLOBAL_PADDING_IDX, GLOBAL_SIZE,
        export_nnue, wdl_huber_loss, carregar_csv_camadas,
        carregar_dataset_mmap, avaliar_validacao_detalhada, tabela_camadas
    )


def filtrar_bucket0(data):
    stm_all, nstm_all, y_all = data["stm"], data["nstm"], data["targets"]
    n = len(y_all)
    stm_list, nstm_list, y_list = [], [], []

    for i in tqdm(range(0, n, 1_000_000), desc="Filtrando Bucket 0 (2..9 pecas)"):
        sb = stm_all[i:i + 1_000_000]
        nb = nstm_all[i:i + 1_000_000]
        yb = y_all[i:i + 1_000_000]
        pc = (sb != PADDING_IDX).sum(dim=1) + 1
        m = (pc <= 9)
        if m.any():
            stm_list.append(sb[m])
            nstm_list.append(nb[m])
            y_list.append(yb[m])

    if not stm_list:
        raise RuntimeError("Nenhuma posicao com <= 9 pecas encontrada no dataset!")

    stm_b0 = torch.cat(stm_list, dim=0)
    nstm_b0 = torch.cat(nstm_list, dim=0)
    y_b0 = torch.cat(y_list, dim=0)
    print(f"Bucket 0 selecionado: {len(y_b0):,} de {n:,} posicoes ({len(y_b0)/n*100:.1f}%)", flush=True)
    return stm_b0, nstm_b0, y_b0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dataset", required=True)
    parser.add_argument("--resume", required=True)
    parser.add_argument("--output", default="barba_branca_v7_1024_f0.nnue")
    parser.add_argument("--validar", required=True)
    parser.add_argument("--validar-csv", required=True)
    parser.add_argument("--epochs", type=int, default=8)
    parser.add_argument("--batch", type=int, default=16384)
    parser.add_argument("--lr", type=float, default=5e-4)
    parser.add_argument("--min-lr", type=float, default=1e-5)
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    torch.manual_seed(args.seed)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}", flush=True)

    data = carregar_dataset_mmap(args.dataset)
    data_stm, data_nstm, data_y = filtrar_bucket0(data)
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

    # Congela TUDO exceto out_delta e out_bias_delta (e protege buckets 1..3)
    for p in model.parameters():
        p.requires_grad = False
    model.out_delta.requires_grad = True
    model.out_bias_delta.requires_grad = True

    saved_delta_123 = model.out_delta.detach()[1:].clone()
    saved_bdelta_123 = model.out_bias_delta.detach()[1:].clone()

    optimizer = optim.AdamW([
        {"params": [model.out_delta, model.out_bias_delta], "weight_decay": 0.0}
    ], lr=args.lr)

    total_steps = max(1, args.epochs * num_batches)
    scheduler = optim.lr_scheduler.CosineAnnealingLR(optimizer, T_max=total_steps, eta_min=args.min_lr)

    res0 = avaliar_validacao_detalhada(model, valid_stm, valid_nstm, valid_y, metas_val, device, 32768)
    ref_anterior = tabela_camadas(res0, "MAE inicial (antes do ajuste Bucket 0)", None)
    best_sem_mate = res0.get("mae__sem_mate", float("inf")) * 100
    best_path = args.output.replace(".nnue", "_best.nnue") if args.output.endswith(".nnue") else f"{args.output}_best.nnue"

    for ep in range(args.epochs):
        model.train()
        sum_mae = count = 0
        ordem = torch.randperm(num_batches).tolist()
        pbar = tqdm(ordem, desc=f"Época {ep+1}/{args.epochs} (Bucket 0)", dynamic_ncols=True, mininterval=1.0)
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

            w0 = model.out_base.detach()[0] + model.out_delta[0]
            b0 = model.out_bias_base.detach()[0] + model.out_bias_delta[0]
            out = (x * w0).sum(dim=1, keepdim=True) + b0

            loss = wdl_huber_loss(out, y)
            optimizer.zero_grad(set_to_none=True)
            loss.backward()
            optimizer.step()
            scheduler.step()

            # Garante 0 alteração nos Buckets 1, 2 e 3
            with torch.no_grad():
                model.out_delta.data[1:] = saved_delta_123
                model.out_bias_delta.data[1:] = saved_bdelta_123

            with torch.no_grad():
                sum_mae += torch.abs(out - y).mean().item()
                count += 1
            if count % 20 == 0 or count == num_batches:
                pbar.set_postfix_str(f"MAE: {(sum_mae/count)*100:.2f} cp | LR: {optimizer.param_groups[0]['lr']:.2e}")

        print(f"\nÉpoca {ep+1}: MAE treino Bucket 0 = {(sum_mae/count)*100:.2f} cp | {(time.time()-t0)/60:.1f} min", flush=True)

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