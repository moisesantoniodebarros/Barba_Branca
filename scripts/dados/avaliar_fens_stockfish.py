import chess
import chess.engine
import argparse
from tqdm import tqdm

def avaliar_epd(input_epd, output_epd, stockfish_path, nodes=4000, clamp=1500):
    engine = chess.engine.SimpleEngine.popen_uci(stockfish_path)
    engine.configure({"Threads": 2, "Hash": 256})
    with open(input_epd, 'r') as f_in, open(output_epd, 'w') as f_out:
        lines = f_in.readlines()
        descartados_mate = 0
        for line in tqdm(lines, desc="Avaliando"):
            parts = line.split(';')
            fen = parts[0].strip()
            try:
                board = chess.Board(fen)
                info = engine.analyse(board, chess.engine.Limit(nodes=nodes))
                score = info["score"].white()
                if score.is_mate():
                    descartados_mate += 1
                    continue
                eval_cp = score.score()
                eval_cp = max(min(eval_cp, clamp), -clamp)
                f_out.write(f"{fen} ; eval {eval_cp} ;\n")
            except Exception:
                continue
    engine.quit()
    print(f'Descartados por mate: {descartados_mate}')

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--stockfish", required=True)
    parser.add_argument("--nodes", type=int, default=4000)
    parser.add_argument("--clamp", type=int, default=1500)
    args = parser.parse_args()
    avaliar_epd(args.input, args.output, args.stockfish, args.nodes, args.clamp)