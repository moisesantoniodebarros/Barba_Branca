#include "Datagen.h"
#include "Busca.h"
#include "GeradorMovimentos.h"
#include "Tabuleiro.h"
#include "bit_utils.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

    static constexpr const char* STARTPOS_FEN =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    // Mesmo mapeamento de 8 Output Buckets da NNUE v8/v9:
    // B0: 2-5p | B1: 6-9p | B2: 10-13p | B3: 14-17p | B4: 18-21p | B5: 22-25p | B6: 26-29p | B7: 30-32p
    inline int output_bucket_de(int n_pcs) {
        return std::clamp((n_pcs - 2) >> 2, 0, 7);
    }

    inline SelfPlayEntry empacotar_posicao(const Tabuleiro& tab, int score_cp, int score_clamp) {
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

        e.score_cp = static_cast<int16_t>(std::clamp(score_cp, -score_clamp, score_clamp));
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

    inline bool eh_inteiro_str(const std::string& s) {
        if (s.empty()) return false;
        for (unsigned char c : s) {
            if (!std::isdigit(c)) return false;
        }
        return true;
    }

    // Extrai FEN limpa de linha EPD ou FEN (ignora opcodes como "bm", "ce", ";", etc.)
    std::string extrair_fen_de_epd(const std::string& linha) {
        size_t semi = linha.find(';');
        std::string limpa = (semi == std::string::npos) ? linha : linha.substr(0, semi);
        std::istringstream iss(limpa);
        std::string p[6];
        for (int i = 0; i < 4; ++i) {
            if (!(iss >> p[i])) return "";
        }
        if (p[0].find('/') == std::string::npos) return "";
        if (p[1] != "w" && p[1] != "b") return "";

        std::string t5, t6;
        if ((iss >> t5) && eh_inteiro_str(t5)) {
            p[4] = t5;
            if ((iss >> t6) && eh_inteiro_str(t6)) {
                p[5] = t6;
            }
            else {
                p[5] = "1";
            }
        }
        else {
            p[4] = "0";
            p[5] = "1";
        }

        return p[0] + " " + p[1] + " " + p[2] + " " + p[3] + " " + p[4] + " " + p[5];
    }

    std::vector<std::string> carregar_livro_epd(const std::string& path) {
        std::vector<std::string> fens;
        if (path.empty()) return fens;

        std::ifstream fin(path);
        if (!fin.is_open()) {
            std::cerr << "[Datagen] AVISO: Nao foi possivel abrir livro EPD: " << path << std::endl;
            return fens;
        }

        std::string linha;
        while (std::getline(fin, linha)) {
            if (!linha.empty() && linha.back() == '\r') linha.pop_back();
            std::string fen = extrair_fen_de_epd(linha);
            if (!fen.empty()) {
                fens.push_back(std::move(fen));
            }
        }
        return fens;
    }

    std::string montar_fen_de_array(const char b[64], bool branco_joga) {
        std::string fen;
        fen.reserve(64);
        for (int r = 7; r >= 0; --r) {
            int vaz = 0;
            for (int f = 0; f < 8; ++f) {
                char ch = b[r * 8 + f];
                if (ch == 0) {
                    vaz++;
                }
                else {
                    if (vaz > 0) { fen.push_back(static_cast<char>('0' + vaz)); vaz = 0; }
                    fen.push_back(ch);
                }
            }
            if (vaz > 0) fen.push_back(static_cast<char>('0' + vaz));
            if (r > 0) fen.push_back('/');
        }
        fen += branco_joga ? " w - - 0 1" : " b - - 0 1";
        return fen;
    }

    bool validar_final_gerado(Tabuleiro& tab, const std::string& fen) {
        if (!tab.set_from_fen(fen, true)) return false;

        const Cor us = tab.get_lado_a_jogar();
        const Cor them = (us == Cor::Branco) ? Cor::Preto : Cor::Branco;
        if (tab.casa_esta_atacada(tab.get_casa_rei(them), us)) return false;
        if (tab.tem_material_insuficiente()) return false;

        ListaMovimentosPilha leg;
        GeradorMovimentos::gerar_movimentos(tab, leg);
        return leg.contador > 0;
    }

    // Gera um final pratico realista de 3 a 5 pecas (Bucket 0 nativo)
    bool gerar_final_3_5_pecas(Tabuleiro& tab, std::mt19937_64& rng) {
        for (int tentativa = 0; tentativa < 32; ++tentativa) {
            char b[64];
            std::memset(b, 0, sizeof(b));

            int kw = static_cast<int>(rng() & 63ULL);
            int kb = static_cast<int>(rng() & 63ULL);
            int df = std::abs((kw & 7) - (kb & 7));
            int dr = std::abs((kw >> 3) - (kb >> 3));
            if (df <= 1 && dr <= 1) continue;

            b[kw] = 'K';
            b[kb] = 'k';

            auto colocar_livre = [&](char ch, bool peao) {
                for (int t = 0; t < 20; ++t) {
                    int sq = peao ? (8 + static_cast<int>(rng() % 48ULL)) : static_cast<int>(rng() & 63ULL);
                    if (b[sq] == 0) {
                        b[sq] = ch;
                        return true;
                    }
                }
                return false;
                };

            const bool inv = (rng() & 1ULL) != 0;
            auto peca_lado = [&](char upper_ch, bool mesmo_lado_forte) -> char {
                bool preto = inv ? mesmo_lado_forte : !mesmo_lado_forte;
                return preto ? static_cast<char>(std::tolower(static_cast<unsigned char>(upper_ch))) : upper_ch;
                };

            const int tipo = static_cast<int>(rng() % 100ULL);
            if (tipo < 25) {
                // 25% Finais puros de peoes (3..5 pecas): KP vs K, KPP vs K, KP vs KP, KPP vs KP
                int sub = static_cast<int>(rng() % 4ULL);
                if (sub == 0) {
                    colocar_livre(peca_lado('P', true), true);
                }
                else if (sub == 1) {
                    colocar_livre(peca_lado('P', true), true);
                    colocar_livre(peca_lado('P', true), true);
                }
                else if (sub == 2) {
                    colocar_livre('P', true);
                    colocar_livre('p', true);
                }
                else {
                    colocar_livre(peca_lado('P', true), true);
                    colocar_livre(peca_lado('P', true), true);
                    colocar_livre(peca_lado('P', false), true);
                }
            }
            else if (tipo < 50) {
                // 25% Finais de torre (3..5 pecas): KR vs K, KR vs KP, KRP vs KR, KR vs KPP, KRP vs KP
                int sub = static_cast<int>(rng() % 5ULL);
                if (sub == 0) {
                    colocar_livre(peca_lado('R', true), false);
                }
                else if (sub == 1) {
                    colocar_livre(peca_lado('R', true), false);
                    colocar_livre(peca_lado('P', false), true);
                }
                else if (sub == 2) {
                    colocar_livre('R', false);
                    colocar_livre('r', false);
                    colocar_livre(peca_lado('P', true), true);
                }
                else if (sub == 3) {
                    colocar_livre(peca_lado('R', true), false);
                    colocar_livre(peca_lado('P', false), true);
                    colocar_livre(peca_lado('P', false), true);
                }
                else {
                    colocar_livre(peca_lado('R', true), false);
                    colocar_livre(peca_lado('P', true), true);
                    colocar_livre(peca_lado('P', false), true);
                }
            }
            else if (tipo < 70) {
                // 20% Finais de pecas menores (4..5 pecas): KBP/KNP vs K, menores c/ peao, KBN/KBB vs K, menor vs peao
                int sub = static_cast<int>(rng() % 5ULL);
                if (sub == 0) {
                    colocar_livre(peca_lado('B', true), false);
                    colocar_livre(peca_lado('P', true), true);
                }
                else if (sub == 1) {
                    colocar_livre(peca_lado('N', true), false);
                    colocar_livre(peca_lado('P', true), true);
                }
                else if (sub == 2) {
                    char m1 = (rng() & 1ULL) ? 'B' : 'N';
                    char m2 = (rng() & 1ULL) ? 'B' : 'N';
                    colocar_livre(peca_lado(m1, true), false);
                    colocar_livre(peca_lado(m2, false), false);
                    colocar_livre(peca_lado('P', true), true);
                }
                else if (sub == 3) {
                    colocar_livre(peca_lado('B', true), false);
                    colocar_livre(peca_lado((rng() & 1ULL) ? 'N' : 'B', true), false);
                }
                else {
                    char m = (rng() & 1ULL) ? 'B' : 'N';
                    colocar_livre(peca_lado(m, true), false);
                    colocar_livre(peca_lado('P', false), true);
                }
            }
            else if (tipo < 85) {
                // 15% Finais de dama (3..5 pecas): KQ vs K, KQ vs KP, KQ vs KR, KQP vs KQ, KQ vs menor
                int sub = static_cast<int>(rng() % 5ULL);
                if (sub == 0) {
                    colocar_livre(peca_lado('Q', true), false);
                }
                else if (sub == 1) {
                    colocar_livre(peca_lado('Q', true), false);
                    colocar_livre(peca_lado('P', false), true);
                }
                else if (sub == 2) {
                    colocar_livre(peca_lado('Q', true), false);
                    colocar_livre(peca_lado('R', false), false);
                }
                else if (sub == 3) {
                    colocar_livre('Q', false);
                    colocar_livre('q', false);
                    colocar_livre(peca_lado('P', true), true);
                }
                else {
                    colocar_livre(peca_lado('Q', true), false);
                    colocar_livre(peca_lado((rng() & 1ULL) ? 'B' : 'N', false), false);
                }
            }
            else {
                // 15% Desequilibrios / conversoes (4..5 pecas): KR vs menor, KPP vs menor, KRP vs menor, menor+P vs P
                int sub = static_cast<int>(rng() % 4ULL);
                char m = (rng() & 1ULL) ? 'B' : 'N';
                if (sub == 0) {
                    colocar_livre(peca_lado('R', true), false);
                    colocar_livre(peca_lado(m, false), false);
                }
                else if (sub == 1) {
                    colocar_livre(peca_lado(m, true), false);
                    colocar_livre(peca_lado('P', false), true);
                    colocar_livre(peca_lado('P', false), true);
                }
                else if (sub == 2) {
                    colocar_livre(peca_lado('R', true), false);
                    colocar_livre(peca_lado('P', true), true);
                    colocar_livre(peca_lado(m, false), false);
                }
                else {
                    colocar_livre(peca_lado(m, true), false);
                    colocar_livre(peca_lado('P', true), true);
                    colocar_livre(peca_lado('P', false), true);
                }
            }

            std::string fen = montar_fen_de_array(b, (rng() & 1ULL) != 0);
            if (validar_final_gerado(tab, fen)) return true;
        }
        return false;
    }

    // Gera um final pratico realista de 6 a 10 pecas (Buckets 1 e 2)
    bool gerar_final_aleatorio(Tabuleiro& tab, std::mt19937_64& rng) {
        for (int tentativa = 0; tentativa < 32; ++tentativa) {
            char b[64];
            std::memset(b, 0, sizeof(b));

            int kw = static_cast<int>(rng() & 63ULL);
            int kb = static_cast<int>(rng() & 63ULL);
            int df = std::abs((kw & 7) - (kb & 7));
            int dr = std::abs((kw >> 3) - (kb >> 3));
            if (df <= 1 && dr <= 1) continue;

            b[kw] = 'K';
            b[kb] = 'k';

            auto colocar_livre = [&](char ch, bool peao) {
                for (int t = 0; t < 20; ++t) {
                    int sq = peao ? (8 + static_cast<int>(rng() % 48ULL)) : static_cast<int>(rng() & 63ULL);
                    if (b[sq] == 0) {
                        b[sq] = ch;
                        return true;
                    }
                }
                return false;
                };

            const int tipo = static_cast<int>(rng() % 100ULL);
            if (tipo < 20) {
                // 20% Finais puros de peoes (6..10 pecas)
                int pw = 2 + static_cast<int>(rng() % 3ULL);
                int pb = 2 + static_cast<int>(rng() % 3ULL);
                for (int i = 0; i < pw; ++i) colocar_livre('P', true);
                for (int i = 0; i < pb; ++i) colocar_livre('p', true);
            }
            else if (tipo < 50) {
                // 30% Finais de torres
                int sub = static_cast<int>(rng() % 3ULL);
                if (sub == 0) {
                    colocar_livre('R', false);
                    colocar_livre('r', false);
                    int pw = 1 + static_cast<int>(rng() % 3ULL);
                    int pb = 1 + static_cast<int>(rng() % 3ULL);
                    for (int i = 0; i < pw; ++i) colocar_livre('P', true);
                    for (int i = 0; i < pb; ++i) colocar_livre('p', true);
                }
                else if (sub == 1) {
                    colocar_livre('R', false); colocar_livre('R', false);
                    colocar_livre('r', false); colocar_livre('r', false);
                    int pw = 1 + static_cast<int>(rng() % 2ULL);
                    int pb = 1 + static_cast<int>(rng() % 2ULL);
                    for (int i = 0; i < pw; ++i) colocar_livre('P', true);
                    for (int i = 0; i < pb; ++i) colocar_livre('p', true);
                }
                else {
                    bool inv = (rng() & 1ULL) != 0;
                    colocar_livre(inv ? 'r' : 'R', false);
                    char menor = (rng() & 1ULL) ? (inv ? 'B' : 'b') : (inv ? 'N' : 'n');
                    colocar_livre(menor, false);
                    int pw = 2 + static_cast<int>(rng() % 2ULL);
                    int pb = 2 + static_cast<int>(rng() % 2ULL);
                    for (int i = 0; i < pw; ++i) colocar_livre('P', true);
                    for (int i = 0; i < pb; ++i) colocar_livre('p', true);
                }
            }
            else if (tipo < 75) {
                // 25% Finais de pecas menores
                int sub = static_cast<int>(rng() % 2ULL);
                if (sub == 0) {
                    colocar_livre((rng() & 1ULL) ? 'B' : 'N', false);
                    colocar_livre((rng() & 1ULL) ? 'b' : 'n', false);
                    int pw = 2 + static_cast<int>(rng() % 2ULL);
                    int pb = 2 + static_cast<int>(rng() % 2ULL);
                    for (int i = 0; i < pw; ++i) colocar_livre('P', true);
                    for (int i = 0; i < pb; ++i) colocar_livre('p', true);
                }
                else {
                    colocar_livre((rng() & 1ULL) ? 'B' : 'N', false);
                    colocar_livre((rng() & 1ULL) ? 'B' : 'N', false);
                    colocar_livre((rng() & 1ULL) ? 'b' : 'n', false);
                    colocar_livre((rng() & 1ULL) ? 'b' : 'n', false);
                    int pw = 1 + static_cast<int>(rng() % 2ULL);
                    int pb = 1 + static_cast<int>(rng() % 2ULL);
                    for (int i = 0; i < pw; ++i) colocar_livre('P', true);
                    for (int i = 0; i < pb; ++i) colocar_livre('p', true);
                }
            }
            else {
                // 25% Finais de damas ou dama vs torre + menor
                if (rng() & 1ULL) {
                    colocar_livre('Q', false);
                    colocar_livre('q', false);
                    int pw = 1 + static_cast<int>(rng() % 3ULL);
                    int pb = 1 + static_cast<int>(rng() % 3ULL);
                    for (int i = 0; i < pw; ++i) colocar_livre('P', true);
                    for (int i = 0; i < pb; ++i) colocar_livre('p', true);
                }
                else {
                    bool inv = (rng() & 1ULL) != 0;
                    colocar_livre(inv ? 'q' : 'Q', false);
                    colocar_livre(inv ? 'R' : 'r', false);
                    colocar_livre((rng() & 1ULL) ? (inv ? 'B' : 'b') : (inv ? 'N' : 'n'), false);
                    int pw = 1 + static_cast<int>(rng() % 2ULL);
                    int pb = 1 + static_cast<int>(rng() % 2ULL);
                    for (int i = 0; i < pw; ++i) colocar_livre('P', true);
                    for (int i = 0; i < pb; ++i) colocar_livre('p', true);
                }
            }

            std::string fen = montar_fen_de_array(b, (rng() & 1ULL) != 0);
            if (validar_final_gerado(tab, fen)) return true;
        }
        return false;
    }

} // namespace

namespace Datagen {

    void executar(const DatagenConfig& cfg) {
        const int n_threads = std::clamp(cfg.threads, 1, 64);
        const int sample_pct = std::clamp(cfg.sample_pct, 1, 100);
        const int max_depth = std::clamp(cfg.max_depth, 4, 32);
        const int endgame35_pct = std::clamp(cfg.endgame35_pct, 0, 100);
        const int endgame_pct = std::clamp(cfg.endgame_pct, 0, 100 - endgame35_pct);
        const int book_pct = std::clamp(cfg.book_pct, 0, 100);
        const int score_clamp = std::clamp(cfg.score_clamp, 500, 30000);

        const std::vector<std::string> book_fens = carregar_livro_epd(cfg.book_path);

        FILE* fout = std::fopen(cfg.output_path.c_str(), "wb");
        if (!fout) {
            std::cerr << "[Datagen] ERRO ao criar arquivo: " << cfg.output_path << std::endl;
            return;
        }
        static constexpr size_t BUFSZ = 1 << 20;
        std::vector<char> io_buf(BUFSZ);
        std::setvbuf(fout, io_buf.data(), _IOFBF, BUFSZ);

        std::cout << "====================================================================\n"
            << "  BarbaBranca v9.6 Datagen Pro 8-Buckets (32 B/pos, 3-32p, Eval+WDL)\n"
            << "  Threads: " << n_threads
            << " | Nodes/lance: " << cfg.nodes_per_move
            << " | MaxDepth: " << max_depth
            << " | Sample: " << sample_pct << "%\n"
            << "  Meta:    " << cfg.target_positions << " pos"
            << " | Clamp: +-" << score_clamp << " cp"
            << " | Hash/thread: " << cfg.hash_mb_per_thread << " MB\n"
            << "  Book:    " << (book_fens.empty() ? "<nenhum>" : cfg.book_path)
            << " (" << book_fens.size() << " fens, " << book_pct << "% das aberturas)\n"
            << "  Finais:  " << endgame35_pct << "% (3-5p B0) | "
            << endgame_pct << "% (6-10p B1/B2)\n"
            << "  Saida:   " << cfg.output_path << "\n"
            << "====================================================================\n" << std::flush;

        // Multiplicadores calibrados para os 70M novos compensarem os 80M anteriores (v9.3/v9.4)
        // B0(2-5p), B1(6-9p), B2(10-13p), B3(14-17p), B4(18-21p), B5(22-25p), B6(26-29p), B7(30-32p)
        static constexpr int kBucketMult[8] = { 200, 30, 45, 110, 130, 140, 150, 165 };

        std::mutex io_mtx;
        std::atomic<uint64_t> total_pos{ 0 };
        std::atomic<uint64_t> total_games{ 0 };
        std::atomic<uint64_t> wins_w{ 0 };
        std::atomic<uint64_t> draws{ 0 };
        std::atomic<uint64_t> wins_b{ 0 };
        std::array<std::atomic<uint64_t>, 8> cnt_bucket{};
        for (auto& c : cnt_bucket) c.store(0, std::memory_order_relaxed);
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
                historico.clear();
                game_buf.clear();

                const int roll = static_cast<int>(rng() % 100ULL);
                const bool usar_final35 = (roll < endgame35_pct);
                const bool usar_final = !usar_final35 && (roll < endgame35_pct + endgame_pct);
                const bool usar_book = !usar_final35 && !usar_final && !book_fens.empty() &&
                    (static_cast<int>(rng() % 100ULL) < book_pct);

                int start_record_ply = 0;
                bool pos_ok = true;

                if (usar_final35) {
                    if (!gerar_final_3_5_pecas(tab, rng)) continue;
                    historico.push_back(tab.get_chave_zobrist());

                    int init_sc = 0;
                    busca.buscar_datagen(tab, 1500, historico, init_sc, 10);
                    // Em 3-5p aceitamos finais ganhos (+1000..+1500), descartando apenas mate imediato
                    if (std::abs(init_sc) >= 20000) continue;

                    // 1 ply de aquecimento para limpar pecas geradas penduradas
                    GeradorMovimentos::gerar_movimentos(tab, legais);
                    if (legais.contador == 0 || tab.tem_material_insuficiente()) {
                        pos_ok = false;
                    }
                    else {
                        int sc_tmp = 0;
                        Movimento m_tmp = busca.buscar_datagen(tab, 1500, historico, sc_tmp, 10);
                        tab.fazer_movimento(m_tmp);
                        historico.push_back(tab.get_chave_zobrist());
                    }
                    start_record_ply = 1;
                }
                else if (usar_final) {
                    if (!gerar_final_aleatorio(tab, rng)) continue;
                    historico.push_back(tab.get_chave_zobrist());

                    int init_sc = 0;
                    busca.buscar_datagen(tab, 1500, historico, init_sc, 10);
                    if (std::abs(init_sc) > 450) continue;

                    for (int k = 0; k < 2; ++k) {
                        GeradorMovimentos::gerar_movimentos(tab, legais);
                        if (legais.contador == 0 || tab.tem_material_insuficiente()) {
                            pos_ok = false;
                            break;
                        }
                        int sc_tmp = 0;
                        Movimento m_tmp = busca.buscar_datagen(tab, 1500, historico, sc_tmp, 10);
                        tab.fazer_movimento(m_tmp);
                        historico.push_back(tab.get_chave_zobrist());
                    }
                    start_record_ply = 2;
                }
                else if (usar_book) {
                    const std::string& fen = book_fens[rng() % book_fens.size()];
                    if (!tab.set_from_fen(fen, true)) continue;
                    historico.push_back(tab.get_chave_zobrist());

                    const int extra_plies = 2 + static_cast<int>(rng() & 1ULL); // 2 ou 3 plies para alta diversidade em B6/B7
                    for (int p = 0; p < extra_plies; ++p) {
                        GeradorMovimentos::gerar_movimentos(tab, legais);
                        if (legais.contador == 0 || tab.tem_material_insuficiente()) {
                            pos_ok = false;
                            break;
                        }
                        int idx = static_cast<int>(rng() % static_cast<uint64_t>(legais.contador));
                        tab.fazer_movimento(legais.lances[idx]);
                        historico.push_back(tab.get_chave_zobrist());
                    }
                    if (!pos_ok) continue;

                    int init_sc = 0;
                    busca.buscar_datagen(tab, 1500, historico, init_sc, 8);
                    if (std::abs(init_sc) > 350) continue;
                    start_record_ply = 16 + extra_plies;
                }
                else {
                    tab.set_from_fen(STARTPOS_FEN, true);
                    historico.push_back(tab.get_chave_zobrist());

                    const int open_plies = 8 + static_cast<int>(rng() & 3ULL);
                    for (int p = 0; p < open_plies; ++p) {
                        GeradorMovimentos::gerar_movimentos(tab, legais);
                        if (legais.contador == 0 || tab.tem_material_insuficiente()) {
                            pos_ok = false;
                            break;
                        }
                        int idx = static_cast<int>(rng() % static_cast<uint64_t>(legais.contador));
                        tab.fazer_movimento(legais.lances[idx]);
                        historico.push_back(tab.get_chave_zobrist());
                    }
                    if (!pos_ok) continue;

                    int init_sc = 0;
                    busca.buscar_datagen(tab, 1500, historico, init_sc, 8);
                    if (std::abs(init_sc) > 300) continue;
                    start_record_ply = open_plies;
                }

                if (!pos_ok) continue;

                const int min_draw_ply = (usar_final35 || usar_final) ? 30 : 80;
                int8_t result_white = 0;
                int win_streak = 0;
                int draw_streak = 0;

                for (int ply = start_record_ply; ply < 400; ++ply) {
                    GeradorMovimentos::gerar_movimentos(tab, legais);
                    const Cor us = tab.get_lado_a_jogar();
                    const Cor them = (us == Cor::Branco) ? Cor::Preto : Cor::Branco;
                    const bool em_xeque = tab.casa_esta_atacada(tab.get_casa_rei(us), them);

                    if (legais.contador == 0) {
                        result_white = em_xeque ? ((us == Cor::Branco) ? -1 : +1) : 0;
                        break;
                    }

                    if (tab.get_contador_regra50() >= 100 ||
                        tab.tem_material_insuficiente() ||
                        eh_repeticao_3x(historico, tab.get_contador_regra50())) {
                        result_white = 0;
                        break;
                    }

                    int score = 0;
                    Movimento best = busca.buscar_datagen(tab, cfg.nodes_per_move, historico, score, max_depth);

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

                    if (ply >= min_draw_ply && std::abs(score) <= 15) {
                        draw_streak++;
                        if (draw_streak >= 10) {
                            result_white = 0;
                            break;
                        }
                    }
                    else {
                        draw_streak = 0;
                    }

                    const int n_pcs = static_cast<int>(__popcnt64(tab.get_ocupadas()));
                    const bool is_capture = (best.peca_capturada != TipoPeca::NUM_TIPOS);
                    const bool is_promo = ((best.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum);
                    if (n_pcs >= 3 && !em_xeque && !is_capture && !is_promo && std::abs(score) < 25000) {
                        const int bucket = output_bucket_de(n_pcs);
                        const int eff_pct = std::clamp((sample_pct * kBucketMult[bucket]) / 100, 8, 100);

                        if (eff_pct >= 100 || static_cast<int>(rng() % 100ULL) < eff_pct) {
                            game_buf.push_back(empacotar_posicao(tab, score, score_clamp));
                        }
                    }

                    tab.fazer_movimento(best);
                    historico.push_back(tab.get_chave_zobrist());
                }

                if (game_buf.empty()) continue;

                for (auto& e : game_buf) {
                    e.wdl = (e.stm == 0) ? result_white : static_cast<int8_t>(-result_white);
                }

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

                            for (size_t k = 0; k < to_write; ++k) {
                                int bk = output_bucket_de(static_cast<int>(game_buf[k].piece_count));
                                cnt_bucket[bk].fetch_add(1, std::memory_order_relaxed);
                            }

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
        uint64_t tot = total_pos.load();
        std::cout << "\n[Datagen CONCLUIDO] " << tot << " posicoes ("
            << (tot * sizeof(SelfPlayEntry) / (1024.0 * 1024.0)) << " MiB) em "
            << std::fixed << std::setprecision(2) << (elapsed / 60.0) << " min -> "
            << cfg.output_path << "\n[Buckets 3-32p]";
        for (int b = 0; b < 8; ++b) {
            double pbk = tot ? (100.0 * cnt_bucket[b].load() / tot) : 0.0;
            std::cout << " B" << b << ":" << std::setprecision(1) << pbk << "%";
        }
        std::cout << std::endl;
    }

} // namespace Datagen