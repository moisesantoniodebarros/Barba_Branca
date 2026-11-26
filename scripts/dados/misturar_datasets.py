import argparse
import random
import os
from tqdm import tqdm

def main():
    parser = argparse.ArgumentParser(description="Junta e embaralha arquivos EPD/FEN.")
    parser.add_argument("inputs", nargs='+', help="Lista de arquivos de entrada (ex: parte1.epd parte2.epd)")
    parser.add_argument("--output", required=True, help="Nome do arquivo de saída")
    args = parser.parse_args()

    todas_as_linhas = []
    
    print(f"Lendo arquivos: {args.inputs}")

    # 1. Ler todos os arquivos para a memória
    for arquivo in args.inputs:
        if not os.path.exists(arquivo):
            print(f"AVISO: Arquivo '{arquivo}' não encontrado. Pulando.")
            continue
            
        print(f"Lendo {arquivo}...")
        with open(arquivo, 'r', encoding='utf-8') as f:
            #readlines carrega tudo pra RAM
            linhas = f.readlines()
            print(f" -> {len(linhas)} linhas carregadas.")
            todas_as_linhas.extend(linhas)

    total = len(todas_as_linhas)
    print(f"\nTotal de posições carregadas: {total}")
    print("Embaralhando (Shuffling)... isso pode levar alguns segundos...")
    
    # 2. Embaralhar
    random.shuffle(todas_as_linhas)

    # 3. Salvar no arquivo final
    print(f"Salvando em {args.output}...")
    with open(args.output, 'w', encoding='utf-8') as f:
        for linha in tqdm(todas_as_linhas, desc="Escrevendo", ncols=80):
            f.write(linha)

    print("\nConcluído! Use este arquivo para o treino.")

if __name__ == "__main__":
    main()