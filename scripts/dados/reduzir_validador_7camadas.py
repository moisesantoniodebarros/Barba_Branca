"""
reduzir_validador_7camadas.py

Lê um EPD + CSV (gerados por gerar_validador_7camadas.py) e reduz
para exatamente --total posições, mantendo a proporção das camadas.

Uso:
  python reduzir_validador_7camadas.py \
    --epd validador_7camadas.epd \
    --csv validador_7camadas.csv \
    --saida validador_500k.epd \
    --csv-saida validador_500k.csv \
    --total 500000
"""

import argparse
import csv
import random
from collections import defaultdict

# Proporções originais (as mesmas do gerador)
CAMADAS = [
    ("ab_brancas", 0.10), ("ab_pretas", 0.10),
    ("mj_eq_b", 0.125), ("mj_eq_p", 0.125),
    ("mj_ds_b", 0.125), ("mj_ds_p", 0.125),
    ("fin_eq_b", 0.05), ("fin_eq_p", 0.05),
    ("fin_ds_b", 0.05), ("fin_ds_p", 0.05),
    ("mate", 0.10),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--epd", required=True)
    ap.add_argument("--csv", required=True)
    ap.add_argument("--saida", required=True)
    ap.add_argument("--csv-saida", required=True)
    ap.add_argument("--total", type=int, default=500000)
    ap.add_argument("--seed", type=int, default=42)
    args = ap.parse_args()

    random.seed(args.seed)

    # 1. Lê o CSV e agrupa por camada
    print(f"Lendo {args.csv}...", flush=True)
    por_camada = defaultdict(list)  # camada -> lista de (indice, linha_csv)
    with open(args.csv, "r", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for row in reader:
            por_camada[row["camada"]].append(row)

    print("Disponível por camada:", flush=True)
    for nome, pct in CAMADAS:
        n = len(por_camada[nome])
        alvo = int(args.total * pct)
        print(f"  {nome:<12}: {n:>8,} disponíveis | alvo {alvo:>8,}", flush=True)

    # 2. Seleciona aleatoriamente --total * pct de cada camada
    selecionados = []
    for nome, pct in CAMADAS:
        alvo = int(args.total * pct)
        disponiveis = por_camada[nome]
        if len(disponiveis) < alvo:
            print(f"  AVISO: {nome} tem só {len(disponiveis):,} < {alvo:,}. "
                  f"Usando todos.", flush=True)
            selecionados.extend(disponiveis)
        else:
            selecionados.extend(random.sample(disponiveis, alvo))

    print(f"\nTotal selecionado: {len(selecionados):,}", flush=True)

    # 3. Escreve o novo EPD + CSV (na ordem das camadas, para consistência)
    print(f"Escrevendo {args.saida} + {args.csv_saida}...", flush=True)
    with open(args.epd, "r", encoding="utf-8", errors="ignore") as f_epd, \
         open(args.saida, "w", encoding="utf-8") as out_epd, \
         open(args.csv_saida, "w", newline="", encoding="utf-8") as out_csv:
        # Lê todas as linhas do EPD para um dict indice -> linha
        linhas_epd = {}
        for linha in f_epd:
            linha = linha.strip()
            if not linha or linha.startswith("#"):
                continue
            # O EPD está na mesma ordem do CSV (índice = linha válida)
            idx = len(linhas_epd)
            linhas_epd[idx] = linha

        writer = csv.writer(out_csv)
        writer.writerow(["indice", "camada", "fase", "turno", "eval_cp", "mate_n"])
        novo_idx = 0
        for row in selecionados:
            idx_orig = int(row["indice"])
            if idx_orig not in linhas_epd:
                continue
            out_epd.write(linhas_epd[idx_orig] + "\n")
            writer.writerow([novo_idx, row["camada"], row["fase"],
                             row["turno"], row["eval_cp"], row["mate_n"]])
            novo_idx += 1

    print(f"Concluído: {novo_idx:,} posições → {args.saida} + {args.csv_saida}", flush=True)


if __name__ == "__main__":
    main()