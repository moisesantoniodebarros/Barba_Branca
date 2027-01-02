# Linha do Tempo & Linhagem das Redes NNUE — BarbaBranca

## Convenção de Nomenclatura (a partir da `v8.5`)
- **Alterações pontuais em C++:** `v8.5`, `v8.6`, `v9.0`, `v9.1`, `v9.2`, `v9.3`, `v9.4`, `v9.6`...
- **Alterações na rede NNUE:** `rede1`, `rede2`, `rede3`, `hibrida1`, `autoral150m`...
- **Nome interno combinado:** `v9.5_1024_hibrida1` *(ex.: `v8.5_1536_rede2_best`, `v9.0_1024_rede1`, `v9.5_1024_hibrida1`)*
- **Executável Lichess:** `BarbaBranca-v9.5.1-win-x64-avx2.exe` *(ex.: `v9.0_1024_rede1` → `BarbaBranca-v9.0.1-win-x64-avx2.exe`; `v9.4_1024_rede1` → `BarbaBranca-v9.4.1-win-x64-avx2.exe`)*

---

## Ranking Geral Consolidado — BarbaBranca *(Mais Forte → Mais Fraca)*

*(Ancorado em **`Barba_Branca_v8.4_1536_rede1_best2.1 = 2658`** [Lichess Blitz]. Os valores da coluna **Elo Relativo** seguem as diferenças medidas em cadeia no `cutechess-cli` [`5+0.1` até `v8.6`; `UHO_4060_v4.epd` / `UHO_Lichess_4852_v1.epd` em `5+0.1` e `15+0.1` a partir da `v9.0`]; a coluna **Lichess Real** registra o rating efetivamente atingido no pool do Lichess, que naturalmente comprime as distâncias em relação ao self-play.)*

| Pos. | Motor / Rede | Arquitetura / Destaque | Referência (`cutechess-cli`) | Δ Elo vs `v8.4` | Elo Relativo *(Ref. 2658)* | Lichess Real | Status |
| :---: | :--- | :--- | :--- | :---: | :---: | :---: | :--- |
| **1º** | **`v9.5_1024_hibrida1`** *(Ép. 14)* | **C++ `v9.4` + Rede `v9` Deep (`135,7M`: `80M v9.3/v9.4 + 56M v5`) do zero (`LR=1e-5`)** | **`190 - 149 - 261` vs `v9.5_rede1`** (`+23,8 ± 20,9`, LOS **`98,7%`**, 600j UHO) | **`~+176,6`** | **`~2835`** | *em operação* | **CAMPEÃ ATUAL** (`v9.5`) |
| **2º** | **`v9.5_1024_hibrida1_best2`** *(Ép. 11)* | Mesma run `hibrida1` (`135,7M`, checkpoint Ép. 11) | `187 - 159 - 285` vs `v9.5_rede1` (`+15,4 ± 20,1`, LOS `93,4%`, 631j UHO `5+0.1`) | `~+168,2` | **`~2826`** | — | Superada pela Ép. 14 |
| **3º** | **`v9.5_1024_hibrida1_best`** *(Ép. 10)* | Mesma run `hibrida1` (`135,7M`, checkpoint Ép. 10) | `105 - 98 - 157` vs `v9.5_rede1` (`+6,8 ± 27,0`, 360j UHO `15+0.1`) | `~+159,6` | **`~2818`** | — | Superada pela Ép. 14 |
| **4º** | **`v9.4_1024_rede1`** *(ou `v9.5_1024_rede1`)* | **C++ `v9.4` Final**: Lazy Threat-Indexed History + **Fix LMR `is_bad_capture`** (`captures_count`) | **`+18,0 ± 25,7` vs `v9.4-beta`** (LOS `91,6%`, 348j; **`+29,1` vs `v9.2`**) | **`~+152,8`** | **`~2811`** | **`2667`** *(estável >2660)* | **Marco busca `v9.4`** *(aposentada)* |
| **5º** | **`v9.4-beta`** *(pré-fix LMR)* | C++ `v9.2` + **Lazy Threat-Indexed History** (`int16[2][64][64][2][2]`, `64 KB`/worker) | **`+11,1 ± 17,4` vs `v9.2_rede1`** (LOS `89,5%`, 720j) | `~+134,8` | **`~2793`** | — | Intermediária `v9.4` |
| **6º** | **`v9.2_1024_rede1`** *(Ép. 14)* | `v9` Deep (`25,3 MB`) + EBF/Podas + RFP/LMP/LMR + `root_depth` + SEE QSearch | **`+6,4 ± 14,2` vs `v9.1.1`** (LOS `81,3%`, **1.080j** UHO `15+0.1`) | `~+123,7` | **`~2782`** | — | Marco EBF `v9.2` |
| **7º** | **`v9.1.1_1024_rede1`** | `v9.1` + ajuste TM meio-jogo (`85LL` em `limite_suave`) | *Transitivo via `v9.2-beta`: `+18,4` vs `v9.1` e `-9,7` vs `v9.1.1` (`~+21,0`)* | `~+117,3` | **`~2775`** | **`2653`** *(testes)* | Validada |
| **8º** | **`v9.1_1024_rede1`** | Fix `is_draw` 3-fold + `K+B+RP` + Fail-Soft + `rule50>20` + TM abertura + `go nodes` | **`96 - 75 - 189` vs `v9.0_rede1`** (`+20,3 ± 24,7`, LOS `94,6%`, 360j UHO `15+0.1`) | **`+96,3`** | **`~2754`** | — | Marco busca `v9.1` |
| **9º** | **`v9.0_1024_rede1`** *(Ép. 14)* | **1ª Rede Profunda `v9`** (`16KB-HM → 1024×2 → PW → L1(16) → L2(32) → 1`) | **`144 - 113 - 243` vs `v8.6_rede3.1`** (`+21,6 ± 21,8`, LOS `97,3%`, UHO) | **`+76,0`** | **`~2734`** | **`2680`** *(pico)* | Campeã rede `v9.0` |
| **10º** | `v9.0_1024_rede3` *(Ép. 9 / 14)* | `MSE + wdl_scale=2.5 + cp_weight=0.02` *(1.220j agregado)* | `+5,6` (500j) / `-2,1` (500j) / `-24,6` (99j) / `-20,1` (121j) vs `rede1` | `+73,4` | **`~2731`** | — | Empate téc. vs `rede1` |
| **11º** | **`v8.6_1536_rede4_best`** *(Ép. 9)* | `16KB-HM + 1536×2 + 8OB` (`60M` SP + `v5`) | `+18,1` e `-8,0` → média `~+6,3` em 1000j vs `v8.6_rede3.1` | `+60,7` | **`~2719`** | — | Campeã `v8` |
| **12º** | **`v9.0_1024_rede1_best`** *(Ép. 9)* | Menor `SP-Val` da `v9.0_rede1` | `+6,3` em `aberturas.pgn` (`85-76-339`) e UHO (`139-130-231`) vs `3.1` | `+60,7` | **`~2719`** | — | Superada pela Ép. 14 |
| **13º** | **`v8.6_1536_rede4.1_best`** *(Ép. 13)* | `16KB-HM + 1536×2 + 8OB` | `193 - 178 - 629` em 1000j vs `v8.6_rede3.1` (`+5,2 ± 13,1`, LOS `78,2%`) | `+59,6` | **`~2718`** | — | Validada |
| **14º** | **`v8.6_1536_rede3.1_best`** | `16KB-HM + 1536×2 + 8OB` (`lote4..5` + `v5`) + `Contempt` UCI | **`130 - 70 - 300` vs `rede2_best`** (`+41,9 ± 19,2`, LOS `100,0%`) | **`+54,4`** | **`~2712`** | **`2680`** *(pico)* | Marco `v8.6` |
| **15º** | `v9.2_1024_autoral3_best` | 100% autoral `60M` de lotes antigos (`v9` Deep) | `-97,0` vs `v9.2_rede1` | `~+26,7` | **`~2685`** | — | Base autoral antiga |
| **16º** | **`v8.5_1536_rede2_best`** *(Ép. 2)* | `16KB-HM + 1536×2 + 8OB` *(FT 30M Self-Play Eval+WDL)* | **`102 - 84 - 314` vs `v8.5_rede1`** (`+12,5`, LOS `90,7%`) | **`+12,5`** | **`~2671`** | **`2669`** | 1ª rede Self-Play |
| **17º** | **`v8.4_1536_rede1_best2.1`** | `16KB-HM + 1536×2 + 8OB` + *Opening Variety* + Fix SMP `quiesce` | `20 - 16 - 84` vs `v8.3` (`+11,6`, LOS `74,8%`) | **`0,0`** *(Ref.)* | **`2658`** | **`2658`** | **Âncora Oficial** |
| **18º** | **`v8.5_1536_rede1_best2.1`** | Mesma busca UCI da `v8.4` + módulo `Datagen` C++ + Linux | `120 - 98 - 282` vs `v8.5_rede2` (`+15,3`, LOS `93,2%`) | `~0,0` | **`~2658`** | — | Base de teste `v8.5` |
| **19º** | **`v8.5_1536_rede2`** *(Ép. 8)* | `16KB-HM + 1536×2 + 8OB` *(30M Self-Play, leve overfitting)* | `108 - 108 - 284` vs `v8.4` (`0,0`) / `-15,3` vs `v8.5_rede1` | `-7,6` *(média 1000j)* | **`~2650`** | — | Superada pela Época 2 |
| **20º** | **`v8.3_1536_rede1_best2.1`** | Empates Técnicos + *50-Move* + TT Eval + NMP Verif + Hist | `98 - 62 - 340` vs `v8.2` (`+25,1`, LOS `99,8%`) | `-11,6` | **`~2646`** | **`2648`** *(final 2635)* | Validada |
| **21º** | **`v8.2_1536_rede1_best2.1`** | Quiet SEE + Double Ext + LMR `tt_capture` + History Aging | `106 - 61 - 333` vs `v8.1` (`+31,4`, LOS `100,0%`) | `-36,7` | **`~2621`** | `2597`* | Validada *(1,7 MNPS)* |
| **22º** | `v9.0_1024_rede2` *(BCE)* | `BCE puro + cp_weight=0.0 + wdl_scale=4.0` | `36 - 111 - 84` vs `v9.0_rede1` (`-117,0 ± 36,6`, LOS `0,0%`) | `-41,0` | **`~2617`** | — | Descartada (escala WDL) |
| **23º** | `v8.6_1536_rede4.3_best` | 100% autoral `60M` SP *(sem `v5` e sem livro de aberturas)* | `50 - 206 - 244` vs `v8.6_rede3.1` (`-112,1`) | `-57,7` | **`~2600`** | — | Experimento autoral |
| **24º** | **`v8.1_1536_rede1_best2.1`** | TT Buckets 4 entradas (64 B) + `tt.prefetch()` | `99 - 85 - 316` vs `v8.0` (`+9,7`, LOS `84,9%`) | `-68,1` | **`~2590`** | — | Validada |
| **25º** | **`v8.0_1536_rede1_best2.1`** | Pilha Circular + Update Fundido AVX2 (`771 kNPS`) | `163 - 70 - 267` vs `v7.2` (`+65,4`, LOS `100,0%`) | `-77,8` | **`~2580`** | **`2624`** *(30j)* | Marco v8.0 |
| **26º** | `v8_1536_ft40m_b0_best` | Lichess HF v1 (40M quietas) + patch Bucket 0 | `61 - 80 - 151` vs `v8.0` (`-22,6`, LOS `5,5%`) | `-100,4` | **`~2558`** | — | Descartada (viés `-55 cp`) |
| **27º** | `v8_1536_rede1_best2` *(pré-pilha)* | 1ª rede `v8` (`16KB-HM + 1536×2 + 8OB`, `495 kNPS`) | `144 - 91 - 265` vs `v7.2` (`+37,0`, LOS `100,0%`) | `-106,2` | **`~2552`** | — | Base pré-Passo A |
| **28º** | `v8_1536_rede1_ft40m` | Lichess HF v1 (40M quietas, sem mates) | `32 - 57 - 110` vs `v8.0` (`-43,9`, LOS `0,4%`) | `-121,7` | **`~2536`** | — | Descartada (`28` mates) |
| **29º** | **`v7.2`** (`v7_1024_f6_best`) | `64KB + 1024×2 SCReLU + 4OB` + Stack Heap + `inc=0` | `91 - 83 - 326` vs `v7.1` (`+5,6`, LOS `72,8%`) | `-143,2` | **`~2515`** | **`2587`** | Campeã da série v7 |
| **30º** | **`v7.1`** (`v7_1024_f6_best`) | MovePicker estágios + ContHist + CapHist + ProbCut + SE | `147 - 61 - 292` vs `v7.0` (`+60,4`, LOS `100,0%`) | `-148,8` | **`~2509`** | **`2536`** | Marco busca v7 |
| **31º** | **`v7.0`** (`v7_1024_f6_best`) | `49152 (+768) → 1024×2 SCReLU → 4OB` + Mágicos `constexpr` | `126 - 38 - 136` vs `v6_fac1.2` (`+105,0`, LOS `100%`) | `-209,2` | **`~2449`** | **`2501`** | Base `dev-v7` |
| **32º** | `v7_1024_e2_best` (`v7.0`) | Mesma `v7.0` (sem patch Bucket 0 de finais) | `82 - 109 - 309` vs `f6_best` (`-18,8`, LOS `2,5%`) | `-228,0` | **`~2430`** | — | Vice-campeã v7 |
| **33º** | `v8_1536_rede1_ft40m_v3` | Lichess HF v3 (sem filtro de capturas) | `17 - 73 - 40` vs `v8.0` (`-160,1`, LOS `0,0%`) | `-237,9` | **`~2420`** | — | Descartada (ruído trocas) |
| **34º** | `v8_1536_rede1_best1` *(Ép. 1)* | 1ª época crua da `v8` | `72 - 220 - 208` vs `v7.2` (`-106,0`, LOS `0,0%`) | `-249,2` | **`~2409`** | — | Checkpoint inicial |
| **35º** | **`v6_fac1.2`** *(Release Pública)* | `49152 (+768) → 1024 CReLU` + Lazy SMP + Standalone | Referência `master` (`-105,0` vs `v7.0`) | `-314,2` | **`~2344`** | **`2498`** | Release `master` (congelada) |

*\*Nota: na `v8.2` no Lichess, o rating temporário de `2597` foi afetado pelo `offer_draw_score: 10` antes de ser desativado.*

---

## Resumo Comparativo Cronológico (Gerações `v3 → v9.6`)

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
| `Motor v8.5.2` (`v8.5_1536_rede2_best`) | `12288 (16KB-HM) → 1536×2 SCReLU → 8OB` (`0x77332214`) | `30M` Self-Play C++ (`lote1..3.dat`) sobre `rede1_best2` | `treinar_colab_barba_branca_v8_selfplay.py` | `SP-Val 0,04358` (`49,11 cp`) | **102 - 84 - 314** vs `v8.5_rede1` (**+12,5 ± 18,6 Elo**, LOS `90,7%`); Lichess **`2669`** |
| `Motor v8.6` (`v8.6_1536_rede3.1_best`) | `12288 (16KB-HM) → 1536×2 SCReLU → 8OB` (`0x77332214`) + `Contempt` | `lote4..5` (`30M`) + `v5` (`56M`) | `treinar_colab_barba_branca_v8_selfplay.py` | — | **130 - 70 - 300** vs `rede2_best` (**+41,9 ± 19,2 Elo**, LOS `100,0%`); Lichess pico **`2680`** |
| `Motor v9.0` (`v9.0_1024_rede1` Ép. 14) | **Geração 6 Deep (`0x77332215`, `25,3 MB`)**: `12288 → 1024×2 → PW → L1(16) → L2(32) → 1` (`8OB`) | `60M` SP (`lote4..7`) + `56M` `v5` = **`115,7M` pos** | `treinar_colab_barba_branca_v9.py` | `SP-Val 47,96 cp` / `SEM_MATE 72,77 cp` / `GLOBAL 80,10 cp` | **144 - 113 - 243** vs `v8.6_rede3.1` (**+21,6 ± 21,8 Elo**, LOS `97,3%`, UHO); `+22,5%` NPS (`497 kNPS` Kiwipete); est. **`~2734`** |
| `Motor v9.1` (`v9.1_1024_rede1`) | Mesma `v9.0_1024_rede1` + Fix `is_draw` 3-fold + `K+B+RP` + Fail-Soft + `rule50>20` + TM abertura + `go nodes` | — | — | `72,77` / `80,10 cp` | **96 - 75 - 189** vs `v9.0_1024_rede1` (**+20,3 ± 24,7 Elo**, LOS `94,6%`, 360j UHO `15+0.1`); est. **`~2754`** |
| `Motor v9.1.1` (`v9.1.1_1024_rede1`) | Mesma `v9.1` + ajuste TM meio-jogo (`85LL` em `limite_suave`) | — | — | `72,77` / `80,10 cp` | Ganho transitivo `~+21,0 Elo` vs `v9.1`; est. **`~2775`** |
| `Motor v9.2` (`v9.2_1024_rede1`) | Mesma `v9.0_1024_rede1` + Redução EBF (RFP/LMP/Futility/History/LMR) + `root_depth` + `ProbCut` guard + `SEE` QSearch | — | — | `72,77` / `80,10 cp` | **+6,4 ± 14,2 Elo** vs `v9.1.1` (LOS `81,3%`, **1.080j** UHO `15+0.1`); `startpos depth 18`: `2,30M → 818k` nós (`-64%` nós / `1,15s`); est. **`~2782`** |
| `Motor v9.3` *(Datagen Pro)* | Mesma busca `v9.2` + Datagen Pro (`--book UHO`, finais 6–10p, balanceamento de fases, filtro `n_pcs >= 6`, fix Linux) | Gera `selfplay_v93_lote1..6.dat` (`60M`, `3500` nós, `depth 18`, `clamp 1500`) | — | — | Infraestrutura de dados limpos (`~26% AB \| 32% MJ \| 42% FIN`) |
| `Motor v9.4` (`v9.4_1024_rede1`) | Mesma `v9.0_1024_rede1` + **Lazy Threat-Indexed History** (`64 KB`) + **Fix LMR `is_bad_capture`** (`captures_count`) | Gera `selfplay_v94_lote1..2.dat` (`20M`, `39% AB \| 43% MJ \| 18% FIN`) | — | `72,77` / `80,10 cp` | **`+29,1 Elo` sobre `v9.2`** (`~+76,8 Elo` C++ vs `v9.0`; `732–771 kNPS` 1T); est. **`~2811`**; Lichess: aposentada em **`2667`** *(mais estável `>2660`)* |
| `v9.5_1024_hibrida1_best2` *(Ép. 11)* | Geração 6 Deep (`0x77332215`, `25,3 MB`) + C++ `v9.4` | `80M` SP (`v9.3/v9.4`) + `56M` `v5` = `135,7M` pos (do zero) | `treinar_colab_barba_branca_v9.py` (original) | — *(Ép. 11)* | **187 - 159 - 285** vs `v9.5_rede1` (**+15,4 ± 20,1 Elo**, LOS `93,4%`, 631j UHO `5+0.1`); est. **`~2826`** *(superada pela Ép. 14)* |
| **`v9.5_1024_hibrida1`** *(Ép. 14)* | **Geração 6 Deep (`0x77332215`, `25,3 MB`) + C++ `v9.4` (`LR=1e-5`)** | **`80M` SP (`v9.3/v9.4`) + `56M` `v5` = `135,7M` pos** (do zero) | `treinar_colab_barba_branca_v9.py` (original) | `SP-Val 42,27 cp` / `SEM_MATE 73,45 cp` / `GLOBAL 82,58 cp` | **CAMPEÃ ATUAL**: **190 - 149 - 261** vs `v9.5_rede1` (**+23,8 ± 20,9 Elo**, LOS **`98,7%`**, 600j UHO); est. **`~2835`**; *em operação no Lichess* |
| `v9.4_1024_autoral86m_best` | Geração 6 Deep (`0x77332215`, `25,3 MB`) — **100% Autoral** | `80M` SP (`v9.3/v9.4`) + `6,5M` finais (`86,5M`, do zero) | `treinar_colab_barba_branca_v9.py` (original) | `SP-Val 42,79 cp` (`0,033708`, `14/14` recordes, gap `6,78 cp`) | Descartada (insuficiente vs híbrida; `6,5M` 3–5p c/ mate em 1 = `1500 cp`) |
| **`Motor v9.6`** *(Datagen Pro 8-Buckets)* | Mesma busca `v9.4` + rede `v9.5_1024_hibrida1` + **Datagen 8-Buckets (`3–32p` nativos, `--endgame35-pct`)** | Meta: `selfplay_v96_lote1..7.dat` (`70M` novos → **`150M` autorais totais**) | — | — | Infraestrutura de geração nativa `B0..B7` (`--nodes 5000`, `depth 18`, `clamp 1500`) |

---

## Evolução Consolidada das Séries `v8` → `v9` (Base: `v7.2 = 2587` Lichess Blitz)

| Versão | Adversário | Jogos | Placar (`V - D - E`) | Brancas / Pretas | Δ Elo no Match | LOS | Acumulado vs `v7.2` |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| `v8.0` *(pré-pilha)* | vs `v7.2` | 500 | `144 - 91 - 265` (`55,3%`) | `60,2%` / `50,4%` | `+37,0 ± 20,9` | `100,0%` | `+37,0` |
| `v8.0` *(best2.1 + Pilha)* | vs `v7.2` | 500 | `163 - 70 - 267` (`59,3%`) | `63,6%` / `55,0%` | **`+65,4 ± 20,7`** | **`100,0%`** | **`+65,4`** |
| `v8.1` *(TT 4-slots)* | vs `v8.0` (`-repeat`) | 500 | `99 - 85 - 316` (`51,4%`) | `57,0%` / `45,8%` | **`+9,7 ± 18,5`** | **`84,9%`** | **`+75,1`** |
| `v8.2` *(Busca)* | vs `v8.1` (`-repeat`) | 500 | `106 - 61 - 333` (`54,5%`) | `59,6%` / `49,4%` | **`+31,4 ± 17,5`** | **`100,0%`** | **`+106,5`** |
| `v8.3` *(Finais+Busca)* | vs `v8.2` (`-repeat`) | 500 | `98 - 62 - 340` (`53,6%`) | `59,6%` / `47,6%` | **`+25,1 ± 17,2`** | **`99,8%`** | **`+131,6`** |
| `v8.4` *(Fix SMP + OV)* | vs `v8.3` (`-repeat`) | 120 | `20 - 16 - 84` (`51,7%`) | `51,7%` / `51,6%` | **`+11,6 ± 34,1`** | **`74,8%`** | **`+143,2`** |
| `v8.5.2` (`rede2_best`) | vs `v8.5_rede1` (`-repeat`) | 500 | `102 - 84 - 314` (`51,8%`) | `58,0%` / `45,6%` | **`+12,5 ± 18,6`** | **`90,7%`** | **`+155,7`** |
| `v8.6` (`rede3.1_best`) | vs `rede2_best` (`-repeat`) | 500 | `130 - 70 - 300` (`56,0%`) | — | **`+41,9 ± 19,2`** | **`100,0%`** | **`+197,6`** |
| `v9.0` (`rede1` Ép. 14) | vs `v8.6_rede3.1` (UHO) | 500 | `144 - 113 - 243` (`53,1%`) | — | **`+21,6 ± 21,8`** | **`97,3%`** | **`+219,2`** |
| `v9.1` *(3-fold + Fail-Soft + TM)* | vs `v9.0_rede1` (UHO `15+0.1`) | 360 | `96 - 75 - 189` (`52,9%`) | `72,8%` / `33,1%` | **`+20,3 ± 24,7`** | **`94,6%`** | **`+239,5`** |
| `v9.1.1` *(TM `85LL`)* | *transitivo via `v9.2-beta`* | 360×2 | `+18,4` vs `v9.1` / `-9,7` vs `v9.1.1` | — | **`~+21,0`** *(est.)* | — | **`~+260,5`** |
| `v9.2` *(EBF / Podas)* | vs `v9.1.1` (UHO `15+0.1`) | **1.080** | *(consolidado c/ 360j iniciais `102-81-177`)* | — | **`+6,4 ± 14,2`** | **`81,3%`** | **`~+266,9`** |
| `v9.4-beta` *(Threat History)* | vs `v9.2_rede1` | **720** | — | — | **`+11,1 ± 17,4`** | **`89,5%`** | **`~+278,0`** |
| `v9.4` *(Fix LMR `is_bad_capture`)* | vs `v9.4-beta` | **348** | — | — | **`+18,0 ± 25,7`** | **`91,6%`** | **`~+296,0`** |
| `v9.5` (`hibrida1_best` Ép. 10) | vs `v9.5_rede1` (UHO `15+0.1`) | 360 | `105 - 98 - 157` (`51,0%`) | — | `+6,8 ± 27,0` | — | `~+302,8` |
| `v9.5` (`hibrida1_best2` Ép. 11) | vs `v9.5_rede1` (UHO `5+0.1`) | 631 | `187 - 159 - 285` (`52,2%`) | — | `+15,4 ± 20,1` | `93,4%` | `~+311,4` |
| **`v9.5` (`hibrida1` Ép. 14)** | vs `v9.5_rede1` (UHO) | **600** | **`190 - 149 - 261` (`53,4%`)** | **`72,0%` / `34,8%`** | **`+23,8 ± 20,9`** | **`98,7%`** | **`~+319,8`** |

### Experimentos `v8` e `v9` Testados e Descartados / Superados (Registro Técnico)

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
| `v8.6_1536_rede4.3_best` *(100% autoral `60M`)* | vs `v8.6_rede3.1` (500j) | `50 - 206 - 244` (`-112,1 Elo`) | Treino do zero sem livro de aberturas reais e sem finais 6–10p (`lote4..7` rasos a 2500 nós) |
| `Contempt` alto (`25–45 cp`) | Lichess | Sacrifícios ruins / recusas de empates mortos | Mantido em `default 0` |
| `v9.0_1024_rede2` *(BCE + `cp_weight=0.0` + `K=4.0`)* | vs `v9.0_rede1` (231j UHO) | `36 - 111 - 84` (`-117,0 ± 36,6`, LOS `0,0%`) | `K_empirico_SP = 1,40` vs `K=4,0` sem âncora `cp_weight` descalibrou escala vs `v5` (`SP-Val MAE 48 → 83 cp`, `validador 80,1 → 89,7 cp`) |
| `v9.0_1024_rede3` *(MSE + `K=2.5` + `cp_weight=0.02`)* | vs `v9.0_rede1` (1.220j total) | `+5,6` / `-2,1` / `-24,6` / `-20,1` *(média `-2,6`)* | Empate técnico (`validador = 80,10 cp`); confirmou teto dos dados antigos (`lote4..7`); mantida receita original da `rede1` |
| `v9.2-beta1` *(Check Ext só `profundidade > 0` + LMR `>= 2`)* | vs `v9.1` (31j) | `4 - 10 - 17` (`-68,1`, parada) | `profundidade > 0` desligou extensão de xeques na fronteira (`depth 1 → 0`), cegando táticas; revertido |
| `v9.3` *(Staged Move Generation c/ gerador legal)* | `startpos depth 18` | `708k → 506k NPS` (`-28%`, `1,15s → 2,09s`) | Gerador 100% legal recalculou `calcular_cravadas` e *magic bitboards* 2×/nó (`gerar_capturas` + `gerar_quietos`); descartada |
| `v9.2_1024_autoral3_best` *(100% autoral `60M` velhos)* | vs `v9.2_rede1` | `-97,0 Elo` (`~2685`) | Lotes antigos sem livro/finais; substituída pelos lotes `v9.3/v9.4/v9.6` |
| `hibrida136m2` *(Fine-tuning c/ `--resume` e `lr=1e-4`)* | Treino / teste | Muito inferior ao treino do zero | Ficou presa em mínimo local; confirmado que treinar do zero (`lr=1e-3 → 1e-5`) é estritamente superior na arquitetura `v9` |
| `v9.4_1024_autoral86m_best` *(100% autoral `86,5M`)* | `cutechess-cli` / Val. `SP-Val 42,79 cp` | Descartada *(inferior à híbrida)* | Volume de `86,5M` autorais ainda insuficiente frente à híbrida (`135,7M` c/ `v5`) + `6,5M` de finais 3–5p c/ mate em 1 = `1500 cp` sem `game_wdl`; substituída pelo plano `v9.6` (`150M` autorais nativos em todos os 8 buckets com `v9.5_1024_hibrida1`) |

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

---

### Motor `v8.3` — Empates Técnicos, *50-Move Scaling*, TT Eval Refine, NMP Verif & Histórico Moderno (22/12/2026)
- **Rede principal:** `v8_1536_rede1_best2` embutida.
- **Novidades C++ (`Avaliacao.cpp`, `Busca.cpp`, `UCI.cpp`):**
  - `ajustar_eval_nnue_finais()` em `Avaliacao.cpp`: escala da Regra dos 50 Lances, empates técnicos sem peões (`KB/KN/KNN`, `KR vs menor/torre`), Bispos de Cores Opostas puros (`5/8`).
  - Refinamento de `eval` pelos bounds da TT, verificação de `NMP` em `depth >= 12` contra *zugzwang*, bônus de histórico moderno `min(300 * depth - 250, 2000)` + malus simétrico.
- **Benchmarks, Match & Lichess `v8.3`:**
  - Kiwipete `go depth 14`: **`453.641` nós em `661 ms`** (`686 kNPS`).
  - Match `v8.3` vs `v8.2` (500j `5+0.1`, `-repeat`): **`98 - 62 - 340 [53,6%]`** → **`+25,1 ± 17,2 Elo`** (`LOS 99,8%`; **`~+131,6 Elo` sobre `v7.2`**).
  - Lichess: pico **`2648`** Blitz (encerrada em `2635`).

---

### Motor `v8.4` — *Opening Variety* (Sem Livro), Saída Rápida em Lance Único & Fix SMP no `quiesce` (22/12/2026)
- **Rede principal:** `v8_1536_rede1_best2` embutida.
- **Novidades C++ (`Busca.h/.cpp`, `UCI.cpp`):**
  - Opção UCI **`Opening Variety`** (`0..30 cp`, padrão `0`), contadores locais de `quiesce` no `SearchWorker` (`1,33 MNPS` em `Threads=2`) e saída rápida em lance único (`depth 4`).
- **Match & Lichess `v8.4`:**
  - Match `v8.4` vs `v8.3` (120j `5+0.1`, `-repeat`): **`20 - 16 - 84 [51,7%]`** → **`+11,6 ± 34,1 Elo`** (`LOS 74,8%`).
  - Lichess (`@BarbaBrancaBot`, `Threads=2`, `Hash=256`, `Opening Variety: 12`): **finalizou em `2658` Blitz** *(Âncora Oficial do Ranking)*.

---

### `v8.5_1536_rede2_best` + Motor `v8.5` (`BarbaBranca-v8.5.2`) — Self-Play Datagen C++, Portabilidade Linux & 1ª Rede *Self-Play* (23–24/12/2026)
- **Arquivo:** `Melhores_Redes/1536_Neuronios/barba_branca_v8.5_1536_rede2_best.nnue` (`Magic = 0x77332214`, `37.800.996` bytes)
- **Novidades C++:** Portabilidade Windows MSVC + Linux GCC (`--nnue`, `--datagen`), gerador *Self-Play Datagen* em C++ (`SelfPlayEntry` de 32 bytes/pos, `Eval + WDL` real da partida).
- **Dataset & Treino:** `30M` posições (`lote1..3.dat`), `treinar_colab_barba_branca_v8_selfplay.py`, melhor checkpoint na Época 2 (`SP-Val = 0,043580`, `49,11 cp`).
- **Match & Lichess:** `102 - 84 - 314` vs `v8.5_rede1` (**`+12,5 ± 18,6 Elo`**, LOS `90,7%`; Lichess **`2669`**).

---

### `v8.6_1536_rede3.1_best` / `rede4_best` + Motor `v8.6` (25–27/12/2026) — Congelada em `dev-v8`
- **Novidades C++:** Opção UCI **`Contempt`** (`-50..100 cp`, padrão `0`, com escala dinâmica por material e avaliação da raiz).
- **Datasets & Treino:** Novos lotes `selfplay_v85_lote4..5.dat` (`30M`, gerados pela `rede2_best`) + `selfplay_v86_lote6..7.dat` (`30M`, gerados pela `rede3.1_best`, `2500` nós, `--sample-pct 50`) combinados com `dataset_unificado_v5_stm_bal.bin` (`56M`).
- **Matches & Lichess:**
  - `v8.6_1536_rede3.1_best` vs `rede2_best` (500j): **`130 - 70 - 300`** (**`+41,9 ± 19,2 Elo`**, LOS `100,0%`, 5 mates vs 0; Lichess pico **`2680`**).
  - `v8.6_1536_rede4_best` (Ép. 9) e `rede4.1_best` (Ép. 13): média `+6,3` / `+5,2 Elo` em 1000j vs `3.1` (`~2718`).

---

### `v9.0_1024_rede1` + Motor `v9.0` — Arquitetura Profunda Geração 6 (`DeepPairwiseSCReLU`, `25,3 MB`) (28/12/2026) — Branch `dev-v9`
- **Arquivo:** `Melhores_Redes/.../barba_branca_v9.0_1024_rede1.nnue` (`Magic = 0x77332215`, **`25.318.436` bytes**)
- **Arquitetura:** `DeepPairwiseNetV9` — `12.288 (16KB-HM) (+768) → 1024×2 (int16, QA=255) → Pairwise (512×2 = 1024 uint8 [0..127], >> 9) → L1 (16 neurônios, int8 QB=64, SCReLU) → L2 (32 neurônios, float32, SCReLU) → Out (32→1) + Skip (16→1)`, tudo fatorizado (`base + delta`) por **8 Output Buckets**.
- **Otimização AVX2 (`EvaluateV9AVX2`):** `Pairwise` vetorizado, extração branchless `nnz` (`constexpr kNnz[256][8]`), `L1` em `int8` transposto `(8, 256, 16, 4)` com `_mm256_maddubs_epi16` desenrolado 2× e `L2/Out/Skip` em `float32` AVX2 (`+22,5%` NPS no Kiwipete: `406 → 497 kNPS`).
- **Dataset & Treino (`treinar_colab_barba_branca_v9.py`, GPU `L4`):**
  - `60M` self-play (`lote4..7.dat`) + `56,01M` `dataset_unificado_v5_stm_bal.bin` = **`115.715.174` posições/época** (`14` épocas, `batch 32768`, `lr 1e-3 → 1e-5`, `warmup 400`, `ft_dropout 0.03`, `0.85 * WDL_MSE(K=4) + 0.15 * SmoothL1`, `game_wdl_lambda 0.25`).
- **Validação (Época 14 — `rede1`):**
  - `Treino`: `loss=0,029155`, `MAE=41,35 cp` | `SP-Val`: `loss=0,038542`, `MAE=47,96 cp`, `Viés=+2,05 cp`.
  - `validador_novo.bin`: `AB=69,11`, `MJ=86,68`, `FIN=74,14`, **`SEM_MATE=72,77 cp`**, **`GLOBAL=80,10 cp`** | `max|ft|=896`, `max|l1_i8|=78`.
  - Validação C++ bit a bit: `TESTE 1 = 0 cp`, `TESTE 1B = 0 cp`, `TESTE 2A (AVX2 vs Escalar) = 0 cp`.
- **Matches (`UHO_4060_v4.epd`, `-repeat`):**
  - vs `v8.6_1536_rede3.1_best` (500j): **`144 - 113 - 243`** (**`+21,6 ± 21,8 Elo`**, LOS `97,3%`; est. **`~2734`**).
  - vs `v9.0_1024_rede1_best` (Ép. 9, 500j): `121 - 116 - 263` (`+3,5 Elo`).
  - Lichess (C++ pré-fixes): oscilou entre `2625` e `2680` Blitz.

---

### Motor `v9.1` & `v9.1.1` — Correção 3-Fold, `K+B+RP`, Fail-Soft & Time Management (29/12/2026)
- **Mesma rede campeã:** `v9.0_1024_rede1.nnue` embutida.
- **Novidades C++ (`Busca.h/.cpp`, `Avaliacao.cpp`, `UCI.h/.cpp`):**
  - **Fix `Busca::is_draw`:** passou a exigir `>= 2` ocorrências prévias em `ptr_historico` (3-fold real), eliminando falsos empates `0.00` em repetições 2-fold pré-raiz (comprovado no lance 100 de `CYvh238R`: `0 cp` → `-1126 cp`).
  - **Fortaleza `K+B+RP` em `Avaliacao.cpp`:** reconhece Rei + Bispo(s) da cor errada + peão(s) de torre (`a`/`h`) vs Rei sozinho (`0 cp` quando o rei defensor está a `dist <= 1` da casa de promoção; `eval / 8` caso contrário).
  - **`rule50 > 20`:** desconto da regra dos 50 lances inicia só após 20 plies sem progresso (`(220 - rule50) / 200`), evitando inverter `improving` artificialmente.
  - **Fail-Soft real em `alphabeta()` e `quiesce()`:** destravou *Double Extensions* e re-buscas pós-LMR (mantendo clamp seguro em `alfa` quando `pruned_any == true`) + proteção de `killer_moves`/`counter_moves` durante `in_singular` + Multi-Cut retornando `singular_beta`.
  - **Time Management + `go nodes`:** fator de abertura progressivo (`45% → 100%` nos primeiros 16 plies), teto `hard_ms <= 30%` do tempo restante, `limite_suave` em `85% * 75%` na `v9.1.1` e suporte efetivo a `go nodes X` (`uint64_t`).
- **Matches (`UHO_4060_v4.epd`, `15+0.1`, `-repeat`):**
  - `v9.1_1024_rede1` vs `v9.0_1024_rede1` (360j): **`96 - 75 - 189 [52,9%]`** → **`+20,3 ± 24,7 Elo`** (`LOS 94,6%`, Brancas `72,8%`, apenas 5 derrotas em 180j de Brancas).
  - `v9.1.1_1024_rede1` (`85LL`): ganho transitivo estimado de **`~+21,0 Elo`** sobre `v9.1` (est. **`~2775`**).

---

### Motor `v9.2` (`v9.2_1024_rede1`) — Redução de EBF, Podas Ampliadas & `root_depth` (29/12/2026)
- **Mesma rede campeã:** `v9.0_1024_rede1.nnue` embutida (`BarbaBranca-v9.2.1-win-x64-avx2.exe`).
- **Novidades C++ (`Busca.cpp`):**
  - **Correção de `improving` invertido no `RFP`** + ampliação para `profundidade <= 8` com margem `max(60, 75*d - (improving ? 20*d : 0))`.
  - **Teto de Check Extension:** `root_depth` no `SearchWorker` com limite `ply < 2 * w.root_depth` (mantendo extensão em `profundidade == 0` para preservar tática de horizonte).
  - **Podas de quietos ampliadas:** `LMP` (`4 + d^2` / `3 + d^2/2`) e `Futility` (`120*d` / `85*d`) até `profundidade <= 6`; `History Pruning` até `profundidade <= 5`.
  - **`LMR_TABLE` mais seletiva:** `0.85 + log(d) * log(m) / 2.00` (antes `0.75 + ... / 2.25`).
  - **Otimizações de velocidade:** guarda rápido `eval + 1100 >= beta + 180` no `ProbCut` e `SEE` preguiçoso na `quiesce()` (`agressor > vitima || is_promo`).
- **Benchmarks & Match `v9.2`:**
  - `position startpos go depth 18`: caiu de **`2.300.063` nós (`2.875 ms`)** → **`817.936` nós (`1.154 ms`)** — **`-64,4%` nós / `2,5×` mais rápido** (`+1,5` a `+2` plies extras pelo mesmo tempo!).
  - Match **`v9.2_1024_rede1`** vs `v9.1.1_1024_rede1` (**1.080 jogos**, `UHO_4060_v4.epd`, `15+0.1`, `-repeat`): consolidou **`+6,4 ± 14,2 Elo`** (`LOS 81,3%`; parcial inicial de 360j havia sido `102 - 81 - 177` = `+20,3`; est. **`~2782`**).

---

### Motor `v9.3` — Datagen Pro & Portabilidade Linux (`Datagen.h/.cpp`, `Barba_Branca.cpp`, `Tabuleiro.h/.cpp`, `GeradorMovimentos.cpp`)
- **Novidades C++:**
  - Suporte a `--book UHO_Lichess_4852_v1.epd` (parser seguro de EPD), `--book-pct`, `--endgame-pct` (finais práticos 6–10 peças), `--depth 18` e `--clamp 1500`.
  - Filtro `n_pcs >= 6` (mantém 100% dos finais de 3–5 peças delegados ao `dataset_Finais_6.5M.bin`), `set_from_fen(fen, true)` silencioso e `start_record_ply = 16 + extra_plies`.
  - Adjudicação de empate (`ply >= 80`, `|score| <= 15`, `streak >= 10`) e amostragem balanceada por fase (`AB 1.40x / MJ 1.25x / FIN 0.40x`).
  - Fix de portabilidade Linux em `GeradorMovimentos.cpp`.
- **Produção de dados (`--nodes 3500`, `--depth 18`, `--clamp 1500`, `UHO_Lichess_4852_v1.epd`):**
  - `selfplay_v93_lote1..6.dat`: **`60M`** posições limpas (`~26% AB | 32% MJ | 42% FIN`).

---

### Motor `v9.4` (`v9.4_1024_rede1`) — Lazy Threat-Indexed History & Fix LMR `is_bad_capture`
- **Rede utilizada na validação:** `v9.0_1024_rede1.nnue` embutida.
- **Novidades C++ (`Busca.h/.cpp`):**
  - **Lazy Threat-Indexed History:** `history_moves` expandida para `int16_t[2][64][64][2][2]` (`64 KB`/worker), indexada por ameaça na casa de origem/destino via `calcular_ameacas()` com cache preguiçoso `picker.get_ameacas()`.
  - **Fix LMR `is_bad_capture`:** passou a usar `captures_count` em vez de `moves_searched` (que era inflado pelos ~30 quietos anteriores), eliminando cegueira em sacrifícios táticos (`36... Bxe4!!` em `6ij6i7ND` encontrado na `depth 12 / 153 ms` vs não encontrado na `depth 18`).
- **Benchmarks, Matches & Lichess `v9.4`:**
  - Velocidade: **`~732k–771k NPS`** em 1 thread.
  - `v9.4-beta` (Lazy Threat-Indexed History) vs `v9.2`: **`+11,1 ± 17,4 Elo`** (`LOS 89,5%`, `720j`).
  - `v9.4` final (Fix LMR `is_bad_capture`) vs `v9.4-beta`: **`+18,0 ± 25,7 Elo`** (`LOS 91,6%`, `348j`).
  - **Acumulado `v9.4` vs `v9.2`:** **`~+29,1 Elo`** (**`~+76,8 Elo` puros no C++ desde a `v9.0`**; est. **`~2811`**).
  - **Produção de dados (`v9.4`):** `selfplay_v94_lote1..2.dat` (`20M` posições limpas, `~39% AB | 43% MJ | 18% FIN`), elevando o total limpo para **`80M`** (`~29,3% AB | ~34,8% MJ | ~36,0% FIN(6–13p)`).
  - **Lichess (`@BarbaBrancaBot`, `Threads=2`, `Hash=256`):** versão mais estável acima de `2660` até então — venceu consistentemente e pouco empatou contra motores mais fracos, manteve equilíbrio (`V/E/D`) contra adversários da mesma faixa e **mais empatou do que perdeu contra motores `> 2850`**, sem quedas de depth para 12–13 em meio-jogo aberto. **Aposentada em `2667` Blitz** e substituída pela `v9.5_1024_hibrida1`.

---

### Redes `v9.5` — **`v9.5_1024_hibrida1` (Ép. 14 — CAMPEÃ ATUAL)**
- **Arquitetura:** Geração 6 Deep (`0x77332215`, `25.318.436` bytes — `12.288 (16KB-HM) (+768) → 1024×2 → Pairwise → L1(16) → L2(32) → 1 + Skip`, `8OB`) rodando no motor C++ `v9.4`.
- **Script & Receita Campeã (`treinar_colab_barba_branca_v9.py` ORIGINAL, GPU `L4`):**
  - Treino **do zero** (sem `--resume`), `14` épocas, `batch 32768`, `lr 1e-3 → 1e-5`, `ft_dropout=0.03`, `0.85 * WDL_MSE(K=4.0) + 0.15 * SmoothL1`, `game_wdl_lambda=0.25`.
- **Linha Híbrida (`80M v9.3/v9.4 + 56M v5 = 135,7M` posições):**
  - **`v9.5_1024_hibrida1` (Ép. 14 — NOVA CAMPEÃ ATUAL):**
    - **Validação:** `SP-Val = 42,27 cp`, `LR = 1e-5`, `validador_novo`: `AB=69,02 | MJ=87,78 | FIN=82,85 | SEM_MATE=73,45 | GLOBAL=82,58`.
    - **Match vs `v9.5_1024_rede1` (600j UHO):** **`190 - 149 - 261 [53,4%]`** (`Brancas 153 - 21 - 126 [72,0%]`, `Pretas 37 - 128 - 135 [34,8%]`, `DrawRatio 43,5%`, `0` timeouts, `1` mate vs `2`) → **`+23,8 ± 20,9 Elo`**, **LOS `98,7%`**; est. **`~2835`**!
    - **Lichess (`@BarbaBrancaBot`):** assumiu como titular substituindo a `v9.4_1024_rede1` (`2667`).
  - **`v9.5_1024_hibrida1_best2` (Ép. 11):** `187 - 159 - 285 [52,2%]` vs `v9.5_1024_rede1` (`+15,4 ± 20,1 Elo`, LOS `93,4%`, `631j` UHO `5+0.1`; est. `~2826`).
  - **`v9.5_1024_hibrida1_best` (Ép. 10):** `105 - 98 - 157 [51,0%]` vs `v9.5_1024_rede1` (`+6,8 ± 27,0 Elo`, `360j` UHO `15+0.1`; est. `~2818`).
- **Linha 100% Autoral (`v9.4_1024_autoral86m_best` — Descartada):**
  - `80M v9.3/v9.4 + 6,5M dataset_Finais_6.5M.bin = 86,5M` posições do zero (`14/14` recordes `SP-Val = 42,79 cp`), descartada por ficar abaixo da híbrida em força real (volume autoral ainda insuficiente + `6,5M` de finais 3–5p com mate em 1 = `1500 cp` sem `game_wdl`). Substituída pelo plano `v9.6` rumo a `150M` autorais nativos.

---

### Motor `v9.6` — Datagen Pro 8-Buckets & Finais 3–5p Nativos (`Datagen.h/.cpp`, `Barba_Branca.cpp`) *(02/01/2027)*
- **Rede geradora:** `v9.5_1024_hibrida1` (`~2835` relativo).
- **Novidades C++:**
  - **Bucket 0 (`3–5` peças) nativo:** novo `gerar_final_3_5_pecas()` (peões, torres, menores, damas e desequilíbrios `3–5p` simétricos 50/50) + redução do corte mínimo de gravação de `n_pcs >= 6` para `n_pcs >= 3`, eliminando o uso do dataset sintético `6,5M` (`mate em 1 = 1500 cp`).
  - **Balanceamento direto nos 8 Output Buckets (`kBucketMult[8]`):** `{200, 30, 45, 110, 130, 140, 150, 165}` desenhado para os novos `70M` compensarem a distribuição dos `80M` anteriores (`v9.3/v9.4`) e entregarem `150M` equilibrados em `B0..B7`.
  - **CLI & Diversidade:** novo flag `--endgame35-pct` (padrão `15%`), `--endgame-pct` padrão `5%`, `--book-pct 80`, `--nodes 5000`, `extra_plies = 2..3` após o livro UHO, `min_draw_ply = 30` em finais e telemetria completa `B0..B7` no resumo final.
- **Meta de produção (`v9.6`):** `selfplay_v96_lote1..7.dat` (`70M` novas posições → **`150M` autorais totais** em `3–32` peças).

---

### Modelo para Copiar nas Próximas Redes (`v9.6_1024_autoral150m`, `v9.6_1024_hibrida2`, `v10`...)
- **Arquivo:** `Melhores_Redes/...`
- **Arquitetura:** ...
- **Datasets de origem:** ...
- **Script de preparação/treino:** ...
- **Hiperparâmetros:** épocas, batch, lr, loss...
- **Validação:** SP-Val / MAE Global / por camada...
- **Matches (`tc=5+0.1` / `15+0.1`):** placar e Elo...