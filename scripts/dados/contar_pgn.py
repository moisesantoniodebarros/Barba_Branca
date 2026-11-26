import os

def contar_jogos_pgn(caminho_arquivo):
    if not os.path.exists(caminho_arquivo):
        print(f"Erro: O arquivo '{caminho_arquivo}' não foi encontrado.")
        return

    contador = 0
    print(f"Lendo {caminho_arquivo}...")
    
    # Abrimos com 'latin-1' ou 'utf-8' com ignore para evitar erros de caracteres especiais comuns em PGNs
    with open(caminho_arquivo, 'r', encoding='utf-8', errors='ignore') as f:
        for linha in f:
            # Cada jogo de xadrez em um PGN deve começar com a tag [Event ...]
            if linha.startswith('[Event '):
                contador += 1
    
    print("-" * 30)
    print(f"Total de jogos encontrados: {contador}")
    print("-" * 30)

if __name__ == "__main__":
    nome_arquivo = "meus_jogos.pgn"
    contar_jogos_pgn(nome_arquivo)