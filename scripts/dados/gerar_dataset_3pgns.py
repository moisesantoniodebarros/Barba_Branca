"""
gerar_dataset_3pgns.py

Lê 3 PGNs (ex.: Drawkiller + 2 matchs), avalia todas as posições
com Stockfish (nodes configuráveis) e escreve um EPD.

Uso:
  python gerar_dataset_3pgns.py \
    --pgns Drawkiller_balanced_big.pgn match1.pgn match2.pgn \
    --saida dataset_3pgns.epd \
    --stockfish C:\\stockfish\\stockfish-64-avx2.exe \
    --sf-nodes 600 \
    --min-ply 2
"""

import argparse
import chess
import chess.pgn
import subprocess
import threading
import time
from tqdm import tqdm

MATE_MAX = 1200
FEN_TIMEOUT = 20


class Stockfish:
    def __init__(self, path):
        self.proc = subprocess.Popen(
            [path], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, bufsize=1
        )
        self.proc.stdin.write("uci\nsetoption name Hash value 16\nisready\n")
        self.proc.stdin.flush()
        for line in self.proc.stdout:
            if "readyok" in line:
                break

    def avaliar(self, fen, nodes):
        self.proc.stdin.write("ucinewgame\n")
        self.proc.stdin.write(f"position fen {fen}\n")
        self.proc.stdin.write(f"go nodes {nodes}\n")
        self.proc.stdin.flush()
        last_score_line = None
        deadline = time.time() + FEN_TIMEOUT
        while time.time() < deadline:
            holder = [None]
            def _read(): holder[0] = self.proc.stdout.readline()
            t = threading.Thread(target=_read, daemon=True)
            t.start()
            t.join(timeout=1.0)
            if t.is_alive():
                continue
            line = holder[0]
            if not line:
                break
            if "score cp" in line or "score mate" in line:
                last_score_line = line
            if line.startswith("bestmove"):
                break
        if last_score_line is None:
            return None, None
        try:
            parts = last_score_line.split()
            idx = parts.index("score")
            tipo = parts[idx + 1]
            val = int(parts[idx + 2])
            if tipo == "cp":
                return val, None
            elif tipo == "mate":
                plies = abs(val) * 2
                discount = plies * 5
                if val > 0:
                    return MATE_MAX - discount, val
                else:
                    return -MATE_MAX + discount, val
        except Exception:
            return None, None
        return None, None

    def fechar(self):
        try:
            self.proc.stdin.write("quit\n")
            self.proc.flush()
            self.proc.terminate()
        except Exception:
            pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pgns", nargs="+", required=True, help="Lista de PGNs")
    ap.add_argument("--saida", required=True)
    ap.add_argument("--stockfish", required=True)
    ap.add_argument("--sf-nodes", type=int, default=600)
    ap.add_argument("--min-ply", type=int, default=2)
    ap.add_argument("--max-games", type=int, default=0)
    args = ap.parse_args()

    print(f"PGNs: {args.pgns}", flush=True)
    print(f"Nodes: {args.sf_nodes} | Min-ply: {args.min_ply}", flush=True)

    sf = Stockfish(args.stockfish)
    total_pos = 0
    total_games = 0
    t_inicio = time.time()

    with open(args.saida, "w", encoding="utf-8") as out:
        for pgn_path in args.pgns:
            print(f"\nLendo {pgn_path}...", flush=True)
            with open(pgn_path, "r", encoding="utf-8", errors="ignore") as f:
                game_count = 0
                while True:
                    game = chess.pgn.read_game(f)
                    if game is None:
                        break
                    game_count += 1
                    total_games += 1

                    board = chess.Board()
                    for i, move in enumerate(game.mainline_moves()):
                        board.push(move)
                        if i < args.min_ply:
                            continue
                        if board.is_game_over():
                            continue

                        fen = board.fen()
                        ev, mate_n = sf.avaliar(fen, args.sf_nodes)
                        if ev is None:
                            continue

                        out.write(f"{fen} ; eval {ev} ;\n")
                        total_pos += 1

                        if total_pos % 10000 == 0:
                            elapsed = time.time() - t_inicio
                            print(f"  {total_pos:,} posições | {total_games:,} jogos | "
                                  f"{elapsed/60:.1f} min", flush=True)

                    if args.max_games > 0 and game_count >= args.max_games:
                        print(f"  Atingiu --max-games {args.max_games} em {pgn_path}.", flush=True)
                        break

                print(f"  {pgn_path}: {game_count:,} jogos lidos", flush=True)

        sf.fechar()

    elapsed = time.time() - t_inicio
    print(f"\nConcluído: {total_pos:,} posições | {total_games:,} jogos | "
          f"{elapsed/60:.1f} min → {args.saida}", flush=True)


if __name__ == "__main__":
    main()