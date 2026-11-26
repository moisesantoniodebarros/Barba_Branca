import chess
import chess.pgn
import argparse
import multiprocessing
import subprocess
from tqdm import tqdm
import os
import ctypes
import sys  # Importante para o exit forçado

#---Função auxiliar pra identificar em que fase do jogo está----
def classify_phase(board: chess.Board):
    pieces = board.piece_map().values()
    queens = sum(1 for p in pieces if p.piece_type == chess.QUEEN)
    minors = sum(1 for p in pieces if p.piece_type in (chess.BISHOP, chess.KNIGHT))
    rooks  = sum(1 for p in pieces if p.piece_type == chess.ROOK)
    total_material = queens * 9 + rooks * 5 + minors * 3

    if total_material > 40: return 0   # abertura
    elif total_material > 14: return 1   # meio-jogo
    else: return 2   # final

# --- PROTEÇÃO DE SISTEMA ---
def impedir_pausa_sistema():
    try:
        if os.name == 'nt': # Apenas Windows
            ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x00000001 | 0x00000040)
            handle = ctypes.windll.kernel32.GetCurrentProcess()
            ctypes.windll.kernel32.SetPriorityClass(handle, 0x00008000)
    except: pass

def worker(game_queue, output_queue, sf_path, sf_nodes):
    try:
        # Inicializa Stockfish
        proc = subprocess.Popen(
            sf_path,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            bufsize=1
        )
        
        proc.stdin.write("uci\n")
        proc.stdin.write("setoption name Hash value 16\n") 
        proc.stdin.write("isready\n")
        proc.stdin.flush()
        
        for line in proc.stdout:
            if "readyok" in line: break

        while True:
            try:
                moves_list = game_queue.get(timeout=1) # Timeout para checar se deve sair
            except:
                continue # Fila vazia, tenta de novo ou loop externo mata

            if moves_list is None: break # Sinal de pare
            
            board = chess.Board()
            
            for i, move_uci in enumerate(moves_list):
                try:
                    move = chess.Move.from_uci(move_uci)
                    board.push(move)
                except: break
                
                # Amostragem
                if i > 12 and i % 5 == 0:
                    if board.is_check() or board.is_game_over(): continue
                    
                    proc.stdin.write(f"position fen {board.fen()}\n")
                    eval_val = None

                    # --- MODO BUSCA ---
                    if sf_nodes > 0:
                        proc.stdin.write(f"go nodes {sf_nodes}\n")
                        proc.stdin.flush()
                        
                        while True:
                            line = proc.stdout.readline()
                            if not line: break
                            
                            if "score cp" in line or "score mate" in line:
                                try:
                                    parts = line.split()
                                    idx = parts.index("score")
                                    type_s = parts[idx+1] 
                                    val_s = int(parts[idx+2])
                                    
                                    if type_s == "cp":
                                        eval_val = val_s
                                    elif type_s == "mate":
                                        moves_to_mate = val_s
                                        # Lógica exata do seu treinador
                                        plies = abs(moves_to_mate) * 2
                                        discount = plies * 5
                                        MATE_MAX = 1200
                                        if moves_to_mate > 0: eval_val = MATE_MAX - discount
                                        else: eval_val = -MATE_MAX + discount
                                except: pass
                            
                            if line.startswith("bestmove"): break
                                
                    # --- MODO ESTÁTICO ---
                    else:
                        proc.stdin.write("eval\n")
                        proc.stdin.flush()
                        while True:
                            line = proc.stdout.readline()
                            if "Final evaluation" in line:
                                try:
                                    parts = line.split()
                                    val = float(parts[2])
                                    e_vez_das_brancas = (board.turn == chess.WHITE)
                                    if "(white side)" in line:
                                        eval_val = int(val * 100) if e_vez_das_brancas else int(-val * 100)
                                    elif "(black side)" in line:
                                        eval_val = int(val * 100) if not e_vez_das_brancas else int(-val * 100)
                                    else:
                                        eval_val = int(val * 100)
                                except: eval_val = None
                                break

                    # Salvar na fila
                    if eval_val is not None:
                        eval_val = max(min(int(eval_val), 1200), -1200)

                    if eval_val is not None and abs(eval_val) <= 1200:
                        phase = classify_phase(board)
                        stm = board.turn
                        try:
                            output_queue.put((f"{board.fen()} ; eval {eval_val} ;", phase, stm), timeout=0.1)
                        except: pass

    except Exception: pass
    finally:
        # Garante a morte do Stockfish
        try:
            proc.stdin.write("quit\n")
            proc.terminate()
            proc.wait(timeout=0.5)
        except: pass

def main():
    impedir_pausa_sistema()
    parser = argparse.ArgumentParser()
    parser.add_argument("--pgn", required=True)
    parser.add_argument("--saida", required=True)
    parser.add_argument("--stockfish", required=True)
    parser.add_argument("--sf-nodes", type=int, default=8000)
    parser.add_argument("--max-pos", type=int, default=1000000)
    parser.add_argument("--instancias", type=int, default=4)
    parser.add_argument("--skip-games", type=int, default=0)
    parser.add_argument("--strata-targets", type=str, default="0.2,0.6,0.2")
    args = parser.parse_args()

    strata_targets = list(map(float, args.strata_targets.split(',')))
    strata_limits = [
        int(args.max_pos * strata_targets[0]),
        int(args.max_pos * strata_targets[1]),
        int(args.max_pos * strata_targets[2]),
    ]
    
    # Filas
    game_queue = multiprocessing.Queue(maxsize=50) 
    output_queue = multiprocessing.Queue(maxsize=1000)
    
    processes = []
    for _ in range(args.instancias):
        # [MODIFICAÇÃO 1] Daemon=True faz o processo filho morrer se o pai morrer
        p = multiprocessing.Process(target=worker, args=(game_queue, output_queue, args.stockfish, args.sf_nodes), daemon=True)
        p.start()
        processes.append(p)

    total_pos = 0
    game_count = 0
    pbar = tqdm(total=args.max_pos, desc="Distilando STM V4")

    strata_count = [0, 0, 0]
    stm_count = {chess.WHITE: 0, chess.BLACK: 0}

    try:
        with open(args.pgn, encoding="utf-8", errors="ignore") as f, open(args.saida, "w") as out:
            if args.skip_games > 0:
                print(f"Saltando {args.skip_games} jogos...")
                for _ in range(args.skip_games):
                    if not chess.pgn.skip_game(f): break
                game_count = args.skip_games

            while total_pos < args.max_pos:
                # Alimenta Workers
                if not game_queue.full():
                    game = chess.pgn.read_game(f)
                    if not game: break
                    mainline_moves = [m.uci() for m in game.mainline_moves()]
                    game_count += 1
                    game_queue.put(mainline_moves)
                
                # Consome Resultados
                while not output_queue.empty() and total_pos < args.max_pos:
                    try:
                        line, phase, stm = output_queue.get(timeout=0.01)
                    except: continue

                    if strata_count[phase] >= strata_limits[phase]: continue

                    # Balanceamento 50/50
                    total_stm = stm_count[chess.WHITE] + stm_count[chess.BLACK]
                    if total_stm > 0:
                        ratio_white = stm_count[chess.WHITE] / total_stm
                        if stm == chess.WHITE and ratio_white > 0.52: continue
                        if stm == chess.BLACK and ratio_white < 0.48: continue

                    out.write(line + "\n")
                    total_pos += 1
                    strata_count[phase] += 1
                    stm_count[stm] += 1
                    pbar.update(1)

    except KeyboardInterrupt:
        print("\nInterrompido pelo usuário.")
    
    finally:
        print("\nLimpando e encerrando...")
        pbar.close()
        
        # Não precisamos de join() educado se usarmos Daemon e os._exit
        # Apenas matamos tudo.
        for p in processes:
            if p.is_alive(): p.terminate()
            
    print(f"Concluído! Total: {total_pos} | Jogos lidos: {game_count}")
    
    # [MODIFICAÇÃO 2] Saída Forçada do Sistema Operacional
    # Isso ignora qualquer buffer de fila travado e fecha o Python imediatamente
    os._exit(0)

if __name__ == "__main__":
    multiprocessing.freeze_support() # Boa prática pra Windows
    main()