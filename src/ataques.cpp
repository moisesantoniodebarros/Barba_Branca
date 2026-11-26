#include "ataques.h"
#include <iostream>
#include <vector>
#include <cassert>
#include <algorithm> // para std::max
#include <cmath>     // para std::abs
#include <chrono>    // Para medir o tempo de inicialização

// Certifique-se de que "tipos.h" define u64
// using u64 = std::uint64_t; // Se não estiver em tipos.h

#if defined(_MSC_VER)
#include <intrin.h>
#endif

// Sua função auxiliar lsb
static inline int get_lsb_index(u64 bitboard) {
    assert(bitboard != 0);
#if defined(_MSC_VER)
    unsigned long index;
    _BitScanForward64(&index, bitboard);
    return index;
#else
    return __builtin_ffsll(bitboard) - 1;
#endif
}


// ============================================================================
// ESTRUTURAS E DEPENDÊNCIAS PARA O LOCALIZADOR DE MÁGICOS (ADAPTADO DO STOCKFISH)
// ============================================================================

// Um gerador de números pseudoaleatórios simples, necessário para encontrar os mágicos.
class PRNG {
    u64 s;
    u64 next() {
        s = (s >> 12) ^ (s << 25) ^ (s >> 27);
        return s * 2685821657736338717ULL;
    }
public:
    PRNG(u64 seed) : s(seed) {}

    // Gera um número "esparso", com poucos bits ligados, que tendem a ser melhores mágicos.
    u64 sparse_rand() {
        return next() & next() & next();
    }
};

// A struct Magic do Stockfish, adaptada para o seu motor.
// Agrupa todos os dados necessários para o lookup de uma casa.
struct Magic {
    u64 mask;
    u64 magic;
    u64* attacks;
    unsigned shift;
};

// Tabelas globais que serão preenchidas pelo localizador.
static Magic BishopMagics[64];
static Magic RookMagics[64];

static u64* g_bispo_attacks = nullptr;
static u64* g_torre_attacks = nullptr;

// ============================================================================
// FUNÇÕES HELPER PARA O LOCALIZADOR (ADAPTADAS DO STOCKFISH)
// ============================================================================

static int distancia_chebyshev(int s1, int s2) {
    const int f1 = s1 % 8, r1 = s1 / 8;
    const int f2 = s2 % 8, r2 = s2 / 8;
    return std::max(std::abs(f1 - f2), std::abs(r1 - r2));
}

// Gera ataques "on-the-fly". Esta é a "verdade" que usamos para preencher a tabela.
static u64 gerar_ataques_on_the_fly(int sq, u64 occupied, bool is_bishop) {
    u64 attacks = 0ULL;
    static const int bishop_dirs[] = { -9, -7, 7, 9 };
    static const int rook_dirs[] = { -8, -1, 1, 8 };

    const int* dirs = is_bishop ? bishop_dirs : rook_dirs;
    const int num_dirs = 4;

    for (int i = 0; i < num_dirs; ++i) {
        int dir = dirs[i];
        int s = sq;
        while (true) {
            s += dir;
            int prev_sq = s - dir;
            if (s < 0 || s > 63 || distancia_chebyshev(s, prev_sq) > 1) break;
            attacks |= (1ULL << s);
            if (occupied & (1ULL << s)) break;
        }
    }
    return attacks;
}

// Gera a máscara de bloqueadores relevantes. A "fechadura" do nosso sistema.
static u64 gerar_mascara_relevante(int sq, bool is_bishop) {
    u64 attacks = 0ULL;
    int r = sq / 8, f = sq % 8;

    for (int i = r + 1; i < 7; ++i) attacks |= (1ULL << (i * 8 + f));
    for (int i = r - 1; i > 0; --i) attacks |= (1ULL << (i * 8 + f));
    for (int i = f + 1; i < 7; ++i) attacks |= (1ULL << (r * 8 + i));
    for (int i = f - 1; i > 0; --i) attacks |= (1ULL << (r * 8 + i));

    if (is_bishop) {
        attacks = 0ULL;
        for (int i = r + 1, j = f + 1; i < 7 && j < 7; ++i, ++j) attacks |= (1ULL << (i * 8 + j));
        for (int i = r + 1, j = f - 1; i < 7 && j > 0; ++i, --j) attacks |= (1ULL << (i * 8 + j));
        for (int i = r - 1, j = f + 1; i > 0 && j < 7; --i, ++j) attacks |= (1ULL << (i * 8 + j));
        for (int i = r - 1, j = f - 1; i > 0 && j > 0; --i, --j) attacks |= (1ULL << (i * 8 + j));
    }
    return attacks;
}

// ============================================================================
// O LOCALIZADOR DE MÁGICOS (ADAPTADO DO STOCKFISH)
// ============================================================================

/*
static void init_magics_finder(bool is_bishop, Magic magics[], u64 table[]) {
    // Sementes para o gerador de números aleatórios, otimizadas para encontrar mágicos rapidamente.
    int seeds[] = { 8977, 44560, 54343, 38998, 5731, 95205, 104912, 17020 };

    // Agora os grandes arrays são alocados no heap via std::vector (não mais na pilha)
    std::vector<u64> occupancy(4096);
    std::vector<u64> reference(4096);
    std::vector<int> epoch(4096, 0);

    static size_t table_offset = 0;

    for (int s = 0; s < 64; ++s) {
        Magic& m = magics[s];
        m.mask = gerar_mascara_relevante(s, is_bishop);

        // Conta os bits 1 (popcount manual)
        int pop_count = 0;
        for (u64 bb = m.mask; bb; bb &= bb - 1)
            pop_count++;

        m.shift = 64 - pop_count;

        // Define onde os ataques serão armazenados na tabela principal
        m.attacks = (s == 0 && table_offset == 0)
            ? table
            : (magics[s - 1].attacks + (1ULL << (64 - magics[s - 1].shift)));

        // PASSO 1: Gerar todas as combinações de bloqueadores e suas respostas corretas.
        u64 b = 0;
        int size = 0;
        do {
            occupancy[size] = b;
            reference[size] = gerar_ataques_on_the_fly(s, b, is_bishop);
            size++;
            b = (b - m.mask) & m.mask;
        } while (b);
        table_offset += size;

        PRNG rng(seeds[s / 8]);

        // PASSO 2: Procurar um número mágico que funcione para todas as combinações.
        int attempts = 0;
        for (int i = 0; i < size;) {
            attempts++;

            // Gera um candidato a mágico até que tenha pelo menos 6 bits 1.
            do {
                m.magic = rng.sparse_rand();
            } while ([&] {
                u64 test = m.magic * m.mask;
                int pc = 0;
                while (test) {
                    test &= test - 1;
                    pc++;
                }
                return pc < 6;
                }());

            // Testa o candidato contra todas as combinações.
            int cnt = attempts;
            for (i = 0; i < size; ++i) {
                size_t idx = (occupancy[i] * m.magic) >> m.shift;

                if (epoch[idx] < cnt) {
                    epoch[idx] = cnt;
                    m.attacks[idx] = reference[i];
                }
                else if (m.attacks[idx] != reference[i]) {
                    // Colisão! Este mágico é ruim. Tente outro.
                    break;
                }
            }
        }
    }
}
*/

/*
static void init_magics_finder(bool is_bishop, Magic magics[], u64 table[]) {
    // Sementes para o gerador de números aleatórios, otimizadas para encontrar mágicos rapidamente.
    int seeds[] = { 8977, 44560, 54343, 38998, 5731, 95205, 104912, 17020 };

    u64 occupancy[4096], reference[4096], b;
    int epoch[4096] = {};
    static size_t table_offset = 0;

    for (int s = 0; s < 64; ++s) {
        Magic& m = magics[s];
        m.mask = gerar_mascara_relevante(s, is_bishop);
        int pop_count = 0;
        for (u64 bb = m.mask; bb; bb &= bb - 1) pop_count++; // popcount manual
        m.shift = 64 - pop_count;

        m.attacks = (s == 0 && table_offset == 0) ? table : (magics[s - 1].attacks + (1ULL << (64 - magics[s - 1].shift)));

        // PASSO 1: Gerar todas as combinações de bloqueadores e suas respostas corretas.
        b = 0;
        int size = 0;
        do {
            occupancy[size] = b;
            reference[size] = gerar_ataques_on_the_fly(s, b, is_bishop);
            size++;
            b = (b - m.mask) & m.mask;
        } while (b);
        table_offset += size;

        PRNG rng(seeds[s / 8]);

        // PASSO 2: Procurar um número mágico que funcione para todas as combinações.
        int attempts = 0;
        for (int i = 0; i < size;) {
            attempts++;
            // Gera um candidato a mágico.
            do { m.magic = rng.sparse_rand(); } while ([&] { u64 test = m.magic * m.mask; int pc = 0; while (test) { test &= test - 1; pc++; } return pc < 6; }());

            // Testa o candidato contra todas as combinações.
            int cnt = attempts;
            for (i = 0; i < size; ++i) {
                size_t idx = (occupancy[i] * m.magic) >> m.shift;

                if (epoch[idx] < cnt) {
                    epoch[idx] = cnt;
                    m.attacks[idx] = reference[i];
                }
                else if (m.attacks[idx] != reference[i]) {
                    break; // Colisão! Este mágico é ruim. Tente outro.
                }
            }
        }
    }
}
*/

static void init_magics_finder(bool is_bishop, Magic magics[], u64 table[]) {
    // Sementes para o gerador de números aleatórios.
    int seeds[] = { 8977, 44560, 54343, 38998, 5731, 95205, 104912, 17020 };

    // --- INÍCIO DA CORREÇÃO: Alocação no Heap com std::vector ---
    // Isto previne o erro de stack overflow em tempo de execução.
    std::vector<u64> occupancy(4096);
    std::vector<u64> reference(4096);
    std::vector<int> epoch(4096, 0);
    // --- FIM DA CORREÇÃO ---

    static size_t table_offset = 0; // Usado para calcular o ponteiro para a tabela de ataques

    for (int s = 0; s < 64; ++s) {
        Magic& m = magics[s];
        m.mask = gerar_mascara_relevante(s, is_bishop);

        int pop_count = 0;
        for (u64 bb = m.mask; bb; bb &= bb - 1) pop_count++;
        m.shift = 64 - pop_count;

        // Calcula o ponteiro para a sub-tabela desta casa
        if (s == 0 && !is_bishop) table_offset = 0; // Zera para a torre
        m.attacks = table + table_offset;

        // PASSO 1: Gerar todas as combinações de bloqueadores e suas respostas corretas.
        u64 b = 0;
        int size = 0;
        do {
            occupancy[size] = b;
            reference[size] = gerar_ataques_on_the_fly(s, b, is_bishop);
            size++;
            b = (b - m.mask) & m.mask;
        } while (b);
        table_offset += size;

        PRNG rng(seeds[s / 8]);

        // PASSO 2: Procurar um número mágico que funcione.
        int attempts = 0;
        for (int i = 0; i < size;) {
            attempts++;
            // Gera um candidato a mágico "esparso".
            do { m.magic = rng.sparse_rand(); } while ([&] { u64 test = m.magic * m.mask; int pc = 0; for (; test; test &= test - 1)pc++; return pc < 6; }());

            // Testa o candidato contra todas as combinações.
            int cnt = attempts;
            for (i = 0; i < size; ++i) {
                size_t idx = (occupancy[i] * m.magic) >> m.shift;

                if (epoch[idx] < cnt) {
                    epoch[idx] = cnt;
                    m.attacks[idx] = reference[i];
                }
                else if (m.attacks[idx] != reference[i]) {
                    break; // Colisão! Este mágico é ruim. Tente outro.
                }
            }
        }
    }
}
// ============================================================================
// A INTERFACE PÚBLICA DA CLASSE ATAQUES
// ============================================================================

void Ataques::init() {
    if (g_bispo_attacks != nullptr && g_torre_attacks != nullptr) return;

    auto t1 = std::chrono::high_resolution_clock::now();
    std::cout << "info string Inicializando tabelas de ataque (procurando magicos)..." << std::endl;
    
    // Aloca a memória para as tabelas de ataque.
    // Os tamanhos são fixos e conhecidos da comunidade.
    g_bispo_attacks = new u64[5248];  // 0x1480
    g_torre_attacks = new u64[102400]; // 0x19000

    // Encontra os mágicos e preenche as tabelas.
    init_magics_finder(true, BishopMagics, g_bispo_attacks);
    init_magics_finder(false, RookMagics, g_torre_attacks);

    auto t2 = std::chrono::high_resolution_clock::now();
    auto duracao_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
    std::cout << "info string Tabelas de ataque inicializadas com sucesso em " << duracao_ms << " ms." << std::endl;
}

Bitboard Ataques::get_ataques_bispo(Casa casa, Bitboard ocupadas) {
    const int sq = to_u8(casa);
    const Magic& m = BishopMagics[sq];
    ocupadas &= m.mask;
    size_t magic_index = (ocupadas * m.magic) >> m.shift;
    return m.attacks[magic_index];
}

Bitboard Ataques::get_ataques_torre(Casa casa, Bitboard ocupadas) {
    const int sq = to_u8(casa);
    const Magic& m = RookMagics[sq];
    ocupadas &= m.mask;
    size_t magic_index = (ocupadas * m.magic) >> m.shift;
    return m.attacks[magic_index];
}

Bitboard Ataques::get_ataques_dama(Casa casa, Bitboard ocupadas) {
    return get_ataques_bispo(casa, ocupadas) | get_ataques_torre(casa, ocupadas);
}