# Linha do Tempo & Linhagem das Redes NNUE — BarbaBranca

## Resumo Comparativo

| Versão | Arquitetura | Dataset Origem | Script de Treino | MAE Validação | Benchmark Motor / Elo |
|---|---|---|---|---|---|
| `Vcolab3.0.5` | 49152 → 256 CReLU | Datasets iniciais v3 | — | — | Tática/agressiva; fraca em 1m+0 |
| `Vcolab3.3.1` | 49152 → 256 CReLU (`kScale=90`) | Datasets v3 | — | — | Boa em aberturas e finais (mate B+N) |
| `Vcolab0.0.27/28` | 49152 → 1024 CReLU | Datasets 1024 iniciais | — | — | Vitórias vs Dragon 4.6; empates em finais |
| `Vcolab0.0.42` | 49152 → 1024 CReLU | — | — | — | Melhor rede até 20/10/2026 |
| `Vcolab0.0.43` | 49152 → 1024 CReLU | `349653` + `704314` (5M stm) | — | 1611 (bench) | 22-74-4 vs Ruffian 1.0.5 |
| `Vcolab0.0.5.2.1` | 49152 → 1024 CReLU | + `1104346` + `dataset_mestre_25.5M` | — | 1482 (bench) | 27-55-18 vs Ruffian 1.0.5 |
| `Vcolab2.1.10` | 49152 → 1024 CReLU | — | — | — | Melhor rede até 31/10/2026 |
| `barba_branca_v6_fac` | 49152 → 1024 CReLU (Factorizer 768) | `dataset_completo_v4.bin` (29,26M) | `treinar_colab_barba_branca_v6.py` | **98,05 cp** (501k) | Bench **913**; **-26,7 Elo** vs Ruffian |
| `v6_fac1.0` (C++ stack) | Mesma `v6_fac.nnue` | `dataset_completo_v4.bin` | — | 98,05 cp | **+275 Elo** sobre Ruffian 1.0.5 |
| `v6_fac1.1` (Opção A) | Mesma `v6_fac.nnue` | `dataset_completo_v4.bin` | — | 98,05 cp | **+235,4** vs `1.0`; **+211,5** vs Spike 1.4; **-137,0** vs SF 3150 |
| `v6_fac1.2` (Multi-Core + Standalone) | Mesma `v6_fac.nnue` (embutida) | `dataset_completo_v4.bin` | — | 98,05 cp | Kiwipete `Threads=4`: **depth 16** em 2,65s (**~2,0 MNPS**) | 
---

## Fichas Técnicas por Versão

### `barba_branca_v6_fac.nnue` (23/11/2026) + Motor `v6_fac1.1` (25/11/2026)
- **Arquivo:** `Melhores_Redes/1024_Neuronios/barba_branca_v6_fac.nnue`
- **Arquitetura:** HalfKP `49152 -> 1024` (CReLU `[0, 637]`), `QA=255`, `QB=64`, `Scale=100`, Feature Factorizer (`ft_global 768 + ft 49152`).
- **Datasets que deram origem:**
  1. `dataset_unificado.epd` (31,84M pos, c/ 3,24M aberturas únicas do 2º ao 9º lance)
  2. `dataset_Finais_6.5M.epd` (amostra 1,5M limpa e validada em STM)
  3. Unificação via `scripts/dados/juntar_finais_seguro.py` → `dataset_completo.epd` (33.344.260 pos)
  4. Conversão via `scripts/dados/converter_para_binario_v4.py` (com zeros preservados: 1,71M, balanceado e shuffle global) → `dataset_completo_v4.bin` (**29.260.248 posições**).
- **Treino:** `scripts/treino/treinar_colab_barba_branca_v6.py` — 10 épocas, batch 32768, AdamW (`bucket_decay=1e-4`), Cosine LR `1e-3 -> 1e-5`, Loss `0.85 * WDL_MSE + 0.15 * SmoothL1`, exportação com `np.round()`.
- **Validação (`validador_novo`, 501.175 pos):** MAE Global **98,05 cp** (`mj_eq: 59,75/59,41`, `fin_eq: 75,61/74,51`, viés `-20,08 cp`).
- **Matches com motor `v6_fac1.1` (tc=10+0.1):**
  - vs `BarbaBranca_v6_fac1.0`: **61 - 2 - 37** (`+235,4 ± 56,4 Elo`)
  - vs `Spike 1.4`: **210 - 47 - 43** (`+211,5 ± 42,1 Elo`)
  - vs `Stockfish UCI_Elo=3150`: **33 - 108 - 59** (`-137,0 ± 42,3 Elo`, 0 derrotas por tempo)

---

### Modelo para Copiar nas Próximas Redes (`v7`, `v8`...)
- **Arquivo:** `Melhores_Redes/...`
- **Arquitetura:** ...
- **Datasets de origem:** ...
- **Script de preparação/treino:** ...
- **Hiperparâmetros:** épocas, batch, lr, loss...
- **Validação:** MAE Global / por camada...
- **Matches (tc=10+0.1):** placar e Elo...


### Motor `v6_fac1.2` — Standalone + Lazy SMP (26/11/2026)
- **Novidades C++:** NNUE `v6_fac` embutida no `.exe` (RCDATA), TT Lockless XOR 16 bytes, Lazy SMP (`Threads` 1..64), opções UCI (`Hash`, `Threads`, `Clear Hash`, `Move Overhead`, `EvalFile`) e bateria temática de 59 FENs (`--test` / `test`).
- **Benchmark Kiwipete (`go movetime 3000`, TT fria):**
  - `Threads = 4`, `Hash = 128`: **depth 16** em `2.651 ms` (`5.274.419` nós | **`~1,99 MNPS`** | `hashfull 49`).

