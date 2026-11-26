import chess
import torch
from treinar_colab_barba_branca_validacao5 import FastNet, QA, QB

CKPT_PATH = "barba_branca_do_zero_v017.nnue.pt"  # <--- COLOQUE O NOME DO SEU .pt AQUI

def fen_to_features(fen):
    board = chess.Board(fen)
    feats = [[], []]  # [0]=Brancas, [1]=Pretas
    ksq_w = board.king(chess.WHITE)
    ksq_b = board.king(chess.BLACK)

    for sq, piece in board.piece_map().items():
        pt = piece.piece_type - 1          # P=0, N=1, B=2, R=3, Q=4, K=5
        color = 0 if piece.color == chess.WHITE else 1

        for persp, k_sq in [(0, ksq_w), (1, ksq_b)]:
            if pt == 5 and sq == k_sq:
                continue
            rel_c = 0 if color == persp else 1
            f_sq = sq ^ 56 if persp == 1 else sq
            f_ksq = k_sq ^ 56 if persp == 1 else k_sq
            idx = f_ksq * 768 + rel_c * 384 + pt * 64 + f_sq
            feats[persp].append(idx)

    stm_p = 0 if board.turn == chess.WHITE else 1
    nstm_p = 1 - stm_p
    stm_t = torch.tensor([feats[stm_p]], dtype=torch.long)
    nstm_t = torch.tensor([feats[nstm_p]], dtype=torch.long)
    return stm_t, nstm_t

model = FastNet()
model.load_state_dict(torch.load(CKPT_PATH, map_location="cpu"))
model.eval()

casos = [
    ("0. Igual (Startpos)", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"),
    ("1. +1 Peao (b7)",     "rnbqkbnr/p1pppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"),
    ("2. +1 Cavalo (b8)",   "r1bqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"),
    ("3. +1 Torre (a8)",    "1nbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQk - 0 1"),
    ("4. +1 Dama (d8)",     "rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"),
    ("5. Kiwipete",         "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"),
]

with torch.no_grad():
    for nome, fen in casos:
        stm, nstm = fen_to_features(fen)
        out_pawns = model(stm, nstm).item()
        print(f"{nome:<22} | Python FLOAT = {out_pawns * 100:.2f} cp")