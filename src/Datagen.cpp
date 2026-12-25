#include "Datagen.h"
#include "Busca.h"
#include "GeradorMovimentos.h"
#include "Tabuleiro.h"
#include "bit_utils.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

namespace {

    static constexpr const char* STARTPOS_FEN =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    inline SelfPlayEntry empacotar_posicao(const Tabuleiro& tab, int score_cp) {
        SelfPlayEntry e{};
        e.occ = tab.get_ocupadas();
        Bitboard b = e.occ;
        int idx = 0;

        while (b && idx < 32) {
            Casa sq = bit_para_casa(b);
            pop_lsb(b);
            Peca p = tab.get_peca_em(sq);
            uint8_t code = static_cast<uint8_t>(
                (cor_da_peca(p) == Cor::Preto ? 6 : 0) + to_u8(tipo_da_peca(p))
                );
            if ((idx & 1) == 0) {
                e.pieces[idx >> 1] = code;
            }
            else {
                e.pieces[idx >> 1] |= static_cast<uint8_t>(code << 4);
            }
            idx++;
        }

        e.score_cp = static_cast<int16_t>(std::clamp(score_cp, -1200, 1200));
        e.stm = (tab.get_lado_a_jogar() == Cor::Branco) ? 0 : 1;
        e.wdl = 0;
        e.piece_count = static_cast<uint8_t>(idx);
        return e;
    }

    inline bool eh_repeticao_3x(const std::vector<Bitboard>& hist, int rule50) {
        if (hist.size() < 5) return false;
        const Bitboard k = hist.back();
        const int sz = static_cast<int>(hist.size());
        const int start = std::max(0, sz - 1 - rule50);
        int reps = 1;
        for (int i = sz - 3; i >= start; i -= 2) {
            if (hist[i] == k) {
                if (++reps >= 3) return true;
            }
        }
        return false;
    }

} // namespace

namespace Datagen {

    void executar(const DatagenConfig& cfg) {
        const int n_threads = std::clamp(cfg.threads, 1, 64);

        const int sample_pct = std::clamp(cfg.sample_pct, 1, 100);

        FILE* fout = std::fopen(cfg.output_path.c_str(), "wb");
        if (!fout) {
            std::cerr << "[Datagen] ERRO ao criar arquivo: " << cfg.output_path << std::endl;
            return;
        }
        static constexpr size_t BUFSZ = 1 << 20;
        std::vector<char> io_buf(BUFSZ);
        std::setvbuf(fout, io_buf.data(), _IOFBF, BUFSZ);

        std::cout << "====================================================================\n"
            << "  BarbaBranca v8.6 — Self-Play Datagen C++ (32 bytes/pos, Eval+WDL)\n"
            << "  Threads: " << n_threads
            << " | Nodes/lance: " << cfg.nodes_per_move
            << " | Sample: " << sample_pct << "%"
            << " | Meta: " << cfg.target_positions << " pos\n"
            << "  Saida:   " << cfg.output_path
            << " | Hash/thread: " << cfg.hash_mb_per_thread << " MB\n"
            << "====================================================================\n" << std::flush;

        std::mutex io_mtx;
        std::atomic<uint64_t> total_pos{ 0 };
        std::atomic<uint64_t> total_games{ 0 };
        std::atomic<uint64_t> wins_w{ 0 };
        std::atomic<uint64_t> draws{ 0 };
        std::atomic<uint64_t> wins_b{ 0 };
        std::atomic<bool> done{ false };

        const auto t0 = std::chrono::steady_clock::now();
        auto last_print = t0;
        uint64_t last_flush = 0;

        auto worker_fn = [&](int tid) {
            std::mt19937_64 rng(cfg.seed ^ (static_cast<uint64_t>(tid + 1) * 0x9E3779B97F4A7C15ULL));

            Busca busca;
            busca.set_threads(1);
            busca.redimensionar_tt(cfg.hash_mb_per_thread);

            Tabuleiro tab;
            ListaMovimentosPilha legais;
            std::vector<Bitboard> historico;
            historico.reserve(512);
            std::vector<SelfPlayEntry> game_buf;
            game_buf.reserve(300);

            while (!done.load(std::memory_order_relaxed)) {
                busca.limpar_memoria();
                tab.set_from_fen(STARTPOS_FEN);
                historico.clear();
                historico.push_back(tab.get_chave_zobrist());
                game_buf.clear();

                
                // 1. Abertura aleatoria controlada (8 a 11 plies — 50/50 Brancas/Pretas)
                const int open_plies = 8 + static_cast<int>(rng() & 3ULL);
                bool abertura_ok = true;
                for (int p = 0; p < open_plies; ++p) {
                    GeradorMovimentos::gerar_movimentos(tab, legais);
                    if (legais.contador == 0 || tab.tem_material_insuficiente()) {
                        abertura_ok = false;
                        break;
                    }
                    int idx = static_cast<int>(rng() % static_cast<uint64_t>(legais.contador));
                    tab.fazer_movimento(legais.lances[idx]);
                    historico.push_back(tab.get_chave_zobrist());
                }
                if (!abertura_ok) continue;

                // Filtro de abertura equilibrada (evita aberturas aleatorias ja perdidas)
                int init_sc = 0;
                busca.buscar_datagen(tab, 1500, historico, init_sc, 8);
                if (std::abs(init_sc) > 300) continue;

                // 2. Partida self-play completa
                int8_t result_white = 0;
                int win_streak = 0;
                int draw_streak = 0;

                for (int ply = open_plies; ply < 400; ++ply) {
                    GeradorMovimentos::gerar_movimentos(tab, legais);
                    const Cor us = tab.get_lado_a_jogar();
                    const Cor them = (us == Cor::Branco) ? Cor::Preto : Cor::Branco;
                    const bool em_xeque = tab.casa_esta_atacada(tab.get_casa_rei(us), them);

                    if (legais.contador == 0) {
                        if (em_xeque) {
                            result_white = (us == Cor::Branco) ? -1 : +1;
                        }
                        else {
                            result_white = 0;
                        }
                        break;
                    }

                    if (tab.get_contador_regra50() >= 100 ||
                        tab.tem_material_insuficiente() ||
                        eh_repeticao_3x(historico, tab.get_contador_regra50())) {
                        result_white = 0;
                        break;
                    }

                    int score = 0;
                    Movimento best = busca.buscar_datagen(tab, cfg.nodes_per_move, historico, score, 12);

                    // Adjudicacao de vitoria
                    if (std::abs(score) >= 2000) {
                        win_streak += 2;
                    }
                    else if (std::abs(score) >= 1000) {
                        win_streak++;
                    }
                    else {
                        win_streak = 0;
                    }

                    if (win_streak >= 4) {
                        int8_t stm_res = (score > 0) ? +1 : -1;
                        result_white = (us == Cor::Branco) ? stm_res : static_cast<int8_t>(-stm_res);
                        break;
                    }

                    // Adjudicacao de empate
                    if (ply >= 60 && std::abs(score) <= 10) {
                        draw_streak++;
                        if (draw_streak >= 8) {
                            result_white = 0;
                            break;
                        }
                    }
                    else {
                        draw_streak = 0;
                    }

                    // Filtro cirurgico: posicoes quietas + subamostragem para dobrar diversidade de jogos
                    const bool is_capture = (best.peca_capturada != TipoPeca::NUM_TIPOS);
                    const bool is_promo = ((best.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum);
                    if (!em_xeque && !is_capture && !is_promo && std::abs(score) < 25000) {
                        if (sample_pct >= 100 || static_cast<int>(rng() % 100ULL) < sample_pct) {
                            game_buf.push_back(empacotar_posicao(tab, score));
                        }
                    }

                    tab.fazer_movimento(best);
                    historico.push_back(tab.get_chave_zobrist());
                }

                if (game_buf.empty()) continue;

                // Preenche WDL real da partida pela perspectiva STM de cada posicao
                for (auto& e : game_buf) {
                    e.wdl = (e.stm == 0) ? result_white : static_cast<int8_t>(-result_white);
                }

                // Grava lote de forma thread-safe
                {
                    std::lock_guard<std::mutex> lock(io_mtx);
                    if (!done.load(std::memory_order_relaxed)) {
                        uint64_t cur = total_pos.load(std::memory_order_relaxed);
                        uint64_t rem = (cur < cfg.target_positions) ? (cfg.target_positions - cur) : 0;
                        size_t to_write = static_cast<size_t>(std::min<uint64_t>(rem, game_buf.size()));

                        if (to_write > 0) {
                            std::fwrite(game_buf.data(), sizeof(SelfPlayEntry), to_write, fout);
                            cur += to_write;
                            total_pos.store(cur, std::memory_order_relaxed);
                            total_games.fetch_add(1, std::memory_order_relaxed);
                            if (result_white > 0) wins_w.fetch_add(1, std::memory_order_relaxed);
                            else if (result_white < 0) wins_b.fetch_add(1, std::memory_order_relaxed);
                            else draws.fetch_add(1, std::memory_order_relaxed);

                            if (cur - last_flush >= 50000) {
                                std::fflush(fout);
                                last_flush = cur;
                            }
                        }

                        if (cur >= cfg.target_positions) {
                            done.store(true, std::memory_order_relaxed);
                        }

                        auto now = std::chrono::steady_clock::now();
                        double since_print = std::chrono::duration<double>(now - last_print).count();
                        if (since_print >= 2.0 || done.load(std::memory_order_relaxed)) {
                            last_print = now;
                            double elapsed = std::chrono::duration<double>(now - t0).count();
                            double pps = (elapsed > 0.0) ? (static_cast<double>(cur) / elapsed) : 0.0;
                            double pct = (100.0 * static_cast<double>(cur)) / static_cast<double>(cfg.target_positions);
                            uint64_t g = total_games.load(std::memory_order_relaxed);
                            double pw = g ? (100.0 * wins_w.load() / g) : 0.0;
                            double pd = g ? (100.0 * draws.load() / g) : 0.0;
                            double pb = g ? (100.0 * wins_b.load() / g) : 0.0;
                            std::cout << "\r[Datagen] " << cur << "/" << cfg.target_positions
                                << " (" << std::fixed << std::setprecision(1) << pct << "%) | "
                                << g << " jogos (B:" << pw << "% E:" << pd << "% P:" << pb << "%) | "
                                << static_cast<uint64_t>(pps) << " pos/s | "
                                << std::setprecision(1) << (elapsed / 60.0) << " min   " << std::flush;
                        }
                    }
                }
            }
            };

        std::vector<std::thread> threads;
        threads.reserve(n_threads);
        for (int t = 0; t < n_threads; ++t) {
            threads.emplace_back(worker_fn, t);
        }
        for (auto& th : threads) {
            if (th.joinable()) th.join();
        }

        std::fflush(fout);
        std::fclose(fout);

        double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::cout << "\n[Datagen CONCLUIDO] " << total_pos.load() << " posicoes ("
            << (total_pos.load() * sizeof(SelfPlayEntry) / (1024.0 * 1024.0)) << " MiB) em "
            << std::fixed << std::setprecision(2) << (elapsed / 60.0) << " min -> "
            << cfg.output_path << std::endl;
    }

} // namespace Datagen