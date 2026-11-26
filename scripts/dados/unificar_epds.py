import argparse
import re
from collections import defaultdict

PECE_VALOR = {'p':1,'n':3,'b':3,'r':5,'q':9,'k':0,
              'P':1,'N':3,'B':3,'R':5,'Q':9,'K':0}

RE_FEN = re.compile(r'^\s*([rnbqkpRNBQKP1-8/]+)\s+([wb])\s+(-|[KQkq]+)\s+(-|[a-h][36])\s+(\d+)\s+(\d+)\s*(.*)$')


def parse_epd_line(line):
    m = RE_FEN.match(line)
    if not m:
        return None
    fen_board = m.group(1)
    side = m.group(2)  # 'w' ou 'b'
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
    fen_canon = f"{m.group(1)} {m.group(2)} {m.group(3)} {m.group(4)} {m.group(5)} {m.group(6)}"
    return fen_canon, ev, fen_board, side


def material_total(fen_board):
    return sum(PECE_VALOR.get(c, 0) for c in fen_board)


def num_pecas(fen_board):
    return sum(1 for c in fen_board if c in PECE_VALOR)


def eh_final_3_4_5(fen_board):
    return num_pecas(fen_board) <= 7 and material_total(fen_board) <= 14


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--inputs', nargs='+', required=True,
                    help='EPDs em ordem de prioridade (primeiro = maior prioridade)')
    ap.add_argument('--output', required=True)
    ap.add_argument('--clamp', type=float, default=1500.0)
    ap.add_argument('--remover-finais-345', action='store_true')
    ap.add_argument('--balancear-turno', action='store_true',
                    help='Balanceia brancas/pretas 50/50 no EPD final')
    ap.add_argument('--seed', type=int, default=42)
    args = ap.parse_args()

    import random
    random.seed(args.seed)

    # 1. Carrega e deduplica
    seen = {}
    total_lidos = total_duplicados = total_mates = total_finais_345 = 0

    for prio, path in enumerate(args.inputs):
        print(f"\n[{prio+1}/{len(args.inputs)}] Lendo {path}...")
        n_lidos = n_novos = n_dup = 0
        with open(path, 'r', encoding='utf-8', errors='replace') as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith('#'):
                    continue
                parsed = parse_epd_line(line)
                if parsed is None:
                    continue
                fen_canon, ev, fen_board, side = parsed
                total_lidos += 1
                n_lidos += 1

                if abs(ev) >= 10000:
                    total_mates += 1
                    continue
                if args.remover_finais_345 and eh_final_3_4_5(fen_board):
                    total_finais_345 += 1
                    continue

                ev = max(-args.clamp, min(args.clamp, ev))

                if fen_canon in seen:
                    total_duplicados += 1
                    n_dup += 1
                    if prio < seen[fen_canon][3]:
                        seen[fen_canon] = (ev, fen_board, side, prio)
                else:
                    seen[fen_canon] = (ev, fen_board, side, prio)
                    n_novos += 1
        print(f"  Lidos: {n_lidos:,} | Novos: {n_novos:,} | Duplicados: {n_dup:,}")

    print(f"\n=== RESUMO DA DEDUPLICAÇÃO ===")
    print(f"Total lido: {total_lidos:,}")
    print(f"Duplicados (mesma FEN): {total_duplicados:,}")
    print(f"Descartados por mate: {total_mates:,}")
    print(f"Descartados por final 3/4/5: {total_finais_345:,}")
    print(f"Únicos após dedup: {len(seen):,}")

    # 2. Separa por turno (brancas/pretas)
    brancas = []
    pretas = []
    for fen_canon, (ev, fen_board, side, prio) in seen.items():
        if side == 'w':
            brancas.append((fen_canon, ev, fen_board, side))
        else:
            pretas.append((fen_canon, ev, fen_board, side))

    print(f"\n=== TURNO ANTES DO BALANCEAMENTO ===")
    print(f"Brancas a jogar: {len(brancas):,}")
    print(f"Pretas a jogar:  {len(pretas):,}")

    # 3. Balanceia turno 50/50
    if args.balancear_turno:
        n_min = min(len(brancas), len(pretas))
        if len(brancas) > n_min:
            brancas = random.sample(brancas, n_min)
        if len(pretas) > n_min:
            pretas = random.sample(pretas, n_min)
        print(f"\n=== TURNO APÓS BALANCEAMENTO ===")
        print(f"Brancas: {len(brancas):,} | Pretas: {len(pretas):,} | Total: {len(brancas)+len(pretas):,}")
        unificado = brancas + pretas
    else:
        unificado = brancas + pretas

    random.shuffle(unificado)

    # 4. Escreve o EPD unificado
    print(f"\nEscrevendo {args.output}...")
    with open(args.output, 'w', encoding='utf-8') as f_out:
        for fen_canon, ev, fen_board, side in unificado:
            f_out.write(f"{fen_canon} ; eval {ev} ;\n")
    print(f"Salvo: {args.output}")

    # 5. Estatísticas finais
    evals = [ev for _, ev, _, _ in unificado]
    positivos = sum(1 for e in evals if e > 0)
    negativos = sum(1 for e in evals if e < 0)
    zeros = sum(1 for e in evals if e == 0)
    print(f"\n=== ESTATÍSTICAS FINAIS ===")
    print(f"N: {len(evals):,}")
    print(f"min/max: {min(evals)}/{max(evals)} cp")
    print(f"média: {sum(evals)/len(evals):.1f} cp")
    print(f"positivos/negativos/zeros: {positivos:,}/{negativos:,}/{zeros:,}")


if __name__ == '__main__':
    main()