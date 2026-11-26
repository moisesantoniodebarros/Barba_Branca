import chess
import chess.pgn
import argparse
import multiprocessing
import subprocess
from tqdm import tqdm
import os
import ctypes
import sys

# --- Classificação das Fases do Jogo ---
def classify_phase(board: chess.Board):
    pieces = board.piece_map().values()
    queens = sum(1 for p in pieces if p.piece_type == chess.QUEEN)
    minors = sum(1 for p in pieces if p.piece_type in (chess.BISHOP, chess.KNIGHT))
    rooks  = sum(1 for p in pieces if p.piece_type == chess.ROOK)
    total_material = queens * 9 + rooks * 5 + minors * 3

    if total_material > 40:
        return 0   # Abertura (10%)
    elif total_material > 14:
        return 1   # Meio-jogo (65%)
    else:
        return 2   # Final (25%)

# --- Proteção de Sistema (Windows) ---
def impedir_pausa_sistema():
    try:
        if os.name == 'nt':
            ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x00000001 | 0x00000040)
            handle = ctypes.windll.kernel32.GetCurrentProcess()
            ctypes.windll.kernel32.SetPriorityClass(handle, 0x00008000)
    except Exception:
        pass

# --- Worker de Avaliação com Stockfish ---
def worker(game_queue, output_queue, sf_path, sf_nodes, max_eval_cp):
    try:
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
            if "readyok" in line:
                break

        while True:
            try:
                moves_list = game_queue.get(timeout=1)
            except Exception:
                continue

            if moves_list is None:
                break
            
            board = chess.Board()
            
            for i, move_uci in enumerate(moves_list):
                try:
                    move = chess.Move.from_uci(move_uci)
                    is_capture = board.is_capture(move)
                    board.push(move)
                except Exception:
                    break
                
                # Amostragem: ignora abertura precoce, pega a cada 5 lances, ignora xeques e capturas recentes
                if i > 12 and i % 5 == 0:
                    if is_capture or board.is_check() or board.is_game_over():
                        continue
                    
                    proc.stdin.write(f"position fen {board.fen()}\n")
                    eval_val = None

                    # --- MODO BUSCA (NODES) ---
                    if sf_nodes > 0:
                        proc.stdin.write(f"go nodes {sf_nodes}\n")
                        proc.stdin.flush()
                        
                        while True:
                            line = proc.stdout.readline()
                            if not line:
                                break
                            
                            if "score cp" in line:
                                try:
                                    parts = line.split()
                                    idx = parts.index("score")
                                    val_s = int(parts[idx+2])
                                    eval_val = val_s
                                except Exception:
                                    pass
                            elif "score mate" in line:
                                # Mate ignorado para evitar poluição do dataset
                                eval_val = None
                            
                            if line.startswith("bestmove"):
                                break
                                
                    # --- MODO ESTÁTICO (EVAL) ---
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
                                except Exception:
                                    eval_val = None
                                break

                    # Filtragem rigorosa: rejeita posições com |eval| > max_eval_cp (default 800 cp)
                    if eval_val is not None and abs(eval_val) <= max_eval_cp:
                        phase = classify_phase(board)
                        stm = board.turn
                        try:
                            output_queue.put((f"{board.fen()} ; eval {eval_val} ;", phase, stm), timeout=0.1)
                        except Exception:
                            pass

    except Exception:
        pass
    finally:
        try:
            proc.stdin.write("quit\n")
            proc.terminate()
            proc.wait(timeout=0.5)
        except Exception:
            pass

def main():
    impedir_pausa_sistema()
    parser = argparse.ArgumentParser()
    parser.add_argument("--pgn", required=True)
    parser.add_argument("--saida", required=True)
    parser.add_argument("--stockfish", required=True)
    parser.add_argument("--sf-nodes", type=int, default=4000)
    parser.add_argument("--max-pos", type=int, default=5000000)
    parser.add_argument("--max-eval-cp", type=int, default=800, help="Corte máximo em centipões (ex: 800 = 8.0 eval)")
    parser.add_argument("--instancias", type=int, default=6)
    parser.add_argument("--skip-games", type=int, default=0)
    parser.add_argument("--strata-targets", type=str, default="0.10,0.65,0.25")
    args = parser.parse_args()

    strata_targets = list(map(float, args.strata_targets.split(',')))
    strata_limits = [
        int(args.max_pos * strata_targets[0]),
        int(args.max_pos * strata_targets[1]),
        int(args.max_pos * strata_targets[2]),
    ]
    
    game_queue = multiprocessing.Queue(maxsize=50) 
    output_queue = multiprocessing.Queue(maxsize=1000)
    
    processes = []
    for _ in range(args.instancias):
        p = multiprocessing.Process(
            target=worker, 
            args=(game_queue, output_queue, args.stockfish, args.sf_nodes, args.max_eval_cp), 
            daemon=True
        )
        p.start()
        processes.append(p)

    total_pos = 0
    game_count = 0
    pbar = tqdm(total=args.max_pos, desc="Gerando Dataset NNUE V4")

    strata_count = [0, 0, 0]
    stm_count = {chess.WHITE: 0, chess.BLACK: 0}

    try:
        with open(args.pgn, encoding="utf-8", errors="ignore") as f, open(args.saida, "w") as out:
            if args.skip_games > 0:
                print(f"Saltando {args.skip_games} jogos...")
                for _ in range(args.skip_games):
                    if not chess.pgn.skip_game(f):
                        break
                game_count = args.skip_games

            while total_pos < args.max_pos:
                if not game_queue.full():
                    game = chess.pgn.read_game(f)
                    if not game:
                        break
                    mainline_moves = [m.uci() for m in game.mainline_moves()]
                    game_count += 1
                    game_queue.put(mainline_moves)
                
                while not output_queue.empty() and total_pos < args.max_pos:
                    try:
                        line, phase, stm = output_queue.get(timeout=0.01)
                    except Exception:
                        continue

                    if strata_count[phase] >= strata_limits[phase]:
                        continue

                    # Balanceamento estrito Brancas / Pretas (50/50)
                    total_stm = stm_count[chess.WHITE] + stm_count[chess.BLACK]
                    if total_stm > 0:
                        ratio_white = stm_count[chess.WHITE] / total_stm
                        if stm == chess.WHITE and ratio_white > 0.51:
                            continue
                        if stm == chess.BLACK and ratio_white < 0.49:
                            continue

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
        for p in processes:
            if p.is_alive():
                p.terminate()
            
    print(f"Concluído! Total: {total_pos} | Jogos lidos: {game_count}")
    print(f"Estrata final: Abertura={strata_count[0]}, Meio-jogo={strata_count[1]}, Final={strata_count[2]}")
    print(f"Distribuição STM: Brancas={stm_count[chess.WHITE]}, Pretas={stm_count[chess.BLACK]}")
    
    os._exit(0)

if __name__ == "__main__":
    multiprocessing.freeze_support()
    main()