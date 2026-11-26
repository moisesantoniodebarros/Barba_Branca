"""
testar_simetria.py (v2 — corrigido)
"""

import argparse
import chess
import chess.pgn

PIECE_MAP = {
    chess.PAWN: 0, chess.KNIGHT: 1, chess.BISHOP: 2,
    chess.ROOK: 3, chess.QUEEN: 4, chess.KING: 5
}
PADDING_IDX = 49152


def get_indices_python(fen):
    board = chess.Board(fen)
    w_indices, b_indices = [], []
    k_w, k_b = board.king(chess.WHITE), board.king(chess.BLACK)
    if k_w is None or k_b is None:
        return None
    off_w, off_b = k_w * 768, (k_b ^ 56) * 768

    for sq, p in board.piece_map().items():
        pt = PIECE_MAP[p.piece_type]
        if not (p.color == chess.WHITE and p.piece_type == chess.KING):
            w_indices.append(off_w + (0 if p.color == chess.WHITE else 384) + (pt * 64) + sq)
        if not (p.color == chess.BLACK and p.piece_type == chess.KING):
            b_indices.append(off_b + (0 if p.color == chess.BLACK else 384) + (pt * 64) + (sq ^ 56))

    w = (w_indices + [PADDING_IDX] * 32)[:32]
    b = (b_indices + [PADDING_IDX] * 32)[:32]
    return (w, b) if board.turn == chess.WHITE else (b, w)


def espelhar_fen(fen):
    """Troca cores E roda 180°. Mantém turn original."""
    board = chess.Board(fen)
    novo = chess.Board(None)
    for sq, p in board.piece_map().items():
        novo.set_piece_at(sq ^ 56, chess.Piece(p.piece_type, not p.color))
    # Roque
    ro = board.castling_rights
    novo.castling_rights = 0
    if ro & chess.BB_H1: novo.castling_rights |= chess.BB_H8
    if ro & chess.BB_A1: novo.castling_rights |= chess.BB_A8
    if ro & chess.BB_H8: novo.castling_rights |= chess.BB_H1
    if ro & chess.BB_A8: novo.castling_rights |= chess.BB_A1
    # En passant
    if board.ep_square is not None:
        novo.ep_square = board.ep_square ^ 56
    novo.turn = board.turn  # MANTÉM o turn
    return novo.fen()


def comparar(a, b):
    return [(i, x, y) for i, (x, y) in enumerate(zip(a, b)) if x != y]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--pgn", required=True)
    parser.add_argument("--n", type=int, default=1000)
    parser.add_argument("--max-lances", type=int, default=60)
    args = parser.parse_args()

    posicoes = []
    with open(args.pgn, encoding="utf-8", errors="ignore") as f:
        while len(posicoes) < args.n:
            game = chess.pgn.read_game(f)
            if not game:
                break
            board = game.board()
            for i, move in enumerate(game.mainline_moves()):
                if i >= args.max_lances:
                    break
                board.push(move)
                if i > 10 and i % 3 == 0 and not board.is_game_over():
                    posicoes.append(board.fen())
                    if len(posicoes) >= args.n:
                        break

    print(f"Posições: {len(posicoes)}")

    falhas = 0
    exemplos = []
    for fen in posicoes:
        orig = get_indices_python(fen)
        if orig is None:
            continue
        stm_o, nstm_o = orig
        esp = get_indices_python(espelhar_fen(fen))
        if esp is None:
            continue
        stm_e, nstm_e = esp

        # Simetria: stm_o == nstm_e e nstm_o == stm_e
        if comparar(stm_o, nstm_e) or comparar(nstm_o, stm_e):
            falhas += 1
            if len(exemplos) < 3:
                exemplos.append(fen)

    print(f"Falhas: {falhas} ({100 * falhas / len(posicoes):.2f}%)")
    if falhas == 0:
        print("✅ Simetria OK no pipeline Python.")
    else:
        print("❌ Falha. Exemplos:")
        for fen in exemplos:
            print(f"  {fen}")


if __name__ == "__main__":
    main()