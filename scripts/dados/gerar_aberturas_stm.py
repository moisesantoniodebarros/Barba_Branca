import chess
import chess.engine
import chess.pgn
import argparse
import multiprocessing
import os
import sys
import time

# Configuração para esconder janelas do Stockfish no Windows
def get_startup_info():
    if os.name == 'nt':
        info = chess.engine.subprocess.STARTUPINFO()
        info.dwFlags |= chess.engine.subprocess.STARTF_USESHOWWINDOW
        return info
    return None

def worker(task_queue, result_queue, sf_path, nodes):
    try:
        engine = chess.engine.SimpleEngine.popen_uci(sf_path, startupinfo=get_startup_info())
        engine.configure({"Threads": 1, "Hash": 16})
        while True:
            fen = task_queue.get()
            if fen is None: break
            try:
                board = chess.Board(fen)
                info = engine.analyse(board, chess.engine.Limit(nodes=nodes))
                score = info["score"].relative
                if score.is_mate():
                    val = 1200 if score.mate() > 0 else -1200
                else:
                    cp = score.score()
                    val = max(min(cp or 0, 1200), -1200)
                result_queue.put(f"{board.fen()}; eval {val}")
            except:
                result_queue.put("SKIP")
        engine.quit()
    except Exception as e:
        result_queue.put(f"ERRO: {e}")

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--inputs", type=str, required=True)
    parser.add_argument("--saida", type=str, default="dataset_aberturas_5M.epd")
    parser.add_argument("--stockfish", type=str, required=True)
    parser.add_argument("--sf-nodes", type=int, default=2000)
    parser.add_argument("--max-pos", type=int, default=5000000)
    parser.add_argument("--instancias", type=int, default=4)
    args = parser.parse_args()

    if not os.path.exists(args.stockfish):
        print(f"Erro: Stockfish não encontrado.")
        return

    # Task queue pequena para não ler o arquivo muito mais rápido que o motor avalia
    task_queue = multiprocessing.Queue(maxsize=args.instancias * 10)
    result_queue = multiprocessing.Queue()

    workers = []
    for _ in range(args.instancias):
        p = multiprocessing.Process(target=worker, args=(task_queue, result_queue, args.stockfish, args.sf_nodes))
        p.daemon = True
        p.start()
        workers.append(p)

    lista_arquivos = [a.strip() for a in args.inputs.split(',')]
    lidas = 0
    concluidas = 0

    print(f"Iniciando... (Aguardando motores carregarem)")
    
    with open(args.saida, "w", encoding="utf-8") as f_out:
        for arq_nome in lista_arquivos:
            if concluidas >= args.max_pos: break
            if not os.path.exists(arq_nome): continue
            
            is_epd = arq_nome.lower().endswith('.epd')
            with open(arq_nome, 'r', encoding='utf-8', errors='ignore') as f:
                while concluidas < args.max_pos:
                    # 1. Tenta ler uma FEN e colocar na fila se houver espaço
                    if lidas < args.max_pos and not task_queue.full():
                        if is_epd:
                            line = f.readline()
                            if not line: break
                            fen = line.strip().split(';')[0].split('hmvc')[0].strip()
                            if fen:
                                task_queue.put(fen)
                                lidas += 1
                        else: # PGN
                            game = chess.pgn.read_game(f)
                            if not game: break
                            # Extrai uma posição por jogo para manter a velocidade
                            board = game.board()
                            moves = list(game.mainline_moves())
                            if len(moves) > 10:
                                for _ in range(min(15, len(moves))): 
                                    if moves: board.push(moves.pop(0))
                                task_queue.put(board.fen())
                                lidas += 1

                    # 2. Coleta resultados e atualiza o contador DUPLO na tela
                    while not result_queue.empty():
                        res = result_queue.get()
                        if res and "ERRO" not in res and res != "SKIP":
                            f_out.write(res + "\n")
                            concluidas += 1
                        
                        # ATUALIZAÇÃO EM TEMPO REAL
                        sys.stdout.write(f"\rLidas: {lidas} | Concluídas: {concluidas}/{args.max_pos}")
                        sys.stdout.flush()

                    if concluidas % 1000 == 0:
                        f_out.flush()
                    
                    if concluidas >= args.max_pos: break
                    
                    # Se a fila de tarefas estiver cheia, espera um milissegundo
                    if task_queue.full():
                        time.sleep(0.001)

    # Finalizar
    for _ in range(args.instancias): task_queue.put(None)
    for w in workers: w.join()
    print(f"\n\nSucesso! Dataset gerado com {concluidas} posições.")

if __name__ == "__main__":
    multiprocessing.freeze_support()
    main()