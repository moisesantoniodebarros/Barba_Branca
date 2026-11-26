#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
gerar_choque_material_v2.py
Correção: Usa Motor Persistente (Global) para evitar abrir/fechar Stockfish a cada lote.
Isso resolve o travamento em 0%.
"""

import sys, os, io, argparse, time, random, ctypes
import multiprocessing
from concurrent.futures import ProcessPoolExecutor, as_completed
from tqdm import tqdm
import chess, chess.pgn, chess.engine

# --- PREVENIR HIBERNAÇÃO ---
def impedir_hibernacao():
    if os.name == 'nt':
        try:
            ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x00000001)
        except: pass

# --- VARIÁVEIS GLOBAIS DO WORKER ---
worker_engine = None

def init_worker(stockfish_path):
    """
    Inicializa o engine UMA VEZ por processo.
    """
    global worker_engine
    try:
        worker_engine = chess.engine.SimpleEngine.popen_uci(stockfish_path)
        # Hash mínimo e 1 thread (já que estamos rodando em paralelo)
        worker_engine.configure({"Threads": 1, "Hash": 16})
    except Exception as e:
        print(f"Erro ao iniciar worker: {e}")
        worker_engine = None

def process_batch_task(pgn_chunk):
    """
    Processa um lote de jogos usando o engine persistente.
    """
    global worker_engine
    if worker_engine is None: return []

    results = []
    limit = chess.engine.Limit(depth=1) # Depth 1 é suficiente para ver material faltando

    for pgn_text in pgn_chunk:
        try:
            game = chess.pgn.read_game(io.StringIO(pgn_text))
            if game is None: continue
        except: continue

        board = game.board()
        moves = list(game.mainline_moves())
        
        # Analisa até 30 plies (15 lances) ou o fim do jogo
        positions_to_check = [board.copy()]
        for i, move in enumerate(moves):
            if i >= 30: break 
            board.push(move)
            positions_to_check.append(board.copy())
        
        for b in positions_to_check:
            # --- LÓGICA DE HANDICAP ---
            victim = random.choice([chess.WHITE, chess.BLACK])
            piece_squares = [sq for sq in chess.SQUARES 
                             if b.piece_at(sq) and b.piece_at(sq).color == victim 
                             and b.piece_at(sq).piece_type != chess.KING]
            
            if not piece_squares: continue

            # Remove 1 a 3 peças
            num_remove = random.randint(1, min(3, len(piece_squares)))
            squares_remove = random.sample(piece_squares, num_remove)

            handicap_board = b.copy()
            for sq in squares_remove:
                handicap_board.remove_piece_at(sq)
            
            if not handicap_board.is_valid(): continue

            # Avalia
            try:
                info = worker_engine.analyse(handicap_board, limit)
                score = info.get("score")
                if score:
                    # Pega score relativo ao lado a jogar
                    cp = score.pov(handicap_board.turn).score(mate_score=2000)
                    results.append(f"{handicap_board.fen()}; eval {cp};")
            except: pass

    return results

def main():
    multiprocessing.freeze_support()
    impedir_hibernacao()

    parser = argparse.ArgumentParser()
    parser.add_argument('--pgn', required=True)
    parser.add_argument('--saida', required=True)
    parser.add_argument('--tamanho', type=int, default=500000)
    parser.add_argument('--threads', type=int, default=os.cpu_count()-1)
    parser.add_argument('--stockfish', required=True)
    args = parser.parse_args()

    if not os.path.exists(args.pgn):
        return print("PGN não encontrado.")

    print(f"--- GERADOR DE HANDICAP (RÁPIDO) ---")
    print(f"Meta: {args.tamanho} posições.")
    print(f"Threads: {args.threads}")

    # Leitura em Lotes Maiores (para diminuir comunicação)
    BATCH_SIZE = 100 

    def batch_gen():
        with open(args.pgn, 'r', encoding='utf-8', errors='ignore') as f:
            batch = []
            while True:
                # Leitura "crua" para velocidade, parse no worker
                # (Simulação simples de leitura de PGN texto a texto)
                game_txt = ""
                while True:
                    line = f.readline()
                    if not line: break # EOF
                    if line.startswith("[Event"):
                        if game_txt: # Se já tinha um jogo no buffer
                            batch.append(game_txt)
                            if len(batch) >= BATCH_SIZE:
                                yield batch
                                batch = []
                            game_txt = line
                        else:
                            game_txt = line
                    else:
                        game_txt += line
                
                # Ultimo jogo
                if game_txt:
                    batch.append(game_txt)
                    yield batch
                break

    pbar = tqdm(total=args.tamanho, unit="pos")
    written = 0

    with open(args.saida, 'w', encoding='utf-8') as f_out:
        # Usa initializer para abrir o stockfish apenas 1 vez
        with ProcessPoolExecutor(max_workers=args.threads, initializer=init_worker, initargs=(args.stockfish,)) as executor:
            
            futures = []
            gen = batch_gen()
            
            # Enche a fila
            for _ in range(args.threads * 2):
                try:
                    batch = next(gen)
                    futures.append(executor.submit(process_batch_task, batch))
                except StopIteration: break

            while futures:
                # Pega o primeiro pronto
                # (Lógica simplificada para manter fluxo)
                done_future = futures.pop(0)
                try:
                    res = done_future.result()
                    for line in res:
                        f_out.write(line + "\n")
                        written += 1
                        pbar.update(1)
                        if written >= args.tamanho: break
                except Exception as e:
                    print(f"Erro worker: {e}")

                if written >= args.tamanho: break
                
                # Alimenta com mais um
                try:
                    batch = next(gen)
                    futures.append(executor.submit(process_batch_task, batch))
                except StopIteration:
                    # Se acabou o arquivo PGN mas não atingiu a meta, paciência (ou loop se quiser)
                    pass
                
                if not futures and written < args.tamanho:
                    print("\nFim do arquivo PGN alcançado antes da meta.")
                    break

    print(f"\nFinalizado: {written} posições.")

if __name__ == "__main__":
    main()