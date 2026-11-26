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

# --- CONFIGURAÇÃO NNUE (MANTIDA) ---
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
    b2 = int(max(-32767, min(
        32767, model.out.bias.detach().item() * QA * QB
    )))

    with open(filename, "wb") as f:
        f.write(struct.pack("<I", MAGIC_NUMBER))
        f.write(w1.tobytes())
        f.write(b1.tobytes())
        f.write(w2.tobytes())
        f.write(struct.pack("<h", b2))

    print(f"\nArquivo NNUE exportado com sucesso: {filename}", flush=True)


def avaliar_validacao(model, data_stm, data_nstm, data_y, device, batch_size):
    """Calcula MAE/L1 sem atualizar os pesos da rede."""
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
            # Soma dos erros absolutos; divide pelo total ao final,
            # evitando dar o mesmo peso a batches de tamanhos diferentes.
            total_erro += torch.abs(output - y).sum().item()

    return total_erro / total_posicoes


def main():
    parser = argparse.ArgumentParser(
        description="Treinador Barba_Branca NNUE - diagnóstico e progresso"
    )
    parser.add_argument("--dataset", required=True)
    parser.add_argument("--output", default="barba_branca_v2.nnue")
    parser.add_argument("--epochs", type=int, default=40)
    parser.add_argument("--resume", type=str, default=None)
    parser.add_argument("--batch", type=int, default=16384)
    parser.add_argument("--lr", type=float, default=0.001)
    parser.add_argument("--log-every", type=int, default=10)
    parser.add_argument("--validar", type=str, default=None,
                        help="Dataset independente para validação (.bin/.pt)")
    args = parser.parse_args()

    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}", flush=True)
    if device.type == "cuda":
        print(f"GPU: {torch.cuda.get_device_name(0)}", flush=True)
        print(
            f"Memória GPU antes do modelo: "
            f"{torch.cuda.memory_allocated() / 1024**3:.2f} GB alocada",
            flush=True
        )

    # 1. Dataset
    print(f"\n[1/4] Carregando dataset: {args.dataset}", flush=True)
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
    if len(data_stm) != total_posicoes or len(data_nstm) != total_posicoes:
        raise ValueError(
            "Tamanhos incompatíveis: stm, nstm e targets precisam ter "
            "o mesmo número de posições."
        )

    num_batches = math.ceil(total_posicoes / args.batch)
    print(
        f"Dataset pronto em {time.time() - t0:.1f}s | "
        f"Posições: {total_posicoes:,} | Batches/época: {num_batches:,}",
        flush=True
    )
    print(
        f"stm: shape={tuple(data_stm.shape)}, dtype={data_stm.dtype} | "
        f"nstm: shape={tuple(data_nstm.shape)}, dtype={data_nstm.dtype} | "
        f"targets: shape={tuple(data_y.shape)}, dtype={data_y.dtype}",
        flush=True
    )

    # Dataset independente de validação (não participa do treinamento)
    valid_stm = valid_nstm = valid_y = None
    if args.validar:
        print(f"\nCarregando dataset de validação: {args.validar}", flush=True)
        t_valid = time.time()
        try:
            valid_data = torch.load(args.validar, map_location="cpu", mmap=True)
            print("Mmap ativado para validação.", flush=True)
        except Exception as e:
            print(f"Aviso: mmap indisponível na validação ({e}). "
                  "Carregando em RAM...", flush=True)
            valid_data = torch.load(args.validar, map_location="cpu")

        valid_stm = valid_data["stm"]
        valid_nstm = valid_data["nstm"]
        valid_y = valid_data["targets"]

        n_valid = len(valid_y)
        if len(valid_stm) != n_valid or len(valid_nstm) != n_valid:
            raise ValueError(
                "Tamanhos incompatíveis no dataset de validação: "
                "stm, nstm e targets precisam ter o mesmo número de posições."
            )
        if n_valid == 0:
            raise ValueError("O dataset de validação está vazio.")

        print(
            f"Validação carregada em {time.time() - t_valid:.1f}s | "
            f"Posições: {n_valid:,}",
            flush=True
        )
        print(
            f"Validação stm: {tuple(valid_stm.shape)} | "
            f"nstm: {tuple(valid_nstm.shape)} | "
            f"targets: {tuple(valid_y.shape)}",
            flush=True
        )
        del valid_data
        gc.collect()

    # 2. Modelo e checkpoint
    print("\n[2/4] Criando modelo...", flush=True)
    t0 = time.time()
    model = FastNet().to(device)
    if device.type == "cuda":
        torch.cuda.synchronize()
    print(f"Modelo pronto em {time.time() - t0:.1f}s.", flush=True)

    if args.resume:
        if not os.path.exists(args.resume):
            raise FileNotFoundError(f"Checkpoint não encontrado: {args.resume}")
        print(f"Carregando checkpoint para RAM: {args.resume}", flush=True)
        t0 = time.time()
        checkpoint = torch.load(args.resume, map_location="cpu")
        print(
            f"Checkpoint lido em {time.time() - t0:.1f}s. "
            "Aplicando pesos ao modelo...",
            flush=True
        )
        t0 = time.time()
        model.load_state_dict(checkpoint)
        del checkpoint
        gc.collect()
        if device.type == "cuda":
            torch.cuda.synchronize()
        print(f"Pesos aplicados em {time.time() - t0:.1f}s.", flush=True)

    optimizer = optim.Adam(model.parameters(), lr=args.lr)
    scheduler = optim.lr_scheduler.ReduceLROnPlateau(
        optimizer, mode="min", factor=0.5,
        patience=1, threshold=0.003, min_lr=1e-5
    )
    criterion = nn.L1Loss()
    best_loss = 999.0

    loss_validacao_inicial = None
    if args.validar:
        print("\n[VALIDAÇÃO INICIAL] Medindo a rede antes do treinamento...", flush=True)
        t_valid = time.time()
        loss_validacao_inicial = avaliar_validacao(
            model, valid_stm, valid_nstm, valid_y, device, args.batch
        )
        print(
            f"Loss de validação inicial: {loss_validacao_inicial * 100:.2f} cp "
            f"| Tempo: {time.time() - t_valid:.1f}s",
            flush=True
        )

    print(
        f"\n[3/4] Iniciando treinamento | batch={args.batch} | "
        f"lr={args.lr:g} | épocas={args.epochs}",
        flush=True
    )

    for ep in range(args.epochs):
        model.train()
        sum_loss = 0.0
        count = 0
        current_lr = optimizer.param_groups[0]["lr"]

        print(
            f"\nÉpoca {ep + 1}/{args.epochs}: gerando ordem aleatória dos batches...",
            flush=True
        )
        t_perm = time.time()
        ordem_batches = torch.randperm(num_batches).tolist()
        print(
            f"Ordem pronta em {time.time() - t_perm:.2f}s. "
            "Começando leitura dos dados...",
            flush=True
        )

        pbar = tqdm(
            ordem_batches,
            desc=f"Época {ep + 1}/{args.epochs}",
            dynamic_ncols=True,
            mininterval=1.0
        )

        epoch_start = time.time()
        for b_idx in pbar:
            batch_start = time.time()
            start_idx = b_idx * args.batch
            end_idx = min(start_idx + args.batch, total_posicoes)

            # Recorte do mmap e transferência para o dispositivo
            stm = data_stm[start_idx:end_idx].to(
                device, non_blocking=True
            ).long()
            nstm = data_nstm[start_idx:end_idx].to(
                device, non_blocking=True
            ).long()
            y = data_y[start_idx:end_idx].to(
                device, non_blocking=True
            ).float().reshape(-1, 1)

            optimizer.zero_grad(set_to_none=True)
            output = model(stm, nstm)
            loss = criterion(output, y)
            loss.backward()
            optimizer.step()

            loss_value = loss.item()
            sum_loss += loss_value
            count += 1

            if count == 1:
                print(
                    f"\nPrimeiro batch concluído em {time.time() - batch_start:.1f}s "
                    f"(batch real: {end_idx - start_idx:,} posições).",
                    flush=True
                )

            if count % args.log_every == 0 or count == num_batches:
                running_avg = (sum_loss / count) * 100
                current_loss = loss_value * 100
                pbar.set_postfix_str(
                    f"Média: {running_avg:.2f} cp | "
                    f"Atual: {current_loss:.2f} cp | LR: {current_lr:.2e}"
                )

        avg_loss = sum_loss / count
        scheduler.step(avg_loss)
        print(
            f"\nFinal da época {ep + 1}: Loss média = {avg_loss * 100:.2f} cp | "
            f"Tempo = {(time.time() - epoch_start) / 60:.1f} min",
            flush=True
        )

        # Validação independente: somente inferência, sem backpropagation.
        if args.validar:
            print(f"\n[VALIDAÇÃO] Avaliando após a época {ep + 1}...", flush=True)
            t_valid = time.time()
            loss_validacao = avaliar_validacao(
                model, valid_stm, valid_nstm, valid_y, device, args.batch
            )
            diferenca = loss_validacao - loss_validacao_inicial
            if diferenca < 0:
                resultado = f"melhorou {abs(diferenca) * 100:.2f} cp"
            elif diferenca > 0:
                resultado = f"piorou {diferenca * 100:.2f} cp"
            else:
                resultado = "permaneceu igual"

            print(
                f"Loss validação: {loss_validacao * 100:.2f} cp | "
                f"Referência anterior: {loss_validacao_inicial * 100:.2f} cp | "
                f"Resultado: {resultado} | "
                f"Tempo: {time.time() - t_valid:.1f}s",
                flush=True
            )
            loss_validacao_inicial = loss_validacao

        # Checkpoint PyTorch
        pt_path = f"{args.output}.pt"
        print(f"Salvando checkpoint: {pt_path}", flush=True)
        torch.save(model.state_dict(), pt_path)

        if avg_loss < best_loss:
            best_loss = avg_loss
            print("Nova melhor loss desta execução. Exportando NNUE...", flush=True)
            export_nnue(model, args.output)

    print("\n[4/4] Treinamento concluído.", flush=True)


if __name__ == "__main__":
    main()
