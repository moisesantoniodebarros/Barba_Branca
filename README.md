# BarbaBranca

**BarbaBranca** (`Barba_Branca v6_fac1.2`) is an original UCI chess engine written in **C++17**, powered by a Negamax/Alpha-Beta search, **Lazy SMP** multi-threading, and a self-trained **AVX2 NNUE** evaluation embedded directly into the Windows executable.

---

## Story & Origins

BarbaBranca started over 10 years ago out of pure curiosity after discovering Arena Chess GUI. Back then, as a hobbyist Delphi / Object Pascal programmer, I learned the UCI protocol and built my first bitboard move generator from scratch using pure bitwise operations — just enough for the engine to play its very first beginner-level game against me.

About 7 years ago, I rewrote the engine in **C++** (now developed in Microsoft Visual Studio 2022). Through countless refactors and bug hunts, it climbed into the ~1500+ Elo range. In 2024, I implemented my first 256-neuron NNUE (~2000 Elo), later upgrading to a self-trained **1024-neuron HalfKP NNUE** (`barba_branca_v6_fac.nnue`). In the `v6_fac1.0` → `v6_fac1.2` cycle, long-standing movegen/search bugs were eliminated (including an illegal en-passant-in-check bug, now 100% Perft-verified), along with the addition of SEE ordering, an atomic Lockless XOR Transposition Table, and Lazy SMP.

---

## Key Features

### Search
* **Negamax / Alpha-Beta** with Principal Variation Search (PVS) & TT cutoffs
* **Lazy SMP** multi-threading (`1` to `64` threads)
* **Atomic Lockless XOR Transposition Table** (16-byte compact entries)
* Iterative Deepening & Internal Iterative Reduction (IIR)
* Null Move Pruning (NMP), Late Move Reductions (LMR) with check/killer protection & `cut_node` handling
* Reverse Futility Pruning (RFP), Futility Pruning, Late Move Pruning (LMP)
* Static Exchange Evaluation (**SEE**) move ordering + Killer/History heuristics
* Soft/Hard UCI time management

### Evaluation (Self-Trained NNUE)
* **Architecture:** HalfKP `49,152 -> 1024` (CReLU, INT16/AVX2 `_mm256_madd_epi16`)
* **Training:** Feature Factorizer (`768 + 49,152`), Hybrid WDL + SmoothL1 loss, trained on `29,260,248` balanced positions
* **Standalone:** `barba_branca_v6_fac.nnue` (~96 MB) is embedded into the `.exe` via Windows resource (`101 RCDATA`), with optional disk loading via UCI `EvalFile`

---

## Benchmarks (`v6_fac1.1` / `v6_fac1.2`)

Matches played with `cutechess-cli`, `tc=10+0.1`, `Threads=1`, no opening book:

| Matchup | Score | Elo Difference |
| :--- | :--- | :--- |
| `v6_fac1.1` vs `v6_fac1.0` | `61 - 2 - 37` | **+235.4 ± 56.4 Elo** (LOS 100%) |
| `v6_fac1.1` vs Spike 1.4 (`CPUs=1`, `OwnBook=false`) | `210 - 47 - 43` (77.2%) | **+211.5 ± 42.1 Elo** |
| `v6_fac1.1` vs Stockfish (`UCI_Elo=3150`) | `33 - 108 - 59` (31.2%) | **-137.0 ± 42.3 Elo** (0 time losses) |

* **Kiwipete (`go movetime 3000`, `Threads=4`, `Hash=128`, cold TT):** `depth 16` in `2,651 ms` (**~1.99 MNPS**)
* **Perft Verification:** `startpos perft 5 = 4,865,609`, `Kiwipete perft 4 = 4,085,603`, `Pos3 perft 5 = 674,624`

---

## UCI Options

| Option | Type | Default | Range |
| :--- | :--- | :--- | :--- |
| `Hash` | spin | `64` | `1` – `4096` MB |
| `Threads` | spin | `1` | `1` – `64` |
| `Clear Hash` | button | — | Clears the Transposition Table |
| `Move Overhead` | spin | `30` | `0` – `1000` ms |
| `EvalFile` | string | `<embedded>` | Path to external `.nnue` or `<embedded>` |

---

## Requirements & Installation

* **OS:** Windows 64-bit (`x86-64`)
* **CPU:** **AVX2** and **POPCNT** support (Intel Haswell 2013+ / AMD Ryzen or newer)
* **Dependencies:** None (statically linked `/MT` build; the NNUE network is embedded inside the executable — just add the `.exe` to any UCI GUI such as CuteChess, Arena, BanksiaGUI, or Fritz)

---

## Development & AI Disclosure

BarbaBranca is an original hobby project developed over 10+ years of personal coding, study from classic chess programming forums/PDFs, and debugging. In recent years, as classic chess programming forums became quieter, I used AI assistants as a study/reference tool for technical Q&A, code review, and auxiliary Python data/training scripts.

---

## License

Licensed under the **GNU General Public License v3.0** — see the [LICENSE](LICENSE) file for details.