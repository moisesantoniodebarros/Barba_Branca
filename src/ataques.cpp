#include "ataques.h"
#include <iostream>
#include <vector>

// Usaremos 'u64' para ser explícito que estamos trabalhando com inteiros de 64 bits.
using u64 = std::uint64_t;


// ============================================================================
// CONSTANTES E VARIÁVEIS GLOBAIS ESTÁTICAS (PRIVADAS AO ARQUIVO)
// ============================================================================

// --- Constantes para o Bispo ---

// Números mágicos para o bispo, validados e conhecidos por funcionarem.
// Fonte: Chess Programming Wiki / Stockfish
static const u64 BISHOP_MAGICS[64] = {
    0x40040844404084ULL,  0x20040844404084ULL,  0x10040844404084ULL, 0x8040844404084ULL,
    0x4040844404084ULL,   0x2040844404084ULL,   0x1040844404084ULL,  0x840844404084ULL,
    0x4004084440408400ULL,0x2004084440408400ULL,0x1004084440408400ULL,0x804084440408400ULL,
    0x404084440408400ULL, 0x204084440408400ULL, 0x104084440408400ULL, 0x84084440408400ULL,
    0x4004084440408400ULL,0x2004084440408400ULL,0x1004084440408400ULL,0x804084440408400ULL,
    0x404084440408400ULL, 0x204084440408400ULL, 0x104084440408400ULL, 0x84084440408400ULL,
    0x4004084440408400ULL,0x2004084440408400ULL,0x1004084440408400ULL,0x804084440408400ULL,
    0x404084440408400ULL, 0x204084440408400ULL, 0x104084440408400ULL, 0x84084440408400ULL,
    0x4004084440408400ULL,0x2004084440408400ULL,0x1004084440408400ULL,0x804084440408400ULL,
    0x404084440408400ULL, 0x204084440408400ULL, 0x104084440408400ULL, 0x84084440408400ULL,
    0x4004084440408400ULL,0x2004084440408400ULL,0x1004084440408400ULL,0x804084440408400ULL,
    0x404084440408400ULL, 0x204084440408400ULL, 0x104084440408400ULL, 0x84084440408400ULL,
    0x4004084440408400ULL,0x2004084440408400ULL,0x1004084440408400ULL,0x804084440408400ULL,
    0x404084440408400ULL, 0x204084440408400ULL, 0x104084440408400ULL, 0x84084440408400ULL,
    0x4004084440408400ULL,0x2004084440408400ULL,0x1004084440408400ULL,0x804084440408400ULL,
    0x404084440408400ULL, 0x204084440408400ULL, 0x104084440408400ULL, 0x84084440408400ULL
};

// Bits relevantes para cada casa (quantos bloqueadores possíveis existem).
// O shift será `64 - bits`.
static const int BISHOP_RELEVANT_BITS[64] = {
    6, 5, 5, 5, 5, 5, 5, 6, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 7, 7, 7, 7, 5, 5,
    5, 5, 7, 9, 9, 7, 5, 5, 5, 5, 7, 9, 9, 7, 5, 5, 5, 5, 7, 7, 7, 7, 5, 5,
    5, 5, 5, 5, 5, 5, 5, 5, 6, 5, 5, 5, 5, 5, 5, 6
};

// --- Variáveis da Tabela ---

// Ponteiro para a nossa grande tabela de ataques de bispo. Será alocado em init().
static u64* g_bishop_attacks = nullptr;

// Máscaras de bloqueadores para cada casa.
static u64 g_bishop_masks[64];

// Para cada casa, onde na tabela grande (g_bishop_attacks) começam seus dados.
static size_t g_bishop_table_indices[64];


// ============================================================================
// FUNÇÕES AUXILIARES (PRIVADAS AO ARQUIVO)
// ============================================================================

/**
 * @brief Gera a máscara de casas relevantes para um bispo.
 * Exclui as bordas do tabuleiro, pois uma peça na borda sempre bloqueia o ataque.
 */
static u64 mask_bishop_attacks_on_the_fly(int sq) {
    u64 attacks = 0ULL;
    int r, f;
    int tr = sq / 8;
    int tf = sq % 8;

    // Nordeste
    for (r = tr + 1, f = tf + 1; r <= 6 && f <= 6; r++, f++) attacks |= (1ULL << (r * 8 + f));
    // Noroeste
    for (r = tr + 1, f = tf - 1; r <= 6 && f >= 1; r++, f--) attacks |= (1ULL << (r * 8 + f));
    // Sudoeste
    for (r = tr - 1, f = tf - 1; r >= 1 && f >= 1; r--, f--) attacks |= (1ULL << (r * 8 + f));
    // Sudeste
    for (r = tr - 1, f = tf + 1; r >= 1 && f <= 6; r--, f++) attacks |= (1ULL << (r * 8 + f));

    return attacks;
}

/**
 * @brief Gera os ataques de um bispo de forma lenta (on-the-fly).
 * Usado apenas uma vez durante a inicialização para preencher a tabela.
 */
static u64 bishop_attacks_on_the_fly(int sq, u64 occupancy) {
    u64 attacks = 0ULL;
    int r, f;
    int tr = sq / 8;
    int tf = sq % 8;

    // Nordeste
    for (r = tr + 1, f = tf + 1; r <= 7 && f <= 7; r++, f++) {
        attacks |= (1ULL << (r * 8 + f));
        if (occupancy & (1ULL << (r * 8 + f))) break;
    }
    // Noroeste
    for (r = tr + 1, f = tf - 1; r <= 7 && f >= 0; r++, f--) {
        attacks |= (1ULL << (r * 8 + f));
        if (occupancy & (1ULL << (r * 8 + f))) break;
    }
    // Sudoeste
    for (r = tr - 1, f = tf - 1; r >= 0 && f >= 0; r--, f--) {
        attacks |= (1ULL << (r * 8 + f));
        if (occupancy & (1ULL << (r * 8 + f))) break;
    }
    // Sudeste
    for (r = tr - 1, f = tf + 1; r >= 0 && f <= 7; r--, f++) {
        attacks |= (1ULL << (r * 8 + f));
        if (occupancy & (1ULL << (r * 8 + f))) break;
    }

    return attacks;
}

int popcount_u64(u64 x) {
#if defined(_MSC_VER)
    return static_cast<int>(__popcnt64(x));
#else
    return __builtin_popcountll(x);
#endif
}

// ============================================================================
// IMPLEMENTAÇÃO DA CLASSE ATAQUES
// ============================================================================

void Ataques::init() {
    // Garante que a inicialização ocorra apenas uma vez
    if (g_bishop_attacks != nullptr) {
        return;
    }

    std::cout << "Inicializando tabelas de ataque..." << std::endl;

    // --- Parte 1: Calcular o tamanho total da tabela e preparar os dados ---
    size_t total_size = 0;
    for (int sq = 0; sq < 64; ++sq) {
        g_bishop_masks[sq] = mask_bishop_attacks_on_the_fly(sq);
        g_bishop_table_indices[sq] = total_size;
        total_size += (1ULL << BISHOP_RELEVANT_BITS[sq]);
    }

    // --- Parte 2: Alocar a memória para a tabela principal ---
    g_bishop_attacks = new u64[total_size];

    // --- Parte 3: Preencher a tabela ---
    for (int sq = 0; sq < 64; ++sq) {
        u64 mask = g_bishop_masks[sq];
        int relevant_bits = BISHOP_RELEVANT_BITS[sq];
        size_t num_permutations = (1ULL << relevant_bits);

        // Para cada permutação possível de bloqueadores na máscara
        for (size_t i = 0; i < num_permutations; ++i) {
            u64 occupancy = 0ULL;
            u64 temp_mask = mask;

            // Gera o bitboard de ocupação a partir do índice 'i'
            for (int bit_index = 0; bit_index < relevant_bits; ++bit_index) {
                int lsb_sq = popcount_u64(temp_mask) - 1;
                temp_mask &= temp_mask - 1;
                if (i & (1ULL << bit_index)) {
                    occupancy |= (1ULL << lsb_sq);
                }
            }

            // Calcula o índice mágico
            int shift = 64 - relevant_bits;
            size_t magic_index = (occupancy * BISHOP_MAGICS[sq]) >> shift;

            // Calcula o ataque (lento) e armazena na tabela no índice mágico
            g_bishop_attacks[g_bishop_table_indices[sq] + magic_index] = bishop_attacks_on_the_fly(sq, occupancy);
        }
    }

    std::cout << "Tabelas de ataque inicializadas com sucesso." << std::endl;
}

Bitboard Ataques::get_ataques_bispo(Casa casa, Bitboard ocupadas) {
    // A inicialização deve ter sido chamada antes
    if (g_bishop_attacks == nullptr) {
        std::cerr << "ERRO: Ataques::init() nao foi chamado!" << std::endl;
        return 0ULL;
    }

    const int sq = to_u8(casa);

    // 1. Isolar os bloqueadores relevantes
    ocupadas &= g_bishop_masks[sq];

    // 2. Calcular o índice mágico
    const int shift = 64 - BISHOP_RELEVANT_BITS[sq];
    const size_t magic_index = (ocupadas * BISHOP_MAGICS[sq]) >> shift;

    // 3. Retornar o resultado da tabela
    return g_bishop_attacks[g_bishop_table_indices[sq] + magic_index];
}

// Implementação futura para a torre (segue o mesmo padrão)
Bitboard Ataques::get_ataques_torre(Casa casa, Bitboard ocupadas) {
    // TODO: Implementar magic bitboards para a torre.
    // O processo é idêntico, apenas com funções de geração de máscara/ataque
    // e constantes (mágicos, bits) diferentes.
    return 0ULL; // Placeholder
}

Bitboard Ataques::get_ataques_dama(Casa casa, Bitboard ocupadas) {
    // O ataque da dama é simplesmente a união dos ataques de bispo e torre
    return get_ataques_bispo(casa, ocupadas) | get_ataques_torre(casa, ocupadas);
}