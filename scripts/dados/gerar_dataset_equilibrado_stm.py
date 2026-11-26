import chess
import chess.pgn
import argparse
import multiprocessing
import subprocess
from tqdm import tqdm
import os
import ctypes
import io

#---Função auxiliar pra identificar em que fase do jogo está----
def classify_phase(board: chess.Board):
    pieces = board.piece_map().values()

    queens = sum(1 for p in pieces if p.piece_type == chess.QUEEN)
    minors = sum(1 for p in pieces if p.piece_type in (chess.BISHOP, chess.KNIGHT))
    rooks  = sum(1 for p in pieces if p.piece_type == chess.ROOK)

    total_material = queens * 9 + rooks * 5 + minors * 3

    if total_material > 40:
        return 0   # abertura
    elif total_material > 14:
        return 1   # meio-jogo
    else:
        return 2   # final


# --- PROTEÇÃO DE SISTEMA ---
def impedir_pausa_sistema():
    try:
        ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x00000001 | 0x00000040)
        handle = ctypes.windll.kernel32.GetCurrentProcess()
        ctypes.windll.kernel32.SetPriorityClass(handle, 0x00008000)
    except: pass

def worker(game_queue, output_queue, sf_path):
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
        # [FIX] Recebemos agora uma lista de lances (strings), não o objeto Game recursivo
        moves_list = game_queue.get()
        if moves_list is None: break
        
        board = chess.Board()
        
        for i, move_uci in enumerate(moves_list):
            try:
                move = chess.Move.from_uci(move_uci)
                board.push(move)
            except: break
            
            # [CORREÇÃO PARIDADE] Usar 5 (ímpar) para pegar Brancas e Pretas alternadamente
            if i > 12 and i % 5 == 0:
                if board.is_check() or board.is_game_over(): continue
                
                proc.stdin.write(f"position fen {board.fen()}\n")
                proc.stdin.write("eval\n")
                proc.stdin.flush()
                
                eval_val = None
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
                
                if eval_val is not None and abs(eval_val) < 3000:
                    phase = classify_phase(board)
                    stm = board.turn

                    output_queue.put((
                        f"{board.fen()} ; eval {eval_val} ;",
                        phase,
                        stm
                    ))
    
    proc.stdin.write("quit\n")
    proc.stdin.flush()
    proc.terminate()

def main():
    impedir_pausa_sistema()
    parser = argparse.ArgumentParser()
    parser.add_argument("--pgn", required=True)
    parser.add_argument("--saida", required=True)
    parser.add_argument("--stockfish", required=True)
    parser.add_argument("--max-pos", type=int, default=1000000)
    parser.add_argument("--instancias", type=int, default=4)
    parser.add_argument("--skip-games", type=int, default=0)
    parser.add_argument("--strata-targets", type=str, default="0.2,0.6,0.2", help="Proporção abertura, meio-jogo, final (ex: 0.2,0.6,0.2)")
    args = parser.parse_args()

    strata_targets = list(map(float, args.strata_targets.split(',')))
    assert len(strata_targets) == 3
    assert abs(sum(strata_targets) - 1.0) < 1e-6

    
    game_queue = multiprocessing.Queue(maxsize=100)
    output_queue = multiprocessing.Queue(maxsize=1000)
    
    processes = []
    for _ in range(args.instancias):
        p = multiprocessing.Process(target=worker, args=(game_queue, output_queue, args.stockfish))
        p.start()
        processes.append(p)

    total_pos = 0
    game_count = 0
    pbar = tqdm(total=args.max_pos, desc="Distilando STM V4")

    strata_count = [0, 0, 0]
    stm_count = {chess.WHITE: 0, chess.BLACK: 0}

    strata_limits = [
    int(args.max_pos * strata_targets[0]),
    int(args.max_pos * strata_targets[1]),
    int(args.max_pos * strata_targets[2]),
    ]


    
    try:
        with open(args.pgn, encoding="utf-8", errors="ignore") as f, open(args.saida, "w") as out:
            if args.skip_games > 0:
                print(f"Saltando {args.skip_games} jogos...")
                for _ in range(args.skip_games):
                    if not chess.pgn.skip_game(f): break
                game_count = args.skip_games

            while total_pos < args.max_pos:
                if not game_queue.full():
                    game = chess.pgn.read_game(f)
                    if not game: break
                    
                    # [SOLUÇÃO DO ERRO] Extraímos apenas a mainline como lista de UCIs
                    # Isso é um objeto simples (lista de strings) que não causa RecursionError
                    mainline_moves = [m.uci() for m in game.mainline_moves()]
                    
                    game_count += 1
                    game_queue.put(mainline_moves)
                
                while not output_queue.empty() and total_pos < args.max_pos:
                    line, phase, stm = output_queue.get()

                    # --- controle de estrato ---
                    if strata_count[phase] >= strata_limits[phase]:
                        continue

                    # --- controle STM 50/50 ---
                    total_stm = stm_count[chess.WHITE] + stm_count[chess.BLACK]
                    if total_stm > 0:
                        ratio_white = stm_count[chess.WHITE] / total_stm
                        if stm == chess.WHITE and ratio_white > 0.5:
                            continue
                        if stm == chess.BLACK and ratio_white < 0.5:
                            continue

                    # aceita posição
                    out.write(line + "\n")
                    total_pos += 1
                    strata_count[phase] += 1
                    stm_count[stm] += 1
                    pbar.update(1)

    except KeyboardInterrupt:
        print("\nInterrompido.")
    finally:
        for _ in range(args.instancias): game_queue.put(None)
        for p in processes: p.join()

    print(f"\nConcluído! Total: {total_pos} | Jogo final: {game_count}")

if __name__ == "__main__":
    main()