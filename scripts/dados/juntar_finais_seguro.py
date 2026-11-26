import argparse
import os
import random
from tqdm import tqdm

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--principal", required=True, help="dataset_unificado.epd")
    ap.add_argument("--finais", required=True, help="dataset_Finais_6.5M.epd")
    ap.add_argument("--output", required=True, help="dataset_para_converter.epd")
    ap.add_argument("--amostra-finais", type=int, default=1200000,
                    help="Quantas posições pegar do arquivo de finais (default: 1.2M)")
    ap.add_argument("--seed", type=int, default=42)
    args = ap.parse_args()

    random.seed(args.seed)

    # 1. Audita o arquivo de finais antes de juntar
    print(f"Auditando {args.finais}...")
    n_fin = 0
    min_ev, max_ev = 10**9, -10**9
    exemplos_suspeitos = 0
    with open(args.finais, "r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            line = line.strip()
            if not line or ";" not in line:
                continue
            try:
                ev = int(line.split(";")[1].split()[1])
            except Exception:
                continue
            n_fin += 1
            if ev < min_ev: min_ev = ev
            if ev > max_ev: max_ev = ev
            if abs(ev) < 100:  # se for arquivo só de mates, |ev| < 100 pode ser mate >= 23 que quase zerou/inverteu!
                exemplos_suspeitos += 1

    print(f"  Total válido em finais: {n_fin:,} | min={min_ev} cp | max={max_ev} cp | |eval|<100: {exemplos_suspeitos:,}")
    if exemplos_suspeitos > n_fin * 0.05:
        print("  ⚠️ AVISO: Muitas posições com |eval| < 100 em um arquivo só de mates! "
              "Verifique se mates profundos (>=24) passaram por 0 e inverteram sinal.")

    prob = min(1.0, args.amostra_finais / max(1, n_fin))
    print(f"  Taxa de amostragem dos finais: {prob*100:.2f}% (alvo ~{args.amostra_finais:,})")

    # 2. Copia principal + amostra dos finais (o converter_v4 fará o shuffle global depois)
    n_prin = 0
    n_finais_pegos = 0
    with open(args.output, "w", encoding="utf-8") as out:
        print(f"Copiando {args.principal}...")
        with open(args.principal, "r", encoding="utf-8", errors="ignore") as fp:
            for line in tqdm(fp, desc="Principal"):
                if line.strip():
                    out.write(line if line.endswith("\n") else line + "\n")
                    n_prin += 1

        print(f"Amostrando {args.finais}...")
        with open(args.finais, "r", encoding="utf-8", errors="ignore") as ff:
            for line in tqdm(ff, desc="Finais"):
                if not line.strip():
                    continue
                if random.random() < prob:
                    out.write(line if line.endswith("\n") else line + "\n")
                    n_finais_pegos += 1
                    if n_finais_pegos >= args.amostra_finais:
                        break

    print(f"\nConcluído: {args.output}")
    print(f"  Principal: {n_prin:,} | Finais adicionados: {n_finais_pegos:,} | Total: {n_prin + n_finais_pegos:,}")

if __name__ == "__main__":
    main()