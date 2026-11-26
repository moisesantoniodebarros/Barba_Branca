import chess
import chess.syzygy
import random
from tqdm import tqdm
import os
import argparse
import sys
import ctypes

# --- CONSTANTES DE SISTEMA PARA WINDOWS ---
ES_CONTINUOUS = 0x80000000
ES_SYSTEM_REQUIRED = 0x00000001
ES_AWAYMODE_REQUIRED = 0x00000040

def configurar_performance_maxima():
    """Impeça o Windows de diminuir a velocidade quando o PC fica ocioso"""
    try:
        if os.name == 'nt':
            import win32api, win32process, win32con
            
            # 1. Eleva a prioridade do processo
            handle = win32process.GetCurrentProcess()
            win32process.SetPriorityClass(handle, win32process.HIGH_PRIORITY_CLASS)
            
            # 2. Impede o Windows de entrar em modo de economia de energia/sleep
            # Isso simula uma atividade de sistema constante
            ctypes.windll.kernel32.SetThreadExecutionState(
                ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_AWAYMODE_REQUIRED
            )
            
            # 3. Tenta desativar o Efficiency Mode (Modo de Eficiência) se for Windows 11
            try:
                # O parâmetro 0x2f desativa o throttling de CPU para o processo
                win32process.SetProcessInformation(handle, 12, bytes([0, 0, 0, 0])) 
            except: pass
            
            print("--- MODO PERFORMANCE MÁXIMA ATIVADO ---")
            print("Windows impedido de diminuir a velocidade durante a ausência do usuário.")
    except Exception as e:
        print(f"Aviso: Não foi possível configurar performance total: {e}")

MAPA_PECAS = {'P': chess.PAWN, 'N': chess.KNIGHT, 'B': chess.BISHOP, 'R': chess.ROOK, 'Q': chess.QUEEN}

def parse_finais_complexos(finais_str):
    resultado = []
    partes_finais = finais_str.split(',')
    for final in partes_finais:
        if 'v' in final:
            lado_a, lado_b = final.split('v')
            pecas_a = [MAPA_PECAS[p] for p in lado_a.upper().replace('K', '') if p in MAPA_PECAS]
            pecas_b = [MAPA_PECAS[p] for p in lado_b.upper().replace('K', '') if p in MAPA_PECAS]
            resultado.append((pecas_a, pecas_b))
        else:
            pecas_a = [MAPA_PECAS[p] for p in final.upper().replace('K', '') if p in MAPA_PECAS]
            resultado.append((pecas_a, []))
    return resultado

def gerar_posicao_versus(pecas_w, pecas_b, turn):
    board = chess.Board(None)
    while True:
        sq_w = random.randint(0, 63)
        sq_b = random.randint(0, 63)
        if chess.square_distance(sq_w, sq_b) > 1:
            board.set_piece_at(sq_w, chess.Piece(chess.KING, chess.WHITE))
            board.set_piece_at(sq_b, chess.Piece(chess.KING, chess.BLACK))
            break

    for p_type in pecas_w:
        tentativas = 0
        while tentativas < 100:
            sq = random.randint(8, 55) if p_type == chess.PAWN else random.randint(0, 63)
            if board.piece_at(sq) is None:
                board.set_piece_at(sq, chess.Piece(p_type, chess.WHITE))
                if board.is_valid(): break
                else: board.remove_piece_at(sq)
            tentativas += 1

    for p_type in pecas_b:
        tentativas = 0
        while tentativas < 100:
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
    parser.add_argument("--n", type=int, default=100000)
    parser.add_argument("--mate", type=int, default=1200)
    parser.add_argument("--decay", type=int, default=10)
    parser.add_argument("--types", type=str, default="KBN")
    parser.add_argument("--output", type=str, default="dataset_finais.epd")
    parser.add_argument("--path", type=str, default="./syzygy")
    parser.add_argument("--balance", type=str, default="0.33,0.33,0.33")
    args = parser.parse_args()

    configurar_performance_maxima()

    if not os.path.exists(args.path):
        print(f"Erro: Pasta Syzygy '{args.path}' não encontrada.")
        return

    bal = [float(x) for x in args.balance.split(',')]
    targets = {"win": int(args.n * bal[0]), "draw": int(args.n * bal[1]), "loss": int(args.n * bal[2])}
    
    lista_configs = parse_finais_complexos(args.types)
    tablebase = chess.syzygy.open_tablebase(args.path)
    
    buckets = {"win": 0, "draw": 0, "loss": 0}
    total_gerado = 0
    tentativas_frustradas = 0

    print(f"Iniciando geração de {args.n} posições...")
    pbar = tqdm(total=args.n)

    try:
        # Abre com buffering de 1 linha para garantir salvamento imediato
        with open(args.output, "w", encoding="utf-8", buffering=1) as f:
            while total_gerado < args.n:
                config = random.choice(lista_configs)
                
                if random.random() > 0.5:
                    pecas_w, pecas_b = config[0], config[1]
                else:
                    pecas_w, pecas_b = config[1], config[0]
                    
                turn = random.choice([chess.WHITE, chess.BLACK])
                board = gerar_posicao_versus(pecas_w, pecas_b, turn)
                
                if board:
                    wdl = tablebase.get_wdl(board)
                    dtz = tablebase.get_dtz(board)
                    
                    if wdl is not None:
                        if wdl > 0: res_type = "win"
                        elif wdl < 0: res_type = "loss"
                        else: res_type = "draw"
                        
                        if buckets[res_type] < targets[res_type]:
                            dist = abs(dtz) if dtz is not None else 50
                            if wdl > 0: score = args.mate - (dist * args.decay)
                            elif wdl < 0: score = -args.mate + (dist * args.decay)
                            else: score = 0
                            
                            f.write(f"{board.fen()}; eval {score}\n")
                            # f.flush() # buffering=1 já cuida disso, mas flush garante
                            buckets[res_type] += 1
                            total_gerado += 1
                            pbar.update(1)
                            tentativas_frustradas = 0
                        else:
                            tentativas_frustradas += 1

                if tentativas_frustradas > 100000:
                    print(f"\nFinalizando: Impossível encontrar mais posições do tipo '{res_type}'.")
                    break

    except KeyboardInterrupt:
        print("\nInterrompido! Os dados processados estão salvos.")
    finally:
        tablebase.close()
        # Avisa ao Windows que ele pode voltar a economizar energia
        if os.name == 'nt':
            ctypes.windll.kernel32.SetThreadExecutionState(ES_CONTINUOUS)
        print(f"\nDistribuição final: {buckets}")

if __name__ == "__main__":
    main()