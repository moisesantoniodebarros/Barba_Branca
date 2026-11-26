import chess
import chess.syzygy
import random
from tqdm import tqdm
import os
import argparse

MAPA_PECAS = {'P': chess.PAWN, 'N': chess.KNIGHT, 'B': chess.BISHOP, 'R': chess.ROOK, 'Q': chess.QUEEN}

def parse_finais_complexos(finais_str):
    """
    Converte "KQvKR" em ([QUEEN], [ROOK])
    Converte "KPPvKP" em ([PAWN, PAWN], [PAWN])
    """
    resultado = []
    partes_finais = finais_str.split(',')
    for final in partes_finais:
        if 'v' in final:
            lado_a, lado_b = final.split('v')
            pecas_a = [MAPA_PECAS[p] for p in lado_a.upper().replace('K', '') if p in MAPA_PECAS]
            pecas_b = [MAPA_PECAS[p] for p in lado_b.upper().replace('K', '') if p in MAPA_PECAS]
            resultado.append((pecas_a, pecas_b))
        else:
            # Caso antigo: apenas um lado com peças extras
            pecas_a = [MAPA_PECAS[p] for p in final.upper().replace('K', '') if p in MAPA_PECAS]
            resultado.append((pecas_a, []))
    return resultado

def gerar_posicao_versus(config_pecas, turn):
    """
    config_pecas: tupla ([pecas_brancas], [pecas_pretas])
    """
    pecas_w, pecas_b = config_pecas
    board = chess.Board(None)
    
    # 1. Colocar os Reis
    while True:
        sq_w = random.randint(0, 63)
        sq_b = random.randint(0, 63)
        if sq_w != sq_b:
            board.set_piece_at(sq_w, chess.Piece(chess.KING, chess.WHITE))
            board.set_piece_at(sq_b, chess.Piece(chess.KING, chess.BLACK))
            if board.is_valid(): break
            else:
                board.remove_piece_at(sq_w)
                board.remove_piece_at(sq_b)

    # 2. Colocar peças Brancas
    for p_type in pecas_w:
        tentativas = 0
        while tentativas < 50:
            sq = random.randint(8, 55) if p_type == chess.PAWN else random.randint(0, 63)
            if board.piece_at(sq) is None:
                board.set_piece_at(sq, chess.Piece(p_type, chess.WHITE))
                if board.is_valid(): break
                else: board.remove_piece_at(sq)
            tentativas += 1

    # 3. Colocar peças Pretas
    for p_type in pecas_b:
        tentativas = 0
        while tentativas < 50:
            sq = random.randint(8, 55) if p_type == chess.PAWN else random.randint(0, 63)
            if board.piece_at(sq) is None:
                board.set_piece_at(sq, chess.Piece(p_type, chess.BLACK))
                if board.is_valid(): break
                else: board.remove_piece_at(sq)
            tentativas += 1
            
    board.turn = turn
    if board.is_valid() and not board.is_game_over():
        return board
    return None

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--n", type=int, default=1000000)
    parser.add_argument("--mate", type=int, default=800)
    parser.add_argument("--decay", type=int, default=1)
    # Exemplo: KQvKR (Dama vs Torre), KPPvKP (2 Peões vs 1 Peão)
    parser.add_argument("--types", type=str, default="KQvKR,KPPvKP,KRvKN,KRPvK")
    parser.add_argument("--output", type=str, default="dataset_finais_versus.epd")
    parser.add_argument("--path", type=str, default="./syzygy")
    args = parser.parse_args()

    if not os.path.exists(args.path):
        print("Pasta Syzygy não encontrada.")
        return

    lista_configs = parse_finais_complexos(args.types)
    tablebase = chess.syzygy.open_tablebase(args.path)
    
    dataset = []
    print(f"Gerando {args.n} posições para os finais: {args.types}")
    pbar = tqdm(total=args.n)

    while len(dataset) < args.n:
        config = random.choice(lista_configs)
        turn = random.choice([chess.WHITE, chess.BLACK])
        
        board = gerar_posicao_versus(config, turn)
        if board:
            wdl = tablebase.get_wdl(board)
            dtz = tablebase.get_dtz(board)
            
            if wdl is not None:
                dist = abs(dtz) if dtz is not None else 50
                if wdl > 0: score = args.mate - (dist * args.decay)
                elif wdl < 0: score = -args.mate + (dist * args.decay)
                else: score = 0

                                
                dataset.append(f"{board.fen()}; eval {score}")
                pbar.update(1)

    tablebase.close()
    random.shuffle(dataset)
    with open(args.output, "w") as f:
        for line in dataset: f.write(line + "\n")

if __name__ == "__main__":
    main()