import argparse
import re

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
    fen_canon = f"{m.group(1)} {m.group(2)} {m.group(3)} {m.group(4)} {m.group(5)} {m.group(6)}"
    return fen_canon, ev, fen_board, side

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--inputs', nargs='+', required=True)
    ap.add_argument('--output', required=True)
    ap.add_argument('--eval-min', type=int, default=100,
                    help='|eval| mínimo para incluir (default 100 cp)')
    ap.add_argument('--clamp', type=int, default=1500)
    args = ap.parse_args()

    seen = set()
    n_total = 0
    n_pretas = 0
    n_escrito = 0

    with open(args.output, 'w', encoding='utf-8') as f_out:
        for path in args.inputs:
            print(f"Lendo {path}...")
            with open(path, 'r', encoding='utf-8', errors='replace') as f:
                for line in f:
                    line = line.strip()
                    if not line or line.startswith('#'):
                        continue
                    parsed = parse_epd_line(line)
                    if parsed is None:
                        continue
                    fen_canon, ev, fen_board, side = parsed
                    n_total += 1
                    if side != 'b':
                        continue
                    n_pretas += 1
                    if abs(ev) < args.eval_min:
                        continue
                    if abs(ev) >= 10000:
                        continue
                    if fen_canon in seen:
                        continue
                    seen.add(fen_canon)
                    ev = max(-args.clamp, min(args.clamp, ev))
                    f_out.write(f"{fen_canon} ; eval {ev} ;\n")
                    n_escrito += 1

    print(f"Total lido: {n_total:,} | Pretas: {n_pretas:,} | Escrito: {n_escrito:,}")

if __name__ == '__main__':
    main()