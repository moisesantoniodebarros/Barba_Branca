import chess.pgn

# Ajuste os nomes dos seus arquivos aqui
ARQUIVO_VALIDACAO = "dataset_validar__stm.epd"
ARQUIVO_PGN = "meus_jogos_Outubro-2026.pgn"
SKIP_INICIAL = 704314  # Coloque o skip-games que você usou ao iniciar a validação (ou 0 se começou do inicio)

# 1. Pega a última FEN gravada
ultima_fen = ""
with open(ARQUIVO_VALIDACAO, "r") as f:
    linhas = f.readlines()
    if linhas:
        ultima_fen = linhas[-1].split(" ;")[0].strip()

print(f"Buscando última FEN: {ultima_fen}")

# 2. Percorre o PGN até encontrar a partida correspondente
with open(ARQUIVO_PGN, encoding="utf-8", errors="ignore") as f:
    if SKIP_INICIAL > 0:
        for _ in range(SKIP_INICIAL):
            chess.pgn.skip_game(f)
            
    game_count = SKIP_INICIAL
    encontrado = False
    
    while True:
        game = chess.pgn.read_game(f)
        if not game:
            break
        game_count += 1
        
        board = game.board()
        for move in game.mainline_moves():
            board.push(move)
            if board.fen() == ultima_fen:
                print(f"\n[ENCONTRADO] O seu dataset parou exatamente na partida: {game_count}")
                print(f"Use na próxima execução: --skip-games {game_count}")
                encontrado = True
                break
        if encontrado:
            break