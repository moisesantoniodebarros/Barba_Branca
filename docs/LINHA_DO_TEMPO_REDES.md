# Linha do Tempo & Linhagem das Redes NNUE — BarbaBranca

## Resumo Comparativo (Gerações v3 → v7.2)

| Versão | Arquitetura | Dataset Origem | Script de Treino | MAE Validação | Benchmark Motor / Elo |
|---|---|---|---|---|---|
| `Vcolab3.0.5` | 49152 → 256 CReLU (`0x77332211`) | Datasets iniciais v3 | — | — | Tática/agressiva; fraca em 1m+0 |
| `Vcolab3.3.1` | 49152 → 256 CReLU (`kScale=90`) | Datasets v3 | — | — | Boa em aberturas e finais (mate B+N) |
| `Vcolab0.0.27/28` | 49152 → 1024 CReLU (`0x77332211`) | Datasets 1024 iniciais | — | — | Vitórias vs Dragon 4.6; empates em finais |
| `Vcolab0.0.42` | 49152 → 1024 CReLU (`0x77332211`) | — | — | 1652 (bench) | Melhor rede até 20/10/2026 |
| `Vcolab0.0.43` | 49152 → 1024 CReLU (`0x77332211`) | `349653` + `704314` (5M stm) | — | 1611 (bench) | 22-74-4 vs Ruffian 1.0.5 |
| `Vcolab0.0.5.2.1` | 49152 → 1024 CReLU (`0x77332211`) | + `1104346` + `dataset_mestre_25.5M` | — | 1482 (bench) | 27-55-18 vs Ruffian 1.0.5 |
| `Vcolab2.1.10` | 49152 → 1024 CReLU (`0x77332211`) | — | — | — | Melhor rede até 31/10/2026 |
| `barba_branca_v6_fac` | 49152 → 1024 CReLU (Factorizer 768) | `dataset_completo_v4.bin` (29,26M) | `treinar_colab_barba_branca_v6.py` | **98,05 cp** (501k) | Bench **913**; **-26,7 Elo** vs Ruffian |
| `v6_fac1.0` (C++ stack) | Mesma `v6_fac.nnue` | `dataset_completo_v4.bin` | — | 98,05 cp | **+275 Elo** sobre Ruffian 1.0.5 |
| `v6_fac1.1` (Opção A) | Mesma `v6_fac.nnue` | `dataset_completo_v4.bin` | — | 98,05 cp | **+235,4** vs `1.0`; **+211,5** vs Spike 1.4; **-137,0** vs SF 3150 |
| `v6_fac1.2` (Multi-Core + Standalone) | Mesma `v6_fac.nnue` (embutida) | `dataset_completo_v4.bin` | — | 98,05 cp | Kiwipete `Threads=4`: **depth 16** em 2,65s (**~2,0 MNPS**); **2498** Lichess Blitz (Ref.) |
| `v7_1024_c_best` | 49152 (+768) → 1024x2 SCReLU → 4 buckets | `dataset_completo_v4.bin` (29,26M) | `treinar_colab_barba_branca_v7.py` | — | **+42,2 ± 44,5** vs `v6_fac1.2` (`~2540`) — Base limpa |
| `v7_1024_e2_best` | 49152 (+768) → 1024x2 SCReLU → 4 buckets | `v4` → `dataset_unificado_v5_stm_bal.bin` (56,01M) | `treinar_colab_barba_branca_v7.py` | — | **+110,1 ± 29,2** vs `v6_fac1.2` (`~2608`) |
| **`v7_1024_f6_best` (`v7.0`)** | 49152 (+768) → 1024x2 SCReLU → 4 buckets (fatorizada) | `v4` → `v5` → `dataset_Finais_6.5M.bin` (Bucket 0) | `treinar_colab_barba_branca_v7.py` + `treinar_bucket_especifico.py` | **`78,26 cp`** (`SEM_MATE`) / **`91,14 cp`** (`GLOBAL`) | **CAMPEÃ OFICIAL**: Bench **366**; **+105,0 ± 29,2** vs `v6_fac1.2` (`+18,8` vs `e2_best`, **`~2603–2627`**) |
| **`Motor v7.1`** (Busca + Multi-Rede) | Qualquer rede v3..v7 (embutida: `f6_best`) | — | — | `78,26` / `91,14 cp` | **147 - 61 - 292** vs `v7.0` (**+60,4 ± 19,5 Elo**, LOS `100,0%`); Kiwipete depth 14 `503.152` nós (`903 ms`, `557 kNPS`, PV 24 plies) |
| `Motor v7.2` (Passo 3: CorrHist + Stack + `inc=0`) | Mesma `v7_1024_f6_best` (multi-rede) | — | — | `78,26` / `91,14 cp` | `Correction History` 3 tabelas + `st_stack` no heap + modo defensivo `inc == 0` *(em validação)* |

---

## Ranking Consolidado das Redes `v7` (Base: `v6_fac1.2 = 2498` Lichess Blitz)

*(Todas as redes `v7` 1024 abaixo usam arquitetura `49152 (+768) -> 1024x2 -> 4 Output Buckets`, ativação **SCReLU AVX2**, `QA=255`, `QB=256`, `kScale=100`, `kMagic=0x77332213`; matches realizados no `cutechess-cli` com caminho completo em `cmd=`.)*

| Pos. | Rede | Ref. do Match | Placar (`V - D - E`) | Δ Elo vs `v6_fac1.2` | LOS | Status | Rating aprox. |
| :---: | :--- | :---: | :---: | :---: | :---: | :--- | :---: |
| **1º** | **`v7_1024_f6_best`** | **vs `1.2` (300j)**<br>*vs `e2_best` (500j)* | **`126 - 38 - 136`**<br>*`109 - 82 - 309`* | **`+105,0 ± 29,2`**<br>*(+18,8 vs `e2`)* | **`100,0%`**<br>*(`97,5%`)* | **CAMPEÃ OFICIAL** | **`~2603–2627`** |
| **2º** | **`v7_1024_f4_best`** | vs `e2_best` (500j) | `112 - 103 - 285` | *(+6,3 vs `e2`)* | `73,0%` | Empate téc. vs `e2` *(transitória)* | `~2614` |
| **3º** | **`v7_1024_e2_best`** | vs `1.2` (300j) | `128 - 36 - 136` | **`+110,1 ± 29,2`** | `100,0%` | Confirmada (300j) | `~2608` |
| **4º** | **`v7_1024_f_best`** | vs `1.2` (300j) | `136 - 46 - 118` | **`+107,5 ± 31,1`** | `100,0%` | Confirmada (300j) | `~2606` |
| **5º** | **`v7_1024_d_best`** | vs `1.2` (300j) | `122 - 51 - 127` | **`+83,8 ± 30,1`** | `100,0%` | Confirmada (300j) | `~2582` |
| **6º** | **`v7_1024_e_best`** | vs `1.2` (300j) | `120 - 53 - 127` | **`+78,9 ± 30,1`** | `100,0%` | Confirmada (300j) | `~2577` |
| **7º** | **`v7_1024_g_best`** | vs `1.2` (208j) | `70 - 38 - 100` | `+53,9 ± 34,1` | `99,9%` | Parada (208j) | `~2552` |
| **8º** | **`v7_1024_c_best`** | vs `1.2` (124j) | `40 - 25 - 59` | `+42,2 ± 44,5` | `96,9%` | SPRT H1 *(base limpa)* | `~2540` |
| **9º** | **`v7_1024_b`** | vs `1.2` (127j) | `37 - 22 - 68` | `+41,2 ± 41,3` | `97,5%` | SPRT H1 | `~2539` |
| **10º** | **`v7_1024_f`** *(20 ép. finais)* | vs `1.2` (175j) | `59 - 52 - 64` | `+13,9 ± 41,1` | `74,7%` | Parada (`llr -0,57`) | `~2512` |
| **11º** | **`v7_1024`** *(sem fatorização)* | vs `1.2` (129j) | `33 - 39 - 57` | `-16,2 ± 45,0` | `24,0%` | Parada (`llr -1,01`) | `~2482` |
| — | **`f7_b1_best`** *(Bucket 1 sobre `f6`)* | vs `f6_best` | *(inferior em jogo)* | — | — | Descartada (`78,13 cp` val.) | — |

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

### Motor `v6_fac1.2` — Standalone + Lazy SMP (26/11/2026) — Release Pública (`master`, commit `e201529`)
- **Novidades C++:** NNUE `v6_fac` embutida no `.exe` (RCDATA), TT Lockless XOR 16 bytes, Lazy SMP (`Threads` 1..64), opções UCI (`Hash`, `Threads`, `Clear Hash`, `Move Overhead`, `EvalFile`) e bateria temática de 59 FENs (`--test` / `test`).
- **Benchmark Kiwipete (`go movetime 3000`, TT fria):**
  - `Threads = 4`, `Hash = 128`: **depth 16** em `2.651 ms` (`5.274.419` nós | **`~1,99 MNPS`** | `hashfull 49`).
- **Lichess Bot:** Rating referência **2498** Blitz.

---

### `v7_1024_f6_best.nnue` + Motor `v7.0` (09/12/2026) — Base `dev-v7`
- **Arquivo:** `Melhores_Redes/1024_Neuronios/barba_branca_v7_1024_f6_best.nnue` (`Magic = 0x77332213`, `100.681.748` bytes)
- **Arquitetura:** `FastNetFactorizedV7` — HalfKP `49152` (+ `GLOBAL=768` fatorizado) → `1024x2` **SCReLU AVX2** (`v = clamp(acc, 0, 255)`, `v2 = (v*v)>>1`, divisor `8.323.200`) → **4 Output Buckets fatorizados** (`out_base + out_delta[4]`, `output_bias[4]` em `int32_t`). `QA=255`, `QB=256`, `kScale=100`.
  - Buckets (`Tabuleiro.cpp`): `clamp((__popcnt64(todas_pecas_bb) - 2) / 8, 0, NNUE::GetOutputBuckets() - 1)` (`2–9`→0, `10–17`→1, `18–25`→2, `26–32`→3).
- **Datasets que deram origem:**
  1. `dataset_completo_v4.bin` (`29.260.248` pos — base limpa de meio-jogo).
  2. `dataset_unificado_v5.epd` (`3,95 GB`, `63.480.262` pos únicas STM, zero vazamento) → `dataset_unificado_v5_stm_bal.bin` (`56.015.174` pos, `13,56 GiB`, `--balancear-stm --clamp 15.0`).
  3. `dataset_Finais_6.5M.bin` (~`6,50M` pos quase 100% em `Bucket 0`).
- **Scripts de preparo/treino (Colab `AIChess/`):**
  - `treinar_colab_barba_branca_v7.py` (`ft_bias=0.25`, `0.75 * WDL + 0.25 * Huber`, `bucket_decay=5e-4`, `delta_decay=1e-3`, salva `*_best.nnue` pelo menor `SEM_MATE`).
  - `treinar_bucket_especifico.py` (congela FT, `out_base` e os outros 3 buckets; ajusta exclusivamente `out_delta[b]` e `out_bias_delta[b]` com `weight_decay=0`).
- **Receita Campeã (`f6_best`):** Base limpa no `v4` (`c_best`) → ajuste suave no `v5` (`d_best`/`e2_best`, 20 épocas) → ajuste isolado do **`Bucket 0`** no `dataset_Finais_6.5M.bin` com `--lr 8e-2 --min-lr 5e-4` (reduziu viés de finais de `-12/-16 cp` para `-2,9/-4,5 cp`).
- **Validação (`f6_best`):** **`SEM_MATE = 78,26 cp`**, **`GLOBAL = 91,14 cp`**, `Diferença Total = 366`, `max|w1|=570`, `max|w2|=856`. Validada 100% bit a bit (`Espelhamento DIFF=0`, `AVX2 vs Escalar DIFF=0`, `PyTorch == C++`).
- **Novidades C++ da `v7.0`:**
  - `src/Ataques.cpp`: removida busca PRNG em runtime e `new[]` no heap; 128 mágicos exatos em `constexpr u64` + arrays estáticos (`boot` caiu de `1.225–2.106 ms` para `~1–2 ms`, zero `info string` pré-`uci`).
  - Benchmark `v7.0`: Kiwipete `go depth 14` = `975.111` nós (`543–601 kNPS`).
- **Matches & Lichess (`BarbaBrancaBot`):**
  - vs `v6_fac1.2` (300j): **126 - 38 - 136** (`+105,0 ± 29,2 Elo`, LOS `100,0%`).
  - vs `v7_1024_e2_best` (500j): **109 - 82 - 309** (`+18,8 Elo`, LOS `97,5%`).
  - Lichess (`09/12/2026`, `Threads=2`, `Hash=256`): Blitz (`2501`): 37j (**22V - 6E - 9D**, `67,6%`); Rápidas (`2614`): 4j (`0V - 1E - 3D`).

---

### Motor `v7.1` — Busca Avançada + Sistema Multi-Rede (13/12/2026)
- **Rede principal:** `v7_1024_f6_best.nnue` embutida (`BarbaBranca_v7_1024_f6_best.exe`).
- **Novidades C++ (`Busca.h/.cpp`, `UCI.cpp`):**
  - `MovePicker` em estágios (`eh_movimento_legal()` antes de gerar lances + SEE preguiçoso + `Countermove` + ordenação de subpromoções).
  - `quiesce()` com consulta/gravação na TT (`depth=0`) e Delta Pruning; correção de TT fail-low (`LimiteSuperior`) para gravar `alfa` quando há podas (`pruned_any`) e correção de `cut_node` no 1º lance.
  - `eval_stack` + heurística `improving` aplicada em Razoring (`depth <= 2`), RFP (`depth <= 6`), LMP e Futility Pruning (`depth <= 4`) e LMR.
  - Históricos avançados: `Capture History [12][64][6]` e `Continuation History 1-ply/2-ply [12][64][12][64]` aplicados na ordenação, LMR e History Pruning (`depth <= 3`).
  - Extensões e podas: `Singular Extensions + Multi-Cut` (`depth >= 7`), `ProbCut` (`depth >= 5`) e `SEE Pruning` (`depth <= 4`).
  - Controle de tempo adaptativo (`movestogo 38 -> 28` após ply 24 + trava de soft-time em `60%`, `125%` se instável, `100%` em `movetime`).
- **Suporte Multi-Rede (`nnue_format.h`, `Nnue.h/.cpp`, `Tabuleiro.cpp`, `Barba_Branca.cpp`, `scripts/*.ps1`):**
  - Detecção automática das 4 famílias (`0x77332211` 256/1024 CReLU, `0x77332212` 512 SCReLU, `0x77332213` 1024 SCReLU) tanto embutidas quanto via `EvalFile`.
  - Loop AVX2 em blocos de 128 sem branch interno (`if`) em `Nnue.cpp`.
  - Identificação automática da rede em `uci` e geração automática de `Barba_Branca_<versao>.exe` no pós-build (`scripts/pos_build_renomear.ps1`).
- **Benchmarks & Match `v7.1`:**
  - Kiwipete `go depth 14`: Passo 1 `234.118` nós (`597 ms`); Passo 2 **`503.152` nós** em **`903 ms`** (`557 kNPS`, PV de **24 plies**).
  - Match `v7.1` vs `v7.0` (`500` partidas `5+0.1`):
    - Passo 1 (com metade do tempo/lance): `122 - 103 - 275` (`+13,2 ± 20,4 Elo`, LOS `89,7%`).
    - Passo 2 (oficial): **`147 - 61 - 292` (`58,6%`)** → **`+60,4 ± 19,5 Elo`** (`LOS 100,0%`; Brancas `99 - 21 - 130` [`65,6%`], Pretas `48 - 40 - 162` [`51,6%`]).

---

### Motor `v7.2` — Correction History + Blindagem de Stack & `inc=0` (Passo 3 — 13/12/2026)
- **Mesma rede principal:** `v7_1024_f6_best` embutida (compatível com todas as redes v3..v7).
- **Novidades C++ (`Busca.cpp`, `UCI.cpp`):**
  - `Correction History` em 3 tabelas (`pawn_corr`, `wnp_corr`, `bnp_corr`, `16.384` entradas por cor, clamp `±120 cp`) aplicado em `alphabeta()` e `quiesce()` para corrigir vieses sistemáticos de avaliação em finais assimétricos.
  - `EstadoTabuleiro st_stack[MAX_PROFUNDIDADE_BUSCA]` movido para o heap do `SearchWorker` (redução de `~12+ KB/ply` na stack).
  - Ajuste defensivo de tempo em `UCI.cpp` exclusivo para partidas sem incremento (`inc == 0`: `movestogo 42..70` e resposta de `15 ms` abaixo de `2s`).

---

### Modelo para Copiar nas Próximas Redes (`v8`, `v9`...)
- **Arquivo:** `Melhores_Redes/...`
- **Arquitetura:** ...
- **Datasets de origem:** ...
- **Script de preparação/treino:** ...
- **Hiperparâmetros:** épocas, batch, lr, loss...
- **Validação:** MAE Global / por camada...
- **Matches (tc=5+0.1 / 10+0.1):** placar e Elo...