"""
recalcular_epd_com_stockfish.py — v2 robusta

Correções:
  - epd_queue.put com timeout (não bloqueia para sempre).
  - readline com timeout por FEN (não trava se Stockfish não responder).
  - ucinewgame antes de cada position fen.
  - flush após position fen.
  - diagnóstico: imprime FEN que travou.
  - maxsize maior (5000).
"""

import argparse
import multiprocessing
import subprocess
import os
import sys
import time
import threading
from tqdm import tqdm

MATE_MAX = 1200
FEN_TIMEOUT_S = 10  # timeout por FEN


def worker(epd_queue, output_queue, sf_path, sf_nodes,
           eval_max, descartar_mates, worker_id):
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

        print(f"[worker {worker_id}] Stockfish pronto.", flush=True)

        while True:
            try:
                fen = epd_queue.get(timeout=1)
            except Exception:
                continue

            if fen is None:
                break

            # --- COMANDO ---
            try:
                proc.stdin.write("ucinewgame\n")
                proc.stdin.write(f"position fen {fen}\n")
                proc.stdin.write(f"go nodes {sf_nodes}\n")
                proc.stdin.flush()
            except Exception as e:
                print(f"[worker {worker_id}] ERRO ao escrever no Stockfish: {e} | FEN: {fen}", flush=True)
                continue

            # --- LEITURA COM TIMEOUT ---
            eval_val = None
            is_mate = False
            last_score_line = None
            deadline = time.time() + FEN_TIMEOUT_S
            got_bestmove = False

            while time.time() < deadline:
                # Verifica se o processo morreu
                if proc.poll() is not None:
                    print(f"[worker {worker_id}] Stockfish morreu! FEN: {fen}", flush=True)
                    break

                # Lê uma linha (com timeout via thread)
                linha_lida = [None]
                def _ler():
                    linha_lida[0] = proc.stdout.readline()
                t = threading.Thread(target=_ler, daemon=True)
                t.start()
                t.join(timeout=1.0)
                if t.is_alive():
                    continue  # timeout de 1s, tenta de novo até o deadline
                line = linha_lida[0]
                if not line:
                    break

                if "score cp" in line or "score mate" in line:
                    last_score_line = line

                if line.startswith("bestmove"):
                    got_bestmove = True
                    break

            if not got_bestmove:
                print(f"[worker {worker_id}] TIMEOUT ({FEN_TIMEOUT_S}s) sem bestmove | FEN: {fen}", flush=True)
                continue

            # --- PARSE ---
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

            # --- FILTROS ---
            if eval_val is not None and descartar_mates and is_mate:
                eval_val = None

            if eval_val is not None:
                eval_val = max(min(int(eval_val), eval_max), -eval_max)

            if eval_val is not None:
                try:
                    output_queue.put((fen, eval_val), timeout=1)
                except Exception:
                    pass

    except Exception as e:
        print(f"[worker {worker_id}] EXCEÇÃO GERAL: {e}", flush=True)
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
    parser.add_argument("--epd", required=True)
    parser.add_argument("--saida", required=True)
    parser.add_argument("--stockfish", required=True)
    parser.add_argument("--sf-nodes", type=int, default=10000)
    parser.add_argument("--instancias", type=int, default=4)
    parser.add_argument("--eval-max", type=int, default=1500)
    parser.add_argument("--descartar-mates", action="store_true")
    parser.add_argument("--fen-timeout", type=int, default=FEN_TIMEOUT_S,
                        help=f"Timeout por FEN em segundos (default {FEN_TIMEOUT_S})")
    args = parser.parse_args()

    if not os.path.exists(args.epd):
        print(f"EPD não encontrado: {args.epd}"); sys.exit(1)
    if not os.path.exists(args.stockfish):
        print(f"Stockfish não encontrado: {args.stockfish}"); sys.exit(1)

    print(f"Lendo {args.epd}...", flush=True)
    fens = []
    n_invalidas = 0
    with open(args.epd, "r", encoding="utf-8", errors="ignore") as f:
        for linha in tqdm(f, desc="Lendo EPD"):
            linha = linha.strip()
            if not linha or linha.startswith("#"):
                continue
            try:
                fen = linha.split(";")[0].strip()
                if fen:
                    fens.append(fen)
                else:
                    n_invalidas += 1
            except Exception:
                n_invalidas += 1

    print(f"FENs válidas: {len(fens):,} | inválidas: {n_invalidas:,}", flush=True)
    if not fens:
        print("Nenhuma FEN válida."); sys.exit(1)

    # FILA ILIMITADA (evita o bug do maxsize)
    epd_queue = multiprocessing.Queue()  # sem maxsize
    output_queue = multiprocessing.Queue()

    processes = []
    for i in range(args.instancias):
        p = multiprocessing.Process(
            target=worker,
            args=(epd_queue, output_queue, args.stockfish,
                  args.sf_nodes, args.eval_max, args.descartar_mates, i),
            daemon=True
        )
        p.start()
        processes.append(p)

    total = len(fens)
    resultados = {}
    pbar = tqdm(total=total, desc=f"Recalculando ({args.sf_nodes} nodes)")

    try:
        # Alimenta a fila COM TIMEOUT (não bloqueia para sempre)
        for fen in fens:
            while True:
                try:
                    epd_queue.put(fen, timeout=1)
                    break
                except Exception:
                    # Se todos os workers morreram, para de tentar
                    if all(not p.is_alive() for p in processes):
                        print("\nTodos os workers morreram. Abortando alimentação.", flush=True)
                        break

        # Sinaliza fim
        for _ in range(args.instancias):
            try:
                epd_queue.put(None, timeout=1)
            except Exception:
                pass

        # Coleta resultados
        n_coletados = 0
        while n_coletados < total:
            try:
                fen, eval_val = output_queue.get(timeout=5)
                resultados[fen] = eval_val
                n_coletados += 1
                pbar.update(1)
            except Exception:
                if all(not p.is_alive() for p in processes) and output_queue.empty():
                    break
                # Se o pbar não anda há muito tempo, avisa
                continue

    except KeyboardInterrupt:
        print("\nInterrompido pelo usuário.")
    finally:
        pbar.close()
        for p in processes:
            if p.is_alive():
                p.terminate()

    print(f"\nPosições recalculadas: {len(resultados):,} / {total:,}", flush=True)

    print(f"Escrevendo {args.saida}...", flush=True)
    n_escritas = 0
    n_descartadas = 0
    with open(args.saida, "w", encoding="utf-8") as out:
        for fen in fens:
            if fen in resultados:
                out.write(f"{fen} ; eval {resultados[fen]} ;\n")
                n_escritas += 1
            else:
                n_descartadas += 1

    print(f"Concluído: {n_escritas:,} escritas | {n_descartadas:,} descartadas.", flush=True)


if __name__ == "__main__":
    multiprocessing.freeze_support()
    main()