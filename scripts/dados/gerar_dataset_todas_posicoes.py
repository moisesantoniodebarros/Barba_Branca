"""
gerar_dataset_todas_posicoes.py

Gera um EPD com TODAS as posições de todos os jogos de um PGN,
avaliadas com Stockfish em modo busca (go nodes N).

- Sem amostragem: pega TODOS os lances de TODOS os jogos.
- Sem filtro de fase: abertura, meio-jogo e final entram todos.
- Sem filtro de turno: brancas e pretas entram todos.
- Sem filtro de eval: aceita qualquer eval (clamp configurável).
- Descarta apenas mates (opcional) e posições finais de jogo (xeque-mate/afogamento).
- Multithread com múltiplos processos Stockfish.

Uso:
  python gerar_dataset_todas_posicoes.py \
    --pgn jogos.pgn \
    --saida dataset_todas.epd \
    --stockfish ./stockfish \
    --sf-nodes 4000 \
    --instancias 4 \
    --eval-max 1500
"""

import argparse
import multiprocessing
import subprocess
import os
import sys
import time
import threading
import chess
import chess.pgn
from tqdm import tqdm

MATE_MAX = 1200
FEN_TIMEOUT_S = 15


def worker(game_queue, output_queue, sf_path, sf_nodes,
           eval_max, descartar_mates, fen_timeout, worker_id):
    proc = None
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
        proc.stdin.write("setoption name Hash value 32\n")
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
                    board.push(move)
                except Exception:
                    break

                # Pula posições de jogo já terminado (mate/afogamento)
                if board.is_game_over():
                    continue

                fen = board.fen()

                try:
                    proc.stdin.write("ucinewgame\n")
                    proc.stdin.write(f"position fen {fen}\n")
                    proc.stdin.write(f"go nodes {sf_nodes}\n")
                    proc.stdin.flush()
                except Exception:
                    continue

                eval_val = None
                is_mate = False
                last_score_line = None
                got_bestmove = False
                deadline = time.time() + fen_timeout

                while time.time() < deadline:
                    if proc.poll() is not None:
                        break

                    linha_lida = [None]
                    def _ler():
                        linha_lida[0] = proc.stdout.readline()
                    t = threading.Thread(target=_ler, daemon=True)
                    t.start()
                    t.join(timeout=1.0)
                    if t.is_alive():
                        continue

                    line = linha_lida[0]
                    if not line:
                        break

                    if "score cp" in line or "score mate" in line:
                        last_score_line = line

                    if line.startswith("bestmove"):
                        got_bestmove = True
                        break

                if not got_bestmove:
                    continue

                if last_score_line is not None:
                    try:
                        parts = last_score_line.split()
                        idx = parts.index("score")
                        type_s = parts[idx + 1]
                        val_s = int(parts[idx + 2])

                        if type_s == "cp":
                            eval_val = val_s
                        elif type_s == "mate":
                            is_mate = True
                            moves_to_mate = val_s
                            plies = abs(moves_to_mate) * 2
                            discount = plies * 5
                            if moves_to_mate > 0:
                                eval_val = MATE_MAX - discount
                            else:
                                eval_val = -MATE_MAX + discount
                    except Exception:
                        eval_val = None

                # Filtro de mate (opcional)
                if eval_val is not None and descartar_mates and is_mate:
                    eval_val = None

                # Clamp
                if eval_val is not None:
                    eval_val = max(min(int(eval_val), eval_max), -eval_max)

                if eval_val is not None:
                    try:
                        output_queue.put((fen, eval_val, board.turn), timeout=1)
                    except Exception:
                        pass

    except Exception as e:
        print(f"[worker {worker_id}] EXCEÇÃO: {e}", flush=True)
    finally:
        if proc is not None:
            try:
                proc.stdin.write("quit\n")
                proc.stdin.flush()
                proc.terminate()
                proc.wait(timeout=1)
            except Exception:
                pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--pgn", required=True)
    parser.add_argument("--saida", required=True)
    parser.add_argument("--stockfish", required=True)
    parser.add_argument("--sf-nodes", type=int, default=4000)
    parser.add_argument("--instancias", type=int, default=4)
    parser.add_argument("--eval-max", type=int, default=1500)
    parser.add_argument("--descartar-mates", action="store_true",
                        help="Descarta posições de mate")
    parser.add_argument("--fen-timeout", type=int, default=FEN_TIMEOUT_S)
    args = parser.parse_args()

    if not os.path.exists(args.pgn):
        print(f"PGN não encontrado: {args.pgn}"); sys.exit(1)
    if not os.path.exists(args.stockfish):
        print(f"Stockfish não encontrado: {args.stockfish}"); sys.exit(1)

    # 1. Lê todos os jogos do PGN em uma lista de listas de UCI moves
    print(f"Lendo {args.pgn}...", flush=True)
    games = []
    with open(args.pgn, "r", encoding="utf-8", errors="ignore") as f:
        while True:
            try:
                game = chess.pgn.read_game(f)
            except Exception:
                break
            if game is None:
                break
            moves = [m.uci() for m in game.mainline_moves()]
            if moves:
                games.append(moves)

    print(f"Jogos lidos: {len(games)}", flush=True)
    if not games:
        print("Nenhum jogo válido."); sys.exit(1)

    # Conta posições esperadas (aproximado, para a barra de progresso)
    total_estimado = sum(max(0, len(g)) for g in games)
    print(f"Posições estimadas: {total_estimado:,} (aproximado)", flush=True)

    # 2. Fila ilimitada, workers
    game_queue = multiprocessing.Queue()
    output_queue = multiprocessing.Queue()

    processes = []
    for i in range(args.instancias):
        p = multiprocessing.Process(
            target=worker,
            args=(game_queue, output_queue, args.stockfish,
                  args.sf_nodes, args.eval_max, args.descartar_mates,
                  args.fen_timeout, i),
            daemon=True
        )
        p.start()
        processes.append(p)

    # 3. Alimenta a fila com jogos
    for moves in games:
        while True:
            try:
                game_queue.put(moves, timeout=1)
                break
            except Exception:
                if all(not p.is_alive() for p in processes):
                    break
    for _ in range(args.instancias):
        try:
            game_queue.put(None, timeout=1)
        except Exception:
            pass

    # 4. Coleta resultados (não sabemos o total exato, usamos a estimativa)
    resultados = []
    pbar = tqdm(total=total_estimado, desc=f"Avaliando ({args.sf_nodes} nodes)")

    try:
        while True:
            try:
                fen, eval_val, turn = output_queue.get(timeout=5)
                resultados.append((fen, eval_val, turn))
                pbar.update(1)
            except Exception:
                if all(not p.is_alive() for p in processes) and output_queue.empty():
                    break
                continue
    except KeyboardInterrupt:
        print("\nInterrompido.")
    finally:
        pbar.close()
        for p in processes:
            if p.is_alive():
                p.terminate()

    print(f"\nPosições avaliadas: {len(resultados):,}", flush=True)

    # 5. Escreve o EPD (sem balanceamento, sem filtro de fase)
    print(f"Escrevendo {args.saida}...", flush=True)
    with open(args.saida, "w", encoding="utf-8") as out:
        for fen, eval_val, turn in resultados:
            out.write(f"{fen} ; eval {eval_val} ;\n")

    print(f"Concluído: {len(resultados):,} posições escritas.", flush=True)


if __name__ == "__main__":
    multiprocessing.freeze_support()
    main()