import argparse
import math
import time
import numpy as np
import torch
import torch.nn as nn
from tqdm.auto import tqdm

# --- CONFIGURAÇÃO NNUE BARBA BRANCA ---
INPUT_SIZE = 49152
HIDDEN_SIZE = 1024
PADDING_IDX = 49152


class FastNet(nn.Module):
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


def carregar_modelo(caminho_pt, device):
    print(f"Carregando checkpoint: {caminho_pt}...", flush=True)
    model = FastNet().to(device)
    checkpoint = torch.load(caminho_pt, map_location="cpu")
    model.load_state_dict(checkpoint)
    model.eval()
    del checkpoint
    return model


def main():
    parser = argparse.ArgumentParser(description="Diagnóstico Segmentado de Redes NNUE")
    parser.add_argument("--dataset", required=True, help="Arquivo .bin para testar (ex: dataset_validar__stm.bin)")
    parser.add_argument("--net1", required=True, help="Checkpoint da Rede Anterior (ex: barba_branca_Vcolab0.0.3.nnue.pt)")
    parser.add_argument("--net2", required=True, help="Checkpoint da Nova Rede (ex: barba_branca_Vcolab0.0.4.nnue.pt)")
    parser.add_argument("--batch", type=int, default=16384)
    parser.add_argument("--max-pos", type=int, default=None, help="Limite de posições a analisar (opcional)")
    args = parser.parse_args()

    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo de teste: {device}", flush=True)

    # 1. Carregar Redes
    m1 = carregar_modelo(args.net1, device)
    m2 = carregar_modelo(args.net2, device)

    # 2. Carregar Dados
    print(f"\nCarregando dataset: {args.dataset}...", flush=True)
    try:
        data = torch.load(args.dataset, map_location="cpu", mmap=True)
    except Exception:
        data = torch.load(args.dataset, map_location="cpu")

    stm_all = data["stm"]
    nstm_all = data["nstm"]
    y_all = data["targets"]

    total = len(y_all)
    if args.max_pos and args.max_pos < total:
        total = args.max_pos
    print(f"Analisando {total:,} posições...", flush=True)

    # Métricas acumuladas por fase
    fases = {
        "Finais 3-5 Peças (<= 5)": {"cnt": 0, "err1": 0.0, "err2": 0.0, "vitorias_net2": 0, "sinal_sf_1": 0, "sinal_sf_2": 0},
        "Finais Gerais (6 a 10)":   {"cnt": 0, "err1": 0.0, "err2": 0.0, "vitorias_net2": 0, "sinal_sf_1": 0, "sinal_sf_2": 0},
        "Meio-Jogo (11 a 25)":     {"cnt": 0, "err1": 0.0, "err2": 0.0, "vitorias_net2": 0, "sinal_sf_1": 0, "sinal_sf_2": 0},
        "Abertura (>= 26)":        {"cnt": 0, "err1": 0.0, "err2": 0.0, "vitorias_net2": 0, "sinal_sf_1": 0, "sinal_sf_2": 0},
    }

    t0 = time.time()
    with torch.no_grad():
        for start in tqdm(range(0, total, args.batch), desc="Diagnosticando", dynamic_ncols=True):
            end = min(start + args.batch, total)

            stm_b = stm_all[start:end].to(device).long()
            nstm_b = nstm_all[start:end].to(device).long()
            y_b = y_all[start:end].to(device).float().reshape(-1, 1)

            # Contagem de peças ativas por posição (HalfKP padding)
            pecas = (stm_b != PADDING_IDX).sum(dim=1).cpu().numpy()

            p1 = m1(stm_b, nstm_b)
            p2 = m2(stm_b, nstm_b)

            e1 = torch.abs(p1 - y_b).cpu().numpy().flatten()
            e2 = torch.abs(p2 - y_b).cpu().numpy().flatten()
            y_cpu = y_b.cpu().numpy().flatten()
            p1_cpu = p1.cpu().numpy().flatten()
            p2_cpu = p2.cpu().numpy().flatten()

            for i in range(len(pecas)):
                np_i = pecas[i]
                if np_i <= 5:
                    cat = "Finais 3-5 Peças (<= 5)"
                elif np_i <= 10:
                    cat = "Finais Gerais (6 a 10)"
                elif np_i <= 25:
                    cat = "Meio-Jogo (11 a 25)"
                else:
                    cat = "Abertura (>= 26)"

                fases[cat]["cnt"] += 1
                fases[cat]["err1"] += e1[i]
                fases[cat]["err2"] += e2[i]
                if e2[i] < e1[i]:
                    fases[cat]["vitorias_net2"] += 1

                # Concordância de sinal com o Stockfish (quem está melhor)
                sf_sign = np.sign(y_cpu[i])
                if np.sign(p1_cpu[i]) == sf_sign:
                    fases[cat]["sinal_sf_1"] += 1
                if np.sign(p2_cpu[i]) == sf_sign:
                    fases[cat]["sinal_sf_2"] += 1

    tempo_total = time.time() - t0
    print(f"\nDiagnóstico finalizado em {tempo_total:.1f}s!\n", flush=True)

    # Exibição dos resultados em tabela formatada
    header = (
        f"{'Fase do Tabuleiro':<26} | {'Amostras':>9} | "
        f"{'MAE Net1':>9} | {'MAE Net2':>9} | {'Diferença':>11} | {'Net2 Melhor?':>13}"
    )
    largura = len(header)
    print("=" * largura)
    print(f"{'RELATÓRIO COMPARATIVO DE PRECISÃO (distância em centipeões vs SF17)':^{largura}}")
    print("=" * largura)
    print(header)
    print("-" * largura)

    tot_amostras = 0
    tot_err1 = 0.0
    tot_err2 = 0.0
    tot_vitorias_2 = 0

    for cat, dados in fases.items():
        c = dados["cnt"]
        if c == 0:
            continue
        tot_amostras += c
        tot_err1 += dados["err1"]
        tot_err2 += dados["err2"]
        tot_vitorias_2 += dados["vitorias_net2"]

        mae1 = (dados["err1"] / c) * 100
        mae2 = (dados["err2"] / c) * 100
        diff = mae2 - mae1
        venceu_pct = (dados["vitorias_net2"] / c) * 100

        print(
            f"{cat:<26} | {c:>9,d} | "
            f"{mae1:>7.2f} cp | {mae2:>7.2f} cp | {diff:>+9.2f} cp | "
            f"{venceu_pct:>6.1f}% dos lances"
        )

    print("-" * largura)
    geral_mae1 = (tot_err1 / tot_amostras) * 100
    geral_mae2 = (tot_err2 / tot_amostras) * 100
    geral_diff = geral_mae2 - geral_mae1
    geral_venceu = (tot_vitorias_2 / tot_amostras) * 100

    print(
        f"{'TOTAL GERAL':<26} | {tot_amostras:>9,d} | "
        f"{geral_mae1:>7.2f} cp | {geral_mae2:>7.2f} cp | {geral_diff:>+9.2f} cp | "
        f"{geral_venceu:>6.1f}% dos lances"
    )
    print("=" * largura)

    print("\n🔍 LEITURA RÁPIDA DOS RESULTADOS:")
    if geral_mae2 < geral_mae1:
        print(f"✅ A nova rede (Net2) reduziu o erro médio global em {abs(geral_diff):.2f} centipeões.")
    else:
        print(f"⚠️ A nova rede (Net2) teve oscilação de {geral_diff:+.2f} cp em relação à anterior.")

    if geral_venceu > 50.0:
        print(f"✅ Em {geral_venceu:.1f}% das posições do teste, a nova rede avaliou mais próximo do Stockfish do que a rede anterior.")
    else:
        print(f"⚠️ A rede anterior foi mais precisa em {100.0 - geral_venceu:.1f}% das posições.")


if __name__ == "__main__":
    main()