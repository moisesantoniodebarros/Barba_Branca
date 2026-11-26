import torch
import torch.nn as nn
import torch.optim as optim
import argparse
import struct
import numpy as np
import os
import gc
import time
import math
import chess
from tqdm.auto import tqdm

INPUT_SIZE = 49152
HIDDEN_SIZE = 1024
QA, QB = 255, 64
MAGIC_NUMBER = 0x77332211
PADDING_IDX = 49152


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

    print(f"[NNUE SALVA] Arquivo exportado: {filename}", flush=True)


def classify_phase(fen):
    board = chess.Board(fen)
    queens = sum(1 for p in board.piece_map().values() if p.piece_type == chess.QUEEN)
    minors = sum(1 for p in board.piece_map().values() if p.piece_type in (chess.BISHOP, chess.KNIGHT))
    rooks = sum(1 for p in board.piece_map().values() if p.piece_type == chess.ROOK)
    total_material = queens * 9 + rooks * 5 + minors * 3
    if total_material > 40:
        return "abertura"
    elif total_material > 14:
        return "meio_jogo"
    else:
        return "final"


def carregar_fases_do_epd(epd_path, n_esperado):
    fases = []
    with open(epd_path, 'r', encoding='utf-8', errors='ignore') as f:
        for linha in f:
            linha = linha.strip()
            if not linha or linha.startswith('#'):
                continue
            fen = linha.split(';')[0].strip()
            fases.append(classify_phase(fen))
    if len(fases) != n_esperado:
        raise ValueError(
            f"EPD tem {len(fases)} linhas, .bin tem {n_esperado}. "
            "Ordem/contagem divergem — não dá para parear fase por índice."
        )
    return fases


def avaliar_validacao_por_fase(model, data_stm, data_nstm, data_y, fases,
                               device, batch_size):
    model.eval()
    soma = {'global': 0.0, 'abertura': 0.0, 'meio_jogo': 0.0, 'final': 0.0}
    cnt  = {'global': 0,   'abertura': 0,   'meio_jogo': 0,   'final': 0}
    total = len(data_y)

    with torch.no_grad():
        pbar = tqdm(range(0, total, batch_size), desc="Validando (fase)",
                    dynamic_ncols=True, mininterval=1.0)
        for start in pbar:
            end = min(start + batch_size, total)
            stm = data_stm[start:end].to(device).long()
            nstm = data_nstm[start:end].to(device).long()
            y = data_y[start:end].to(device).float().reshape(-1, 1)

            out = model(stm, nstm)
            erros = torch.abs(out - y).squeeze(1).cpu()

            soma['global'] += erros.sum().item()
            cnt['global'] += erros.numel()

            for fase in ('abertura', 'meio_jogo', 'final'):
                local = [i - start for i in range(start, end) if fases[i] == fase]
                if local:
                    soma[fase] += erros[local].sum().item()
                    cnt[fase] += len(local)

    return tuple(
        soma[k] / cnt[k] if cnt[k] else float('nan')
        for k in ('global', 'abertura', 'meio_jogo', 'final')
    )


def main():
    parser = argparse.ArgumentParser(
        description="Treinador Barba_Branca NNUE v4 — zero com MAE por fase, warmup e cosine"
    )
    parser.add_argument("--dataset", default=None)
    parser.add_argument("--output", default="barba_branca_do_zero.nnue")
    parser.add_argument("--epochs", type=int, default=3)
    parser.add_argument("--resume", type=str, default=None)
    parser.add_argument("--batch", type=int, default=16384)
    parser.add_argument("--lr", type=float, default=1e-3)
    parser.add_argument("--min-lr", type=float, default=1e-5,
                        help="LR mínimo do cosine (default 1e-5)")
    parser.add_argument("--warmup", type=int, default=100,
                        help="Steps de warmup linear (default 100)")
    parser.add_argument("--scheduler", choices=["cosine", "plateau", "none"],
                        default="cosine",
                        help="cosine (default, recomendado para resume), plateau, none")
    parser.add_argument("--log-every", type=int, default=10)
    parser.add_argument("--validar", type=str, default=None)
    parser.add_argument("--validar-epd", type=str, default=None)
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    if args.validar and not args.validar_epd:
        parser.error("--validar-epd é obrigatório quando --validar é usado.")
    if args.epochs > 0 and not args.dataset:
        parser.error("--dataset é obrigatório quando --epochs > 0.")

    torch.manual_seed(args.seed)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}", flush=True)

    # 1. Dataset de treino
    data_stm = data_nstm = data_y = None
    total_posicoes = 0
    num_batches = 0
    if args.epochs > 0:
        print(f"\n[1/4] Carregando dataset de treino: {args.dataset}", flush=True)
        t0 = time.time()
        try:
            data = torch.load(args.dataset, map_location="cpu", mmap=True)
            print("Memory-map (mmap) ativado.", flush=True)
        except Exception as e:
            print(f"Aviso: mmap indisponível ({e}). Carregando em RAM...", flush=True)
            data = torch.load(args.dataset, map_location="cpu")

        data_stm = data["stm"]
        data_nstm = data["nstm"]
        data_y = data["targets"]
        total_posicoes = len(data_y)
        num_batches = math.ceil(total_posicoes / args.batch)
        print(
            f"Dataset de treino pronto em {time.time() - t0:.1f}s | "
            f"Posições: {total_posicoes:,} | Batches/época: {num_batches:,}",
            flush=True
        )
    else:
        print("\n[1/4] --epochs 0: pulando carregamento do dataset de treino.", flush=True)

    # 2. Validação
    valid_stm = valid_nstm = valid_y = fases_val = None
    if args.validar:
        print(f"\nCarregando validação: {args.validar}", flush=True)
        try:
            valid_data = torch.load(args.validar, map_location="cpu", mmap=True)
        except Exception:
            valid_data = torch.load(args.validar, map_location="cpu")

        valid_stm = valid_data["stm"]
        valid_nstm = valid_data["nstm"]
        valid_y = valid_data["targets"]
        n_valid = len(valid_y)
        if len(valid_stm) != n_valid or len(valid_nstm) != n_valid:
            raise ValueError("Tamanhos incompatíveis no dataset de validação.")
        print(f"Validação pronta | Posições: {n_valid:,}", flush=True)

        print(f"Carregando fases do EPD: {args.validar_epd}", flush=True)
        t_fase = time.time()
        fases_val = carregar_fases_do_epd(args.validar_epd, n_valid)
        from collections import Counter
        dist = Counter(fases_val)
        print(
            f"Fases prontas em {time.time() - t_fase:.1f}s | "
            f"ab={dist['abertura']:,} mj={dist['meio_jogo']:,} fin={dist['final']:,}",
            flush=True
        )

    # 3. Modelo
    print("\n[2/4] Inicializando modelo...", flush=True)
    model = FastNet().to(device)

    if args.resume:
        if not os.path.exists(args.resume):
            raise FileNotFoundError(f"Checkpoint não encontrado: {args.resume}")
        print(f"Carregando pesos prévios: {args.resume}", flush=True)
        checkpoint = torch.load(args.resume, map_location="cpu")
        model.load_state_dict(checkpoint)
        del checkpoint
        gc.collect()

    optimizer = optim.Adam(model.parameters(), lr=args.lr)

    # Scheduler
    scheduler = None
    scheduler_mode = args.scheduler
    if scheduler_mode == "cosine":
        total_steps = max(1, args.epochs * num_batches)
        def lr_lambda(step):
            if step < args.warmup:
                return (step + 1) / max(1, args.warmup)
            progress = (step - args.warmup) / max(1, total_steps - args.warmup)
            progress = min(1.0, max(0.0, progress))
            cos_factor = 0.5 * (1.0 + math.cos(math.pi * progress))
            min_ratio = args.min_lr / args.lr
            return min_ratio + (1.0 - min_ratio) * cos_factor
        scheduler = optim.lr_scheduler.LambdaLR(optimizer, lr_lambda)
        print(f"Scheduler: cosine (warmup={args.warmup}, total_steps={total_steps})", flush=True)
    elif scheduler_mode == "plateau":
        scheduler = optim.lr_scheduler.ReduceLROnPlateau(
            optimizer, mode="min", factor=0.7, patience=4, threshold=0.001, min_lr=args.min_lr
        )
        print("Scheduler: ReduceLROnPlateau (patience=4)", flush=True)
    else:
        print("Scheduler: none", flush=True)

    criterion = nn.L1Loss()

    mae_val_ref = None
    if args.validar:
        print("\n[VALIDAÇÃO INICIAL] Medindo antes do treino...", flush=True)
        t_val = time.time()
        g, ab, mj, fin = avaliar_validacao_por_fase(
            model, valid_stm, valid_nstm, valid_y, fases_val, device, args.batch
        )
        print(
            f"MAE inicial: global={g*100:.2f} ab={ab*100:.2f} "
            f"mj={mj*100:.2f} fin={fin*100:.2f} cp | Tempo={time.time() - t_val:.1f}s",
            flush=True
        )
        mae_val_ref = (g, ab, mj, fin)

    if args.epochs == 0:
        print("\n[4/4] --epochs 0: nenhum treino realizado. Saindo.", flush=True)
        return

    print(
        f"\n[3/4] Iniciando treino | batch={args.batch} | "
        f"lr={args.lr:g} | épocas={args.epochs} | scheduler={scheduler_mode}",
        flush=True
    )

    historico = []

    for ep in range(args.epochs):
        model.train()
        sum_loss = 0.0
        count = 0

        # SLICE CONTÍGUO: embaralha ordem dos BLOCOS, não das posições.
        # Isso evita fancy indexing no mmap (que lê 16k posições aleatórias por batch).
        ordem_batches = torch.randperm(num_batches).tolist()

        pbar = tqdm(ordem_batches, desc=f"Época {ep + 1}/{args.epochs}",
                    dynamic_ncols=True, mininterval=1.0)
        epoch_start = time.time()

        for b_idx in pbar:
            start_idx = b_idx * args.batch
            end_idx = min(start_idx + args.batch, total_posicoes)

            # SLICE CONTÍGUO (rápido no mmap)
            stm = data_stm[start_idx:end_idx].to(device, non_blocking=True).long()
            nstm = data_nstm[start_idx:end_idx].to(device, non_blocking=True).long()
            y = data_y[start_idx:end_idx].to(device, non_blocking=True).float().reshape(-1, 1)

            optimizer.zero_grad(set_to_none=True)
            output = model(stm, nstm)
            loss = criterion(output, y)
            loss.backward()
            optimizer.step()

            if scheduler is not None and scheduler_mode == "cosine":
                scheduler.step()

            loss_value = loss.item()
            sum_loss += loss_value
            count += 1

            if count % args.log_every == 0 or count == num_batches:
                running_avg = (sum_loss / count) * 100
                cur_lr = optimizer.param_groups[0]["lr"]
                pbar.set_postfix_str(f"Treino: {running_avg:.2f} cp | LR: {cur_lr:.2e}")

        avg_train_loss = sum_loss / count
        print(
            f"\nÉpoca {ep + 1}: Loss treino = {avg_train_loss * 100:.2f} cp | "
            f"Tempo = {(time.time() - epoch_start) / 60:.1f} min",
            flush=True
        )

        if args.validar:
            t_val = time.time()
            g, ab, mj, fin = avaliar_validacao_por_fase(
                model, valid_stm, valid_nstm, valid_y, fases_val, device, args.batch
            )
            cur_lr = optimizer.param_groups[0]["lr"]
            print(
                f"Época {ep + 1}: MAE global={g*100:.2f} | "
                f"ab={ab*100:.2f} | mj={mj*100:.2f} | fin={fin*100:.2f} cp | "
                f"LR={cur_lr:.2e} | Tempo={time.time() - t_val:.1f}s",
                flush=True
            )
            if scheduler is not None and scheduler_mode == "plateau":
                scheduler.step(g)
            historico.append((mj, ab, fin))

            if len(historico) >= 2:
                prev_mj, prev_ab, prev_fin = historico[-2]
                cur_mj, cur_ab, cur_fin = historico[-1]
                if cur_ab > prev_ab + 1.0 or cur_fin > prev_fin + 1.0:
                    print("STOP: abertura ou final pioraram > 1 cp vs. época anterior.", flush=True)
                    break
            if len(historico) >= 3:
                if historico[-1][0] >= historico[-2][0] >= historico[-3][0]:
                    print("STOP: meio-jogo não cai há 2 épocas consecutivas.", flush=True)
                    break
        else:
            if scheduler is not None and scheduler_mode == "plateau":
                scheduler.step(avg_train_loss)

        pt_path = f"{args.output}.pt"
        print(f"Salvando checkpoint: {pt_path}", flush=True)
        export_nnue(model, args.output)
        torch.save(model.state_dict(), pt_path)

    print("\n[4/4] Treinamento concluído.", flush=True)


if __name__ == "__main__":
    main()