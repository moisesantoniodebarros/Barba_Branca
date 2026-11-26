import torch
import torch.nn as nn
import torch.optim as optim
from torch.utils.data import IterableDataset, DataLoader
import argparse
import chess
import struct
import numpy as np
import os
import random
import ctypes
from tqdm import tqdm
import time

# --- PROTEÇÃO DE SISTEMA ---
def impedir_pausa_sistema():
    try:
        ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x00000001 | 0x00000040)
        handle = ctypes.windll.kernel32.GetCurrentProcess()
        ctypes.windll.kernel32.SetPriorityClass(handle, 0x00008000)
    except: pass

# --- CONFIGURAÇÃO NNUE ---
INPUT_SIZE = 49152
HIDDEN_SIZE = 256
QA, QB = 255, 64
MAGIC_NUMBER = 0x77332211
PADDING_IDX = 49152 

PIECE_MAP = {
    chess.PAWN: 0, chess.KNIGHT: 1, chess.BISHOP: 2,
    chess.ROOK: 3, chess.QUEEN: 4, chess.KING: 5
}

class FastNet(nn.Module):
    def __init__(self):
        super().__init__()
        self.ft = nn.EmbeddingBag(INPUT_SIZE + 1, HIDDEN_SIZE, mode='sum', padding_idx=PADDING_IDX)
        self.ft_bias = nn.Parameter(torch.zeros(HIDDEN_SIZE))
        self.out = nn.Linear(HIDDEN_SIZE * 2, 1)

    def forward(self, stm, nstm):
        t_stm = torch.clamp(self.ft(stm) + self.ft_bias, 0.0, 2.5)
        t_nstm = torch.clamp(self.ft(nstm) + self.ft_bias, 0.0, 2.5)
        combined = torch.cat([t_stm, t_nstm], dim=1)
        return self.out(combined)

def get_halfkp_indices_fast(board):
    w_indices, b_indices = [], []
    k_w, k_b = board.king(chess.WHITE), board.king(chess.BLACK)
    offset_w, offset_b = k_w * 768, (k_b ^ 56) * 768
    for sq in chess.SQUARES:
        p = board.piece_at(sq)
        if not p: continue
        
        pt = PIECE_MAP[p.piece_type]
        # Perspectiva Branca
        if not (p.color == chess.WHITE and p.piece_type == chess.KING):
            c_rel_w = 0 if p.color == chess.WHITE else 1
            w_indices.append(offset_w + (c_rel_w * 384) + (pt * 64) + sq)
        # Perspectiva Preta
        if not (p.color == chess.BLACK and p.piece_type == chess.KING):
            c_rel_b = 0 if p.color == chess.BLACK else 1
            b_indices.append(offset_b + (c_rel_b * 384) + (pt * 64) + (sq ^ 56))
    return w_indices, b_indices

class StreamedChessDataset(IterableDataset):
    def __init__(self, filename, pov_mode, buffer_size=20000):
        self.filename = filename
        self.pov_mode = pov_mode
        self.buffer_size = buffer_size

    def process_line(self, line):
        try:
            parts = line.split(";")
            fen = parts[0].strip()
            score = int(parts[1].split()[1])
            
            # [RESTAURADO] Limite de 2000cp e Divisor de 100.0
            score = max(-2000, min(2000, score))
            target = float(score) / 100.0
            
            board = chess.Board(fen)
            w, b = get_halfkp_indices_fast(board)
            w = (w + [PADDING_IDX]*32)[:32]
            b = (b + [PADDING_IDX]*32)[:32]
            
            # Se o dataset for STM, o target já está pronto. 
            # Se for White, inverte para as Pretas.
            final_target = target
            if self.pov_mode == "white" and board.turn == chess.BLACK:
                final_target = -target

            if board.turn == chess.WHITE:
                return torch.tensor(w), torch.tensor(b), torch.tensor([final_target], dtype=torch.float32)
            else:
                return torch.tensor(b), torch.tensor(w), torch.tensor([final_target], dtype=torch.float32)
        except: return None

    def __iter__(self):
        worker_info = torch.utils.data.get_worker_info()
        buffer = []
        with open(self.filename, "r") as f:
            for i, line in enumerate(f):
                if worker_info and i % worker_info.num_workers != worker_info.id: continue
                buffer.append(line)
                if len(buffer) >= self.buffer_size:
                    random.shuffle(buffer)
                    for l in buffer:
                        data = self.process_line(l)
                        if data: yield data
                    buffer = []
            for l in buffer:
                data = self.process_line(l)
                if data: yield data

def count_lines(filename):
    print(f"Contando posicoes...")
    count = 0
    with open(filename, 'rb') as f:
        for _ in f: count += 1
    return count

def export_nnue(model, filename):
    ft_weight = model.ft.weight.data[:-1, :].cpu().numpy()
    w1 = (ft_weight * QA).astype(np.int16)
    b1 = (model.ft_bias.data.cpu().numpy() * QA).astype(np.int16)
    w2 = (model.out.weight.data.cpu().numpy().flatten() * QB).astype(np.int16)
    b2 = int(max(-32767, min(32767, model.out.bias.data.item() * QA * QB)))
    with open(filename, "wb") as f:
        f.write(struct.pack("<I", MAGIC_NUMBER))
        f.write(w1.tobytes()); f.write(b1.tobytes()); f.write(w2.tobytes())
        f.write(struct.pack("<h", b2))

def main():
    impedir_pausa_sistema()
    parser = argparse.ArgumentParser()
    parser.add_argument("--dataset", required=True)
    parser.add_argument("--output", default="barba_branca_v2.nnue")
    parser.add_argument("--epochs", type=int, default=40)
    parser.add_argument("--resume", type=str, default=None)
    parser.add_argument("--batch", type=int, default=4096)
    parser.add_argument("--lr", nargs=2, type=float, default=[0.001, 1e-5])
    parser.add_argument("--pov", choices=['white', 'stm'], default='stm')
    args = parser.parse_args()

    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    model = FastNet().to(device)
    
    if args.resume and os.path.exists(args.resume):
        print(f"Carregando: {args.resume}")
        model.load_state_dict(torch.load(args.resume, map_location=device))

    total_lines = count_lines(args.dataset)
    steps_per_epoch = total_lines // args.batch

    train_ds = StreamedChessDataset(args.dataset, args.pov)
    train_loader = DataLoader(train_ds, batch_size=args.batch, num_workers=2, pin_memory=True)

    optimizer = optim.Adam(model.parameters(), lr=args.lr[0])
    # [RESTAURADO] Threshold de 0.30 cp (0.003)
    scheduler = optim.lr_scheduler.ReduceLROnPlateau(
        optimizer, mode='min', factor=0.5, patience=1, threshold=0.003, min_lr=args.lr[1]
    )
    
    # [RESTAURADO] L1Loss é o padrão para regressão de centipawns
    criterion = nn.L1Loss()
    best_loss = 999.0

    for ep in range(args.epochs):
        model.train()
        sum_loss, count = 0, 0
        current_lr = optimizer.param_groups[0]['lr']
        pbar = tqdm(train_loader, desc=f"Ep {ep+1}/{args.epochs}", total=steps_per_epoch)
        
        for stm, nstm, y in pbar:
            stm, nstm, y = stm.to(device), nstm.to(device), y.to(device)
            optimizer.zero_grad()
            loss = criterion(model(stm, nstm), y)
            loss.backward()
            optimizer.step()
            sum_loss += loss.item()
            count += 1
            if count % 10 == 0:
                pbar.set_postfix_str(f"Loss: {loss.item()*100:.1f} cp | LR: {current_lr:.2e}")
            
        avg_loss = sum_loss / count
        scheduler.step(avg_loss)
        print(f"Ep {ep+1} concluida. Loss: {avg_loss*100:.2f} cp")
        
        torch.save(model.state_dict(), f"{args.output}.pt")
        if avg_loss < best_loss:
            best_loss = avg_loss
            export_nnue(model, args.output)

if __name__ == "__main__":
    main()