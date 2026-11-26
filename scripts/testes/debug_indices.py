import chess

# CONFIGURAÇÃO
PIECE_MAP = {
    chess.PAWN: 0, chess.KNIGHT: 1, chess.BISHOP: 2,
    chess.ROOK: 3, chess.QUEEN: 4, chess.KING: 5
}

def make_index(k_sq, p_type, p_color, p_sq):
    # k_sq: 0..63
    # p_type: 0..5
    # p_color: 0 (Amigo), 1 (Inimigo)
    # p_sq: 0..63
    king_offset = k_sq * 768
    piece_offset = (p_color * 384) + (p_type * 64) + p_sq
    return king_offset + piece_offset

def debug_fen(fen):
    print("--- DEBUG PYTHON (HalfKP) ---")
    print(f"FEN: {fen}")
    board = chess.Board(fen)
    
    # Encontrar Reis
    king_w = board.king(chess.WHITE)
    king_b = board.king(chess.BLACK)
    
    print(f"Rei Branco em: {king_w}, Rei Preto em: {king_b}")
    
    # 1. Perspectiva Branca
    print(f"\n[Indices Perspectiva BRANCA (Rei em {king_w})]")
    for sq in chess.SQUARES:
        p = board.piece_at(sq)
        if p:
            type_idx = PIECE_MAP[p.piece_type]
            # Branco é amigo (0), Preto é inimigo (1)
            rel_color = 0 if p.color == chess.WHITE else 1
            idx = make_index(king_w, type_idx, rel_color, sq)
            
            c_real = 0 if p.color == chess.WHITE else 1
            print(f"Peca={type_idx} CorReal={c_real} Casa={sq} -> IDX={idx}")
            
    # 2. Perspectiva Preta
    print(f"\n[Indices Perspectiva PRETA (Rei em {king_b})]")
    # Espelha rei
    king_b_mirror = king_b ^ 56
    
    for sq in chess.SQUARES:
        p = board.piece_at(sq)
        if p:
            type_idx = PIECE_MAP[p.piece_type]
            # Preto é amigo (0), Branco é inimigo (1)
            rel_color = 0 if p.color == chess.BLACK else 1
            
            # Espelha casa da peça
            sq_mirror = sq ^ 56
            
            idx = make_index(king_b_mirror, type_idx, rel_color, sq_mirror)
            
            c_real = 0 if p.color == chess.WHITE else 1
            print(f"Peca={type_idx} CorReal={c_real} Casa={sq} (Espelho {sq_mirror}) -> IDX={idx}")

if __name__ == "__main__":
    debug_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR")
    print("\n-----------------------------------\n")
    debug_fen("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1")