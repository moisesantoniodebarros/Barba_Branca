#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
pgn_to_epd_jogos_completos.py
Gera dataset processando a HISTÓRIA COMPLETA das partidas (Move-by-Move).
Ideal para ensinar à rede a transição Abertura -> Meio-Jogo -> Final.
"""

import sys, os, io, argparse, time, ctypes
import multiprocessing
from concurrent.futures import ProcessPoolExecutor, as_completed
from tqdm import tqdm
import chess, chess.pgn, chess.engine

# --- PREVENIR HIBERNAÇÃO (WINDOWS) ---
def impedir_hibernacao():
    if os.name == 'nt':
        try:
            # ES_CONTINUOUS | ES_SYSTEM_REQUIRED
            ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x00000001)
        except: pass

# --- CONFIGURAÇÃO GLOBAL DO WORKER ---
worker_engine = None

def init_worker(stockfish_path, threads_per_engine, hash_size):
    """
    Inicializa o Stockfish uma única vez por núcleo.
    """
    global worker_engine
    try:
        worker_engine = chess.engine.SimpleEngine.popen_uci(stockfish_path)
        worker_engine.configure({"Threads": threads_per_engine, "Hash": hash_size})
    except Exception as e:
        print(f"Erro fatal no worker: {e}")
        worker_engine = None

def process_batch_task(batch_data):
    """
    Recebe uma lista de strings PGN cruas.
    Processa cada jogo lance a lance.
    Retorna lista de linhas EPD.
    """
    pgn_strings, config = batch_data
    global worker_engine
    
    if worker_engine is None: return []

    results = []
    
    # Configuração de limites
    limit = None
    if config['nodes'] > 0:
        limit = chess.engine.Limit(nodes=config['nodes'])
    elif config['depth'] > 0:
        limit = chess.engine.Limit(depth=config['depth'])
    else:
        limit = chess.engine.Limit(time=0.05) # Fallback seguro

    pular_lances = config['pular_lances']

    for pgn_text in pgn_strings:
        try:
            # Lê o jogo da string em memória
            game = chess.pgn.read_game(io.StringIO(pgn_text))
            if game is None: continue

            board = game.board()
            
            # Itera sobre os movimentos da partida
            for i, move in enumerate(game.mainline_moves()):
                board.push(move)

                # 1. Pula os primeiros N lances (Teoria decorada)
                # 'i' começa em 0. Se pular_lances=0, pega tudo.
                if i < pular_lances:
                    continue

                # 2. Ignora Xeque-Mate (Posição terminal não precisa de eval)
                if board.is_checkmate():
                    continue

                # 3. Analisa com Stockfish
                try:
                    info = worker_engine.analyse(board, limit)
                    score = info.get("score")
                    
                    if score:
                        # Obtém score relativo ao lado a jogar (Side-to-Move)
                        # O script de treino (train_nnue.py) que fará a inversão para as Brancas.
                        cp = score.pov(board.turn).score(mate_score=2000)
                        
                        # Formato EPD: "fen; eval <int>;"
                        epd_line = f"{board.fen()}; eval {cp};"
                        results.append(epd_line)
                except:
                    pass
        except:
            continue # Se um jogo falhar, pula para o próximo no lote

    return results

def main():
    multiprocessing.freeze_support()
    impedir_hibernacao()

    parser = argparse.ArgumentParser(description="Gerador de Dataset - Jogos Completos")
    
    # Arquivos
    parser.add_argument('--arquivo', required=True, help="Arquivo .pgn de entrada")
    parser.add_argument('--saida', required=True, help="Arquivo .epd de saída")
    parser.add_argument('--stockfish', required=True, help="Caminho do executável Stockfish")

    # Controle de Quantidade
    parser.add_argument('--inicio', type=int, default=1, help="Pular jogos iniciais até chegar neste número")
    parser.add_argument('--quantidade', type=int, required=True, help="Quantos JOGOS processar")
    
    # Qualidade da Análise
    parser.add_argument('--sf-nodes', type=int, default=50000, help="Nós por posição (Recomendado 50k)")
    parser.add_argument('--sf-depth', type=int, default=0, help="Profundidade fixa (Opcional)")
    
    # Filtros
    parser.add_argument('--pular-lances', type=int, default=0, help="Pular N primeiros movimentos de cada jogo")
    
    # Hardware
    parser.add_argument('--threads', type=int, default=max(1, os.cpu_count()-1))

    args = parser.parse_args()

    if not os.path.exists(args.arquivo):
        print("Erro: Arquivo PGN não encontrado.")
        return

    # Configuração para passar aos workers
    config = {
        'nodes': args.sf_nodes,
        'depth': args.sf_depth,
        'pular_lances': args.pular_lances
    }

    print(f"=== GERADOR DE JOGOS COMPLETOS ===")
    print(f"Alvo: Processar {args.quantidade} jogos a partir do jogo {args.inicio}")
    print(f"Qualidade: {args.sf_nodes} nodes por posição")
    
    # Gerador que lê do arquivo de forma segura
    def game_yielder():
        with open(args.arquivo, 'r', encoding='utf-8', errors='ignore') as f:
            # 1. Fast Skip (Pular jogos iniciais sem ler)
            games_to_skip = args.inicio - 1
            if games_to_skip > 0:
                print(f"Pulando {games_to_skip} jogos iniciais (Fast Skip)...")
                skipped = 0
                while skipped < games_to_skip:
                    if not chess.pgn.skip_game(f): 
                        print("Aviso: Fim do arquivo atingido durante o pulo.")
                        return
                    skipped += 1
                print("Iniciando leitura dos jogos...")

            # 2. Ler jogos alvo
            count = 0
            while count < args.quantidade:
                try:
                    game = chess.pgn.read_game(f)
                except: continue
                
                if game is None: break
                
                # Transforma em string para serializar para o worker
                exporter = chess.pgn.StringExporter(headers=False, variations=False, comments=False)
                yield game.accept(exporter)
                count += 1

    # Executor
    BATCH_SIZE = 10 # Processa 10 jogos por vez em cada núcleo (balanceamento de carga)
    
    total_positions = 0
    games_processed = 0
    
    # Barra de progresso baseada em Jogos
    pbar = tqdm(total=args.quantidade, unit="jogos", desc="Processando")

    with open(args.saida, 'w', encoding='utf-8') as f_out:
        
        # Inicializa pool de processos
        # hash=16MB é suficiente por processo
        with ProcessPoolExecutor(max_workers=args.threads, initializer=init_worker, initargs=(args.stockfish, 1, 16)) as executor:
            
            futures = []
            batch_buffer = []
            gen = game_yielder()
            
            # Loop principal de despacho
            while True:
                # Alimenta a fila se houver espaço
                # Mantém 2x threads tarefas na fila para a CPU não ficar ociosa
                while len(futures) < args.threads * 2:
                    try:
                        # Enche o batch
                        while len(batch_buffer) < BATCH_SIZE:
                            game_str = next(gen)
                            batch_buffer.append(game_str)
                        
                        # Despacha
                        futures.append(executor.submit(process_batch_task, (batch_buffer, config)))
                        batch_buffer = []
                    
                    except StopIteration:
                        # Se sobrou algo no buffer final, despacha
                        if batch_buffer:
                            futures.append(executor.submit(process_batch_task, (batch_buffer, config)))
                            batch_buffer = []
                        break
                
                # Se não tem mais nada rodando nem para ler, acabou
                if not futures: break

                # Monitora conclusões
                # Espera o primeiro terminar (pop(0) mantém a ordem de submissão +-)
                # ou usa as_completed se a ordem não importar (mais rápido)
                
                done_indices = [i for i, f in enumerate(futures) if f.done()]
                
                if not done_indices:
                    time.sleep(0.1) # Respira CPU
                    continue
                
                # Processa concluídos (de trás para frente para índice não quebrar)
                for i in sorted(done_indices, reverse=True):
                    fut = futures.pop(i)
                    try:
                        res = fut.result()
                        if res:
                            for line in res:
                                f_out.write(line + "\n")
                                total_positions += 1
                            
                            # Flush periódico para segurança
                            if total_positions % 5000 == 0:
                                f_out.flush()
                                os.fsync(f_out.fileno())

                        # Atualiza barra (cada future era BATCH_SIZE jogos, ou menos no final)
                        # Como não sabemos exato quantos jogos tinha no future sem rastrear, 
                        # atualizamos um valor aproximado ou rastreamos.
                        # Simplificação: assumimos BATCH_SIZE exceto no final.
                        pbar.update(BATCH_SIZE) 
                        games_processed += BATCH_SIZE

                    except Exception as e:
                        print(f"Erro no worker: {e}")

    pbar.close()
    print(f"\nConcluído!")
    print(f"Jogos processados (aprox): {min(games_processed, args.quantidade)}")
    print(f"Total de posições geradas: {total_positions}")
    print(f"Arquivo salvo: {args.saida}")

if __name__ == "__main__":
    main()