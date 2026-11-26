#!/usr/bin/env python3
"""
Filtra um EPD gerado por gerar_dataset_equilibrado_stm2.py, mantendo:
  - TODAS as posições de abertura (fase 0, material > 40)
  - TODAS as posições de meio-jogo (fase 1, 14 < material <= 40) com |eval| >= 300

Formato de linha esperado (gerado pelo gerador):
  <FEN> ; eval <int> ;

Uso:
  python filtrar_epd_abertura_meiojogo.py \
      --input dataset_validar__stm.epd \
      --output dataset_abertura_meiojogo_forte.epd \
      --eval-min 300
"""

import argparse
import sys
from collections import Counter
from tqdm import tqdm

import chess


# --- Idêntico ao classify_phase do gerador (NÃO alterar sem alterar o treino) ---
def classify_phase(board: chess.Board) -> int:
    pieces = board.piece_map().values()
    queens = sum(1 for p in pieces if p.piece_type == chess.QUEEN)
    minors = sum(1 for p in pieces if p.piece_type in (chess.BISHOP, chess.KNIGHT))
    rooks  = sum(1 for p in pieces if p.piece_type == chess.ROOK)
    total_material = queens * 9 + rooks * 5 + minors * 3

    if total_material > 40: return 0   # abertura
    elif total_material > 14: return 1 # meio-jogo
    else: return 2                     # final


def parse_epd_line(line: str):
    """
    Parseia 'FEN ; eval N ;' de forma tolerante.
    Retorna (board, eval_int, linha_original) ou None se inválida.
    """
    line = line.strip()
    if not line:
        return None

    # Formato esperado: <FEN> ; eval <int> ;
    if " ; eval " not in line:
        return None

    try:
        fen_part, rest = line.split(" ; eval ", 1)
        eval_part = rest.split(" ;", 1)[0].strip()
        eval_val = int(eval_part)
    except (ValueError, IndexError):
        return None

    try:
        board = chess.Board(fen_part.strip())
    except ValueError:
        return None

    return board, eval_val, line


def main():
    ap = argparse.ArgumentParser(description="Filtra EPD por fase + |eval| mínimo.")
    ap.add_argument("--input", required=True, help="EPD de entrada")
    ap.add_argument("--output", required=True, help="EPD de saída")
    ap.add_argument("--eval-min", type=int, default=300,
                    help="|eval| mínimo para meio-jogo (default: 300). Abertura ignora esse filtro.")
    ap.add_argument("--include-finais", action="store_true",
                    help="Se passado, também inclui finais (fase 2) que passem no filtro de eval.")
    args = ap.parse_args()

    # Contadores
    total_lidas = 0
    invalidas = 0
    escritas = 0

    # Por fase: quantas lidas, quantas escritas
    lidas_por_fase = Counter()
    escritas_por_fase = Counter()

    # Distribuição de eval nas escritas (para conferência)
    # Faixas: [0-100), [100-300), [300-500), [500-800), [800-1200]
    faixas = [(0, 100), (100, 300), (300, 500), (500, 800), (800, 1201)]
    dist_escritas = {f: Counter() for f in range(3)}

    def faixa_de(ev):
        a = abs(ev)
        for lo, hi in faixas:
            if lo <= a < hi:
                return f"{lo}-{hi-1}" if hi <= 1200 else f"{lo}+"
        return "?"

    with open(args.input, "r", encoding="utf-8", errors="ignore") as fin, \
         open(args.output, "w", encoding="utf-8") as fout:

        # Conta linhas primeiro para a barra de progresso (opcional, mas útil em arquivos grandes)
        # Se o arquivo for enorme (>100M linhas), isso pode demorar; comente se necessário.
        try:
            with open(args.input, "rb") as fcount:
                n_lines = sum(1 for _ in fcount)
        except Exception:
            n_lines = None

        for line in tqdm(fin, total=n_lines, desc="Filtrando", unit="pos"):
            total_lidas += 1
            parsed = parse_epd_line(line)
            if parsed is None:
                invalidas += 1
                continue

            board, eval_val, original = parsed
            phase = classify_phase(board)
            lidas_por_fase[phase] += 1

            # Regra de inclusão
            incluir = False
            if phase == 0:
                # Abertura: TODAS
                incluir = True
            elif phase == 1:
                # Meio-jogo: só |eval| >= eval_min
                incluir = abs(eval_val) >= args.eval_min
            elif phase == 2 and args.include_finais:
                incluir = abs(eval_val) >= args.eval_min

            if incluir:
                fout.write(original + "\n")
                escritas += 1
                escritas_por_fase[phase] += 1
                dist_escritas[phase][faixa_de(eval_val)] += 1

    # --- Relatório final ---
    print("\n=== RESUMO ===")
    print(f"Linhas lidas:        {total_lidas}")
    print(f"Linhas inválidas:    {invalidas}")
    print(f"Posições escritas:   {escritas}")
    print()
    nomes = {0: "Abertura", 1: "Meio-jogo", 2: "Final"}
    for ph in (0, 1, 2):
        print(f"[{nomes[ph]}] lidas={lidas_por_fase[ph]:>9}  "
              f"escritas={escritas_por_fase[ph]:>9}")
    print()
    print("Distribuição de |eval| nas posições escritas:")
    for ph in (0, 1, 2):
        if not dist_escritas[ph]:
            continue
        print(f"  {nomes[ph]}:")
        for lo, hi in faixas:
            k = f"{lo}-{hi-1}" if hi <= 1200 else f"{lo}+"
            v = dist_escritas[ph].get(k, 0)
            if v:
                print(f"    |eval| {k:>8} : {v}")


if __name__ == "__main__":
    main()