"""
gerar_validador_7camadas.py — v9

Mudança em relação ao v8 (APENAS --skip-games):
  - --skip-games N: pula os primeiros N jogos do PGN antes de processar.
    Útil para continuar de onde parou (ex.: se interrompeu no jogo 5000,
    rode com --skip-games 5000 para continuar do jogo 5001).

Tudo o mais é idêntico ao v8:
  - Pré-filtro para final (economia de tempo).
  - Mate prioritário: 5.000 mates encontrados.
  - Encerramento: todas (exceto mate) >= 90% E mate >= 5.000.
  - Salvamento a cada 5%, tabela a cada 10%.
  - Buffer 110% nas camadas.
  - --resume para continuar do parcial.
"""

import argparse
import chess
import chess.pgn
import csv
import os
import random
import subprocess
import sys
import threading
import time
from collections import defaultdict

MATE_MAX = 1200
FEN_TIMEOUT = 20
MIN_MATE_EVAL = 1150
MAX_PIECES_MATE = 15
MATE_PRIORIDADE_PCT = 0.01
MAX_PIECES_FINAL = 16
MIN_PLY_FINAL = 40


def classify_phase(board):
    queens = sum(1 for p in board.piece_map().values() if p.piece_type == chess.QUEEN)
    minors = sum(1 for p in board.piece_map().values() if p.piece_type in (chess.BISHOP, chess.KNIGHT))
    rooks = sum(1 for p in board.piece_map().values() if p.piece_type == chess.ROOK)
    mat = queens * 9 + rooks * 5 + minors * 3
    if mat > 40: return "abertura"
    elif mat > 14: return "meio_jogo"
    else: return "final"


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
            t = threading.Thread(target=_read, daemon=True); t.start()
            t.join(timeout=1.0)
            if t.is_alive(): continue
            line = holder[0]
            if not line: break
            if "score cp" in line or "score mate" in line:
                last_score_line = line
            if line.startswith("bestmove"): break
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
            self.proc.stdin.write("quit\n"); self.proc.flush()
            self.proc.terminate()
        except Exception:
            pass


def salvar(epd_path, csv_path, fila, rows_parcial, linhas_parcial, camadas_ordem):
    idx = 0
    with open(epd_path, "w", encoding="utf-8") as out_epd, \
         open(csv_path, "w", newline="", encoding="utf-8") as out_csv:
        writer = csv.writer(out_csv)
        writer.writerow(["indice", "camada", "fase", "turno", "eval_cp", "mate_n"])
        if linhas_parcial and rows_parcial:
            for i, row in enumerate(rows_parcial):
                if i < len(linhas_parcial):
                    out_epd.write(linhas_parcial[i] + "\n")
                    writer.writerow([idx, row["camada"], row["fase"], row["turno"],
                                     row["eval_cp"], row["mate_n"]])
                    idx += 1
        for nome in camadas_ordem:
            for fen, ev, turno, fase, mate_n in fila[nome]:
                out_epd.write(f"{fen} ; eval {ev} ;\n")
                writer.writerow([idx, nome, fase, turno, ev,
                                 mate_n if mate_n is not None else ""])
                idx += 1
    return idx


def tabela_progresso(fila, rows_parcial, limites, total, camadas_ordem, titulo="",
                     mate_alvo_prioridade=5000):
    print(f"\n{'='*80}")
    if titulo:
        print(f"  {titulo}")
        print(f"{'='*80}")
    print(f"{'Camada':<14} {'Parcial':>8} {'Novo':>8} {'Total':>8} {'Alvo':>8} {'%':>7}")
    print(f"{'-'*80}")
    total_geral = 0
    for nome in camadas_ordem:
        n_parcial = sum(1 for r in rows_parcial if r["camada"] == nome) if rows_parcial else 0
        n_novo = len(fila[nome])
        n_total = n_parcial + n_novo
        alvo = limites[nome]
        pct = 100 * n_total / alvo if alvo else 0
        if nome == "mate":
            flag = "OK" if n_total >= mate_alvo_prioridade else "-"
        else:
            flag = "OK" if n_total >= alvo * 0.9 else ("~" if n_total >= alvo * 0.5 else "-")
        total_geral += n_total
        print(f"{nome:<14} {n_parcial:>8} {n_novo:>8} {n_total:>8} {alvo:>8} {pct:>6.1f}% {flag}")
    print(f"{'-'*80}")
    print(f"{'TOTAL':<14} {'':>8} {'':>8} {total_geral:>8} {total:>8} {100*total_geral/total:>6.1f}%")
    print(f"{'='*80}\n", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pgn", required=True)
    ap.add_argument("--saida", required=True)
    ap.add_argument("--csv", required=True)
    ap.add_argument("--stockfish", required=True)
    ap.add_argument("--total", type=int, default=500000)
    ap.add_argument("--sf-nodes", type=int, default=600)
    ap.add_argument("--sf-nodes-mate", type=int, default=3000)
    ap.add_argument("--min-ply", type=int, default=2)
    ap.add_argument("--resume", type=str, default=None)
    ap.add_argument("--max-games", type=int, default=0)
    ap.add_argument("--skip-games", type=int, default=0,
                    help="Pula os primeiros N jogos do PGN (para continuar de onde parou)")
    ap.add_argument("--seed", type=int, default=42)
    args = ap.parse_args()

    random.seed(args.seed)

    todas_camadas = [
        ("ab_brancas", 0.10), ("ab_pretas", 0.10),
        ("mj_eq_b", 0.125), ("mj_eq_p", 0.125),
        ("mj_ds_b", 0.125), ("mj_ds_p", 0.125),
        ("fin_eq_b", 0.05), ("fin_eq_p", 0.05),
        ("fin_ds_b", 0.05), ("fin_ds_p", 0.05),
        ("mate", 0.10),
    ]
    camadas_ordem = [c[0] for c in todas_camadas]
    limites = {nome: int(args.total * pct) for nome, pct in todas_camadas}
    limites_max = {nome: int(limites[nome] * 1.10) for nome in limites}

    MATE_PRIORIDADE_ALVO = int(args.total * MATE_PRIORIDADE_PCT)

    fila = defaultdict(list)
    rows_parcial = []
    linhas_parcial = []

    if args.resume:
        print(f"Carregando parcial: {args.resume}", flush=True)
        with open(args.resume, "r", encoding="utf-8") as f:
            reader = csv.DictReader(f)
            rows_parcial = list(reader)
        epd_parcial = args.resume.replace(".csv", ".epd")
        if os.path.exists(epd_parcial):
            with open(epd_parcial, "r", encoding="utf-8", errors="ignore") as f:
                for linha in f:
                    linha = linha.strip()
                    if linha and not linha.startswith("#"):
                        linhas_parcial.append(linha)
        print(f"  Parcial: {len(rows_parcial):,} linhas CSV, {len(linhas_parcial):,} linhas EPD", flush=True)

    count_parcial = defaultdict(int)
    for row in rows_parcial:
        count_parcial[row["camada"]] += 1

    print(f"\nLendo PGN: {args.pgn}", flush=True)
    print(f"Total alvo: {args.total:,} | Nodes normais: {args.sf_nodes} | Nodes mate: {args.sf_nodes_mate}", flush=True)
    print(f"Min-ply: {args.min_ply} | Mate prioritário: {MATE_PRIORIDADE_ALVO:,} mates (1%)", flush=True)
    if args.skip_games > 0:
        print(f"Pulando os primeiros {args.skip_games:,} jogos do PGN", flush=True)

    tabela_progresso(fila, rows_parcial, limites, args.total, camadas_ordem, "INÍCIO",
                     MATE_PRIORIDADE_ALVO)

    sf = Stockfish(args.stockfish)
    game_count = 0
    pos_count = 0
    mates_encontrados = 0
    t_inicio = time.time()
    ultimo_salvamento_pct = 0
    ultima_tabela_pct = 0
    interrompido = False

    try:
        with open(args.pgn, "r", encoding="utf-8", errors="ignore") as f:
            # Pular os primeiros N jogos
            if args.skip_games > 0:
                pulados = 0
                while pulados < args.skip_games:
                    game = chess.pgn.read_game(f)
                    if game is None:
                        print(f"AVISO: só existem {pulados} jogos para pular (pedido: {args.skip_games}).", flush=True)
                        break
                    pulados += 1
                print(f"  {pulados:,} jogos pulados.", flush=True)

            while True:
                game = chess.pgn.read_game(f)
                if game is None:
                    print("\nFim do PGN.", flush=True)
                    break
                game_count += 1

                board = chess.Board()
                for i, move in enumerate(game.mainline_moves()):
                    board.push(move)
                    if i < args.min_ply:
                        continue
                    if board.is_game_over():
                        continue

                    fen = board.fen()
                    fase = classify_phase(board)
                    turno = "w" if board.turn == chess.WHITE else "b"
                    sufixo = "b" if turno == "w" else "p"
                    n_pecas = len(board.piece_map())

                    mate_prioridade = mates_encontrados < MATE_PRIORIDADE_ALVO

                    if mate_prioridade and n_pecas <= MAX_PIECES_MATE:
                        ev, mate_n = sf.avaliar(fen, args.sf_nodes_mate)
                        pos_count += 1
                        if mate_n is not None:
                            fila["mate"].append((fen, ev, turno, fase, mate_n))
                            mates_encontrados += 1
                        total_atual = sum(count_parcial[n] + len(fila[n]) for n in camadas_ordem)
                        pct_total = 100 * total_atual / args.total
                        if pct_total >= ultima_tabela_pct + 10:
                            ultima_tabela_pct = int(pct_total // 10) * 10
                            tabela_progresso(fila, rows_parcial, limites, args.total,
                                             camadas_ordem, f"PROGRESSO {pct_total:.0f}%",
                                             MATE_PRIORIDADE_ALVO)
                        if pct_total >= ultimo_salvamento_pct + 5:
                            ultimo_salvamento_pct = int(pct_total // 5) * 5
                            n_salvo = salvar(args.saida, args.csv, fila, rows_parcial,
                                             linhas_parcial, camadas_ordem)
                            print(f"  [SALVO AUTOMÁTICO] {n_salvo:,} posições → {args.saida}", flush=True)
                        continue

                    # Pré-filtro: se só faltam finais, pula o que não é provável final
                    faltam_finais = any(
                        (count_parcial[c] + len(fila[c])) < 0.9 * limites[c]
                        for c in ["fin_eq_b", "fin_eq_p", "fin_ds_b", "fin_ds_p"]
                    )
                    faltam_outras = any(
                        (count_parcial[c] + len(fila[c])) < 0.9 * limites[c]
                        for c in camadas_ordem
                        if c not in ["fin_eq_b", "fin_eq_p", "fin_ds_b", "fin_ds_p", "mate"]
                    )
                    if faltam_finais and not faltam_outras:
                        if n_pecas > MAX_PIECES_FINAL and i < MIN_PLY_FINAL:
                            continue

                    todas_90 = all(
                        (count_parcial[n] + len(fila[n])) >= 0.9 * limites[n]
                        for n in camadas_ordem if n != "mate"
                    )
                    mate_ok = (count_parcial["mate"] + len(fila["mate"])) >= MATE_PRIORIDADE_ALVO
                    if todas_90 and mate_ok:
                        break

                    if fase == "abertura":
                        cam = "ab_brancas" if turno == "w" else "ab_pretas"
                        if (count_parcial[cam] + len(fila[cam])) >= limites_max[cam]:
                            continue

                    ev, mate_n = sf.avaliar(fen, args.sf_nodes)
                    pos_count += 1

                    if mate_n is not None:
                        if (count_parcial["mate"] + len(fila["mate"])) < limites_max["mate"]:
                            fila["mate"].append((fen, ev, turno, fase, mate_n))
                    elif ev is not None:
                        if fase == "abertura":
                            cam = "ab_brancas" if turno == "w" else "ab_pretas"
                            if (count_parcial[cam] + len(fila[cam])) < limites_max[cam]:
                                fila[cam].append((fen, ev, turno, fase, None))
                        elif fase == "meio_jogo":
                            if abs(ev) < 100:
                                faixa = "eq"
                            elif 100 <= abs(ev) < 500:
                                faixa = "ds"
                            else:
                                faixa = None
                            if faixa:
                                cam = f"mj_{faixa}_{sufixo}"
                                if (count_parcial[cam] + len(fila[cam])) < limites_max[cam]:
                                    fila[cam].append((fen, ev, turno, fase, None))
                        elif fase == "final":
                            if abs(ev) < 100:
                                faixa = "eq"
                            elif 100 <= abs(ev) < 500:
                                faixa = "ds"
                            else:
                                faixa = None
                            if faixa:
                                cam = f"fin_{faixa}_{sufixo}"
                                if (count_parcial[cam] + len(fila[cam])) < limites_max[cam]:
                                    fila[cam].append((fen, ev, turno, fase, None))

                    total_atual = sum(count_parcial[n] + len(fila[n]) for n in camadas_ordem)
                    pct_total = 100 * total_atual / args.total

                    if pct_total >= ultima_tabela_pct + 10:
                        ultima_tabela_pct = int(pct_total // 10) * 10
                        tabela_progresso(fila, rows_parcial, limites, args.total,
                                         camadas_ordem, f"PROGRESSO {pct_total:.0f}%",
                                         MATE_PRIORIDADE_ALVO)

                    if pct_total >= ultimo_salvamento_pct + 5:
                        ultimo_salvamento_pct = int(pct_total // 5) * 5
                        n_salvo = salvar(args.saida, args.csv, fila, rows_parcial,
                                         linhas_parcial, camadas_ordem)
                        print(f"  [SALVO AUTOMÁTICO] {n_salvo:,} posições → {args.saida}", flush=True)

                    if pos_count % 10000 == 0:
                        elapsed = time.time() - t_inicio
                        print(f"  {total_atual:,}/{args.total:,} ({pct_total:.1f}%) | "
                              f"{pos_count:,} avaliadas | {game_count} jogos | {elapsed/60:.1f} min", flush=True)

                todas_90 = all(
                    (count_parcial[n] + len(fila[n])) >= 0.9 * limites[n]
                    for n in camadas_ordem if n != "mate"
                )
                mate_ok = (count_parcial["mate"] + len(fila["mate"])) >= MATE_PRIORIDADE_ALVO
                if todas_90 and mate_ok:
                    print(f"\nEncerramento: todas (exceto mate) >= 90% e mate >= {MATE_PRIORIDADE_ALVO:,} após {game_count} jogos.", flush=True)
                    break

                if args.max_games > 0 and game_count >= args.max_games:
                    print(f"\nAtingiu --max-games {args.max_games}. Parando.", flush=True)
                    break

    except KeyboardInterrupt:
        print("\n[Ctrl+C] Salvando o que já foi coletado...", flush=True)
        interrompido = True
    finally:
        sf.fechar()
        n_salvo = salvar(args.saida, args.csv, fila, rows_parcial, linhas_parcial, camadas_ordem)
        print(f"\n[FINAL] {n_salvo:,} posições → {args.saida} + {args.csv}", flush=True)
        tabela_progresso(fila, rows_parcial, limites, args.total, camadas_ordem, "FINAL",
                         MATE_PRIORIDADE_ALVO)
        elapsed = time.time() - t_inicio
        print(f"Tempo total: {elapsed/60:.1f} min | Jogos: {game_count:,} | "
              f"Mates encontrados: {mates_encontrados:,}", flush=True)
        if interrompido:
            print("AVISO: interrompido — use --resume para continuar.", flush=True)


if __name__ == "__main__":
    main()