#!/usr/bin/env python3
# -*- coding: utf-8 -*-

"""
Gera dataset EPD equilibrado para treino NNUE HalfKP
Formato da linha:
<FEN> ; eval <centipawns> ;

Autor: pipeline NNUE HalfKP
"""

import chess
import chess.pgn
import chess.engine
import random
import argparse
from collections import defaultdict
from tqdm import tqdm

# --------------------------------------------------
# PARÂMETROS DE BALANCEAMENTO
# --------------------------------------------------

PHASE_LIMITS = {
    "opening": 0.35,
    "middlegame": 0.40,
    "endgame": 0.25
}

MAX_CP = 1500          # descarta posições completamente ganhas
BALANCE_ZERO = 0.40    # % de posições perto de 0
ZERO_WINDOW = 50       # [-50, +50] cp

# --------------------------------------------------

def detect_phase(ply):
    if ply < 20:
        return "opening"
    elif ply < 60:
        return "middlegame"
    else:
        return "endgame"


def parse_args():
    ap = argparse.ArgumentParser()
    ap.add_argument("--arquivo", required=True, help="PGN de entrada")
    ap.add_argument("--saida", required=True, help="EPD de saída")
    ap.add_argument("--inicio", type=int, default=1, help="Jogo inicial")
    ap.add_argument("--fim", type=int, default=10**9, help="Jogo final")
    ap.add_argument("--threads", type=int, default=1)
    ap.add_argument("--stockfish", required=True)
    ap.add_argument("--sf-nodes", type=int, default=8000)
    ap.add_argument("--skip-plies", type=int, default=6)
    ap.add_argument("--step-plies", type=int, default=5)
    ap.add_argument("--max-pos", type=int, default=2_000_000)
    return ap.parse_args()


# --------------------------------------------------

def main():
    args = parse_args()

    engine = chess.engine.SimpleEngine.popen_uci(args.stockfish)
    engine.configure({"Threads": args.threads})

    counts_phase = defaultdict(int)
    counts_score = {"zero": 0, "pos": 0, "neg": 0}

    total_written = 0
    total_target = args.max_pos

    out = open(args.saida, "w", encoding="utf-8")

    with open(args.arquivo, encoding="utf-8", errors="ignore") as pgn:
        game_idx = 0

        for game in tqdm(iter(lambda: chess.pgn.read_game(pgn), None)):
            game_idx += 1
            if game_idx < args.inicio:
                continue
            if game_idx > args.fim:
                break
            if total_written >= total_target:
                break

            board = game.board()
            ply = 0

            for move in game.mainline_moves():
                board.push(move)
                ply += 1

                if ply < args.skip_plies:
                    continue
                if ply % args.step_plies != 0:
                    continue

                phase = detect_phase(ply)

                if counts_phase[phase] / max(1, total_written) > PHASE_LIMITS[phase]:
                    continue

                try:
                    info = engine.analyse(
                        board,
                        chess.engine.Limit(nodes=args.sf_nodes)
                    )
                except:
                    continue

                score = info["score"].white().score(mate_score=20000)
                if score is None:
                    continue

                if abs(score) > MAX_CP:
                    continue

                # Balanceamento de score
                if abs(score) <= ZERO_WINDOW:
                    bucket = "zero"
                elif score > 0:
                    bucket = "pos"
                else:
                    bucket = "neg"

                if bucket == "zero":
                    if counts_score["zero"] / max(1, total_written) > BALANCE_ZERO:
                        continue

                fen = board.fen()
                out.write(f"{fen} ; eval {score} ;\n")

                counts_phase[phase] += 1
                counts_score[bucket] += 1
                total_written += 1

                if total_written >= total_target:
                    break

    out.close()
    engine.quit()

    print("\nDataset gerado com sucesso!")
    print("Total posições:", total_written)
    print("Fases:", dict(counts_phase))
    print("Scores:", counts_score)


if __name__ == "__main__":
    main()
