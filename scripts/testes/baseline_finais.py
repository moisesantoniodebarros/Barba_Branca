"""
baseline_finais.py

Avalia SOMENTE as posições classificadas como 'final' em um .epd,
com um ou mais checkpoints, e imprime um relatório comparativo.

Reusa a arquitetura FastNet e a lógica de get_indices/classify_phase
do analisar_erros.py.

Uso:
  python baseline_finais.py ^
    --epd dataset_analise_erro.epd ^
    --checkpoints Melhores_Redes/1024_Neuronios/barba_branca_Vcolab0.0.5.2.1.nnue.pt ^
    --output base_finais_v1.csv
"""

import argparse
import csv
import math
import os
import sys

import chess
import torch
import torch.nn as nn
from tqdm import tqdm

# --- CONFIG (igual ao treino/analisar_erros.py) ---
INPUT_SIZE = 49152
HIDDEN_SIZE = 1024
PADDING_IDX = 49152

PIECE_MAP = {
    chess.PAWN: 0, chess.KNIGHT: 1, chess.BISHOP: 2,
    chess.ROOK: 3, chess.QUEEN: 4, chess.KING: 5
}


class FastNet(nn.Module):
    def __init__(self):
        super().__init__()
        self.ft = nn.EmbeddingBag(INPUT_SIZE + 1, HIDDEN_SIZE,
                                  mode='sum', padding_idx=PADDING_IDX)
        self.ft_bias = nn.Parameter(torch.zeros(HIDDEN_SIZE))
        self.out = nn.Linear(HIDDEN_SIZE * 2, 1)

    def forward(self, stm, nstm):
        t_stm = torch.clamp(self.ft(stm) + self.ft_bias, 0.0, 2.5)
        t_nstm = torch.clamp(self.ft(nstm) + self.ft_bias, 0.0, 2.5)
        return self.out(torch.cat([t_stm, t_nstm], dim=1))


def get_indices(fen):
    board = chess.Board(fen)
    w, b = [], []
    k_w, k_b = board.king(chess.WHITE), board.king(chess.BLACK)
    if k_w is None or k_b is None:
        return None
    off_w, off_b = k_w * 768, (k_b ^ 56) * 768
    for sq, p in board.piece_map().items():
        pt = PIECE_MAP[p.piece_type]
        if not (p.color == chess.WHITE and p.piece_type == chess.KING):
            w.append(off_w + (0 if p.color == chess.WHITE else 384) + pt * 64 + sq)
        if not (p.color == chess.BLACK and p.piece_type == chess.KING):
            b.append(off_b + (0 if p.color == chess.BLACK else 384) + pt * 64 + (sq ^ 56))
    w = (w + [PADDING_IDX] * 32)[:32]
    b = (b + [PADDING_IDX] * 32)[:32]
    return (w, b) if board.turn == chess.WHITE else (b, w)


def classify_phase(board):
    pieces = board.piece_map().values()
    q = sum(1 for p in pieces if p.piece_type == chess.QUEEN)
    r = sum(1 for p in pieces if p.piece_type == chess.ROOK)
    m = sum(1 for p in pieces if p.piece_type in (chess.BISHOP, chess.KNIGHT))
    tot = q * 9 + r * 5 + m * 3
    return "abertura" if tot > 40 else ("meio_jogo" if tot > 14 else "final")


def carregar_finais_epd(path):
    finais = []
    with open(path) as f:
        for line in tqdm(f, desc="Lendo EPD"):
            line = line.strip()
            if not line:
                continue
            try:
                parts = line.split(";")
                if len(parts) < 2:
                    continue
                fen = parts[0].strip()
                ref = int(parts[1].split()[1])
                board = chess.Board(fen)
                if classify_phase(board) != "final":
                    continue
                idx = get_indices(fen)
                if idx is None:
                    continue
                stm, nstm = idx
                finais.append({"fen": fen, "eval_ref": ref, "stm": stm, "nstm": nstm})
            except Exception:
                continue
    return finais


def avaliar(model, posicoes, device, batch=2048):
    model.eval()
    for start in range(0, len(posicoes), batch):
        chunk = posicoes[start:start + batch]
        stm_t = torch.tensor([p["stm"] for p in chunk], dtype=torch.long, device=device)
        nstm_t = torch.tensor([p["nstm"] for p in chunk], dtype=torch.long, device=device)
        with torch.no_grad():
            out = model(stm_t, nstm_t).squeeze(-1) * 100
        for p, ev in zip(chunk, out.cpu().tolist()):
            p["eval_rede"] = ev
            p["erro"] = ev - p["eval_ref"]


def estatisticas(posicoes, nome):
    n = len(posicoes)
    erros_abs = sorted(abs(p["erro"]) for p in posicoes)
    mae = sum(erros_abs) / n
    rmse = math.sqrt(sum(p["erro"] ** 2 for p in posicoes) / n)
    vies = sum(p["erro"] for p in posicoes) / n
    med = erros_abs[n // 2]
    p90 = erros_abs[int(n * 0.9)]
    p99 = erros_abs[min(int(n * 0.99), n - 1)]
    print(f"\n[{nome}] n={n:,}")
    print(f"  MAE={mae:.1f}  RMSE={rmse:.1f}  viés={vies:+.1f}  "
          f"mediana={med:.1f}  P90={p90:.1f}  P99={p99:.1f}")
    for lim in (200, 300, 500):
        g = sum(1 for p in posicoes if abs(p["erro"]) > lim)
        print(f"  erros>{lim}cp: {g:,} ({100*g/n:.1f}%)")
    return mae, rmse, vies


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--epd", required=True)
    ap.add_argument("--checkpoints", nargs="+", required=True)
    ap.add_argument("--output", default=None, help="CSV da linha de base")
    ap.add_argument("--batch", type=int, default=2048)
    args = ap.parse_args()

    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}")

    print(f"Lendo finais de {args.epd}...")
    finais = carregar_finais_epd(args.epd)
    if not finais:
        print("Nenhuma posição de final encontrada. Abortando.")
        sys.exit(1)
    print(f"Posições de final: {len(finais):,}")

    resumo = []
    for ckpt in args.checkpoints:
        if not os.path.exists(ckpt):
            print(f"Checkpoint não encontrado: {ckpt}")
            continue
        model = FastNet().to(device)
        model.load_state_dict(torch.load(ckpt, map_location="cpu"))
        avaliar(model, finais, device, args.batch)
        mae, rmse, vies = estatisticas(finais, os.path.basename(ckpt))
        resumo.append((os.path.basename(ckpt), mae, rmse, vies))
        # salva CSV da última (ou de cada uma, se quiser)
        if args.output:
            base = os.path.splitext(ckpt)[0].replace("\\", "_").replace("/", "_")
            out = f"{base}_finais.csv"
            with open(out, "w", newline="") as f:
                w = csv.writer(f)
                w.writerow(["fen", "eval_ref", "eval_rede", "erro"])
                for p in finais:
                    w.writerow([p["fen"], p["eval_ref"],
                                f"{p['eval_rede']:.2f}", f"{p['erro']:.2f}"])
            print(f"  CSV salvo: {out}")
        del model
        torch.cuda.empty_cache()

    # Comparação final
    if len(resumo) > 1:
        print("\n" + "=" * 60)
        print("COMPARAÇÃO ENTRE CHECKPOINTS (subconjunto final)")
        print("=" * 60)
        print(f"{'checkpoint':50s} {'MAE':>8s} {'RMSE':>8s} {'viés':>8s}")
        for nome, mae, rmse, vies in resumo:
            print(f"{nome:50s} {mae:8.1f} {rmse:8.1f} {vies:+8.1f}")


if __name__ == "__main__":
    main()