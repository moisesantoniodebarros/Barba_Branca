import torch
import chess
import numpy as np
from tqdm import tqdm
import argparse
import sys
import os

# --- CONFIGURAÇÕES ---
PIECE_MAP = {
    chess.PAWN: 0, chess.KNIGHT: 1, chess.BISHOP: 2,
    chess.ROOK: 3, chess.QUEEN: 4, chess.KING: 5
}
PADDING_IDX = 49152

def get_indices_into_array(fen, array_stm, array_nstm, idx):
    board = chess.Board(fen)
    w_indices, b_indices = [], []
    k_w, k_b = board.king(chess.WHITE), board.king(chess.BLACK)
    off_w, off_b = k_w * 768, (k_b ^ 56) * 768
    
    for sq, p in board.piece_map().items():
        pt = PIECE_MAP[p.piece_type]
        if not (p.color == chess.WHITE and p.piece_type == chess.KING):
            w_indices.append(off_w + (0 if p.color == chess.WHITE else 384) + (pt * 64) + sq)
        if not (p.color == chess.BLACK and p.piece_type == chess.KING):
            b_indices.append(off_b + (0 if p.color == chess.BLACK else 384) + (pt * 64) + (sq ^ 56))
            
    # Preenchimento direto no array NumPy pré-alocado
    w = (w_indices + [PADDING_IDX]*32)[:32]
    b = (b_indices + [PADDING_IDX]*32)[:32]
    
    if board.turn == chess.WHITE:
        array_stm[idx] = w
        array_nstm[idx] = b
    else:
        array_stm[idx] = b
        array_nstm[idx] = w

def converter_dataset(input_file, output_file):
    # 1. Contagem rápida de linhas para pré-alocação
    print(f"Contando linhas em {input_file}...")
    total_lines = 0
    with open(input_file, 'rb') as f:
        for _ in f: total_lines += 1
    print(f"Total de posições: {total_lines}")

    # 2. Pré-alocação de memória (Muito mais eficiente que listas)
    # 20M posições x 32 colunas x 4 bytes (int32) = ~2.5 GB por array
    print("Alocando memória (isso pode demorar alguns segundos)...")
    indices_stm = np.full((total_lines, 32), PADDING_IDX, dtype=np.int32)
    indices_nstm = np.full((total_lines, 32), PADDING_IDX, dtype=np.int32)
    targets = np.zeros(total_lines, dtype=np.float32)

    # 3. Processamento
    valid_count = 0
    with open(input_file, "r") as f:
        for line in tqdm(f, total=total_lines, desc="Convertendo"):
            try:
                parts = line.split(";")
                if len(parts) < 2: continue
                
                fen = parts[0].strip()
                #score = int(parts[1].split()[1])
                #score = max(-2000, min(2000, score))
                
                get_indices_into_array(fen, indices_stm, indices_nstm, valid_count)
                #targets[valid_count] = float(score) / 100.0

                score = int(parts[1].split()[1])

                # Detectar "mate-like" por magnitude
                if abs(score) >= 10000:
                    # Normaliza para uma faixa distinta, mas NÃO mistura com material
                    # Mate vira ±100.0
                    target = 100.0 if score > 0 else -100.0
                else:
                    # Eval normal do Stockfish (material / posição)
                    target = score / 100.0

                targets[valid_count] = float(target)
                
                valid_count += 1
            except:
                continue

    # 4. Ajustar tamanho caso tenha havido linhas inválidas
    if valid_count < total_lines:
        print(f"Limpando {total_lines - valid_count} linhas inválidas...")
        indices_stm = indices_stm[:valid_count]
        indices_nstm = indices_nstm[:valid_count]
        targets = targets[:valid_count]

    # 5. Salvamento
    print(f"Salvando em {output_file}...")
    data = {
        'stm': torch.from_numpy(indices_stm),
        'nstm': torch.from_numpy(indices_nstm),
        'targets': torch.from_numpy(targets)
    }
    torch.save(data, output_file)
    print("Concluído!")

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("input")
    parser.add_argument("output")
    args = parser.parse_args()
    
    if not os.path.exists(args.input):
        print("Arquivo de entrada não encontrado!")
        return

    converter_dataset(args.input, args.output)

if __name__ == "__main__":
    main()