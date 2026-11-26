"""
converter_para_binario_v3.py

Versão com memória controlada para Colab:
  - Processa o EPD em chunks de --chunk-linhas (default 500.000).
  - Aloca os arrays só para o chunk, não para o total.
  - Salva os chunks em arquivos temporários .npy e, no final, concatena
    em um único .bin (torch.save) — ou salva incrementalmente.
  - Suporta --balancear-stm (mas balanceia por chunk, não global — aviso).
  - Clamp em ±--clamp peões.

Uso:
  python converter_para_binario_v3.py validador_novo.epd validador_novo.bin --clamp 15.0
  python converter_para_binario_v3.py dataset_unificado.epd dataset_unificado.bin --clamp 15.0 --chunk-linhas 1000000
"""

import argparse
import os
import tempfile

import chess
import numpy as np
import torch
from tqdm import tqdm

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
        array_stm[idx] = w
        array_nstm[idx] = b
    else:
        array_stm[idx] = b
        array_nstm[idx] = w


def parse_eval(ops_str):
    for token in ops_str.replace(';', ' ').split():
        t = token.lstrip('-')
        if t.isdigit():
            v = int(token)
            if abs(v) < 10000:
                return v
    return None


def processar_chunk(lines, chunk_id, tmp_dir, clamp_peoes):
    """Processa um chunk de linhas. Salva .npy temporário. Retorna (n_validas, stats)."""
    n = len(lines)
    indices_stm = np.full((n, 32), PADDING_IDX, dtype=np.int32)
    indices_nstm = np.full((n, 32), PADDING_IDX, dtype=np.int32)
    targets = np.zeros(n, dtype=np.float32)

    valid_count = 0
    descartados_mate = 0
    descartados_eval = 0
    descartados_fen = 0

    for line in lines:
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

    indices_stm = indices_stm[:valid_count]
    indices_nstm = indices_nstm[:valid_count]
    targets = targets[:valid_count]

    np.save(os.path.join(tmp_dir, f"stm_{chunk_id}.npy"), indices_stm)
    np.save(os.path.join(tmp_dir, f"nstm_{chunk_id}.npy"), indices_nstm)
    np.save(os.path.join(tmp_dir, f"targets_{chunk_id}.npy"), targets)

    return valid_count, (descartados_mate, descartados_eval, descartados_fen)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("input")
    parser.add_argument("output")
    parser.add_argument("--balancear-stm", action="store_true")
    parser.add_argument("--clamp", type=float, default=EVAL_CLAMP_PEOES)
    parser.add_argument("--chunk-linhas", type=int, default=500000,
                        help="Linhas por chunk (default 500k). Use 1M para EPDs grandes.")
    args = parser.parse_args()

    if not os.path.exists(args.input):
        print("Arquivo de entrada não encontrado!")
        return

    print(f"Contando linhas em {args.input}...")
    total_lines = 0
    with open(args.input, 'rb') as f:
        for _ in f:
            total_lines += 1
    print(f"Total de posições: {total_lines:,}")
    print(f"Chunk de {args.chunk_linhas:,} linhas → ~{total_lines / args.chunk_linhas:.1f} chunks")

    tmp_dir = tempfile.mkdtemp(prefix="conv_bin_")
    print(f"Diretório temporário: {tmp_dir}")

    # Processa em chunks
    chunk_id = 0
    total_validas = 0
    total_descartados_mate = 0
    total_descartados_eval = 0
    total_descartados_fen = 0

    with open(args.input, "r", encoding='utf-8', errors='replace') as f:
        pbar = tqdm(total=total_lines, desc="Convertendo (chunks)")
        lines_buffer = []
        for line in f:
            lines_buffer.append(line)
            if len(lines_buffer) >= args.chunk_linhas:
                n_validas, (dm, de, df) = processar_chunk(
                    lines_buffer, chunk_id, tmp_dir, args.clamp
                )
                total_validas += n_validas
                total_descartados_mate += dm
                total_descartados_eval += de
                total_descartados_fen += df
                pbar.update(len(lines_buffer))
                lines_buffer = []
                chunk_id += 1

        if lines_buffer:
            n_validas, (dm, de, df) = processar_chunk(
                lines_buffer, chunk_id, tmp_dir, args.clamp
            )
            total_validas += n_validas
            total_descartados_mate += dm
            total_descartados_eval += de
            total_descartados_fen += df
            pbar.update(len(lines_buffer))
            chunk_id += 1

        pbar.close()

    print(f"\nVálidas: {total_validas:,} | descartadas: "
          f"mate={total_descartados_mate}, eval={total_descartados_eval}, "
          f"fen={total_descartados_fen}")

    # Concatena os chunks (em memória, mas só o total válido)
    print(f"\nConcatenando {chunk_id} chunks...")
    all_stm = np.empty((total_validas, 32), dtype=np.int32)
    all_nstm = np.empty((total_validas, 32), dtype=np.int32)
    all_targets = np.empty(total_validas, dtype=np.float32)

    pos = 0
    for cid in range(chunk_id):
        stm_c = np.load(os.path.join(tmp_dir, f"stm_{cid}.npy"))
        nstm_c = np.load(os.path.join(tmp_dir, f"nstm_{cid}.npy"))
        tgt_c = np.load(os.path.join(tmp_dir, f"targets_{cid}.npy"))
        n = len(tgt_c)
        all_stm[pos:pos+n] = stm_c
        all_nstm[pos:pos+n] = nstm_c
        all_targets[pos:pos+n] = tgt_c
        pos += n
        os.remove(os.path.join(tmp_dir, f"stm_{cid}.npy"))
        os.remove(os.path.join(tmp_dir, f"nstm_{cid}.npy"))
        os.remove(os.path.join(tmp_dir, f"targets_{cid}.npy"))

    os.rmdir(tmp_dir)

    # Balanceamento (se pedido)
    if args.balancear_stm:
        pos_mask = np.where(all_targets > 0)[0]
        neg_mask = np.where(all_targets < 0)[0]
        n_min = min(len(pos_mask), len(neg_mask))
        keep = np.concatenate([pos_mask[:n_min], neg_mask[:n_min]])
        keep.sort()
        all_stm = all_stm[keep]
        all_nstm = all_nstm[keep]
        all_targets = all_targets[keep]
        print(f"Balanceado STM 50/50: {len(all_targets):,}")

    print(f"\nSalvando em {args.output}...")
    data = {
        'stm': torch.from_numpy(all_stm),
        'nstm': torch.from_numpy(all_nstm),
        'targets': torch.from_numpy(all_targets)
    }
    torch.save(data, args.output)
    print(f"Concluído! N={len(all_targets):,}, min/max/media="
          f"{all_targets.min():.2f}/{all_targets.max():.2f}/{all_targets.mean():.3f}")


if __name__ == "__main__":
    main()