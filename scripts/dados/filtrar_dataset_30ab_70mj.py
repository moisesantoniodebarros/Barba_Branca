#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
filtrar_dataset_30ab_70mj.py

Filtra um EPD (já com eval de referência, ex.: Stockfish depth 4000) para
produzir um dataset 30% abertura / 70% meio-jogo, descartando finais.

- Streaming: uma passada, sem carregar tudo em memória.
- Estratificação por material (mesma regra do pipeline Barba Branca):
    > 40  -> abertura
    > 14  -> meio-jogo
    <= 14 -> final (descartado)
- Opcional: --eval-min para priorizar meio-jogo tático (|eval| >= N cp).
- Respeita o formato EPD existente (linhas com FEN + ops + ';').
  O eval de referência é lido do op 'eval' ou 'score' se presente,
  senão tenta 'ce' / 'cp' / 'ref'. Se ausente, --eval-min é ignorado
  para aquela linha (mas ela ainda pode entrar por fase).

Uso típico:
    python filtrar_dataset_30ab_70mj.py \
        --input dataset_validar__stm.epd \
        --output dataset_30ab_70mj.epd \
        --eval-min 300 \
        --seed 42

    # Só balancear fases, sem filtro tático:
    python filtrar_dataset_30ab_70mj.py -i in.epd -o out.epd

    # Querer 25/75:
    python filtrar_dataset_30ab_70mj.py -i in.epd -o out.epd \
        --frac-abertura 0.25 --frac-meiojogo 0.75
"""

import argparse
import random
import re
import sys
from collections import Counter
from pathlib import Path

# ---------------------------------------------------------------------------
# Config fixa do pipeline (deve bater com treino/análise)
# ---------------------------------------------------------------------------
# classify_phase por material:
#   > 40  abertura
#   > 14  meio-jogo
#   <=14  final
MAT_ABERTURA_MIN = 40   # material total > 40 -> abertura
MAT_MEIOJOGO_MIN = 14   # material total > 14 -> meio-jogo

# Pesos das peças (para somar material do tabuleiro)
PECE_VALOR = {
    'p': 1, 'n': 3, 'b': 3, 'r': 5, 'q': 9, 'k': 0,
    'P': 1, 'N': 3, 'B': 3, 'R': 5, 'Q': 9, 'K': 0,
}

# Regex para separar FEN do resto (ops) no EPD
RE_FEN = re.compile(r'^\s*([rnbqkpRNBQKP1-8/]+)\s+([wb])\s+(-|[KQkq]+)\s+(-|[a-h][36])\s+(\d+)\s+(\d+)\s*(.*)$')

# Ops candidatos a conter o eval de referência
OPS_EVAL = ('eval', 'score', 'ce', 'cp', 'ref', 'depth4000', 'sf')

RE_OP_EVAL = re.compile(r'\b(' + '|'.join(OPS_EVAL) + r')\s+(-?\d+(?:\.\d+)?)\s*;?', re.IGNORECASE)


def material_total(fen_board: str) -> int:
    """Soma material do tabuleiro (peões=1, N/B=3, R=5, Q=9, K=0)."""
    total = 0
    for ch in fen_board:
        if ch in PECE_VALOR:
            total += PECE_VALOR[ch]
    return total


def classify_phase(mat: int) -> str:
    if mat > MAT_ABERTURA_MIN:
        return 'abertura'
    if mat > MAT_MEIOJOGO_MIN:
        return 'meiojogo'
    return 'final'


def parse_eval(ops_str: str):
    """Extrai o eval de referência em cp do trecho de ops do EPD.
    Retorna int (cp) ou None se não encontrado.
    Heurística: primeiro op conhecido em OPS_EVAL; se vier em 'peões'
    (|v| < 100 e com casa decimal), multiplica por 100.
    """
    if not ops_str:
        return None
    m = RE_OP_EVAL.search(ops_str)
    if not m:
        return None
    try:
        v = float(m.group(2))
    except ValueError:
        return None
    # Se vier como fração de peão (ex.: 0.34, -1.2), converte para cp.
    # Heurística: |v| < 50 e tem ponto decimal -> peões.
    if abs(v) < 50 and '.' in m.group(2):
        v *= 100.0
    return int(round(v))


def iter_epd(path: Path):
    """Itera linhas EPD não vazias, yield (linha_original, fen_board, side, ops)."""
    with path.open('r', encoding='utf-8', errors='replace') as f:
        for raw in f:
            line = raw.rstrip('\n')
            if not line.strip() or line.lstrip().startswith('#'):
                continue
            m = RE_FEN.match(line)
            if not m:
                continue
            fen_board = m.group(1)
            side = m.group(2)
            ops = m.group(7) if m.lastindex and m.lastindex >= 7 else ''
            yield line, fen_board, side, ops


def main():
    ap = argparse.ArgumentParser(description='Filtra EPD para 30% abertura / 70% meio-jogo.')
    ap.add_argument('-i', '--input', required=True, type=Path, help='EPD de entrada')
    ap.add_argument('-o', '--output', required=True, type=Path, help='EPD de saída')
    ap.add_argument('--frac-abertura', type=float, default=0.30,
                    help='Fração alvo de abertura (default 0.30)')
    ap.add_argument('--frac-meiojogo', type=float, default=0.70,
                    help='Fração alvo de meio-jogo (default 0.70)')
    ap.add_argument('--eval-min', type=int, default=None,
                    help='Se setado, no meio-jogo só aceita |eval| >= N cp (tático). '
                         'Abertura é sempre aceita. Default: None (sem filtro).')
    ap.add_argument('--max-pos', type=int, default=None,
                    help='Limite total de posições no output (default: todas as que couberem).')
    ap.add_argument('--seed', type=int, default=42, help='Seed do RNG (default 42)')
    ap.add_argument('--dry-run', action='store_true',
                    help='Só conta e reporta, não escreve saída.')
    ap.add_argument('--quiet', action='store_true', help='Menos logs.')
    args = ap.parse_args()

    random.seed(args.seed)

    if abs(args.frac_abertura + args.frac_meiojogo - 1.0) > 1e-6:
        print('[erro] frac-abertura + frac-meiojogo deve somar 1.0', file=sys.stderr)
        sys.exit(2)

    if not args.input.exists():
        print(f'[erro] input não encontrado: {args.input}', file=sys.stderr)
        sys.exit(2)

    # ------------------------------------------------------------------
    # Passada 1: classificar e contar
    # ------------------------------------------------------------------
    total_linhas = 0
    cont_ab = 0
    cont_mj = 0
    cont_mj_tatico = 0      # meio-jogo com |eval| >= eval-min
    cont_final = 0
    cont_ab_com_eval = 0
    cont_mj_com_eval = 0

    linhas_ab = []          # (linha, fen_board, side, ops)
    linhas_mj = []          # idem, mas só meio-jogo (todos, filtramos depois)
    # Para economia de memória em EPDs gigantes, guardamos linhas brutas.
    # Se o EPD for enorme (>500MB), ver nota no rodapé.

    if not args.quiet:
        print(f'[info] lendo {args.input} ...', file=sys.stderr)

    for line, fen_board, side, ops in iter_epd(args.input):
        total_linhas += 1
        mat = material_total(fen_board)
        fase = classify_phase(mat)
        ev = parse_eval(ops)
        if fase == 'abertura':
            cont_ab += 1
            if ev is not None:
                cont_ab_com_eval += 1
            linhas_ab.append((line, fen_board, side, ops))
        elif fase == 'meiojogo':
            cont_mj += 1
            if ev is not None:
                cont_mj_com_eval += 1
            if args.eval_min is not None:
                if ev is not None and abs(ev) >= args.eval_min:
                    cont_mj_tatico += 1
                    linhas_mj.append((line, fen_board, side, ops))
            else:
                linhas_mj.append((line, fen_board, side, ops))
        else:
            cont_final += 1

    if not args.quiet:
        print(f'[info] total linhas EPD lidas: {total_linhas}', file=sys.stderr)
        print(f'[info] abertura={cont_ab} (com eval={cont_ab_com_eval})', file=sys.stderr)
        print(f'[info] meio-jogo={cont_mj} (com eval={cont_mj_com_eval})', file=sys.stderr)
        if args.eval_min is not None:
            print(f'[info] meio-jogo tático (|eval|>={args.eval_min}): {cont_mj_tatico}', file=sys.stderr)
        print(f'[info] final descartado={cont_final}', file=sys.stderr)

    pool_ab = linhas_ab
    pool_mj = linhas_mj

    if not pool_ab or not pool_mj:
        print('[erro] pool de abertura ou meio-jogo vazio; ajuste --eval-min ou o EPD.', file=sys.stderr)
        sys.exit(3)

    # ------------------------------------------------------------------
    # Calcular quantas pegar de cada pool para respeitar 30/70
    # ------------------------------------------------------------------
    # Capacidade máxima respeitando as frações:
    #   n_ab / (n_ab + n_mj) = f_ab
    #   n_mj / (n_ab + n_mj) = f_mj
    # Restrição: n_ab <= len(pool_ab), n_mj <= len(pool_mj)
    # Solução: n_mj = min(len(pool_mj), int(len(pool_ab) * f_mj / f_ab))
    #           n_ab = int(n_mj * f_ab / f_mj)
    # Se faltar abertura, reduz n_mj proporcionalmente.
    f_ab = args.frac_abertura
    f_mj = args.frac_meiojogo

    n_mj = min(len(pool_mj), int(len(pool_ab) * f_mj / f_ab)) if f_ab > 0 else len(pool_mj)
    n_ab = int(n_mj * f_ab / f_mj) if f_mj > 0 else len(pool_ab)
    # re-ajusta limites
    n_ab = min(n_ab, len(pool_ab))
    n_mj = min(n_mj, len(pool_mj))
    # Se max-pos setado, limitar total
    if args.max_pos is not None and (n_ab + n_mj) > args.max_pos:
        escala = args.max_pos / float(n_ab + n_mj)
        n_ab = max(1, int(n_ab * escala))
        n_mj = max(1, int(n_mj * escala))

    if not args.quiet:
        print(f'[info] alvo: abertura={n_ab} / meio-jogo={n_mj} '
              f'(total={n_ab + n_mj}, fração real ab={n_ab/(n_ab+n_mj):.3f})',
              file=sys.stderr)

    # ------------------------------------------------------------------
    # Amostragem e escrita
    # ------------------------------------------------------------------
    amostra_ab = random.sample(pool_ab, n_ab) if n_ab < len(pool_ab) else list(pool_ab)
    amostra_mj = random.sample(pool_mj, n_mj) if n_mj < len(pool_mj) else list(pool_mj)

    saida = amostra_ab + amostra_mj
    random.shuffle(saida)

    if args.dry_run:
        if not args.quiet:
            print(f'[dry-run] escreveria {len(saida)} linhas em {args.output}', file=sys.stderr)
        return

    args.output.parent.mkdir(parents=True, exist_ok=True)
    cont_escrito_ab = 0
    cont_escrito_mj = 0
    cont_escrito_final = 0  # deve ser 0
    with args.output.open('w', encoding='utf-8', newline='\n') as f:
        for line, fen_board, side, ops in saida:
            f.write(line + '\n')
            fase = classify_phase(material_total(fen_board))
            if fase == 'abertura':
                cont_escrito_ab += 1
            elif fase == 'meiojogo':
                cont_escrito_mj += 1
            else:
                cont_escrito_final += 1

    if not args.quiet:
        tot = cont_escrito_ab + cont_escrito_mj + cont_escrito_final
        print(f'[ok] escrito {args.output}', file=sys.stderr)
        print(f'[ok] abertura={cont_escrito_ab} ({cont_escrito_ab/tot:.3f})', file=sys.stderr)
        print(f'[ok] meio-jogo={cont_escrito_mj} ({cont_escrito_mj/tot:.3f})', file=sys.stderr)
        if cont_escrito_final:
            print(f'[aviso] {cont_escrito_final} finais escaparam (não deveria ocorrer)', file=sys.stderr)


if __name__ == '__main__':
    main()