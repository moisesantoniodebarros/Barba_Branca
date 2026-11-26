import argparse
import re
from collections import Counter, defaultdict

PECE_VALOR = {'p':1,'n':3,'b':3,'r':5,'q':9,'k':0,
              'P':1,'N':3,'B':3,'R':5,'Q':9,'K':0}

RE_FEN = re.compile(r'^\s*([rnbqkpRNBQKP1-8/]+)\s+([wb])\s+(-|[KQkq]+)\s+(-|[a-h][36])\s+(\d+)\s+(\d+)\s*(.*)$')


def parse_epd_line(line):
    m = RE_FEN.match(line)
    if not m:
        return None
    fen_board = m.group(1)
    side = m.group(2)
    ops = m.group(7) if m.lastindex and m.lastindex >= 7 else ''
    ev = None
    for token in ops.replace(';', ' ').split():
        t = token.lstrip('-')
        if t.isdigit():
            v = int(token)
            if abs(v) < 10000:
                ev = v
                break
    if ev is None:
        return None
    return fen_board, side, ev


def num_pecas(fen_board):
    return sum(1 for c in fen_board if c in PECE_VALOR)


def material_total(fen_board):
    return sum(PECE_VALOR.get(c, 0) for c in fen_board)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--input', required=True)
    ap.add_argument('--exemplos', type=int, default=3,
                    help='Quantos exemplos mostrar por faixa de peças')
    args = ap.parse_args()

    n_total = 0
    n_validos = 0
    n_mates = 0
    n_descartados = 0

    evals = []
    por_pecas = Counter()          # quantas posições por nº de peças
    eval_min_por_pecas = defaultdict(lambda: 10**9)
    eval_max_por_pecas = defaultdict(lambda: -10**9)
    exemplos = defaultdict(list)   # exemplos de FEN+eval por nº de peças

    with open(args.input, 'r', encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            n_total += 1
            parsed = parse_epd_line(line)
            if parsed is None:
                n_descartados += 1
                continue
            fen_board, side, ev = parsed
            if abs(ev) >= 10000:
                n_mates += 1
                # Conta mate, mas não inclui no range de eval
                np = num_pecas(fen_board)
                por_pecas[np] += 1
                continue
            n_validos += 1
            evals.append(ev)
            np = num_pecas(fen_board)
            por_pecas[np] += 1
            if ev < eval_min_por_pecas[np]:
                eval_min_por_pecas[np] = ev
            if ev > eval_max_por_pecas[np]:
                eval_max_por_pecas[np] = ev
            if len(exemplos[np]) < args.exemplos:
                exemplos[np].append((fen_board, side, ev))

    print(f"=== RESUMO DO EPD ===")
    print(f"Linhas lidas:          {n_total:,}")
    print(f"Válidas (eval normal): {n_validos:,}")
    print(f"Mates (|eval|>=10000): {n_mates:,}")
    print(f"Descartadas (formato): {n_descartados:,}")

    if evals:
        evals_sorted = sorted(evals)
        n = len(evals_sorted)
        print(f"\n=== RANGE DE EVAL (só posições normais, sem mates) ===")
        print(f"min: {evals_sorted[0]:+d} cp")
        print(f"max: {evals_sorted[-1]:+d} cp")
        print(f"média: {sum(evals)/n:+.1f} cp")
        print(f"mediana: {evals_sorted[n//2]:+d} cp")
        print(f"P1: {evals_sorted[int(n*0.01)]:+d} cp")
        print(f"P99: {evals_sorted[int(n*0.99)]:+d} cp")

        # Distribuição por faixa de eval
        faixas = [
            ("|eval| < 100", lambda e: abs(e) < 100),
            ("100 <= |eval| < 300", lambda e: 100 <= abs(e) < 300),
            ("300 <= |eval| < 600", lambda e: 300 <= abs(e) < 600),
            ("600 <= |eval| < 1000", lambda e: 600 <= abs(e) < 1000),
            ("|eval| >= 1000", lambda e: abs(e) >= 1000),
        ]
        print(f"\n=== DISTRIBUIÇÃO POR FAIXA DE EVAL ===")
        for nome, cond in faixas:
            cnt = sum(1 for e in evals if cond(e))
            print(f"  {nome:25s}: {cnt:>10,}  ({100*cnt/n:5.1f}%)")

    print(f"\n=== DISTRIBUIÇÃO POR Nº DE PEÇAS ===")
    print(f"{'Peças':>6} | {'Posições':>12} | {'%':>6} | {'eval min':>9} | {'eval max':>9} | Exemplo (eval, FEN)")
    print("-" * 120)
    for np in sorted(por_pecas.keys()):
        cnt = por_pecas[np]
        pct = 100 * cnt / n_total
        emin = eval_min_por_pecas.get(np, None)
        emax = eval_max_por_pecas.get(np, None)
        emin_str = f"{emin:+d}" if emin is not None and emin != 10**9 else "N/A"
        emax_str = f"{emax:+d}" if emax is not None and emax != -10**9 else "N/A"
        ex = ""
        if exemplos.get(np):
            fen, side, ev = exemplos[np][0]
            ex = f"{ev:+d} | {fen[:50]}"
        print(f"{np:>6} | {cnt:>12,} | {pct:>5.1f}% | {emin_str:>9} | {emax_str:>9} | {ex}")

    # Resumo dos finais 3/4/5
    n_345 = sum(por_pecas[np] for np in range(3, 8) if np in por_pecas)
    if n_345:
        print(f"\n=== FINAIS 3/4/5 (até 7 peças) ===")
        print(f"Posições com <= 7 peças: {n_345:,} ({100*n_345/n_total:.1f}% do total)")
        for np in sorted(por_pecas.keys()):
            if 3 <= np <= 7:
                print(f"  {np} peças: {por_pecas[np]:,}")
    else:
        print(f"\n=== FINAIS 3/4/5 ===")
        print("Nenhuma posição com <= 7 peças encontrada.")


if __name__ == '__main__':
    main()