#pragma once
#ifndef DATAGEN_H
#define DATAGEN_H

#include <cstdint>
#include <string>

#pragma pack(push, 1)
struct SelfPlayEntry {
    uint64_t occ;          // 8 B: bitboard de todas as pecas ocupadas
    uint8_t  pieces[16];   // 16 B: 32 nibbles (4 bits/peca na ordem LSB de occ):
    //       0..5 = Brancas (P,N,B,R,Q,K), 6..11 = Pretas (p,n,b,r,q,k)
    int16_t  score_cp;     // 2 B: eval da busca pela perspectiva STM
    uint8_t  stm;          // 1 B: 0 = Branco, 1 = Preto
    int8_t   wdl;          // 1 B: +1 = STM venceu, 0 = empate, -1 = STM perdeu
    uint8_t  piece_count;  // 1 B: total de pecas no tabuleiro (2..32)
    uint8_t  reserved[3];  // 3 B: alinhamento para 32 bytes exatos
};
#pragma pack(pop)
static_assert(sizeof(SelfPlayEntry) == 32, "SelfPlayEntry deve ter exatamente 32 bytes");

struct DatagenConfig {
    int threads = 4;
    uint64_t nodes_per_move = 5000;
    uint64_t target_positions = 1000000;
    size_t hash_mb_per_thread = 16;
    uint64_t seed = 20270102ULL;
    int sample_pct = 60;
    int max_depth = 18;
    int endgame_pct = 5;       // Finais praticos 6-10 pecas (B1/B2)
    int endgame35_pct = 15;    // Finais nativos 3-5 pecas (B0)
    int book_pct = 80;         // % das partidas normais usando livro EPD
    int score_clamp = 1500;
    std::string book_path = "";
    std::string output_path = "selfplay_v96.dat";
};

namespace Datagen {
    void executar(const DatagenConfig& cfg);
}

#endif // DATAGEN_H