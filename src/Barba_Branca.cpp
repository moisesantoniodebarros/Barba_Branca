// src/Barba_Branca.cpp

#include "UCI.h"
#include "ataques.h"
#include "Zobrist.h"
#include "bit_tabl.h"
#include "bit_utils.h"
#include "Pesos.h"
#include "AvaliacaoPeoes.h"
#include "tipos.h"
#include "Nnue.h"
#include "Avaliacao.h"
#include "Datagen.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifdef _WIN32
#include <windows.h>
#endif

#include <clocale>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <cctype>
#include <filesystem>

namespace fs = std::filesystem;

// Descobre em qual pasta o .exe está rodando
std::string obter_diretorio_do_executavel() {
#ifdef _WIN32
    char buffer[MAX_PATH];
    GetModuleFileNameA(NULL, buffer, MAX_PATH);
    std::string caminho_completo(buffer);

    size_t ultima_barra = caminho_completo.find_last_of("\\/");
    if (ultima_barra != std::string::npos) {
        return caminho_completo.substr(0, ultima_barra + 1);
    }
#endif
    return "./";
}

// Procura "Melhores_Redes" subindo a partir da pasta do .exe (até 5 níveis)
std::string encontrar_pasta_redes(const std::string& pasta_inicial) {
    fs::path p(pasta_inicial);
    for (int i = 0; i < 5; ++i) {
        fs::path candidato = p / "Melhores_Redes";
        if (fs::exists(candidato) && fs::is_directory(candidato)) {
            return candidato.string();
        }
        if (!p.has_parent_path() || p.parent_path() == p) break;
        p = p.parent_path();
    }
    return "";
}

bool carregar_nnue_embutida() {
#ifdef _WIN32
    HRSRC res = FindResourceA(NULL, MAKEINTRESOURCEA(101), MAKEINTRESOURCEA(10));
    if (!res) return false;
    HGLOBAL mem = LoadResource(NULL, res);
    if (!mem) return false;
    DWORD sz = SizeofResource(NULL, res);
    const void* ptr = LockResource(mem);
    if (!ptr || sz == 0) return false;
    return NNUE::LoadFromMemory(ptr, static_cast<size_t>(sz));
#else
    return false;
#endif
}

// Espelha qualquer FEN verticalmente e inverte cores/turno/roque/en-passant
std::string espelhar_fen(const std::string& fen) {
    std::istringstream iss(fen);
    std::string board, stm, castling, ep, halfmove = "0", fullmove = "1";
    iss >> board >> stm >> castling >> ep;
    if (iss >> halfmove) iss >> fullmove;

    std::vector<std::string> ranks;
    std::stringstream ss(board);
    std::string rank;
    while (std::getline(ss, rank, '/')) {
        ranks.push_back(rank);
    }

    std::string novo_board;
    for (int i = static_cast<int>(ranks.size()) - 1; i >= 0; --i) {
        for (char c : ranks[i]) {
            if (std::isupper(static_cast<unsigned char>(c))) {
                novo_board += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            else if (std::islower(static_cast<unsigned char>(c))) {
                novo_board += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            else {
                novo_board += c;
            }
        }
        if (i > 0) novo_board += '/';
    }

    std::string novo_stm = (stm == "w") ? "b" : "w";

    std::string novo_castling;
    if (castling == "-") {
        novo_castling = "-";
    }
    else {
        if (castling.find('k') != std::string::npos) novo_castling += 'K';
        if (castling.find('q') != std::string::npos) novo_castling += 'Q';
        if (castling.find('K') != std::string::npos) novo_castling += 'k';
        if (castling.find('Q') != std::string::npos) novo_castling += 'q';
        if (novo_castling.empty()) novo_castling = "-";
    }

    std::string novo_ep = "-";
    if (ep != "-" && ep.size() == 2) {
        novo_ep = ep;
        novo_ep[1] = static_cast<char>(('9' - ep[1]) + '0');
    }

    return novo_board + " " + novo_stm + " " + novo_castling + " " + novo_ep + " " + halfmove + " " + fullmove;
}

void testar_espelhamento_nnue() {
    struct CasoTeste {
        const char* nome;
        const char* fen;
    };

    CasoTeste casos[] = {
        {"1. Inicial (STM/NSTM)",    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"2. Meio-jogo Assimetrico", "r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQ1RK1 b kq - 5 5"},
        {"3. Kiwipete (Roques)",     "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"},
        {"4. Final Reis Assimetric", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"},
        {"5. Simetrico Pretas",      "r2q1rk1/1pp2ppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP2PPP/R2Q1RK1 w - - 0 10"},
        {"6. Final En Passant",      "3r2k1/p4ppp/1p6/3pP3/8/1P4P1/P4P1P/3R2K1 w - d6 0 25"},
        {"7. Desequilibrio Dama",    "r1b1k2r/pp1n1ppp/2p1pn2/q2p4/1b1P4/2NBPN2/PPQ2PPP/R1B1K2R w KQkq - 2 8"},
        {"8. Peao Prestes Promover", "4k3/P7/8/8/8/8/7p/4K3 w - - 0 1"}
    };

    int DifTotal = 0;
    int falhas = 0;

    std::cout << "info string === TESTE 1: ESPELHAMENTO BRANCAS vs PRETAS ===\n";

    Tabuleiro tab;
    for (const auto& c : casos) {
        std::string fen_orig = c.fen;
        std::string fen_mirr = espelhar_fen(fen_orig);

        tab.set_from_fen(fen_orig);
        int score_orig = tab.avaliar_nnue();

        tab.set_from_fen(fen_mirr);
        int score_mirr = tab.avaliar_nnue();

        int diff = std::abs(score_orig - score_mirr);
        DifTotal += diff;
        if (diff != 0) falhas++;

        std::cout << "info string " << c.nome
            << " | ORIG=" << score_orig << " cp"
            << " | MIRR=" << score_mirr << " cp"
            << " | DIFF=" << diff << " cp"
            << (diff == 0 ? " [OK]" : " [FALHA]") << "\n";
    }

    std::cout << "info string === RESUMO TESTE 1: Falhas=" << falhas
        << " | DifTotal=" << DifTotal << " cp ===\n\n";
}

// Espelha qualquer FEN horizontalmente (colunas a <-> h) para validar HM da v8
std::string espelhar_fen_horizontal(const std::string& fen) {
    std::istringstream iss(fen);
    std::string board, stm, castling, ep, halfmove = "0", fullmove = "1";
    iss >> board >> stm >> castling >> ep;
    if (iss >> halfmove) iss >> fullmove;

    std::stringstream ss(board);
    std::string rank, novo_board;
    bool primeiro = true;
    while (std::getline(ss, rank, '/')) {
        if (!primeiro) novo_board += '/';
        primeiro = false;
        novo_board.append(rank.rbegin(), rank.rend());
    }

    std::string novo_ep = "-";
    if (ep != "-" && ep.size() == 2) {
        novo_ep = ep;
        novo_ep[0] = static_cast<char>('h' - (ep[0] - 'a'));
    }

    return novo_board + " " + stm + " - " + novo_ep + " " + halfmove + " " + fullmove;
}

void testar_espelhamento_horizontal_nnue() {
    if (!NNUE::GetConfig().use_hm) {
        std::cout << "info string === TESTE 1B: ESPELHAMENTO HORIZONTAL (HM=OFF nesta rede, pulado) ===\n\n";
        return;
    }

    struct CasoHM { const char* nome; const char* fen; };
    CasoHM casos[] = {
        {"1. Roque Curto vs Longo Sim", "r2q1rk1/ppp2ppp/2n2n2/3pp3/3PP3/2N2N2/PPP2PPP/R2Q1RK1 w - - 0 10"},
        {"2. Meio-jogo Assimetrico",    "2r2rk1/1p1qbppp/p2p1n2/4p3/4P3/1NN1BP2/PPP1Q1PP/2KR3R w - - 0 14"},
        {"3. Final Rei na Coluna H/A",  "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"},
        {"4. Final Torre Fileira 7",    "7r/4kp1p/1p3p2/8/8/2N3P1/PP3P1P/3K4 b - - 2 26"},
        {"5. Ataque Rei em g1/b1",      "r1bq1rk1/pp2b1pp/1np1pp2/4N2Q/2BP4/2PR4/P4PPP/R1B3K1 w - - 0 13"}
    };

    int dif_total = 0;
    int falhas = 0;
    std::cout << "info string === TESTE 1B: ESPELHAMENTO HORIZONTAL (HM a <-> h) ===\n";

    Tabuleiro tab;
    for (const auto& c : casos) {
        tab.set_from_fen(c.fen);
        int s1 = tab.avaliar_nnue();

        tab.set_from_fen(espelhar_fen_horizontal(c.fen));
        int s2 = tab.avaliar_nnue();

        int diff = std::abs(s1 - s2);
        dif_total += diff;
        if (diff != 0) falhas++;

        std::cout << "info string " << c.nome
            << " | ORIG=" << s1 << " cp"
            << " | HM=" << s2 << " cp"
            << " | DIFF=" << diff << " cp"
            << (diff == 0 ? " [OK]" : " [FALHA]") << "\n";
    }
    std::cout << "info string === RESUMO TESTE 1B: Falhas=" << falhas
        << " | DifTotal=" << dif_total << " cp ===\n\n";
}

void testar_escala_material_nnue() {
    struct Caso { const char* nome; const char* fen; };
    Caso casos[] = {
        {"0. Igual (Startpos)", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"1. +1 Peao (b7)",     "rnbqkbnr/p1pppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"2. +1 Cavalo (b8)",   "r1bqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"3. +1 Torre (a8)",    "1nbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQk - 0 1"},
        {"4. +1 Dama (d8)",     "rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"}
    };

    std::cout << "info string === TESTE 2 (PRELIMINAR): ESCALA MATERIAL ===\n";
    Tabuleiro tab;
    for (const auto& c : casos) {
        tab.set_from_fen(c.fen);
        int score = tab.avaliar_nnue();
        std::cout << "info string " << c.nome << " | score=" << score << " cp\n";
    }
    std::cout << "\n";
}

void testar_avx2_vs_escalar() {
    const char* fens[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "rnbqkbnr/p1pppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r1bqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "1nbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQk - 0 1",
        "rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
    };

    std::cout << "info string === TESTE 2A: AVX2 vs ESCALAR ===\n";

    Tabuleiro tab;
    for (int i = 0; i < 6; ++i) {
        tab.set_from_fen(fens[i]);
        int avx = tab.avaliar_nnue();
        int max_acc = 0;
        int esc = tab.avaliar_nnue_escalar_debug(max_acc);

        std::cout << "info string Pos " << i
            << " | AVX2=" << avx
            << " | ESC=" << esc
            << " | DIFF=" << (avx - esc)
            << " | MaxAbsAcc=" << max_acc << "\n";
    }
    std::cout << "\n";
}

void rodar_bateria_testes_nnue(const std::string& versao) {
    testar_espelhamento_nnue();
    testar_espelhamento_horizontal_nnue();
    testar_escala_material_nnue();
    testar_avx2_vs_escalar();

    Tabuleiro tab;
    std::cout << "info string === BENCHMARK REDE: " << versao << " ===\n";

    // ---------------------------------------------------------
    // 1. BENCHMARK PRINCIPAL (DifTotal nas 14 posições base)
    // ---------------------------------------------------------
    int DifTotal = 0;

    tab.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    int score = tab.avaliar_nnue();
    std::cout << "info string Score Inicial (Startpos): " << score << " cp => alvo 13/23 cp\n";
    DifTotal += std::abs(score - 23);

    struct BenchPos { const char* fen; int alvo; };
    BenchPos bench[] = {
        {"4n1k1/1b2qp2/1p2p2p/1Q6/2P5/P5BP/1P3PP1/7K b - - 0 29", 170},
        {"8/Pb6/5k2/1PB1pp1K/8/5P1P/6n1/8 b - - 0 53", 70},
        {"8/P7/5k1K/1PB1pp2/8/5b1P/6n1/8 b - - 1 54", 188},
        {"r1bqkb1r/pp3p1p/2n2p2/3Q4/8/6P1/PP2PPBP/RN2K1NR b - - 0 9", 1},
        {"r1b1kb1r/1p3p1p/1p3p2/8/8/2N3P1/PPnKPPBP/R5NR b - - 3 13", -90},
        {"4k2r/1B3p1p/1p3p2/5b2/3r4/2N1K1P1/PP3P1P/R7 b - - 1 20", 60},
        {"7r/4kp1p/1p3p2/8/8/2N3P1/PP3P1P/3K4 b - - 2 26", 200},
        {"r3nrk1/pppqbpp1/3p3p/4P3/3Q1B2/2N5/PPP2PPP/R2R2K1 w - - 0 13", 104},
        {"2rbnrk1/pQp2pp1/4q2p/3Np3/5B2/3R4/PPP2PPP/R5K1 w - - 1 17", 107},
        {"2Q1nrk1/p4pp1/1bp1N2p/8/8/5R2/P3qPPP/5RK1 w - - 4 24", 170},
        {"4n1k1/p4pp1/1bQ4p/4q3/P7/5R2/5PPP/5RK1 w - - 1 27", 622},
        {"r1bq1rk1/pp2b1pp/1np1pp2/4N2Q/2BP4/2PR4/P4PPP/R1B3K1 w - - 0 13", 56},
        {"r1bq1r2/pp2bkpQ/1np1p3/4p3/2BP4/2P4R/P4PPP/R1B3K1 w - - 1 15", 206}
    };

    for (const auto& b : bench) {
        tab.set_from_fen(b.fen);
        score = tab.avaliar_nnue();
        DifTotal += std::abs(score - b.alvo);
        std::cout << "info string " << b.fen << " | " << score << " cp => alvo " << b.alvo << " cp\n";
    }
    std::cout << "info string Diferenca Total: " << DifTotal << "\n\n";

    // Helper para os demais blocos temáticos
    struct BenchTema { const char* desc; const char* fen; const char* ref; };
    auto rodar_bloco = [&](const char* titulo, const auto& lista) {
        std::cout << "info string === " << titulo << " ===\n";
        for (const auto& item : lista) {
            tab.set_from_fen(item.fen);
            int s = tab.avaliar_nnue();
            std::cout << "info string " << item.desc << " | " << s << " cp => ref " << item.ref << "\n";
        }
        std::cout << "\n";
        };

    // ---------------------------------------------------------
    // 2. POSIÇÕES EXTRAS DE MEIO-JOGO E DESEQUILÍBRIO (inclui antigas /* */)
    // ---------------------------------------------------------
    BenchTema extras_meio_jogo[] = {
        {"Dama vs Rei (b)",            "8/6k1/8/8/2Q5/8/8/4K3 b - - 0 1", "-531 cp"},
        {"Meio-jogo tatico 1 (b)",     "r1b2b1r/pp2kppp/n2Np3/2Pp1nP1/3Q4/2B5/PPP1NPP1/R3KB1R b KQ - 0 13", "-672 / -2374 cp"},
        {"Meio-jogo tatico 2 (b)",     "r1bqkb1r/pp3ppp/5n2/2P1n3/3P4/8/PP2PPPP/RN1QKBNR b KQkq - 0 8", "198 / 161 cp"},
        {"Meio-jogo complexo 3 (w)",   "3r2k1/p1rq1b1p/Qpp2b1P/5p2/1P1PpNp1/4P1P1/PBR2P2/2R3K1 w - - 1 31", "300 / 230 cp"},
        {"Meio-jogo complexo 4 (w)",   "4r1k1/p5q1/b1p1rb2/2Ppnp2/N3p1pP/PP5P/1B1QPPB1/2RR3K w - - 0 31", "-355 / -812 cp"}
    };
    rodar_bloco("TEMA 1: MEIO-JOGO E DESEQUILIBRIOS", extras_meio_jogo);

    // ---------------------------------------------------------
    // 3. MATERIAL REMOVIDO NA POSIÇÃO INICIAL (Dama, Peão, Cavalo, Bispo, Torre)
    // ---------------------------------------------------------
    BenchTema material_inicial[] = {
        // Dama
        {"Sem Dama Brancas (w)",     "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNB1KBNR w KQkq - 0 1", "-725 / -2249 cp"},
        {"Sem Dama Brancas (b)",     "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNB1KBNR b KQkq - 0 1", "506 / 9897 cp"},
        {"Sem Dama Pretas (w)",      "rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "508 / 9949 cp"},
        {"Sem Dama Pretas (b)",      "rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1", "-724 / -2305 cp"},
        // Peão e2/e7
        {"Sem Peao e2 (w)",          "rnbqkbnr/pppppppp/8/8/8/8/PPPP1PPP/RNBQKBNR w KQkq - 0 1", "-139 / -101 cp"},
        {"Sem Peao e2 (b)",          "rnbqkbnr/pppppppp/8/8/8/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1", "177 / 178 cp"},
        {"Sem Peao e7 (w)",          "rnbqkbnr/pppp1ppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "177 / 181 cp"},
        {"Sem Peao e7 (b)",          "rnbqkbnr/pppp1ppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1", "-138 / -88 cp"},
        // Peão a2/a7
        {"Sem Peao a2 (w)",          "rnbqkbnr/pppppppp/8/8/8/8/1PPPPPPP/RNBQKBNR w KQkq - 0 1", "-39 / -17 cp"},
        {"Sem Peao a2 (b)",          "rnbqkbnr/pppppppp/8/8/8/8/1PPPPPPP/RNBQKBNR b KQkq - 0 1", "100 / 105 cp"},
        {"Sem Peao a7 (w)",          "rnbqkbnr/1ppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "99 / 109 cp"},
        {"Sem Peao a7 (b)",          "rnbqkbnr/1ppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1", "-39 / -21 cp"},
        // Cavalo b1/b8
        {"Sem Cavalo b1 (w)",        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/R1BQKBNR w KQkq - 0 1", "-497 / -549 cp"},
        {"Sem Cavalo b1 (b)",        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/R1BQKBNR b KQkq - 0 1", "552 / 1388 cp"},
        {"Sem Cavalo b8 (w)",        "r1bqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "552 / 1411 cp"},
        {"Sem Cavalo b8 (b)",        "r1bqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1", "-497 / -550 cp"},
        // Bispo c1/c8
        {"Sem Bispo c1 (w)",         "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RN1QKBNR w KQkq - 0 1", "-557 / -1320 cp"},
        {"Sem Bispo c1 (b)",         "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RN1QKBNR b KQkq - 0 1", "626 / 1300 cp"},
        {"Sem Bispo c8 (w)",         "rn1qkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "626 / 1300 cp"},
        {"Sem Bispo c8 (b)",         "rn1qkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1", "-557 / -1300 cp"},
        // Torre a1/a8
        {"Sem Torre a1 (w)",         "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/1NBQKBNR w KQkq - 0 1", "-544 / -968 cp"},
        {"Sem Torre a1 (b)",         "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/1NBQKBNR b KQkq - 0 1", "552 / 5276 cp"},
        {"Sem Torre a8 (w)",         "1nbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "552 / 5287 cp"},
        {"Sem Torre a8 (b)",         "1nbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1", "-543 / -997 cp"}
    };
    rodar_bloco("TEMA 2: ESCALA MATERIAL NA STARTPOS", material_inicial);

    // ---------------------------------------------------------
    // 4. FINAIS DE TORRE E DAMA
    // ---------------------------------------------------------
    BenchTema finais_torre[] = {
        {"KR vs K (Mate em 15)",     "8/8/8/5k2/2R5/6K1/8/8 w - - 1 65", "461 / 10016 cp"},
        {"KR vs K (Mate em 4)",      "7k/2R5/8/8/5K2/8/8/8 w - - 21 76", "588 / 11617 cp"},
        {"KR vs KQ (Mate em 14)",    "8/6R1/4k3/6K1/8/3q4/8/8 b - - 40 21", "vantagem Pretas"},
        {"KR vs KQ (Mate em 18)",    "8/8/4k1R1/8/7K/4q3/8/8 b - - 41 21", "vantagem Pretas"},
        {"KR vs KQ (Mate em 22)",    "8/6R1/4k3/8/7K/q7/8/8 b - - 41 21", "vantagem Pretas"}
    };
    rodar_bloco("TEMA 3: FINAIS DE TORRE E DAMA", finais_torre);

    // ---------------------------------------------------------
    // 5. PROGRESSÃO DE MATE: BISPO + CAVALO + PEÃO vs 3 PEÕES (antigas /* */)
    // ---------------------------------------------------------
    BenchTema mate_bnp[] = {
        {"BNP vs 3P (passo 1)",      "8/4k3/1p4p1/7p/8/2N5/B5P1/1K6 w - - 3 4", "600 cp"},
        {"BNP vs 3P (passo 2)",      "8/5B2/1N4p1/7p/8/8/6k1/2K5 w - - 0 10", "320 cp"},
        {"BNP vs 3P (9 plies peao)", "8/8/8/3N4/4B3/6kp/8/5K2 w - - 0 17", "650 cp"},
        {"BNP vs 3P (passo 4)",      "8/8/8/3N4/8/8/4k1BK/8 w - - 5 24", "850 cp"},
        {"KBN vs K (Mate tecnico)",  "3k4/8/8/2KN4/6B1/8/8/8 w - - 5 36", "1130 cp"}
    };
    rodar_bloco("TEMA 4: PROGRESSAO DE MATE (B+N)", mate_bnp);

    // ---------------------------------------------------------
    // 6. PROGRESSÃO DE MATE COM MUITAS PEÇAS (antigas /* */)
    // ---------------------------------------------------------
    BenchTema mate_complexo[] = {
        {"Sequencia Mate em 22",     "r7/8/4R3/2b3p1/k1p2p2/2Pp2pP/3P1pK1/5N2 b - - 3 59", "mate 22"},
        {"Sequencia Mate em 18",     "8/8/8/1kb2Rp1/2p2p2/2Pp2pP/3P1pK1/r4N2 b - - 7 61", "mate 18"},
        {"Sequencia Mate em 15",     "8/8/2kb4/5Rp1/2p2p2/2Pp2pP/3P1pK1/3r1N2 b - - 15 65", "mate 15"},
        {"Sequencia Mate em 11",     "8/8/2kb4/6R1/2p2p2/2Pp2pP/3P1pK1/r4N2 b - - 0 66", "mate 11"},
        {"Sequencia Mate em 8",      "8/8/2kb4/R7/2p5/2Pp1KpP/3P1p2/6r1 b - - 3 69", "mate 8"},
        {"Sequencia Mate em 5",      "8/8/2kb4/R7/2p5/2Pp1KpP/3P1p2/6r1 b - - 0 70", "mate 5"}
    };
    rodar_bloco("TEMA 5: PROGRESSAO DE MATE COMPLEXO", mate_complexo);
}

int main(int argc, char* argv[]) {
#ifdef _WIN32
    setlocale(LC_ALL, ".UTF8");
    SetConsoleOutputCP(CP_UTF8);
#endif

    bool rodar_testes = false;
    bool rodar_datagen = false;
    std::string nnue_externa;
    DatagenConfig dg_cfg;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--test") rodar_testes = true;
        else if (arg == "--datagen") rodar_datagen = true;
        else if (arg == "--nnue" && i + 1 < argc) nnue_externa = argv[++i];
        else if (arg == "--threads" && i + 1 < argc) dg_cfg.threads = std::stoi(argv[++i]);
        else if (arg == "--nodes" && i + 1 < argc) dg_cfg.nodes_per_move = std::stoull(argv[++i]);
        else if (arg == "--positions" && i + 1 < argc) dg_cfg.target_positions = std::stoull(argv[++i]);
        else if (arg == "--hash" && i + 1 < argc) dg_cfg.hash_mb_per_thread = std::stoull(argv[++i]);
        else if (arg == "--seed" && i + 1 < argc) dg_cfg.seed = std::stoull(argv[++i]);
        else if (arg == "--sample-pct" && i + 1 < argc) dg_cfg.sample_pct = std::stoi(argv[++i]);
        else if (arg == "--depth" && i + 1 < argc) dg_cfg.max_depth = std::stoi(argv[++i]);
        else if (arg == "--endgame-pct" && i + 1 < argc) dg_cfg.endgame_pct = std::stoi(argv[++i]);
        else if (arg == "--endgame35-pct" && i + 1 < argc) dg_cfg.endgame35_pct = std::stoi(argv[++i]);
        else if (arg == "--book-pct" && i + 1 < argc) dg_cfg.book_pct = std::stoi(argv[++i]);
        else if (arg == "--book-pct" && i + 1 < argc) dg_cfg.book_pct = std::stoi(argv[++i]);
        else if (arg == "--clamp" && i + 1 < argc) dg_cfg.score_clamp = std::stoi(argv[++i]);
        else if (arg == "--book" && i + 1 < argc) dg_cfg.book_path = argv[++i];
        else if (arg == "--out" && i + 1 < argc) dg_cfg.output_path = argv[++i];
    }

    // Inicializa os subsistemas do motor
    Zobrist::init();
    Ataques::init();
    BitTabl::init();
    AvaliacaoPeoes::inicializar_mascaras();

    std::string pasta_base = obter_diretorio_do_executavel();
    std::string versao = "v9.5_1024_hibrida1";
    bool carregou_nnue = false;

    // 1. Se passou --nnue <arquivo>, carrega ela primeiro (ideal para Linux/Colab)
    if (!nnue_externa.empty()) {
        if (NNUE::Load(nnue_externa)) {
            NNUE::SetNetworkName(nnue_externa);
            usa_nnue = true;
            carregou_nnue = true;
            std::cout << "info string NNUE carregada via --nnue: " << nnue_externa << std::endl;
        }
        else {
            std::cerr << "ERRO: Falha ao carregar --nnue: " << nnue_externa << std::endl;
            return 1;
        }
    }
    // 2. Tenta carregar a rede embutida dentro do .exe (Windows)
    else if (carregar_nnue_embutida()) {
        NNUE::SetNetworkName(versao);
        usa_nnue = true;
        carregou_nnue = true;
        if (rodar_testes) {
            std::cout << "info string NNUE embutida carregada da memoria do executavel." << std::endl;
        }
    }
    else {
        // 3. Fallback automatico para arquivo em disco
        std::string pasta_redes = encontrar_pasta_redes(pasta_base);
        if (!pasta_redes.empty()) {
            std::string caminho_rede = pasta_redes + "/1536_Neuronios/barba_branca_" + versao + ".nnue";
            if (NNUE::Load(caminho_rede)) {
                NNUE::SetNetworkName(versao);
                usa_nnue = true;
                carregou_nnue = true;
                if (rodar_testes) {
                    std::cout << "info string NNUE carregada do disco: " << caminho_rede << std::endl;
                }
            }
        }
    }

    if (carregou_nnue) {
        if (rodar_testes) {
            rodar_bateria_testes_nnue(NNUE::GetNetworkName());
        }
    }
    else {
        usa_nnue = false;
        std::cout << "info string AVISO: Nenhuma NNUE encontrada. Usando avaliacao manual." << std::endl;
    }

    std::string caminho_pesos = pasta_base + "pesos.txt";
    if (PESOS.carregar_de_arquivo(caminho_pesos)) {
        if (rodar_testes) {
            std::cout << "info string Pesos TXT carregados." << std::endl;
        }
    }

    if (rodar_datagen) {
        Datagen::executar(dg_cfg);
        return 0;
    }

    UCI uci;
    uci.loop();
    return 0;
}