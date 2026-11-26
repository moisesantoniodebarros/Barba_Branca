"""
contar_turn.py

Conta quantas posições têm turn=w e turn=b em um arquivo .epd.
Se não estiver ~50/50, o gerador de dataset não está balanceando STM corretamente.

Uso:
  python contar_turn.py --epd dataset_principal.epd
  python contar_turn.py --epd dataset_analise_erro.epd
"""

import argparse
import chess
from collections import Counter


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--epd", required=True)
    args = parser.parse_args()

    contador = Counter()
    total = 0
    invalidas = 0

    with open(args.epd, encoding="utf-8", errors="ignore") as f:
        for linha in f:
            linha = linha.strip()
            if not linha:
                continue
            try:
                fen = linha.split(";")[0].strip()
                board = chess.Board(fen)
                contador[board.turn] += 1
                total += 1
            except Exception:
                invalidas += 1

    if total == 0:
        print("Nenhuma posição válida.")
        return

    brancas = contador[chess.WHITE]
    pretas = contador[chess.BLACK]
    print(f"Total de posições: {total:,}")
    print(f"  turn=white: {brancas:,} ({100 * brancas / total:.2f}%)")
    print(f"  turn=black: {pretas:,} ({100 * pretas / total:.2f}%)")
    print(f"Linhas inválidas: {invalidas:,}")

    # Alerta
    desvio = abs(brancas - pretas) / total
    if desvio > 0.05:
        print(f"\n⚠️  DESVIO GRANDE: {desvio * 100:.1f}% de diferença. "
              f"O balanceamento 50/50 não está funcionando como esperado.")
    else:
        print(f"\n✅ Balanceamento OK (desvio {desvio * 100:.1f}%).")


if __name__ == "__main__":
    main()