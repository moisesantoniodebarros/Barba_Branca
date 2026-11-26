#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
PGN -> EPD + eval (centipawns)
Versão OTIMIZADA: Cache de avaliação + Barra de Progresso TQDM.
Removemos o "silêncio" inicial: a barra aparece imediatamente.
"""

import sys, os, io, argparse, threading, time
from hashlib import sha1
from concurrent.futures import ThreadPoolExecutor, as_completed
from tqdm import tqdm
import chess, chess.pgn, chess.engine


# Thread-local engine storage
_thread_local = threading.local()
_engine_registry = []
_engine_registry_lock = threading.Lock()

def hash_fen(fen: str) -> str:
    return sha1(fen.encode()).hexdigest()[:16]

def classify_phase(board: chess.Board, opening_ply_cutoff: int = 16) -> str:
    ply = (board.fullmove_number - 1) * 2 + (0 if board.turn else 1)
    if ply <= opening_ply_cutoff:
        return 'opening'
    material = 0
    for sq in chess.SQUARES:
        p = board.piece_at(sq)
        if p:
            if p.piece_type == chess.PAWN:
                material += 1
            elif p.piece_type in (chess.KNIGHT, chess.BISHOP):
                material += 3
            elif p.piece_type == chess.ROOK:
                material += 5
            elif p.piece_type == chess.QUEEN:
                material += 9
    if material <= 6:
        return 'endgame'
    return 'middlegame'

def is_tactical(board: chess.Board) -> bool:
    for mv in board.legal_moves:
        if board.is_capture(mv): return True
        if board.gives_check(mv): return True
        if mv.promotion is not None: return True
    for sq in chess.SQUARES:
        p = board.piece_at(sq)
        if not p: continue
        attackers_op = board.attackers(not p.color, sq)
        attackers_own = board.attackers(p.color, sq)
        if attackers_op and not attackers_own:
            return True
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
            if not self.path:
                return None
            if not os.path.exists(self.path):
                raise FileNotFoundError(f"Stockfish not found at: {self.path}")
            eng = chess.engine.SimpleEngine.popen_uci(self.path)
            try:
                eng.configure({"Threads": max(1, int(self.threads)), "Hash": 16})
            except Exception:
                pass
            _thread_local.engine = eng
            with _engine_registry_lock:
                _engine_registry.append(eng)
        return eng

    def analyse_cp(self, board: chess.Board, depth=None, movetime=None, nodes=None):
        eng = self._ensure_engine()
        if eng is None: return None
        try:
            if movetime is not None:
                limit = chess.engine.Limit(time=movetime / 1000.0)
            elif depth is not None:
                limit = chess.engine.Limit(depth=depth)
            elif nodes is not None:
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
        except Exception:
            return None

def process_game(game_text: str, params) -> list:
    import io as _io
    try:
        game = chess.pgn.read_game(_io.StringIO(game_text))
        if game is None: return []
    except Exception:
        return []

    board = game.board()
    move_number = 0
    out = []
    seen = set()

    analyzer: EngineManager = params.get('analyzer')
    tactical_only = params.get('tactical_only', False)
    opening_cut = params.get('opening_cut', 8)
    blunder_threshold = params.get('blunder_threshold', 600)
    sf_depth = params.get('sf_depth', None)
    sf_movetime = params.get('sf_movetime', None)
    sf_nodes = params.get('sf_nodes', None)

    prev_eval_cp = None 

    for mv in game.mainline_moves():
        move_number += 1
        board.push(mv)

        if move_number <= opening_cut: continue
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

        phase = classify_phase(board, opening_cut)
        epd_line = f"{fen}; eval {eval_cp};"
        out.append((epd_line, phase))
        prev_eval_cp = eval_cp

    return out

def main():
    parser = argparse.ArgumentParser(description='PGN -> EPD final optimized with TQDM')
    parser.add_argument('--arquivo', required=True)
    parser.add_argument('--saida', required=True)
    parser.add_argument('--inicio', type=int, required=True)
    parser.add_argument('--fim', type=int, required=True)
    parser.add_argument('--abrir', type=int, default=8)
    parser.add_argument('--threads', type=int, default=4)
    parser.add_argument('--stockfish', type=str, default=None)
    parser.add_argument('--sf-depth', type=int, default=12)
    parser.add_argument('--movetime', type=int, default=None)
    parser.add_argument('--sf-nodes', type=int, default=None)
    parser.add_argument('--tactical-only', action='store_true')
    parser.add_argument('--strata-targets', type=str, default='0.2,0.6,0.2')
    parser.add_argument('--mode', choices=['normal','tactical_only'], default='normal')
    parser.add_argument('--blunder-threshold', type=int, default=600)
    parser.add_argument('--threads-per-engine', type=int, default=1)
    args = parser.parse_args()

    if not os.path.exists(args.arquivo):
        print("PGN file not found:", args.arquivo)
        return

    analyzer = None
    if args.stockfish:
        try:
            analyzer = EngineManager(path=args.stockfish, threads=args.threads_per_engine,
                                     depth=args.sf_depth, movetime=args.movetime, nodes=args.sf_nodes)
            print("Stockfish engine configured.")
        except Exception as e:
            print("Warning: stockfish init failed:", e)
            analyzer = None

    try:
        parts = [float(x) for x in args.strata_targets.split(',')]
        if len(parts) != 3: raise ValueError()
        target_open, target_mid, target_end = parts
    except:
        target_open, target_mid, target_end = 0.2, 0.6, 0.2

    total_goal = args.fim - args.inicio + 1
    targets = {
        'opening': int(total_goal * target_open),
        'middlegame': int(total_goal * target_mid),
    }
    targets['endgame'] = total_goal - targets['opening'] - targets['middlegame']

    counts = {'opening': 0, 'middlegame': 0, 'endgame': 0}
    tmp_files = {k: args.saida + f'.{k}.tmp' for k in ['opening', 'middlegame', 'endgame']}
    tmp_handlers = {k: open(v, 'w', encoding='utf-8') for k, v in tmp_files.items()}

    executor = ThreadPoolExecutor(max_workers=args.threads)
    pending_futures = []
    
    global_counter = 0
    written_total = 0

    # Usando TQDM para barra de progresso
    pbar = tqdm(total=total_goal, desc="Gerando Dataset", unit="pos", ncols=100)

    # Função auxiliar para processar resultados
    def process_result(res_list):
        nonlocal global_counter, written_total
        added = 0
        for epd_line, phase in res_list:
            global_counter += 1
            if global_counter < args.inicio: continue
            if global_counter > args.fim: break
            
            written = False
            if counts[phase] < targets[phase]:
                tmp_handlers[phase].write(epd_line + "\n")
                counts[phase] += 1
                written = True
            else:
                for alt in ('middlegame', 'opening', 'endgame'):
                    if counts[alt] < targets[alt]:
                        tmp_handlers[alt].write(epd_line + "\n")
                        counts[alt] += 1
                        written = True
                        break
            if written:
                written_total += 1
                added += 1
                pbar.update(1)
                
            if written_total >= total_goal: break
        return added

    with open(args.arquivo, 'r', encoding='utf-8', errors='ignore') as pgn:
        while True:
            # Gerenciar fila manualmente para manter fluxo constante
            # Se a fila estiver cheia, processamos o que estiver pronto
            if len(pending_futures) >= args.threads * 4:
                # Removemos os que já terminaram
                done_indices = [i for i, f in enumerate(pending_futures) if f.done()]
                
                if not done_indices:
                    # Se nenhum terminou, esperamos o primeiro da fila (o mais antigo)
                    try:
                        res = pending_futures[0].result()
                        process_result(res)
                        pending_futures.pop(0)
                    except Exception:
                        pending_futures.pop(0)
                else:
                    # Processamos todos os concluídos (de trás para frente para não quebrar índices)
                    for i in sorted(done_indices, reverse=True):
                        try:
                            res = pending_futures[i].result()
                            process_result(res)
                        except Exception: 
                            pass
                        pending_futures.pop(i)

            if written_total >= total_goal: break
            if global_counter > args.fim: break

            game = chess.pgn.read_game(pgn)
            if game is None: break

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

    # Processar o restante
    for f in pending_futures:
        if written_total >= total_goal: break
        try:
            res = f.result()
            process_result(res)
        except Exception:
            pass

    pbar.close()
    for h in tmp_handlers.values(): h.close()

    # Merge final
    print("Combinando arquivos temporários...")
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

    print("\nConcluído! Posições geradas:", written_total)

if __name__ == '__main__':
    main()