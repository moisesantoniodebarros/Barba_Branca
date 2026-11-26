"""
analisar_erros.py

Lê um arquivo .epd (FEN ; eval X), avalia cada posição com a NNUE treinada
(checkpoint .pt do PyTorch) e compara com o eval de referência do .epd.

Produz:
  - Relatório no terminal (estatísticas por fase, por faixa de eval, etc.)
  - CSV com todos os erros individuais (para inspeção manual)
  - Lista das N posições com maior erro absoluto (para revisar visualmente)

Uso:
  python analisar_erros.py \
    --epd dataset_analise_erro.epd \
    --checkpoint barba_branca_fase1.nnue.pt \
    --output analise_erros.csv \
    --top 50
"""

import argparse
import csv
import math
import os
import sys
from collections import defaultdict

import chess
import torch
import torch.nn as nn
from tqdm import tqdm

# --- CONFIGURAÇÕES (DEVEM BATER COM O TREINO) ---
INPUT_SIZE = 49152
HIDDEN_SIZE = 1024
QA, QB = 255, 64
PADDING_IDX = 49152

PIECE_MAP = {
    chess.PAWN: 0, chess.KNIGHT: 1, chess.BISHOP: 2,
    chess.ROOK: 3, chess.QUEEN: 4, chess.KING: 5
}


class FastNet(nn.Module):
    """Mesma arquitetura do treinador. Precisa ser idêntica para load_state_dict funcionar."""
    def __init__(self):
        super().__init__()
        self.ft = nn.EmbeddingBag(
            INPUT_SIZE + 1, HIDDEN_SIZE,
            mode='sum', padding_idx=PADDING_IDX
        )
        self.ft_bias = nn.Parameter(torch.zeros(HIDDEN_SIZE))
        self.out = nn.Linear(HIDDEN_SIZE * 2, 1)

    def forward(self, stm, nstm):
        t_stm = torch.clamp(self.ft(stm) + self.ft_bias, 0.0, 2.5)
        t_nstm = torch.clamp(self.ft(nstm) + self.ft_bias, 0.0, 2.5)
        combined = torch.cat([t_stm, t_nstm], dim=1)
        return self.out(combined)


def get_indices(fen):
    """
    Retorna (indices_stm, indices_nstm) como listas de 32 índices cada,
    no mesmo formato que o converter_para_binario.py.
    """
    board = chess.Board(fen)
    w_indices, b_indices = [], []
    k_w, k_b = board.king(chess.WHITE), board.king(chess.BLACK)
    if k_w is None or k_b is None:
        return None  # posição inválida
    off_w, off_b = k_w * 768, (k_b ^ 56) * 768

    for sq, p in board.piece_map().items():
        pt = PIECE_MAP[p.piece_type]
        if not (p.color == chess.WHITE and p.piece_type == chess.KING):
            w_indices.append(off_w + (0 if p.color == chess.WHITE else 384) + (pt * 64) + sq)
        if not (p.color == chess.BLACK and p.piece_type == chess.KING):
            b_indices.append(off_b + (0 if p.color == chess.BLACK else 384) + (pt * 64) + (sq ^ 56))

    w = (w_indices + [PADDING_IDX] * 32)[:32]
    b = (b_indices + [PADDING_IDX] * 32)[:32]

    if board.turn == chess.WHITE:
        return w, b
    else:
        return b, w


def classify_phase(board):
    """Mesma lógica do gerador de dataset."""
    pieces = board.piece_map().values()
    queens = sum(1 for p in pieces if p.piece_type == chess.QUEEN)
    minors = sum(1 for p in pieces if p.piece_type in (chess.BISHOP, chess.KNIGHT))
    rooks = sum(1 for p in pieces if p.piece_type == chess.ROOK)
    total_material = queens * 9 + rooks * 5 + minors * 3
    if total_material > 40:
        return "abertura"
    elif total_material > 14:
        return "meio_jogo"
    else:
        return "final"


def eval_batch(model, batch_stm, batch_nstm, device):
    """Avalia um batch de posições. Retorna lista de evals em centipeões (cp)."""
    stm_t = torch.tensor(batch_stm, dtype=torch.long, device=device)
    nstm_t = torch.tensor(batch_nstm, dtype=torch.long, device=device)
    with torch.no_grad():
        # O modelo retorna valor em "peões" (target/100). Multiplica por 100 para cp.
        out = model(stm_t, nstm_t).squeeze(-1)
    return (out * 100).cpu().numpy().tolist()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--epd", required=True, help="Arquivo .epd com FEN ; eval X")
    parser.add_argument("--checkpoint", required=True, help="Checkpoint .pt do PyTorch")
    parser.add_argument("--output", default="analise_erros.csv", help="CSV de saída")
    parser.add_argument("--top", type=int, default=50, help="N posições com maior erro para listar")
    parser.add_argument("--batch", type=int, default=2048, help="Tamanho do batch de inferência")
    parser.add_argument("--limite-erro-cp", type=int, default=200, help="Erro mínimo (cp) para contar como 'erro grande'")
    args = parser.parse_args()

    if not os.path.exists(args.epd):
        print(f"Arquivo não encontrado: {args.epd}")
        sys.exit(1)
    if not os.path.exists(args.checkpoint):
        print(f"Checkpoint não encontrado: {args.checkpoint}")
        sys.exit(1)

    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}")

    # Carrega modelo
    print("Carregando modelo...")
    model = FastNet().to(device)
    checkpoint = torch.load(args.checkpoint, map_location="cpu")
    model.load_state_dict(checkpoint)
    model.eval()
    del checkpoint
    torch.cuda.empty_cache() if device.type == "cuda" else None
    print("Modelo pronto.")

    # Lê o EPD
    print(f"Lendo {args.epd}...")
    posicoes = []  # lista de dicts com fen, eval_ref, phase
    with open(args.epd, "r") as f:
        for line in tqdm(f, desc="Lendo EPD"):
            line = line.strip()
            if not line:
                continue
            try:
                parts = line.split(";")
                if len(parts) < 2:
                    continue
                fen = parts[0].strip()
                score_ref = int(parts[1].split()[1])
                board = chess.Board(fen)
                phase = classify_phase(board)
                indices = get_indices(fen)
                if indices is None:
                    continue
                stm_idx, nstm_idx = indices
                posicoes.append({
                    "fen": fen,
                    "eval_ref": score_ref,
                    "phase": phase,
                    "stm": stm_idx,
                    "nstm": nstm_idx,
                    "eval_rede": None,
                    "erro": None,
                })
            except Exception:
                continue
    print(f"Posições válidas: {len(posicoes):,}")

    if not posicoes:
        print("Nenhuma posição válida. Abortando.")
        sys.exit(1)

    # Inferência em batch
    print("Avaliando com a rede...")
    for start in tqdm(range(0, len(posicoes), args.batch), desc="Inferência"):
        end = min(start + args.batch, len(posicoes))
        batch = posicoes[start:end]
        batch_stm = [p["stm"] for p in batch]
        batch_nstm = [p["nstm"] for p in batch]
        evals = eval_batch(model, batch_stm, batch_nstm, device)
        for p, ev in zip(batch, evals):
            p["eval_rede"] = ev
            p["erro"] = ev - p["eval_ref"]  # erro assinado: positivo = rede superestima

    # --- ANÁLISE ---
    print("\n" + "=" * 70)
    print("ANÁLISE DE ERRO")
    print("=" * 70)

    n = len(posicoes)
    erros_abs = [abs(p["erro"]) for p in posicoes]
    mae = sum(erros_abs) / n
    rmse = math.sqrt(sum(p["erro"] ** 2 for p in posicoes) / n)
    viés = sum(p["erro"] for p in posicoes) / n  # positivo = rede superestima em média

    print(f"\nEstatísticas globais ({n:,} posições):")
    print(f"  MAE  (erro absoluto médio): {mae:.1f} cp")
    print(f"  RMSE (raiz do erro quadrático médio): {rmse:.1f} cp")
    print(f"  Viés (rede - referência): {viés:+.1f} cp  (>0 = superestima)")
    print(f"  Mediana do erro absoluto: {sorted(erros_abs)[n // 2]:.1f} cp")
    print(f"  Percentil 90 do erro absoluto: {sorted(erros_abs)[int(n * 0.9)]:.1f} cp")
    print(f"  Percentil 99 do erro absoluto: {sorted(erros_abs)[int(n * 0.99)]:.1f} cp")

    # Por fase
    print("\nPor fase:")
    por_fase = defaultdict(list)
    for p in posicoes:
        por_fase[p["phase"]].append(p)

    for fase in ["abertura", "meio_jogo", "final"]:
        grupo = por_fase.get(fase, [])
        if not grupo:
            continue
        g_mae = sum(abs(p["erro"]) for p in grupo) / len(grupo)
        g_vies = sum(p["erro"] for p in grupo) / len(grupo)
        g_grandes = sum(1 for p in grupo if abs(p["erro"]) > args.limite_erro_cp)
        pct = 100 * g_grandes / len(grupo)
        print(f"  {fase:10s}: n={len(grupo):6,}  MAE={g_mae:6.1f} cp  "
              f"viés={g_vies:+6.1f} cp  erros>{args.limite_erro_cp}cp: {g_grandes} ({pct:.1f}%)")

    # Por faixa de eval de referência
    print("\nPor faixa de eval de referência (Stockfish):")
    faixas = [
        ("|eval| < 50 (equilibrado)", lambda e: abs(e) < 50),
        ("50 <= |eval| < 200", lambda e: 50 <= abs(e) < 200),
        ("200 <= |eval| < 500", lambda e: 200 <= abs(e) < 500),
        ("500 <= |eval| < 1000", lambda e: 500 <= abs(e) < 1000),
        ("|eval| >= 1000 (decisivo)", lambda e: abs(e) >= 1000),
    ]
    for nome, cond in faixas:
        grupo = [p for p in posicoes if cond(p["eval_ref"])]
        if not grupo:
            continue
        g_mae = sum(abs(p["erro"]) for p in grupo) / len(grupo)
        g_vies = sum(p["erro"] for p in grupo) / len(grupo)
        print(f"  {nome:35s}: n={len(grupo):6,}  MAE={g_mae:6.1f} cp  viés={g_vies:+6.1f} cp")

    # Top N maiores erros
    print(f"\nTop {args.top} posições com maior erro absoluto:")
    top = sorted(posicoes, key=lambda p: abs(p["erro"]), reverse=True)[:args.top]
    for i, p in enumerate(top, 1):
        print(f"  [{i:3d}] erro={p['erro']:+8.1f} cp | ref={p['eval_ref']:+6d} | "
              f"rede={p['eval_rede']:+8.1f} | {p['phase']:10s} | {p['fen']}")

    # --- CSV ---
    print(f"\nSalvando CSV em {args.output}...")
    with open(args.output, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["fen", "phase", "eval_ref", "eval_rede", "erro"])
        for p in posicoes:
            writer.writerow([p["fen"], p["phase"], p["eval_ref"],
                             f"{p['eval_rede']:.2f}", f"{p['erro']:.2f}"])
    print("Concluído.")

    # --- RECOMENDAÇÃO AUTOMÁTICA ---
    print("\n" + "=" * 70)
    print("RECOMENDAÇÃO BASEADA NA ANÁLISE")
    print("=" * 70)
    for fase in ["abertura", "meio_jogo", "final"]:
        grupo = por_fase.get(fase, [])
        if not grupo:
            continue
        g_mae = sum(abs(p["erro"]) for p in grupo) / len(grupo)
        if g_mae > 150:
            print(f"  ⚠️  {fase}: MAE alto ({g_mae:.0f} cp). Considere fine-tuning específico.")
        elif g_mae > 100:
            print(f"  ⚡ {fase}: MAE moderado ({g_mae:.0f} cp). Monitorar.")
        else:
            print(f"  ✅ {fase}: MAE baixo ({g_mae:.0f} cp). OK.")


if __name__ == "__main__":
    main()