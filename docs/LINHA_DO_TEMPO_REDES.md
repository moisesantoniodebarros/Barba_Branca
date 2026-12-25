# Linha do Tempo & Linhagem das Redes NNUE — BarbaBranca

## Convenção de Nomenclatura (a partir da `v8.5`)
- **Alterações pontuais em C++:** `v8.5`, `v8.6`, `v8.7`...
- **Alterações na rede NNUE:** `rede2`, `rede3`, `rede4`...
- **Nome interno combinado:** `v8.5_1536_rede2` *(ex.: `v8.5_1536_rede2_best`)*
- **Executável Lichess:** `BarbaBranca-v8.5.<N>-win-x64-avx2.exe` *(ex.: `v8.5_1536_rede2` → `BarbaBranca-v8.5.2-win-x64-avx2.exe`; `v8.5_1536_rede4` → `BarbaBranca-v8.5.4-win-x64-avx2.exe`)*

---

## Ranking Geral Consolidado — BarbaBranca *(Mais Forte → Mais Fraca)*

*(Ancorado em **`Barba_Branca_v8.4_1536_rede1_best2.1 = 2658`** [Lichess Blitz]. Os valores da coluna **Elo Relativo** seguem as diferenças medidas em cadeia no `cutechess-cli` `5+0.1`; a coluna **Lichess Real** registra o rating efetivamente atingido no pool do Lichess, que naturalmente comprime um pouco as distâncias em relação ao self-play `5+0.1`.)*

| Pos. | Motor / Rede | Arquitetura / Destaque | Referência (`cutechess-cli`) | Δ Elo vs `v8.4` | Elo Relativo *(Ref. 2658)* | Lichess Real | Status |
| :---: | :--- | :--- | :--- | :---: | :---: | :---: | :--- |
| **1º** | **`v8.5_1536_rede2_best`** *(Ép. 2)* | **`16KB-HM + 1536×2 + 8OB`** *(FT 30M Self-Play Eval+WDL)* | **`102 - 84 - 314` vs `v8.5_rede1`** (`+12,5`, LOS `90,7%`) | **`+12,5`** | **`~2671`** | *a estrear* | **CAMPEÃ ATUAL** (`v8.5.2`) |
| **2º** | **`v8.4_1536_rede1_best2.1`** | `16KB-HM + 1536×2 + 8OB` + *Opening Variety* + Fix SMP `quiesce` | `20 - 16 - 84` vs `v8.3` (`+11,6`, LOS `74,8%`) | **`0,0`** *(Ref.)* | **`2658`** | **`2658`** | **Âncora Oficial** |
| **3º** | **`v8.5_1536_rede1_best2.1`** | Mesma busca UCI da `v8.4` + módulo `Datagen` C++ + Linux | `120 - 98 - 282` vs `v8.5_rede2` (`+15,3`, LOS `93,2%`) | `~0,0` | **`~2658`** | — | Base de teste `v8.5` |
| **4º** | **`v8.5_1536_rede2`** *(Ép. 8)* | `16KB-HM + 1536×2 + 8OB` *(30M Self-Play, leve overfitting)* | `108 - 108 - 284` vs `v8.4` (`0,0`) / `-15,3` vs `v8.5_rede1` | `-7,6` *(média 1000j)* | **`~2650`** | — | Superada pela Época 2 |
| **5º** | **`v8.3_1536_rede1_best2.1`** | Empates Técnicos + *50-Move* + TT Eval + NMP Verif + Hist | `98 - 62 - 340` vs `v8.2` (`+25,1`, LOS `99,8%`) | `-11,6` | **`~2646`** | **`2648`** *(final 2635)* | Validada |
| **6º** | **`v8.2_1536_rede1_best2.1`** | Quiet SEE + Double Ext + LMR `tt_capture` + History Aging | `106 - 61 - 333` vs `v8.1` (`+31,4`, LOS `100,0%`) | `-36,7` | **`~2621`** | `2597`* | Validada *(1,7 MNPS)* |
| **7º** | **`v8.1_1536_rede1_best2.1`** | TT Buckets 4 entradas (64 B) + `tt.prefetch()` | `99 - 85 - 316` vs `v8.0` (`+9,7`, LOS `84,9%`) | `-68,1` | **`~2590`** | — | Validada |
| **8º** | **`v8.0_1536_rede1_best2.1`** | Pilha Circular + Update Fundido AVX2 (`771 kNPS`) | `163 - 70 - 267` vs `v7.2` (`+65,4`, LOS `100,0%`) | `-77,8` | **`~2580`** | **`2624`** *(30j)* | Marco v8.0 |
| **9º** | `v8_1536_ft40m_b0_best` | Lichess HF v1 (40M quietas) + patch Bucket 0 | `61 - 80 - 151` vs `v8.0` (`-22,6`, LOS `5,5%`) | `-100,4` | **`~2558`** | — | Descartada (viés `-55 cp`) |
| **10º** | `v8_1536_rede1_best2` *(pré-pilha)* | 1ª rede `v8` (`16KB-HM + 1536×2 + 8OB`, `495 kNPS`) | `144 - 91 - 265` vs `v7.2` (`+37,0`, LOS `100,0%`) | `-106,2` | **`~2552`** | — | Base pré-Passo A |
| **11º** | `v8_1536_rede1_ft40m` | Lichess HF v1 (40M quietas, sem mates) | `32 - 57 - 110` vs `v8.0` (`-43,9`, LOS `0,4%`) | `-121,7` | **`~2536`** | — | Descartada (`28` mates) |
| **12º** | **`v7.2`** (`v7_1024_f6_best`) | `64KB + 1024×2 SCReLU + 4OB` + Stack Heap + `inc=0` | `91 - 83 - 326` vs `v7.1` (`+5,6`, LOS `72,8%`) | `-143,2` | **`~2515`** | **`2587`** | Campeã da série v7 |
| **13º** | **`v7.1`** (`v7_1024_f6_best`) | MovePicker estágios + ContHist + CapHist + ProbCut + SE | `147 - 61 - 292` vs `v7.0` (`+60,4`, LOS `100,0%`) | `-148,8` | **`~2509`** | **`2536`** | Marco busca v7 |
| **14º** | **`v7.0`** (`v7_1024_f6_best`) | `49152 (+768) → 1024×2 SCReLU → 4OB` + Mágicos `constexpr` | `126 - 38 - 136` vs `v6_fac1.2` (`+105,0`, LOS `100%`) | `-209,2` | **`~2449`** | **`2501`** | Base `dev-v7` |
| **15º** | `v7_1024_e2_best` (`v7.0`) | Mesma `v7.0` (sem patch Bucket 0 de finais) | `82 - 109 - 309` vs `f6_best` (`-18,8`, LOS `2,5%`) | `-228,0` | **`~2430`** | — | Vice-campeã v7 |
| **16º** | `v8_1536_rede1_ft40m_v3` | Lichess HF v3 (sem filtro de capturas) | `17 - 73 - 40` vs `v8.0` (`-160,1`, LOS `0,0%`) | `-237,9` | **`~2420`** | — | Descartada (ruído trocas) |
| **17º** | `v8_1536_rede1_best1` *(Ép. 1)* | 1ª época crua da `v8` | `72 - 220 - 208` vs `v7.2` (`-106,0`, LOS `0,0%`) | `-249,2` | **`~2409`** | — | Checkpoint inicial |
| **18º** | **`v6_fac1.2`** *(Release Pública)* | `49152 (+768) → 1024 CReLU` + Lazy SMP + Standalone | Referência `master` (`-105,0` vs `v7.0`) | `-314,2` | **`~2344`** | **`2498`** | Release `master` (congelada) |

*\*Nota: na `v8.2` no Lichess, o rating temporário de `2597` foi afetado pelo `offer_draw_score: 10` antes de ser desativado.*

---

## Resumo Comparativo Cronológico (Gerações v3 → v8.5.2)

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
| `v7_1024_f6_best` (`v7.0`) | 49152 (+768) → 1024x2 SCReLU → 4 buckets (fatorizada) | `v4` → `v5` → `dataset_Finais_6.5M.bin` (Bucket 0) | `treinar_colab_barba_branca_v7.py` + `treinar_bucket_especifico.py` | **`78,26 cp`** (`SEM_MATE`) / **`91,14 cp`** (`GLOBAL`) | Campeã v7: Bench **366**; **+105,0 ± 29,2** vs `v6_fac1.2` (`+18,8` vs `e2_best`) |
| `Motor v7.1` (Busca + Multi-Rede) | Qualquer rede v3..v7 (embutida: `f6_best`) | — | — | `78,26` / `91,14 cp` | **147 - 61 - 292** vs `v7.0` (**+60,4 ± 19,5 Elo**, LOS `100,0%`); Kiwipete depth 14 `503.152` nós (`903 ms`, `557 kNPS`); Lichess `2536` |
| `Motor v7.2` (Stack + `inc=0` + AVX2 128) | Mesma `v7_1024_f6_best` (multi-rede) | — | — | `78,26` / `91,14 cp` | **91 - 83 - 326** vs `v7.1` (**+5,6 ± 18,0 Elo**, LOS `72,8%`, `~+66` vs `v7.0`); Kiwipete `494.073` nós (`972 ms`, `508 kNPS`); Lichess **`2587`** Blitz |
| `Motor v8.0` (`v8_1536_rede1_best2.1`) | **12288 (`16KB-HM`) (+768) → 1536x2 SCReLU → 8 buckets** (`0x77332214`) | `dataset_unificado_v5_stm_bal.bin` (56,01M, remap GPU) | `treinar_colab_barba_branca_v8.py` | **`75,73 cp`** (`SEM_MATE`) / **`86,38 cp`** (`GLOBAL`) | **163 - 70 - 267** vs `v7.2` (**+65,4 ± 20,7 Elo**, LOS `100,0%`); Kiwipete `522.486` nós (`678 ms`, **`771 kNPS`**); Lichess **`2624`** Blitz (+37 em 30j) |
| `Motor v8.1` (TT 4-Buckets + `prefetch`) | Mesma `v8_1536_rede1_best2` (multi-rede v3..v8) | — | — | `75,73` / `86,38 cp` | **99 - 85 - 316** vs `v8.0` (**+9,7 ± 18,5 Elo**, LOS `84,9%`, `~+75,1` vs `v7.2`) |
| `Motor v8.2` (Quiet SEE + Double Ext + LMR + Aging) | Mesma `v8_1536_rede1_best2` (multi-rede v3..v8) | — | — | `75,73` / `86,38 cp` | **106 - 61 - 333** vs `v8.1` (**+31,4 ± 17,5 Elo**, LOS `100,0%`, `~+106,5` vs `v7.2`); Kiwipete **`371.172` nós (`551 ms`, `-36,3%` nós)**; Lichess `1,7 MNPS` / `Depth 35` |
| `Motor v8.3` (Empates Técnicos + TT Eval + NMP Verif + Hist) | Mesma `v8_1536_rede1_best2` (multi-rede v3..v8) | — | — | `75,73` / `86,38 cp` | **98 - 62 - 340** vs `v8.2` (**+25,1 ± 17,2 Elo**, LOS `99,8%`, `~+131,6` vs `v7.2`); Kiwipete `453.641` nós (`661 ms`); Lichess **`2648`** *(final 2635)* |
| `Motor v8.4` (*Opening Variety* + Fix SMP `quiesce` + Lance Único) | Mesma `v8_1536_rede1_best2` (multi-rede v3..v8) | — | — | `75,73` / `86,38 cp` | **20 - 16 - 84** vs `v8.3` (**+11,6 ± 34,1 Elo**, LOS `74,8%`); `Threads=2` **`1,33 MNPS`** (`+25–40%` NPS); Lichess **`2658`** Blitz |
| **`Motor v8.5.2` (`v8.5_1536_rede2_best`)** | **12288 (`16KB-HM`) (+768) → 1536x2 SCReLU → 8 buckets** (`0x77332214`) | **`30M` Self-Play C++ (`lote1..3.dat`, Eval+WDL)** sobre `rede1_best2` | `treinar_colab_barba_branca_v8_selfplay.py` | **`SP-Val 0,04358`** (`49,11 cp`) / `FIN 86,22 cp` / `mate 359 cp` | **CAMPEÃ ATUAL**: **102 - 84 - 314** vs `v8.5_rede1` (**+12,5 ± 18,6 Elo**, LOS `90,7%`; **`~+155,7 Elo` acumulados sobre `v7.2`**, est. **`~2671`**) |

---

## Evolução Consolidada da Série `v8` (Base: `v7.2 = 2587` Lichess Blitz)

*(Todas as versões `v8` usam a arquitetura Geração 5 — `16 King Buckets (HM) × 768 = 12.288 (+768) → 1536×2 SCReLU → 8 Output Buckets`, `Magic = 0x77332214`, `37.800.996` bytes, `QA=255`, `QB=256`, `Scale=100`; matches no `cutechess-cli` em `5+0.1`.)*

| Versão | Adversário | Jogos | Placar (`V - D - E`) | Brancas / Pretas | Δ Elo no Match | LOS | Acumulado vs `v7.2` |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| `v8.0` *(pré-pilha)* | vs `v7.2` | 500 | `144 - 91 - 265` (`55,3%`) | `60,2%` / `50,4%` | `+37,0 ± 20,9` | `100,0%` | `+37,0` |
| `v8.0` *(best2.1 + Pilha)* | vs `v7.2` | 500 | `163 - 70 - 267` (`59,3%`) | `63,6%` / `55,0%` | **`+65,4 ± 20,7`** | **`100,0%`** | **`+65,4`** |
| `v8.1` *(TT 4-slots)* | vs `v8.0` (`-repeat`) | 500 | `99 - 85 - 316` (`51,4%`) | `57,0%` / `45,8%` | **`+9,7 ± 18,5`** | **`84,9%`** | **`+75,1`** |
| `v8.2` *(Busca)* | vs `v8.1` (`-repeat`) | 500 | `106 - 61 - 333` (`54,5%`) | `59,6%` / `49,4%` | **`+31,4 ± 17,5`** | **`100,0%`** | **`+106,5`** |
| `v8.3` *(Finais+Busca)* | vs `v8.2` (`-repeat`) | 500 | `98 - 62 - 340` (`53,6%`) | `59,6%` / `47,6%` | **`+25,1 ± 17,2`** | **`99,8%`** | **`+131,6`** |
| `v8.4` *(Fix SMP + OV)* | vs `v8.3` (`-repeat`) | 120 | `20 - 16 - 84` (`51,7%`) | `51,7%` / `51,6%` | **`+11,6 ± 34,1`** | **`74,8%`** | **`+143,2`** |
| **`v8.5.2` (`rede2_best`)** | vs `v8.5_rede1` (`-repeat`) | **500** | **`102 - 84 - 314` (`51,8%`)** | **`58,0%` / `45,6%`** | **`+12,5 ± 18,6`** | **`90,7%`** | **`+155,7`** |

### Experimentos `v8` Testados e Descartados / Superados (Registro Técnico)

| Experimento | Match / Teste | Resultado | Motivo da Remoção / Descarte |
| :--- | :---: | :---: | :--- |
| `v8_1536_rede1_best1` *(Época 1)* | vs `v7.2` (500j) | `72 - 220 - 208` (`-106,0 Elo`) | Rede crua da 1ª época (LR no pico, viés `-27 cp`) |
| `v8_1536_finais` *(Bucket 0,1,2 no `6,5M`)* | Validação `validador_novo` | `FINAIS 89,29 → 89,31 cp` | `6,5M` já estava contido no `v5_stm_bal` (saturado) |
| `v8_1536_rede1_ft40m` *(Lichess HF v1, sem mates)* | vs `v8.0` (199j) | `32 - 57 - 110` (`-43,9 Elo`) | Filtro `mate == null` zerou Bucket 0 (`28` derrotas por mate vs `1`; `KQ vs K = -47 cp`) |
| `v8_1536_ft40m_b0_best` *(v1 + patch Bucket 0)* | vs `v8.0` (292j) | `61 - 80 - 151` (`-22,6 Elo`) | Recuperou `+21,3 Elo` e mates (`28 → 8`), mas filtro assimétrico de capturas criou viés `-55 cp` (Pretas `41,1%`) e escala `1,48×` |
| `v8_1536_rede1_ft40m_v3` *(Lichess v3 s/ filtro capturas)* | vs `v8.0` (130j) | `17 - 73 - 40` (`-160,1 Elo`) | Posições de nuvem do Lichess em meio a trocas/xeques degradaram a avaliação material (`73 - 17` em adjudicações) |
| *Lazy Accumulator* (sem `static_eval` na TT) | Kiwipete `depth 14` | `522.486` nós (`728 ms` vs `738 ms`) | Ganho de NPS ~`1%` não compensou a complexidade; revertido para manter update fundido direto |
| `v8.4` *(beta: Node-Based Time + `ch4` + `CapHist` LMR)* | vs `v8.3` (161j / 177j) | `-15,1` e `-21,6 Elo` (`LOS 5,8%`) | No PVS+LMR o lance nº 1 concentra `75–90%` dos nós → fórmula cortou tempo para `~38%` do soft-time + `ch4` pesou cache/escala; revertidos na `v8.4` final |
| `v8.5_1536_rede2` *(Época 8 Self-Play)* | vs `v8.4` / `v8.5_rede1` (1000j) | `0,0` e `-15,3 Elo` (média `-7,6`) | Overfitting nas épocas 3→8 (`SP-Val` subiu de `0,04358 → 0,04410`); superada em `+27,8 Elo` pela Época 2 (`rede2_best`) |

---

## Ranking Consolidado das Redes `v7` (Base: `v6_fac1.2 = 2498` Lichess Blitz)

*(Todas as redes `v7` 1024 abaixo usam arquitetura `49152 (+768) -> 1024x2 -> 4 Output Buckets`, ativação **SCReLU AVX2**, `QA=255`, `QB=256`, `kScale=100`, `kMagic=0x77332213`; matches realizados no `cutechess-cli` com caminho completo em `cmd=`.)*

| Pos. | Rede | Ref. do Match | Placar (`V - D - E`) | Δ Elo vs `v6_fac1.2` | LOS | Status | Rating aprox. |
| :---: | :--- | :---: | :---: | :---: | :---: | :--- | :---: |
| **1º** | **`v7_1024_f6_best`** | **vs `1.2` (300j)**<br>*vs `e2_best` (500j)* | **`126 - 38 - 136`**<br>*`109 - 82 - 309`* | **`+105,0 ± 29,2`**<br>*(+18,8 vs `e2`)* | **`100,0%`**<br>*(`97,5%`)* | **CAMPEÃ v7** | **`~2603–2627`** |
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
  - Match `v7.1` vs `v7.0` (`500` partidas `5+0.1`): **`147 - 61 - 292` (`58,6%`)** → **`+60,4 ± 19,5 Elo`** (`LOS 100,0%`; Brancas `65,6%`, Pretas `51,6%`).
  - Lichess (`@BarbaBrancaBot`): subiu para **`2536`** Blitz.

---

### Motor `v7.2` — Blindagem de Stack & `inc=0` (13/12/2026)
- **Mesma rede principal:** `v7_1024_f6_best` embutida (compatível com todas as redes v3..v7).
- **Novidades C++ (`Nnue.cpp`, `Busca.cpp`, `UCI.cpp`):**
  - `st_stack` movido para o heap do `SearchWorker` (~12+ KB/ply economizados na stack).
  - Modo defensivo exclusivo para `inc == 0` (`movestogo 42..70`, resposta de `15 ms` abaixo de `2s`).
  - `Correction History` testado e **removido** após causar `-14,6 ± 17,8 Elo` (`LOS 5,4%`).
- **Benchmarks, Match & Lichess `v7.2`:**
  - Kiwipete `go depth 14`: **`494.073` nós (`972 ms`, `508 kNPS`, PV 24 plies)**.
  - Match `v7.2` vs `v7.1` (`500` partidas `5+0.1`): **`91 - 83 - 326` (`50,8%`)** → **`+5,6 ± 18,0 Elo`** (`LOS 72,8%`, `0` timeouts; **`~+66 Elo` sobre `v7.0`**).
  - Lichess (`@BarbaBrancaBot`, `Threads=2`, `Hash=256`): subiu de `2536` para **`2587`** Blitz.

---

### `v8_1536_rede1_best2` + Motor `v8.0` — Arquitetura Geração 5 (HM + 1536×2 + 8OB) & Pilha Circular (21/12/2026) — Branch `dev-v8`
- **Arquivo:** `Melhores_Redes/1536_Neuronios/barba_branca_v8_1536_rede1_best2.nnue` (`Magic = 0x77332214`, **`37.800.996` bytes** — 2,6× menor que a `v7_1024`!)
- **Arquitetura:** `FastNetFactorizedV8` — **16 King Buckets com Espelhamento Horizontal (`HM`)** (`12.288` features + `GLOBAL=768` fatorizado) → **`1536×2` SCReLU AVX2** → **8 Output Buckets fatorizados** (`out_base + out_delta[8]`, `output_bias[8]` em `int32_t`). `QA=255`, `QB=256`, `Scale=100`.
  - Mapa simétrico `kKingBucketMap16[64]`: fileiras 1–2 com 1 bucket/casa (`0..7`), fileiras 3–4 em blocos 2×1 (`8..11`), fileiras 5–8 em blocos 2×2 (`12..15`).
  - Buckets de saída (`NNUE::GetOutputBucket`): `clamp((piece_count - 2) >> 2, 0, 7)` (`2–5`→0, `6–9`→1, ..., `30–32`→7).
- **Dataset & Treino:**
  - `dataset_unificado_v5_stm_bal.bin` (`56.015.174` pos, média `-12,75 cp`) com remapeamento instantâneo `49152 → 12288` na GPU via LUT (`192 KB` na VRAM, autotestada em todas as 49.152 combinações).
  - Script: `treinar_colab_barba_branca_v8.py` — `batch 16384`, `lr 2.0e-3 → 1e-5` (Cosine, `warmup 200`), `bucket_decay=3e-4`, `delta_decay=1e-3`, `0.75 * WDL + 0.25 * SmoothL1`, `ft_bias_init=0.05`.
- **Validação (`v8_1536_rede1_best2`):**
  - **`SEM_MATE = 75,73 cp`** (`-2,53 cp` vs `f6_best`) | **`GLOBAL = 86,38 cp`** (`-4,76 cp` vs `f6_best`) | Bench `474` | `max|w1|=911`, `max|w2|=2010`.
  - Validação C++ 100% bit a bit: `TESTE 1 (Vertical) = 0 cp`, **`TESTE 1B (Horizontal HM a↔h) = 0 cp`**, `TESTE 2A (AVX2 vs Escalar) = 0 cp`, `TESTE 3 (Debug) = 0 erros`.
- **Novidades C++ da `v8.0` (`nnue_format.h`, `Nnue.h/.cpp`, `Tabuleiro.h/.cpp`, `Barba_Branca.cpp`, `UCI.cpp`):**
  - Autodetecção multi-rede expandida para **5 gerações** (`0x77332211`..`0x77332214`) sem aumentar 1 byte de RAM estática em `feature_weights`.
  - **Refresh seletivo de rei por perspectiva** (`NNUE::NeedsRefresh`): só recarrega o acumulador do rei se mudar de King Bucket ou cruzar `d ↔ e`; a perspectiva rival faz apenas update incremental.
  - **Pilha circular de 128 `AccumulatorPair` no heap** (`EstadoTabuleiro` encolheu de `6.160 B` → `16 B`; `desfazer_movimento` em `O(1)` com zero cópia) + **`NNUE::UpdateAccumulatorCopy()`** com loops AVX2 fundidos (`dst = src - rem + add` em blocos de 64 `int16`).
- **Benchmarks, Matches & Lichess `v8.0`:**
  - Kiwipete `go depth 14`: `522.486` nós em `1056 ms` (`495 kNPS`, pré-pilha) → **`522.486` nós exatos em `678 ms` (`771 kNPS`, `+55,8%` NPS!)**.
  - Match `v8_1536_rede1_best2` (pré-pilha) vs `v7.2` (500j `5+0.1`): `144 - 91 - 265 [55,3%]` → **`+37,0 ± 20,9 Elo`** (`LOS 100,0%`).
  - Match **`v8.0` (`best2.1` + Pilha)** vs `v7.2` (500j `5+0.1`): **`163 - 70 - 267 [59,3%]`** → **`+65,4 ± 20,7 Elo`** (`LOS 100,0%`; Brancas `63,6%`, Pretas `55,0%`).
  - Lichess (`@BarbaBrancaBot`, `Threads=2`, `Hash=256`): subiu **`+37 Elo` em 30 jogos** (`2587` → **`2624`** Blitz).

---

### Motor `v8.1` — TT com Buckets de 4 Entradas (64 B) + `prefetch` (21/12/2026)
- **Rede principal:** `v8_1536_rede1_best2` embutida.
- **Novidades C++ (`TabelaTransposicao.h/.cpp`, `Busca.cpp`, `UCI.cpp`):**
  - `BucketTT` de 4 slots (`4 × 16 B = 64 bytes`, alinhado a 1 cache line) com Lockless XOR para Lazy SMP e substituição por `old_prof - 8 * age_diff`.
  - `tt.prefetch(tab.get_chave_zobrist())` após `fazer_movimento()` em `alphabeta()` e `quiesce()`.
- **Benchmarks & Match `v8.1`:**
  - Kiwipete `go depth 14`: Depth 12 `-25,3%` nós (`260.344`), Depth 13 `-15,9%` nós (`402.097`), Depth 14 `583.081` nós (`859 ms`, `679 kNPS`, `hashfull 37`).
  - Match `v8.1` vs `v8.0` (500j `5+0.1`, `-repeat`): **`99 - 85 - 316 [51,4%]`** → **`+9,7 ± 18,5 Elo`** (`LOS 84,9%`, `0` timeouts; **`~+75,1 Elo` sobre `v7.2`**).

---

### Motor `v8.2` — Quiet SEE Pruning, Double Extensions, LMR `tt_capture` & History Aging (21/12/2026)
- **Rede principal:** `v8_1536_rede1_best2` embutida.
- **Novidades C++ (`Busca.cpp`, `UCI.cpp`):**
  - `History Aging` (`/ 2`) em `history_moves`, `cont_history` e `cap_history` a cada nova busca.
  - `Quiet SEE Pruning` (`depth <= 5`, `SEE < -65 * depth`) com `lance_da_xeque()` preguiçoso.
  - `LMR` com `tt_capture` (`reducao++`) + *Deeper Re-search* após fail-high forte.
  - `Double Extensions` nas Extensões Singulares (`se_score < singular_beta - 25`, cap `< 6`).
- **Benchmarks, Match & Lichess `v8.2`:**
  - Kiwipete `go depth 14`: **`371.172` nós em `551 ms`** (`-36,3%` nós vs `v8.1`, `674 kNPS`).
  - `Threads=2` (`go movetime 1000`): **`1,40 MNPS`** (`depth 15` em `228 ms`, `depth 17` em `789 ms`). Em partida real no Lichess (`bggwl3fj`) atingiu **`1,7 MNPS` e `Depth 35`** em final de bispo.
  - Match `v8.2` vs `v8.1` (500j `5+0.1`, `-repeat`): **`106 - 61 - 333 [54,5%]`** → **`+31,4 ± 17,5 Elo`** (`LOS 100,0%`, `0` timeouts, `0` mates sofridos; **`~+106,5 Elo` sobre `v7.2`**).
  - Nota Lichess (`config.yml`): ativar `offer_draw_enabled: true` (`score: 10`) reduziu temporariamente o rating (`2624 → 2597` por empates fáceis contra bots mais fracos devido ao viés de `-26 cp` da `best2`); ajustado para `offer_draw_score: 0`, `offer_draw_for_egtb_zero: true`, `offer_draw_pieces: 5` (aceitando apenas empates teóricos Syzygy como `KB vs KB` de cores opostas / `KR+P vs KR`).

---

### Motor `v8.3` — Empates Técnicos, *50-Move Scaling*, TT Eval Refine, NMP Verif & Histórico Moderno (22/12/2026)
- **Rede principal:** `v8_1536_rede1_best2` embutida.
- **Novidades C++ (`Avaliacao.cpp`, `Busca.cpp`, `UCI.cpp`):**
  - `ajustar_eval_nnue_finais()` em `Avaliacao.cpp` (mantendo `tab.avaliar_nnue()` puro para `--test`):
    - Escala suave da Regra dos 50 Lances: `eval * (200 - rule50) / 200`.
    - Empates técnicos sem peões do lado com vantagem: `KB/KN/KNN` → `eval / 16`; `KR vs menor/torre` → `eval / 4`.
    - Finais puros de Bispos de Cores Opostas (diferença `<= 2` peões): escala `5 / 8`.
  - Refinamento de `eval` pelos bounds da TT (`Exato`, `LimiteInferior`, `LimiteSuperior`) usado em `Razoring`, `RFP`, `NMP` e `ProbCut`.
  - Busca de verificação de `NMP` em `depth >= 12` contra *zugzwang* em finais profundos.
  - Bônus de histórico moderno `min(300 * depth - 250, 2000)` + malus simétrico `-bonus`.
- **Benchmarks, Match & Lichess `v8.3`:**
  - Kiwipete `go depth 14`: **`453.641` nós em `661 ms`** (`686 kNPS`). `KR vs KR (rule50=60)` avaliado em `0 cp` exatos.
  - Match `v8.3` vs `v8.2` (500j `5+0.1`, `-repeat`): **`98 - 62 - 340 [53,6%]`** → **`+25,1 ± 17,2 Elo`** (`LOS 99,8%`, Brancas `70 - 22 - 158 [59,6%]`, `0` timeouts, `0` mates sofridos; **`~+131,6 Elo` sobre `v7.2`**).
  - Lichess (`@BarbaBrancaBot`, `Threads=2`, `Hash=256`): atingiu pico de **`2648`** Blitz (encerrada em `2635`).

---

### Motor `v8.4` — *Opening Variety* (Sem Livro), Saída Rápida em Lance Único & Fix SMP no `quiesce` (22/12/2026)
- **Rede principal:** `v8_1536_rede1_best2` embutida.
- **Novidades C++ (`Busca.h/.cpp`, `UCI.cpp`):**
  - Opção UCI **`Opening Variety`** (`0..30 cp`, padrão `0` determinístico): nos primeiros `8` plies, usa busca *Soft-Window* na raiz para avaliar todos os candidatos dentro de `Opening Variety` cp do melhor e sorteia com peso quadrático (alternando `e4`, `d4`, `Nf3`, `c4` e defesas sem livro externo!).
  - **Remoção da contenção atômica no `quiesce()`:** `qsearch_chamadas` e `qsearch_estouros` movidos para contadores locais no `SearchWorker` com flush único ao fim da busca (`+25%` a `+40%` NPS em `Threads = 2`, saltando para **`1,33 MNPS`**!).
  - **Saída rápida em lance único legal** (`depth 4` quando `lances_legais.contador == 1`).
  - *(Experimentos de `Node-Based Time Management` + `ch4` + `CapHist` no LMR testados em `v8.4` beta e revertidos após `-15,1` / `-21,6 Elo` vs `v8.3`.)*
- **Benchmarks, Match & Lichess `v8.4`:**
  - Kiwipete `go depth 14` (`Threads=1`, `Opening Variety=0`): **exatos `453.641` nós** (`667 ms`, `680–727 kNPS`, equivalência 100% com `v8.3`).
  - `Threads=2` (`go movetime 1000`): **`1,33 MNPS`** (`depth 14` em `265 ms` vs `436 ms` na `v8.3`).
  - Match `v8.4` vs `v8.3` (120j `5+0.1`, `-repeat`): **`20 - 16 - 84 [51,7%]`** → **`+11,6 ± 34,1 Elo`** (`LOS 74,8%`; Brancas `51,7%`, Pretas `51,6%`, `0` timeouts e `0` mates).
  - Lichess (`@BarbaBrancaBot`, `Threads=2`, `Hash=256`, `Opening Variety: 12`): **finalizou em `2658` Blitz** *(Âncora Oficial do Ranking!)*.

---

### `v8.5_1536_rede2_best` + Motor `v8.5` (`BarbaBranca-v8.5.2`) — Self-Play Datagen C++, Portabilidade Linux & 1ª Rede *Self-Play (Eval + WDL)* (23–24/12/2026) — **CAMPEÃ ATUAL**
- **Arquivo:** `Melhores_Redes/1536_Neuronios/barba_branca_v8.5_1536_rede2_best.nnue` (`Magic = 0x77332214`, `37.800.996` bytes)
- **Novidades C++ da `v8.5` (`bit_utils.h`, `Datagen.h/.cpp`, `Busca.h/.cpp`, `Barba_Branca.cpp`, `GeradorMovimentos.cpp`, `Tabuleiro.cpp`, `UCI.cpp`):**
  - **Portabilidade Windows (MSVC 2022) + Linux (Colab `g++ -O3 -march=native`):** guardas `#ifdef _WIN32` / `#ifdef _MSC_VER` e `__builtin_ctzll` / `__builtin_popcountll` em `bit_utils.h`; CLI `--nnue <arquivo>` e `--datagen`.
  - **Gerador *Self-Play Datagen* nativo em C++ (`Datagen.h/.cpp` + `Busca::buscar_datagen()`):**
    - Multi-thread independente por núcleo (`Hash 16 MB/thread`, `Threads=1`, zero contenção), abertura aleatória controlada (`8–9` plies, filtro `|eval| <= 350 cp`), adjudicação de vitórias/empates e filtro estrito de **posições quietas** (fora de xeque, melhor lance sem captura e sem promoção).
    - **Formato binário ultracompacto de `32 bytes`/posição (`.dat`):** `occ (8 B) + pieces[16] (16 B, 4 bits/peça) + score_cp (2 B STM) + stm (1 B) + wdl (1 B real da partida: +1/0/-1) + piece_count (1 B) + 3 B pad`.
    - Validação local (`validar_selfplay_dat.py`, 4 threads, `3000` nodes): `493 pos/s`, **`0` erros estruturais**, `49,8% / 50,2%` STM, média `+11,31 cp`, sanidade sinal `77,2% / 80,1%`.
- **Dataset *Self-Play* gerado no Colab CPU (`30.000.000` posições = `~960 MB`):**
  - `selfplay_v85_lote1.dat` (`10M`) + `selfplay_v85_lote2.dat` (`10M`) + `selfplay_v85_lote3.dat` (`10M`) gerados pela `v8.5` com `rede1_best2`.
  - Estatísticas reais dos `30M`: **Média STM = `+12,38 cp`** | `WDL (+1: 9.470.784 / 0: 11.169.541 / -1: 9.359.675)` — simetria perfeita!
- **Treino (`treinar_colab_barba_branca_v8_selfplay.py`, GPU `L4`, `3,2 min/época`):**
  - Decodificador C++ `-O3` embutido carrega os `30M` direto em `int16` (`4,08 GB` RAM) em **`11,5s`**, com **shuffle global posição-por-posição em toda época** + validação interna de `200.000` posições (`SP-Val`) + backup automático no Google Drive.
  - Fine-tuning descongelado a partir de `barba_branca_v8_1536_rede1_best2.nnue.pt`: `batch 16384`, `lr 5.0e-4 → 1e-5` (Cosine, `warmup 150`), perda **`Eval + WDL real da partida`** (`game_wdl_lambda = 0.35`, `cp_weight = 0.15`).
  - Melhor checkpoint salvo automaticamente na **Época 2** (`barba_branca_v8.5_1536_rede2_best.nnue`): **`SP-Val loss = 0,043580`** (`-35,6%` vs `0,067616` inicial), `SP-Val MAE = 49,11 cp` (`Vies = -1,82 cp`), `FINAIS (validador_novo) = 86,22 cp` (`-3,07 cp` vs `rede1_best2`), `mate = 359,30 cp` (`-52,7 cp` vs `rede1_best2`).
- **Validação C++ & Match `v8.5_1536_rede2_best`:**
  - `TESTE 1 (Vertical) = 0 cp`, `TESTE 1B (Horizontal HM) = 0 cp`, `TESTE 2A (AVX2 vs Escalar) = 0 cp`, `max|w1|=937`, `max|w2|=1960`.
  - Escada material perfeitamente monotônica: `Startpos (+31) < Peão (+191) < Cavalo (+478) < Torre (+516) < Dama (+659)`.
  - Match **`v8.5_1536_rede2_best`** vs `v8.5_1536_rede1_best2.1` (500j `5+0.1`, `-repeat`): **`102 - 84 - 314 [51,8%]`** → **`+12,5 ± 18,6 Elo`** (`LOS 90,7%`; Brancas `67 - 27 - 156 [58,0%]`, `0` timeouts; **`+27,8 Elo`** sobre a Época 8 `rede2` e **`~+155,7 Elo` acumulados sobre a `v7.2`**!).

---

### Modelo para Copiar nas Próximas Redes (`v8.5_1536_rede3`, `v8.6`, `v9`...)
- **Arquivo:** `Melhores_Redes/...`
- **Arquitetura:** ...
- **Datasets de origem:** ...
- **Script de preparação/treino:** ...
- **Hiperparâmetros:** épocas, batch, lr, loss...
- **Validação:** SP-Val / MAE Global / por camada...
- **Matches (tc=5+0.1 / 10+0.1):** placar e Elo...