"""
comparar_epds.py

Compara dois arquivos .epd (FEN ; eval X) e reporta:
  - Quantas posições têm o mesmo FEN exato
  - Quantas têm mesmo FEN e mesmo eval
  - Quantas têm mesmo FEN mas eval diferente
  - (Opcional) Quantas são a mesma posição "posicional"
    (mesmas peças + lado a jogar + direitos de roque + en passant,
     ignorando halfmove clock e fullmove number)

Uso:
  python comparar_epds.py --a dataset1.epd --b dataset2.epd
  python comparar_epds.py --a dataset1.epd --b dataset2.epd --posicional
  python comparar_epds.py --a dataset1.epd --b dataset2.epd --listar 20
"""

import argparse
import sys
from collections import defaultdict

import chess


def parse_epd(caminho):
    """
    Lê um .epd e retorna:
      - dict: fen_completo -> eval (int)
      - dict: fen_posicional -> lista de (fen_completo, eval)
      - int: total de linhas válidas
    """
    por_fen = {}
    por_posicional = defaultdict(list)
    total = 0
    invalidas = 0

    with open(caminho, "r", encoding="utf-8", errors="ignore") as f:
        for linha in f:
            linha = linha.strip()
            if not linha:
                continue
            try:
                partes = linha.split(";")
                if len(partes) < 2:
                    invalidas += 1
                    continue
                fen = partes[0].strip()
                eval_str = partes[1].strip()
                # Aceita "eval 123" ou apenas "123"
                tokens = eval_str.split()
                if len(tokens) >= 2 and tokens[0].lower() == "eval":
                    eval_val = int(tokens[1])
                else:
                    eval_val = int(tokens[0])

                board = chess.Board(fen)
                # Chave posicional: FEN sem halfmove clock e fullmove number
                # board.fen() já normaliza; cortamos os dois últimos campos.
                fen_pos = " ".join(board.fen().split()[:4])

                por_fen[fen] = eval_val
                por_posicional[fen_pos].append((fen, eval_val))
                total += 1
            except Exception:
                invalidas += 1
                continue

    return por_fen, por_posicional, total, invalidas


def main():
    parser = argparse.ArgumentParser(
        description="Compara dois datasets .epd e verifica sobreposição de posições."
    )
    parser.add_argument("--a", required=True, help="Primeiro .epd (referência)")
    parser.add_argument("--b", required=True, help="Segundo .epd (a comparar)")
    parser.add_argument(
        "--posicional", action="store_true",
        help="Compara também por posição posicional (ignora halfmove/fullmove)."
    )
    parser.add_argument(
        "--listar", type=int, default=0,
        help="Listar até N exemplos de FENs em comum (0 = não listar)."
    )
    args = parser.parse_args()

    print(f"Lendo A: {args.a}")
    a_por_fen, a_por_pos, a_total, a_inv = parse_epd(args.a)
    print(f"  -> {a_total:,} posições válidas, {a_inv:,} linhas inválidas")

    print(f"Lendo B: {args.b}")
    b_por_fen, b_por_pos, b_total, b_inv = parse_epd(args.b)
    print(f"  -> {b_total:,} posições válidas, {b_inv:,} linhas inválidas")

    if a_total == 0 or b_total == 0:
        print("Um dos arquivos está vazio ou inválido. Abortando.")
        sys.exit(1)

    print("\n" + "=" * 70)
    print("COMPARAÇÃO POR FEN EXATO")
    print("=" * 70)

    # Interseção por FEN exato
    fens_comuns = set(a_por_fen.keys()) & set(b_por_fen.keys())
    n_comuns = len(fens_comuns)

    # Mesmo FEN e mesmo eval
    mesmo_eval = 0
    eval_diferente = []
    for fen in fens_comuns:
        if a_por_fen[fen] == b_por_fen[fen]:
            mesmo_eval += 1
        else:
            eval_diferente.append(
                (fen, a_por_fen[fen], b_por_fen[fen])
            )

    print(f"Posições em A: {a_total:,}")
    print(f"Posições em B: {b_total:,}")
    print(f"FENs em comum (independente de eval): {n_comuns:,}")
    print(f"  - Mesmo FEN e MESMO eval:     {mesmo_eval:,}")
    print(f"  - Mesmo FEN e eval DIFERENTE: {len(eval_diferente):,}")
    print(f"  - Só em A: {len(a_por_fen) - n_comuns:,}")
    print(f"  - Só em B: {len(b_por_fen) - n_comuns:,}")

    if n_comuns > 0:
        pct_a = 100.0 * n_comuns / len(a_por_fen)
        pct_b = 100.0 * n_comuns / len(b_por_fen)
        print(f"\nSobreposição:")
        print(f"  - {pct_a:.2f}% de A está em B")
        print(f"  - {pct_b:.2f}% de B está em A")

    if eval_diferente:
        print(f"\nEstatísticas de diferença de eval (nos {len(eval_diferente):,} FENs comuns):")
        difs = [abs(ea - eb) for _, ea, eb in eval_diferente]
        difs_sorted = sorted(difs)
        n_d = len(difs)
        print(f"  - Diferença absoluta média:  {sum(difs) / n_d:.1f} cp")
        print(f"  - Diferença absoluta mediana: {difs_sorted[n_d // 2]} cp")
        print(f"  - Diferença absoluta máxima:  {difs_sorted[-1]} cp")
        print(f"  - Quantas com diff > 50 cp:   {sum(1 for d in difs if d > 50):,}")
        print(f"  - Quantas com diff > 200 cp:  {sum(1 for d in difs if d > 200):,}")

        if args.listar > 0:
            print(f"\nPrimeiros {args.listar} casos com eval diferente:")
            for i, (fen, ea, eb) in enumerate(eval_diferente[:args.listar], 1):
                print(f"  [{i}] A={ea:+6d}  B={eb:+6d}  diff={ea - eb:+6d}  {fen}")

    # --- Comparação posicional ---
    if args.posicional:
        print("\n" + "=" * 70)
        print("COMPARAÇÃO POSICIONAL (ignora halfmove/fullmove)")
        print("=" * 70)

        chaves_comuns = set(a_por_pos.keys()) & set(b_por_pos.keys())
        n_pos_comuns = len(chaves_comuns)

        # Contar quantos pares (fen_a, fen_b) existem para cada posição comum
        # Um mesmo "chave posicional" pode ter múltiplos FENs completos (por halfmove).
        # Aqui contamos por chave posicional (cada chave é uma posição real).
        mesmo_fen_exato_em_pos = 0
        mesmo_eval_em_pos = 0
        exemplos_pos = []

        for chave in chaves_comuns:
            lista_a = a_por_pos[chave]
            lista_b = b_por_pos[chave]
            evals_a = {ev for _, ev in lista_a}
            evals_b = {ev for _, ev in lista_b}

            # Consideramos "mesmo eval" se houver interseção de evals
            # (caso o mesmo FEN apareça com halfmove diferente mas mesmo eval)
            if evals_a & evals_b:
                mesmo_eval_em_pos += 1
            else:
                if len(exemplos_pos) < args.listar if args.listar > 0 else False:
                    exemplos_pos.append((chave, lista_a[0], lista_b[0]))

            # Verifica se algum FEN completo bate exatamente
            fens_a = {f for f, _ in lista_a}
            fens_b = {f for f, _ in lista_b}
            if fens_a & fens_b:
                mesmo_fen_exato_em_pos += 1

        print(f"Posições posicionais em comum: {n_pos_comuns:,}")
        print(f"  - Com pelo menos um FEN completo em comum: {mesmo_fen_exato_em_pos:,}")
        print(f"  - Com pelo menos um eval em comum:         {mesmo_eval_em_pos:,}")
        print(f"  - Só em A (posicional): {len(a_por_pos) - n_pos_comuns:,}")
        print(f"  - Só em B (posicional): {len(b_por_pos) - n_pos_comuns:,}")

        if n_pos_comuns > 0:
            pct_a = 100.0 * n_pos_comuns / len(a_por_pos)
            pct_b = 100.0 * n_pos_comuns / len(b_por_pos)
            print(f"\nSobreposição posicional:")
            print(f"  - {pct_a:.2f}% de A está em B")
            print(f"  - {pct_b:.2f}% de B está em A")

        if exemplos_pos:
            print(f"\nExemplos de posições comuns com eval diferente:")
            for i, (chave, (fa, ea), (fb, eb)) in enumerate(exemplos_pos, 1):
                print(f"  [{i}] A={ea:+6d}  B={eb:+6d}")
                print(f"      A: {fa}")
                print(f"      B: {fb}")

    print("\nConcluído.")


if __name__ == "__main__":
    main()