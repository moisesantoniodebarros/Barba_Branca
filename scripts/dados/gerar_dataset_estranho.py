import chess
import chess.pgn
import random
import tqdm
import os

# --- 1. CONFIGURAÇÃO DE VALORES (AQUI FORÇAMOS A MATEMÁTICA) ---
# Estes valores vão ensinar à rede que Torre > Bispo e Dama >> Torre
PIECE_VALUES = {
    chess.PAWN: 100,
    chess.KNIGHT: 320,  # Cavalo
    chess.BISHOP: 330,  # Bispo (Ligeiramente melhor que cavalo)
    chess.ROOK: 500,    # Torre (MUITO melhor que bispo - Gap de 170cp)
    chess.QUEEN: 950,   # Dama (MUITO melhor que torre - Gap de 450cp)
    chess.KING: 0
}

# --- 2. FUNÇÃO DE AVALIAÇÃO (MATERIAL + RUÍDO) ---
def get_stm_score(board):
    # Calcula material bruto (Brancas - Pretas)
    white_mat = 0
    black_mat = 0
    
    for sq in chess.SQUARES:
        piece = board.piece_at(sq)
        if piece:
            val = PIECE_VALUES[piece.piece_type]
            if piece.color == chess.WHITE:
                white_mat += val
            else:
                black_mat += val
    
    # Score absoluto (perspectiva das brancas)
    raw_score = white_mat - black_mat
    
    # Adiciona Ruído Posicional (+/- 25cp)
    # Isso é vital para a rede não "viciar" em números exatos e aprender
    # que posições variam, mas o material dita a magnitude.
    noise = random.randint(-25, 25)
    final_score = raw_score + noise
    
    # --- CONVERSÃO PARA STM (SIDE TO MOVE) ---
    # Se for a vez das Pretas, invertemos o sinal.
    # Ex: Brancas tem +500 (Torre a mais). Vez das Pretas.
    # Score perspectiva Pretas: -500 (Estou perdendo por uma torre).
    if board.turn == chess.BLACK:
        final_score = -final_score
        
    return int(final_score)

# --- 3. GERADOR DE POSIÇÕES ---
def generate_calibration_dataset(filename="dataset_calibracao.txt", num_positions=2000000):
    print(f"Gerando {num_positions} posições com hierarquia forçada...")
    
    with open(filename, "w") as f:
        board = chess.Board()
        
        # Barra de progresso
        for _ in tqdm.tqdm(range(num_positions)):
            
            # Reset se o jogo acabar ou ficar muito longo
            if board.is_game_over() or board.fullmove_number > 60:
                board.reset()
            
            # Tenta fazer um lance aleatório
            try:
                legal_moves = list(board.legal_moves)
                if not legal_moves:
                    board.reset()
                    continue
                move = random.choice(legal_moves)
                board.push(move)
            except:
                board.reset()
                continue

            # --- CRIAÇÃO DE DESEQUILÍBRIO ARTIFICIAL ---
            # Em 10% das vezes, removemos uma peça aleatória para criar
            # situações claras de "Torre a menos", "Dama a mais", etc.
            # Isso acelera o aprendizado da hierarquia.
            if random.random() < 0.10:
                # Escolhe uma casa ocupada aleatória (excluindo reis)
                piece_map = board.piece_map()
                squares = [sq for sq, p in piece_map.items() if p.piece_type != chess.KING]
                if squares:
                    sq_to_remove = random.choice(squares)
                    board.remove_piece_at(sq_to_remove)

            # Ignora posições de xeque para focar no valor estático
            if board.is_check():
                continue

            # Calcula o score STM
            score = get_stm_score(board)
            
            # Escreve no formato solicitado: FEN; eval SCORE;
            f.write(f"{board.fen()}; eval {score};\n")

    print(f"\nConcluído! Arquivo salvo como: {filename}")

# --- EXECUÇÃO ---
generate_calibration_dataset(num_positions=2000000)