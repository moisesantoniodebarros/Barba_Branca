"""
analisar_erros2.py

Versão corrigida do analisar_erros.py:
  - Descarta mates (|eval| >= 10000 ou "mate N") por padrão.
  - classifica fase como "mate" quando aplicável (não abertura/meio-jogo/final).
  - Parser robusto para "eval N", "mate N", "score cp N", "score mate N".
  - Top N separa mates de posições normais.
  - --incluir-mates para manter os mates na análise (relatório com fase "mate").

Uso:
  python analisar_erros2.py \
    --epd dataset_analise_erro.epd \
    --checkpoint barba_branca_Vcolab0.0.5.2.1.nnue.pt \
    --output analise_erros.csv \
    --top 20

  # Para incluir mates (fase "mate" no relatório):
  python analisar_erros2.py \
    --epd dataset_analise_erro.epd \
    --checkpoint barba_branca_do_zero_v2.nnue.pt \
    --output analise_erros.csv \
    --top 20 --incluir-mates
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

MATE_THRESHOLD = 10000  # |eval| >= 10000 é mate (convenção do gerador)


class FastNet(nn.Module):
    """Mesma arquitetura do treinador."""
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
    """Retorna (indices_stm, indices_nstm) — mesmo formato do converter_para_binario."""
    board = chess.Board(fen)
    w_indices, b_indices = [], []
    k_w, k_b = board.king(chess.WHITE), board.king(chess.BLACK)
    if k_w is None or k_b is None:
        return None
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


def classify_phase(board, score_ref=None):
    """
    Se score_ref indica mate (|score_ref| >= MATE_THRESHOLD), retorna "mate".
    Senão, classifica por material (idêntico ao analisar_erros.py).
    """
    if score_ref is not None and abs(score_ref) >= MATE_THRESHOLD:
        return "mate"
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


def parse_eval_field(parts):
    """
    Extrai (score_ref, is_mate) de parts[1].
    Formatos aceitos:
      "eval 1180"         -> (1180, False)
      "eval -320"         -> (-320, False)
      "mate 3"            -> (MATE_THRESHOLD, True)  [positivo: mate a favor de quem tem o turno? Não.]
      "mate -2"           -> (-MATE_THRESHOLD, True)
      "score cp 1180"     -> (1180, False)
      "score mate 3"      -> (MATE_THRESHOLD, True)
    Retorna (score_ref, is_mate). Se não reconhecer, retorna (None, False).
    """
    if len(parts) < 2:
        return None, False
    s = parts[1].strip().lower()
    tokens = s.split()

    if not tokens:
        return None, False

    # "eval N" ou "score cp N"
    if tokens[0] == "eval" and len(tokens) >= 2:
        try:
            return int(tokens[1]), False
        except ValueError:
            return None, False
    if tokens[0] == "score" and len(tokens) >= 3:
        if tokens[1] == "cp":
            try:
                return int(tokens[2]), False
            except ValueError:
                return None, False
        if tokens[1] == "mate":
            try:
                n = int(tokens[2])
                return (MATE_THRESHOLD if n >= 0 else -MATE_THRESHOLD), True
            except ValueError:
                return None, False

    # "mate N" direto
    if tokens[0] == "mate" and len(tokens) >= 2:
        try:
            n = int(tokens[1])
            return (MATE_THRESHOLD if n >= 0 else -MATE_THRESHOLD), True
        except ValueError:
            return None, False

    # fallback: tenta int direto (formato antigo "eval N" sem prefixo)
    try:
        return int(tokens[-1]), False
    except ValueError:
        return None, False


def eval_batch(model, batch_stm, batch_nstm, device):
    """Avalia um batch. Retorna lista de evals em cp."""
    stm_t = torch.tensor(batch_stm, dtype=torch.long, device=device)
    nstm_t = torch.tensor(batch_nstm, dtype=torch.long, device=device)
    with torch.no_grad():
        out = model(stm_t, nstm_t).squeeze(-1)
    return (out * 100).cpu().numpy().tolist()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--epd", required=True, help="Arquivo .epd com FEN ; eval N / mate N")
    parser.add_argument("--checkpoint", required=True, help="Checkpoint .pt do PyTorch")
    parser.add_argument("--output", default="analise_erros.csv", help="CSV de saída")
    parser.add_argument("--top", type=int, default=20, help="N posições com maior erro para listar")
    parser.add_argument("--batch", type=int, default=2048, help="Batch de inferência")
    parser.add_argument("--limite-erro-cp", type=int, default=200,
                        help="Erro mínimo (cp) para contar como 'erro grande'")
    parser.add_argument("--incluir-mates", action="store_true",
                        help="Inclui mates na análise (fase 'mate'). "
                             "Default: descarta mates.")
    args = parser.parse_args()

    if not os.path.exists(args.epd):
        print(f"Arquivo não encontrado: {args.epd}")
        sys.exit(1)
    if not os.path.exists(args.checkpoint):
        print(f"Checkpoint não encontrado: {args.checkpoint}")
        sys.exit(1)

    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}", flush=True)

    # Carrega modelo
    print("Carregando modelo...", flush=True)
    model = FastNet().to(device)
    checkpoint = torch.load(args.checkpoint, map_location="cpu")
    model.load_state_dict(checkpoint)
    model.eval()
    del checkpoint
    torch.cuda.empty_cache() if device.type == "cuda" else None
    print("Modelo pronto.", flush=True)

    # Lê o EPD
    print(f"Lendo {args.epd}...", flush=True)
    posicoes = []
    n_descartados_mate = 0
    n_descartados_invalido = 0

    with open(args.epd, "r", encoding="utf-8", errors="ignore") as f:
        for line in tqdm(f, desc="Lendo EPD"):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            try:
                parts = line.split(";")
                if len(parts) < 2:
                    n_descartados_invalido += 1
                    continue
                fen = parts[0].strip()
                score_ref, is_mate = parse_eval_field(parts)
                if score_ref is None:
                    n_descartados_invalido += 1
                    continue
                if is_mate or abs(score_ref) >= MATE_THRESHOLD:
                    if not args.incluir_mates:
                        n_descartados_mate += 1
                        continue
                board = chess.Board(fen)
                phase = classify_phase(board, score_ref)
                indices = get_indices(fen)
                if indices is None:
                    n_descartados_invalido += 1
                    continue
                stm_idx, nstm_idx = indices
                posicoes.append({
                    "fen": fen,
                    "eval_ref": score_ref,
                    "phase": phase,
                    "stm": stm_idx,
                    "nstm": nstm_idx,
                    "is_mate": is_mate or abs(score_ref) >= MATE_THRESHOLD,
                    "eval_rede": None,
                    "erro": None,
                })
            except Exception:
                n_descartados_invalido += 1
                continue

    print(
        f"Posições válidas: {len(posicoes):,} | "
        f"descartados: mate={n_descartados_mate:,} inválido={n_descartados_invalido:,}",
        flush=True
    )
    if not posicoes:
        print("Nenhuma posição válida. Abortando.")
        sys.exit(1)

    # Inferência em batch
    print("Avaliando com a rede...", flush=True)
    for start in tqdm(range(0, len(posicoes), args.batch), desc="Inferência"):
        end = min(start + args.batch, len(posicoes))
        batch = posicoes[start:end]
        batch_stm = [p["stm"] for p in batch]
        batch_nstm = [p["nstm"] for p in batch]
        evals = eval_batch(model, batch_stm, batch_nstm, device)
        for p, ev in zip(batch, evals):
            p["eval_rede"] = ev
            p["erro"] = ev - p["eval_ref"]

    # --- ANÁLISE ---
    print("\n" + "=" * 70)
    print("ANÁLISE DE ERRO")
    print("=" * 70)

    n = len(posicoes)
    erros_abs = [abs(p["erro"]) for p in posicoes]
    mae = sum(erros_abs) / n
    rmse = math.sqrt(sum(p["erro"] ** 2 for p in posicoes) / n)
    vies = sum(p["erro"] for p in posicoes) / n

    print(f"\nEstatísticas globais ({n:,} posições):")
    print(f"  MAE  (erro absoluto médio): {mae:.1f} cp")
    print(f"  RMSE (raiz do erro quadrático médio): {rmse:.1f} cp")
    print(f"  Viés (rede - referência): {vies:+.1f} cp  (>0 = superestima)")
    print(f"  Mediana do erro absoluto: {sorted(erros_abs)[n // 2]:.1f} cp")
    print(f"  Percentil 90 do erro absoluto: {sorted(erros_abs)[int(n * 0.9)]:.1f} cp")
    print(f"  Percentil 99 do erro absoluto: {sorted(erros_abs)[int(n * 0.99)]:.1f} cp")

    # Por fase (inclui "mate" se --incluir-mates)
    print("\nPor fase:")
    por_fase = defaultdict(list)
    for p in posicoes:
        por_fase[p["phase"]].append(p)

    fases_ordem = ["abertura", "meio_jogo", "final"]
    if args.incluir_mates:
        fases_ordem.append("mate")

    for fase in fases_ordem:
        grupo = por_fase.get(fase, [])
        if not grupo:
            continue
        g_mae = sum(abs(p["erro"]) for p in grupo) / len(grupo)
        g_vies = sum(p["erro"] for p in grupo) / len(grupo)
        g_grandes = sum(1 for p in grupo if abs(p["erro"]) > args.limite_erro_cp)
        pct = 100 * g_grandes / len(grupo)
        print(f"  {fase:10s}: n={len(grupo):6,}  MAE={g_mae:6.1f} cp  "
              f"viés={g_vies:+6.1f} cp  erros>{args.limite_erro_cp}cp: {g_grandes} ({pct:.1f}%)")

    # Por faixa de eval de referência (só posições não-mate)
    nao_mate = [p for p in posicoes if not p["is_mate"]]
    if nao_mate:
        print("\nPor faixa de eval de referência (Stockfish, só não-mate):")
        faixas = [
            ("|eval| < 50 (equilibrado)", lambda e: abs(e) < 50),
            ("50 <= |eval| < 200", lambda e: 50 <= abs(e) < 200),
            ("200 <= |eval| < 500", lambda e: 200 <= abs(e) < 500),
            ("500 <= |eval| < 1000", lambda e: 500 <= abs(e) < 1000),
            ("|eval| >= 1000 (decisivo)", lambda e: abs(e) >= 1000),
        ]
        for nome, cond in faixas:
            grupo = [p for p in nao_mate if cond(p["eval_ref"])]
            if not grupo:
                continue
            g_mae = sum(abs(p["erro"]) for p in grupo) / len(grupo)
            g_vies = sum(p["erro"] for p in grupo) / len(grupo)
            print(f"  {nome:35s}: n={len(grupo):6,}  MAE={g_mae:6.1f} cp  viés={g_vies:+6.1f} cp")

    # Top N — separado em mate e não-mate
    print(f"\nTop {args.top} posições com maior erro absoluto (NÃO-MATE):")
    top_nm = sorted([p for p in posicoes if not p["is_mate"]],
                    key=lambda p: abs(p["erro"]), reverse=True)[:args.top]
    for i, p in enumerate(top_nm, 1):
        print(f"  [{i:3d}] erro={p['erro']:+8.1f} cp | ref={p['eval_ref']:+6d} | "
              f"rede={p['eval_rede']:+8.1f} | {p['phase']:10s} | {p['fen']}")

    if args.incluir_mates:
        mates = [p for p in posicoes if p["is_mate"]]
        if mates:
            print(f"\nTop {args.top} posições com maior erro absoluto (MATE):")
            top_m = sorted(mates, key=lambda p: abs(p["erro"]), reverse=True)[:args.top]
            for i, p in enumerate(top_m, 1):
                print(f"  [{i:3d}] erro={p['erro']:+8.1f} cp | ref={p['eval_ref']:+6d} | "
                      f"rede={p['eval_rede']:+8.1f} | mate       | {p['fen']}")

    # --- CSV ---
    print(f"\nSalvando CSV em {args.output}...", flush=True)
    with open(args.output, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["fen", "phase", "is_mate", "eval_ref", "eval_rede", "erro"])
        for p in posicoes:
            writer.writerow([p["fen"], p["phase"], int(p["is_mate"]),
                             p["eval_ref"], f"{p['eval_rede']:.2f}", f"{p['erro']:.2f}"])
    print("Concluído.", flush=True)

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