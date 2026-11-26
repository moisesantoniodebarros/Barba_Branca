#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
unir_pgns_filtrado.py
Lê múltiplos arquivos PGN de uma pasta, filtra por faixa de ELO
e salva em um único arquivo grande.
"""

import chess.pgn
import argparse
import os
import glob
from tqdm import tqdm

def get_elo(game, tag):
    """Tenta extrair o ELO do header de forma segura."""
    val = game.headers.get(tag, "?")
    try:
        return int(val)
    except:
        return 0

def main():
    parser = argparse.ArgumentParser(description="Une e filtra PGNs por ELO.")
    parser.add_argument("--pasta", required=True, help="Pasta contendo os arquivos .pgn")
    parser.add_argument("--saida", required=True, help="Nome do arquivo final (ex: amadores.pgn)")
    parser.add_argument("--min", type=int, default=1000, help="ELO Mínimo")
    parser.add_argument("--max", type=int, default=1600, help="ELO Máximo")
    
    args = parser.parse_args()

    # Busca todos os .pgn na pasta (e subpastas se quiser usar recursive=True)
    arquivos = glob.glob(os.path.join(args.pasta, "*.pgn"))
    
    if not arquivos:
        print(f"Nenhum arquivo .pgn encontrado na pasta: {args.pasta}")
        return

    print(f"Encontrados {len(arquivos)} arquivos. Filtrando jogos com ELO entre {args.min} e {args.max}...")

    total_jogos = 0
    jogos_salvos = 0

    with open(args.saida, "w", encoding="utf-8") as f_out:
        exporter = chess.pgn.FileExporter(f_out)
        
        for arquivo_pgn in arquivos:
            print(f"Processando: {os.path.basename(arquivo_pgn)}...")
            
            with open(arquivo_pgn, "r", encoding="utf-8", errors="ignore") as f_in:
                while True:
                    try:
                        # Lê o jogo
                        game = chess.pgn.read_game(f_in)
                    except:
                        continue # Pula jogos corrompidos
                    
                    if game is None: break # Fim do arquivo atual

                    total_jogos += 1

                    # Extrai ELOs
                    w_elo = get_elo(game, "WhiteElo")
                    b_elo = get_elo(game, "BlackElo")

                    # LÓGICA DE FILTRO:
                    # Aceita se a MÉDIA dos jogadores estiver no range
                    # Ou se pelo menos um deles tiver ranking válido no range
                    # Aqui usamos a média (se ambos tiverem rating)
                    
                    aceitar = False
                    
                    if w_elo > 0 and b_elo > 0:
                        media = (w_elo + b_elo) / 2
                        if args.min <= media <= args.max:
                            aceitar = True
                    elif w_elo > 0: # Só tem rating branco
                        if args.min <= w_elo <= args.max: aceitar = True
                    elif b_elo > 0: # Só tem rating preto
                        if args.min <= b_elo <= args.max: aceitar = True
                    
                    # Se não tiver rating nenhum, ignoramos (geralmente não serve pra treino de qualidade)
                    
                    if aceitar:
                        game.accept(exporter)
                        jogos_salvos += 1
                        
                        # Flush periódico para não comer memória
                        if jogos_salvos % 1000 == 0:
                            f_out.flush()

            print(f" -> Jogos salvos até agora: {jogos_salvos}")

    print("\n================ CONCLUÍDO ================")
    print(f"Total processado: {total_jogos}")
    print(f"Total salvo: {jogos_salvos}")
    print(f"Arquivo gerado: {args.saida}")

if __name__ == "__main__":
    main()