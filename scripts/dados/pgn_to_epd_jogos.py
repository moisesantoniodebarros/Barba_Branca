#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
PGN -> EPD (Gerador de Dataset de Aberturas/Geral)
Versão Modificada: Controle por --tamanho, Pulo inicial rápido, Filtro de Posição Inicial.
"""

import sys, os, io, argparse, threading, time
from hashlib import sha1
from concurrent.futures import ThreadPoolExecutor
from tqdm import tqdm
import chess, chess.pgn, chess.engine
import ctypes

def impedir_hibernacao():
    """
    Informa ao Windows que uma tarefa crítica está em andamento.
    ES_CONTINUOUS | ES_SYSTEM_REQUIRED = Impede suspensão do sistema.
    O monitor ainda pode desligar (o que é bom).
    """
    ES_CONTINUOUS = 0x80000000
    ES_SYSTEM_REQUIRED = 0x00000001
    
    # Chama a API do Windows
    ctypes.windll.kernel32.SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED)
    print("Mecanismo anti-hibernação do Windows ativado.")

def permitir_hibernacao():
    ES_CONTINUOUS = 0x80000000
    # Reseta para o padrão (permite dormir)
    ctypes.windll.kernel32.SetThreadExecutionState(ES_CONTINUOUS)

# Thread-local engine storage
_thread_local = threading.local()
_engine_registry = []
_engine_registry_lock = threading.Lock()

# FEN DA POSIÇÃO INICIAL PADRÃO
START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

def hash_fen(fen: str) -> str:
    return sha1(fen.encode()).hexdigest()[:16]

def classify_phase(board: chess.Board, opening_ply_cutoff: int = 16) -> str:
    ply = (board.fullmove_number - 1) * 2 + (0 if board.turn else 1)
    # Se estamos filtrando abertura, forçamos a tag opening
    if ply <= opening_ply_cutoff + 20: 
        return 'opening'
    
    # Lógica padrão para o resto
    material = 0
    for sq in chess.SQUARES:
        p = board.piece_at(sq)
        if p:
            if p.piece_type == chess.PAWN: material += 1
            elif p.piece_type in (chess.KNIGHT, chess.BISHOP): material += 3
            elif p.piece_type == chess.ROOK: material += 5
            elif p.piece_type == chess.QUEEN: material += 9
    if material <= 6: return 'endgame'
    return 'middlegame'

def is_tactical(board: chess.Board) -> bool:
    for mv in board.legal_moves:
        if board.is_capture(mv): return True
        if board.gives_check(mv): return True
        if mv.promotion is not None: return True
    return False

class EngineManager:
    def __init__(self, path: str = None, threads: int = 1, depth: int = 12, movetime: int = None, nodes: int = None):
        self.path = path
        self.threads = threads
        self.depth = depth
        self.movetime = movetime
        self.nodes = nodes

    def _ensure_engine(self):
        eng = getattr(_thread_local, 'engine', None)
        if eng is None:
            if not self.path: return None
            if not os.path.exists(self.path): raise FileNotFoundError(f"Stockfish not found: {self.path}")
            eng = chess.engine.SimpleEngine.popen_uci(self.path)
            try:
                eng.configure({"Threads": max(1, int(self.threads)), "Hash": 16})
            except: pass
            _thread_local.engine = eng
            with _engine_registry_lock:
                _engine_registry.append(eng)
        return eng

    def analyse_cp(self, board: chess.Board, depth=None, movetime=None, nodes=None):
        eng = self._ensure_engine()
        if eng is None: return None
        try:
            if movetime is not None and movetime > 0:
                limit = chess.engine.Limit(time=movetime / 1000.0)
            elif nodes is not None and nodes > 0:
                limit = chess.engine.Limit(nodes=nodes)
            else:
                limit = chess.engine.Limit(depth=self.depth)
            
            info = eng.analyse(board, limit)
            score = info.get("score")
            if score is None: return None
            
            pov = score.pov(board.turn)
            if score.is_mate():
                m = pov.mate()
                return 100000 if m is not None and m > 0 else -100000
            cp = pov.cp
            return int(cp) if cp is not None else None
        except:
            return None

def process_game(game_text: str, params) -> list:
    import io as _io
    try:
        game = chess.pgn.read_game(_io.StringIO(game_text))
        if game is None: return []
    except:
        return []

    # === FILTRO DE POSIÇÃO INICIAL ===
    # Verifica se o jogo começa com a posição padrão do xadrez
    root_fen = game.board().fen()
    if root_fen != START_FEN:
        # Se for variante ou Chess960 ou posição montada, ignora
        return []
    # =================================

    board = game.board()
    move_number = 0
    out = []
    seen = set()

    analyzer = params.get('analyzer')
    tactical_only = params.get('tactical_only', False)
    opening_cut = params.get('opening_cut', 0)
    blunder_threshold = params.get('blunder_threshold', 600)
    sf_depth = params.get('sf_depth', None)
    sf_movetime = params.get('sf_movetime', None)
    sf_nodes = params.get('sf_nodes', None)

    prev_eval_cp = None 

    for mv in game.mainline_moves():
        # Lógica de "abrir X": se opening_cut=0, pega desde o lance 1.
        # move_number começa em 0 antes do primeiro lance.
        
        move_number += 1
        board.push(mv)

        # Se opening_cut for 0, queremos pegar logo de cara.
        # Ply 1 (1. e4) -> OK.
        if move_number <= opening_cut: 
            continue
            
        if board.is_checkmate(): continue

        fen = board.fen()
        h = hash_fen(fen)
        if h in seen:
            prev_eval_cp = None
            continue
        seen.add(h)

        if tactical_only and not is_tactical(board):
            prev_eval_cp = None
            continue

        eval_cp = None
        if analyzer is not None:
            eval_cp = analyzer.analyse_cp(board, depth=sf_depth, movetime=sf_movetime, nodes=sf_nodes)

        if eval_cp is None:
            prev_eval_cp = None
            continue

        if prev_eval_cp is not None:
            delta = prev_eval_cp + eval_cp
            if delta >= blunder_threshold:
                prev_eval_cp = eval_cp
                continue

        # Classificação forçada se estamos focando em abertura
        phase = classify_phase(board, opening_cut)
        
        epd_line = f"{fen}; eval {eval_cp};"
        out.append((epd_line, phase))
        prev_eval_cp = eval_cp

    return out

def main():
    impedir_hibernacao()

    parser = argparse.ArgumentParser(description='PGN -> EPD Generator (Filtered)')
    parser.add_argument('--arquivo', required=True)
    parser.add_argument('--saida', required=True)
    
    # NOVOS ARGUMENTOS
    parser.add_argument('--inicio', type=int, default=1, help='Numero do jogo para comecar a ler (pula os anteriores)')
    parser.add_argument('--tamanho', type=int, required=True, help='Quantidade de POSICOES para gerar e salvar')
    
    parser.add_argument('--abrir', type=int, default=0)
    parser.add_argument('--threads', type=int, default=4)
    parser.add_argument('--stockfish', type=str, default=None)
    parser.add_argument('--sf-depth', type=int, default=1)
    parser.add_argument('--movetime', type=int, default=0)
    parser.add_argument('--sf-nodes', type=int, default=1)
    parser.add_argument('--tactical-only', action='store_true')
    parser.add_argument('--strata-targets', type=str, default='1.0,0.0,0.0') # Default 100% opening
    parser.add_argument('--mode', choices=['normal','tactical_only'], default='normal')
    parser.add_argument('--blunder-threshold', type=int, default=600)
    parser.add_argument('--threads-per-engine', type=int, default=1)
    args = parser.parse_args()

    if not os.path.exists(args.arquivo):
        print("Arquivo PGN nao encontrado:", args.arquivo)
        return

    analyzer = None
    if args.stockfish:
        try:
            analyzer = EngineManager(path=args.stockfish, threads=args.threads_per_engine,
                                     depth=args.sf_depth, movetime=args.movetime, nodes=args.sf_nodes)
            print(f"Engine carregada: {args.stockfish} (Nodes: {args.sf_nodes}, Depth: {args.sf_depth})")
        except Exception as e:
            print("Erro engine:", e)
            return

    try:
        parts = [float(x) for x in args.strata_targets.split(',')]
        t_open, t_mid, t_end = parts
    except:
        t_open, t_mid, t_end = 1.0, 0.0, 0.0

    # Define metas baseadas no TAMANHO pedido
    target_goal = args.tamanho
    targets = {
        'opening': int(target_goal * t_open),
        'middlegame': int(target_goal * t_mid),
        'endgame': int(target_goal * t_end)
    }
    # Ajuste para garantir soma exata
    targets['opening'] += target_goal - sum(targets.values())

    print(f"Meta de Posições: {target_goal}")
    print(f"Distribuicao Alvo: {targets}")

    counts = {'opening': 0, 'middlegame': 0, 'endgame': 0}
    tmp_files = {k: args.saida + f'.{k}.tmp' for k in ['opening', 'middlegame', 'endgame']}
    tmp_handlers = {k: open(v, 'w', encoding='utf-8') for k, v in tmp_files.items()}

    executor = ThreadPoolExecutor(max_workers=args.threads)
    pending_futures = []
    
    written_total = 0
    games_read_count = 0

    pbar = tqdm(total=target_goal, desc="Gerando Posições", unit="pos")

    def process_result(res_list):
        nonlocal written_total
        for epd_line, phase in res_list:
            if written_total >= target_goal: break
            
            written = False
            # Tenta salvar no bucket correto
            if counts[phase] < targets[phase]:
                tmp_handlers[phase].write(epd_line + "\n")
                counts[phase] += 1
                written = True
            else:
                # Overflow para outros buckets se necessario
                for alt in ('opening', 'middlegame', 'endgame'):
                    if counts[alt] < targets[alt]:
                        tmp_handlers[alt].write(epd_line + "\n")
                        counts[alt] += 1
                        written = True
                        break
            if written:
                written_total += 1
                pbar.update(1)

    print(f"Abrindo PGN. Pulando os primeiros {args.inicio - 1} jogos...")
    
    with open(args.arquivo, 'r', encoding='utf-8', errors='ignore') as pgn:
        # --- FAST SKIP ---
        # Pula jogos sem processar até chegar no --inicio
        skip_count = 0
        target_skip = args.inicio - 1
        
        if target_skip > 0:
            # Loop rapido usando parser leve do chess.pgn
            while skip_count < target_skip:
                if not chess.pgn.skip_game(pgn):
                    print("Fim do arquivo alcancado durante o salto.")
                    break
                skip_count += 1
            print(f"Salto concluido. Começando leitura do jogo {args.inicio}...")

        # --- LEITURA E PROCESSAMENTO ---
        while True:
            if len(pending_futures) >= args.threads * 4:
                # Limpa fila
                done_indices = [i for i, f in enumerate(pending_futures) if f.done()]
                if not done_indices:
                    try:
                        res = pending_futures[0].result()
                        process_result(res)
                        pending_futures.pop(0)
                    except: pending_futures.pop(0)
                else:
                    for i in sorted(done_indices, reverse=True):
                        try:
                            res = pending_futures[i].result()
                            process_result(res)
                        except: pass
                        pending_futures.pop(i)

            if written_total >= target_goal: break

            try:
                game = chess.pgn.read_game(pgn)
            except:
                continue
                
            if game is None: break # Fim do arquivo

            games_read_count += 1

            s = io.StringIO()
            exporter = chess.pgn.StringExporter(headers=True, variations=False, comments=False)
            s.write(game.accept(exporter))
            game_text = s.getvalue()

            future = executor.submit(process_game, game_text, {
                'analyzer': analyzer,
                'tactical_only': (args.mode == 'tactical_only' or args.tactical_only),
                'opening_cut': args.abrir,
                'blunder_threshold': args.blunder_threshold,
                'sf_depth': args.sf_depth,
                'sf_movetime': args.movetime,
                'sf_nodes': args.sf_nodes
            })
            pending_futures.append(future)

    # Drena restante
    for f in pending_futures:
        if written_total >= target_goal: break
        try:
            res = f.result()
            process_result(res)
        except: pass

    pbar.close()
    for h in tmp_handlers.values(): h.close()

    print("Combinando arquivos...")
    with open(args.saida, 'w', encoding='utf-8') as out:
        for phase in ('opening', 'middlegame', 'endgame'):
            path = tmp_files[phase]
            if os.path.exists(path):
                with open(path, 'r', encoding='utf-8') as ph:
                    for ln in ph: out.write(ln)
                os.remove(path)
                
    with _engine_registry_lock:
        for eng in _engine_registry:
            try: eng.quit()
            except: pass

    print(f"\nFinalizado. Total salvo: {written_total}")

if __name__ == '__main__':
    main()