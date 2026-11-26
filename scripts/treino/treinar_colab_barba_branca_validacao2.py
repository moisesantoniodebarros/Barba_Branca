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


def avaliar_validacao(model, data_stm, data_nstm, data_y, device, batch_size):
    model.eval()
    total_erro = 0.0
    total_posicoes = len(data_y)

    with torch.no_grad():
        pbar = tqdm(
            range(0, total_posicoes, batch_size),
            desc="Validando",
            dynamic_ncols=True,
            mininterval=1.0
        )
        for start_idx in pbar:
            end_idx = min(start_idx + batch_size, total_posicoes)

            stm = data_stm[start_idx:end_idx].to(device).long()
            nstm = data_nstm[start_idx:end_idx].to(device).long()
            y = data_y[start_idx:end_idx].to(device).float().reshape(-1, 1)

            output = model(stm, nstm)
            total_erro += torch.abs(output - y).sum().item()

    return total_erro / total_posicoes


def main():
    parser = argparse.ArgumentParser(description="Treinador Barba_Branca NNUE v4 - Always Save Every Epoch")
    parser.add_argument("--dataset", required=True)
    parser.add_argument("--output", default="barba_branca_Vcolab0.0.5.nnue")
    parser.add_argument("--epochs", type=int, default=15)
    parser.add_argument("--resume", type=str, default=None)
    parser.add_argument("--batch", type=int, default=16384)
    parser.add_argument("--lr", type=float, default=0.0002)
    parser.add_argument("--log-every", type=int, default=10)
    parser.add_argument("--validar", type=str, default=None)
    args = parser.parse_args()

    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}", flush=True)

    # 1. Dataset Treino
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
    print(f"Dataset de treino pronto em {time.time() - t0:.1f}s | Posições: {total_posicoes:,}", flush=True)

    # Dataset Validação
    valid_stm = valid_nstm = valid_y = None
    if args.validar:
        print(f"\nCarregando dataset de validação: {args.validar}", flush=True)
        t_valid = time.time()
        try:
            valid_data = torch.load(args.validar, map_location="cpu", mmap=True)
        except Exception:
            valid_data = torch.load(args.validar, map_location="cpu")

        valid_stm = valid_data["stm"]
        valid_nstm = valid_data["nstm"]
        valid_y = valid_data["targets"]
        print(f"Validação pronta em {time.time() - t_valid:.1f}s | Posições: {len(valid_y):,}", flush=True)

    # 2. Modelo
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
    scheduler = optim.lr_scheduler.ReduceLROnPlateau(
        optimizer, mode="min", factor=0.7, patience=2, threshold=0.001, min_lr=1e-5
    )
    criterion = nn.L1Loss()
    best_loss = 999.0
    loss_val_ref = None

    # Validação inicial
    if args.validar:
        print("\n[VALIDAÇÃO INICIAL] Medindo modelo antes do treino...", flush=True)
        t_val = time.time()
        loss_val_ref = avaliar_validacao(model, valid_stm, valid_nstm, valid_y, device, args.batch)
        print(f"Loss inicial de validação: {loss_val_ref * 100:.2f} cp | Tempo: {time.time() - t_val:.1f}s", flush=True)
        best_loss = loss_val_ref

    print(f"\n[3/4] Iniciando Treino | Batch={args.batch} | LR={args.lr:g} | Épocas={args.epochs}", flush=True)

    for ep in range(args.epochs):
        model.train()
        sum_loss = 0.0
        count = 0
        current_lr = optimizer.param_groups[0]["lr"]

        print(f"\nÉpoca {ep + 1}/{args.epochs}: Gerando permutação aleatória de posições...", flush=True)
        t_perm = time.time()
        indices_shuffled = torch.randperm(total_posicoes)
        print(f"Embaralhamento concluído em {time.time() - t_perm:.2f}s.", flush=True)

        pbar = tqdm(range(num_batches), desc=f"Época {ep + 1}/{args.epochs}", dynamic_ncols=True, mininterval=1.0)
        epoch_start = time.time()

        for b_idx in pbar:
            start_idx = b_idx * args.batch
            end_idx = min(start_idx + args.batch, total_posicoes)
            batch_indices = indices_shuffled[start_idx:end_idx]

            stm = data_stm[batch_indices].to(device, non_blocking=True).long()
            nstm = data_nstm[batch_indices].to(device, non_blocking=True).long()
            y = data_y[batch_indices].to(device, non_blocking=True).float().reshape(-1, 1)

            optimizer.zero_grad(set_to_none=True)
            output = model(stm, nstm)
            loss = criterion(output, y)
            loss.backward()
            optimizer.step()

            loss_value = loss.item()
            sum_loss += loss_value
            count += 1

            if count % args.log_every == 0 or count == num_batches:
                running_avg = (sum_loss / count) * 100
                pbar.set_postfix_str(f"Treino Média: {running_avg:.2f} cp | LR: {current_lr:.2e}")

        avg_train_loss = sum_loss / count
        print(f"\nFinal da época {ep + 1}: Loss Treino = {avg_train_loss * 100:.2f} cp | Tempo = {(time.time() - epoch_start)/60:.1f} min", flush=True)

        # Validação e Feedback Comparativo
        if args.validar:
            t_val = time.time()
            loss_validacao = avaliar_validacao(model, valid_stm, valid_nstm, valid_y, device, args.batch)
            diferenca = loss_validacao - loss_val_ref
            
            if diferenca < 0:
                resultado = f"melhorou {abs(diferenca) * 100:.2f} cp"
            elif diferenca > 0:
                resultado = f"piorou {diferenca * 100:.2f} cp"
            else:
                resultado = "permaneceu igual"

            print(
                f"Loss Validação Época {ep + 1}: {loss_validacao * 100:.2f} cp | "
                f"Ref anterior: {loss_val_ref * 100:.2f} cp | "
                f"Resultado: {resultado} | Tempo: {time.time() - t_val:.1f}s",
                flush=True
            )
            loss_val_ref = loss_validacao
            scheduler.step(loss_validacao)
        else:
            scheduler.step(avg_train_loss)

        # SALVAMENTO INCONDICIONAL: Salva a rede NNUE e os pesos PyTorch ao final de CADA época
        pt_path = f"{args.output}.pt"
        print(f"\n--> [ÉPOCA {ep + 1}] Salvando obrigatoriamente checkpoints:", flush=True)
        export_nnue(model, args.output)
        torch.save(model.state_dict(), pt_path)
        print(f"[CHECKPOINT SALVO] Pesos PyTorch salvos em: {pt_path}\n", flush=True)

    print("\n[4/4] Treinamento concluído com sucesso.", flush=True)


if __name__ == "__main__":
    main()