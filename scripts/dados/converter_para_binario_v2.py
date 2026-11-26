import torch
import chess
import numpy as np
from tqdm import tqdm
import argparse
import os

PIECE_MAP = {
    chess.PAWN: 0, chess.KNIGHT: 1, chess.BISHOP: 2,
    chess.ROOK: 3, chess.QUEEN: 4, chess.KING: 5
}
PADDING_IDX = 49152
EVAL_CLAMP_PEOES = 15.0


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
    w = (w_indices + [PADDING_IDX]*32)[:32]
    b = (b_indices + [PADDING_IDX]*32)[:32]
    if board.turn == chess.WHITE:
        array_stm[idx] = w; array_nstm[idx] = b
    else:
        array_stm[idx] = b; array_nstm[idx] = w


def parse_eval(ops_str):
    for token in ops_str.replace(';', ' ').split():
        t = token.lstrip('-')
        if t.isdigit():
            v = int(token)
            if abs(v) < 10000:
                return v
    return None


def converter_dataset(input_file, output_file, balancear_stm=False, clamp_peoes=EVAL_CLAMP_PEOES):
    print(f"Contando linhas em {input_file}...")
    total_lines = 0
    with open(input_file, 'rb') as f:
        for _ in f: total_lines += 1
    print(f"Total de posições: {total_lines}")

    print("Alocando memória...")
    indices_stm = np.full((total_lines, 32), PADDING_IDX, dtype=np.int32)
    indices_nstm = np.full((total_lines, 32), PADDING_IDX, dtype=np.int32)
    targets = np.zeros(total_lines, dtype=np.float32)

    valid_count = 0
    descartados_mate = 0
    descartados_eval = 0
    descartados_fen = 0

    with open(input_file, "r", encoding='utf-8', errors='replace') as f:
        for line in tqdm(f, total=total_lines, desc="Convertendo"):
            try:
                parts = line.split(";")
                if len(parts) < 2:
                    continue
                fen = parts[0].strip()
                ev = parse_eval(parts[1] if len(parts) > 1 else '')
                if ev is None:
                    descartados_eval += 1
                    continue
                if abs(ev) >= 10000:
                    descartados_mate += 1
                    continue
                target = ev / 100.0
                target = max(-clamp_peoes, min(clamp_peoes, target))
                get_indices_into_array(fen, indices_stm, indices_nstm, valid_count)
                targets[valid_count] = float(target)
                valid_count += 1
            except Exception:
                descartados_fen += 1
                continue

    print(f"Válidas: {valid_count} | descartadas: mate={descartados_mate}, "
          f"eval={descartados_eval}, fen={descartados_fen}")

    indices_stm = indices_stm[:valid_count]
    indices_nstm = indices_nstm[:valid_count]
    targets = targets[:valid_count]

    if balancear_stm:
        pos = np.where(targets > 0)[0]
        neg = np.where(targets < 0)[0]
        n_min = min(len(pos), len(neg))
        keep = np.concatenate([pos[:n_min], neg[:n_min]])
        keep.sort()
        indices_stm = indices_stm[keep]
        indices_nstm = indices_nstm[keep]
        targets = targets[keep]
        print(f"Balanceado STM 50/50: {len(targets)}")

    print(f"Salvando em {output_file}...")
    data = {
        'stm': torch.from_numpy(indices_stm),
        'nstm': torch.from_numpy(indices_nstm),
        'targets': torch.from_numpy(targets)
    }
    torch.save(data, output_file)
    print(f"Concluído! N={len(targets)}, min/max/media="
          f"{targets.min():.2f}/{targets.max():.2f}/{targets.mean():.3f}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("input")
    parser.add_argument("output")
    parser.add_argument("--balancear-stm", action="store_true")
    parser.add_argument("--clamp", type=float, default=EVAL_CLAMP_PEOES)
    args = parser.parse_args()
    if not os.path.exists(args.input):
        print("Arquivo de entrada não encontrado!"); return
    converter_dataset(args.input, args.output, args.balancear_stm, args.clamp)


if __name__ == "__main__":
    main()