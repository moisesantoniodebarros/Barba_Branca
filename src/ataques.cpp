#include "ataques.h"
#include <iostream>
#include <vector>
#include <cassert> // Para assert

#if defined(_MSC_VER)
#include <intrin.h> // Header para intrínsecas do MSVC
#endif

// Usaremos 'u64' para ser explícito que estamos trabalhando com inteiros de 64 bits.
using u64 = std::uint64_t;


// ============================================================================
// FUNÇÕES AUXILIARES GLOBAIS (PRIVADAS AO ARQUIVO)
// ============================================================================

/**
 * @brief Encontra o índice do bit menos significativo (LSB - Least Significant Bit).
 * @return O índice da casa (0-63) do primeiro bit "ligado".
 */
static inline int get_lsb_index(u64 bitboard) {
    assert(bitboard != 0); // Garante que não estamos passando um bitboard vazio.
#if defined(_MSC_VER)
    unsigned long index;
    _BitScanForward64(&index, bitboard);
    return index;
#else
    return __builtin_ffsll(bitboard) - 1;
#endif
}


// ============================================================================
// CONSTANTES E VARIÁVEIS GLOBAIS ESTÁTICAS (PRIVADAS AO ARQUIVO)
// ============================================================================

// --- Constantes para o BISPO ---
static const u64 BISPO_MAGICS[64] = {
    0x89a1121896040240ULL, 0x2004844802002010ULL, 0x2068080051921000ULL, 0x62880a0220200808ULL,
    0x0040420040000000ULL, 0x00100822020200011ULL, 0x0c00444222012000aULL, 0x0028808801216001ULL,
    0x0400492088408100ULL, 0x0201c401040c0084ULL, 0x00840800910a0010ULL, 0x000082080240060ULL,
    0x2000840504006000ULL, 0x30010c4108405004ULL, 0x1008005410080802ULL, 0x8144042209100900ULL,
    0x0208081020014400ULL, 0x004800201208ca00ULL, 0x00f18140408012008ULL, 0x1004002802102001ULL,
    0x0841000820080811ULL, 0x0040200200a42008ULL, 0x0000800054042000ULL, 0x88010400410c9000ULL,
    0x0520040470104290ULL, 0x1004040051500081ULL, 0x2002081833080021ULL, 0x000400c00c010142ULL,
    0x941408200c002000ULL, 0x0658810000806011ULL, 0x0188071040440a00ULL, 0x4800404002011c00ULL,
    0x0104442040404200ULL, 0x0511080202091021ULL, 0x0004022401120400ULL, 0x80c0040400080120ULL,
    0x8040010040820802ULL, 0x0480810700020090ULL, 0x0102008e00040242ULL, 0x0809005202050100ULL,
    0x8002024220104080ULL, 0x0431008804142000ULL, 0x0019001802081400ULL, 0x0200014208040080ULL,
    0x3308082008200100ULL, 0x041010500040c020ULL, 0x4012020c04210308ULL, 0x208220a202004080ULL,
    0x0111040120082000ULL, 0x6803040141280a00ULL, 0x2101004202410000ULL, 0x8200000041108022ULL,
    0x000021082088000ULL,  0x0002410204010040ULL, 0x00040100400809000ULL, 0x0822088220820214ULL,
    0x0040808090012004ULL, 0x000910224040218c9ULL, 0x000402814422015008ULL, 0x0090014004842410ULL,
    0x0001000042304105ULL, 0x010008830412a00ULL,  0x2520081090008908ULL, 0x40102000a0a60140ULL,
};

static const int BISPO_RELEVANTE_BITS[64] = {
    6, 5, 5, 5, 5, 5, 5, 6,
    5, 5, 5, 5, 5, 5, 5, 5,
    5, 5, 7, 7, 7, 7, 5, 5,
    5, 5, 7, 9, 9, 7, 5, 5,
    5, 5, 7, 9, 9, 7, 5, 5,
    5, 5, 7, 7, 7, 7, 5, 5,
    5, 5, 5, 5, 5, 5, 5, 5,
    6, 5, 5, 5, 5, 5, 5, 6,
};

// --- Constantes para a TORRE ---
static const u64 TORRE_MAGICS[64] = {
    0x00a8002c000108020ULL, 0x006c00049b0002001ULL, 0x00100200010090040ULL, 0x02480041000800801ULL,
    0x00280028004000800ULL, 0x00900410008040022ULL, 0x00280020001001080ULL, 0x02880002041000080ULL,
    0x0a000800080400034ULL, 0x0004808020004000ULL,  0x2290802004801000ULL, 0x00411000d00100020ULL,
    0x00402800800040080ULL, 0x000b000401004208ULL,  0x2409000100040200ULL, 0x0001002100004082ULL,
    0x00022878001e24000ULL, 0x1090810021004010ULL, 0x00801030040200012ULL, 0x00500808008001000ULL,
    0x00a08018014000880ULL, 0x08000808004000200ULL, 0x00201008080010200ULL, 0x0801020000441091ULL,
    0x0000800080204005ULL,  0x1040200040100048ULL, 0x000120200402082ULL,  0x0d14880480100080ULL,
    0x00012040280080080ULL, 0x00100040080020080ULL, 0x09020010080800200ULL, 0x0813241200148449ULL,
    0x0491604001800080ULL,  0x00100401000402001ULL, 0x04820010021001040ULL, 0x00400402202000812ULL,
    0x00209009005000802ULL, 0x0810800601800400ULL,  0x04301083214000150ULL, 0x204026458e001401ULL,
    0x00040204000808000ULL, 0x08001008040010020ULL, 0x08410820820420010ULL, 0x1003001000090020ULL,
    0x00804040008008080ULL, 0x00012000810020004ULL, 0x01000100200040208ULL, 0x0430000a044020001ULL,
    0x0280009023410300ULL,  0x000e0100040002240ULL, 0x0000200100401700ULL,  0x2244100408008080ULL,
    0x00008000400801980ULL, 0x00002000810040200ULL, 0x8010100228810400ULL, 0x2000009044210200ULL,
    0x4080008040102101ULL,  0x00040002080411d01ULL, 0x2005524060000901ULL, 0x00502001008400422ULL,
    0x0489a000810200402ULL, 0x00001004400080a13ULL, 0x04000011008020084ULL, 0x00026002114058042ULL,
};

static const int TORRE_RELEVANTE_BITS[64] = {
    12, 11, 11, 11, 11, 11, 11, 12,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    12, 11, 11, 11, 11, 11, 11, 12,
};

// --- Tabelas de Ataque e Máscaras ---
static u64* g_bispo_attacks = nullptr;
static u64 g_bispo_masks[64];
static size_t g_bispo_table_indices[64];

static u64* g_torre_attacks = nullptr;
static u64 g_torre_masks[64];
static size_t g_torre_table_indices[64];


// ============================================================================
// FUNÇÕES DE GERAÇÃO "ON-THE-FLY" (USADAS APENAS EM INIT)
// ============================================================================

// --- Funções para o Bispo ---
static u64 mask_bishop_attacks_on_the_fly(int sq) {
    u64 attacks = 0ULL;
    int r, f;
    int tr = sq / 8;
    int tf = sq % 8;
    for (r = tr + 1, f = tf + 1; r <= 6 && f <= 6; r++, f++) attacks |= (1ULL << (r * 8 + f));
    for (r = tr + 1, f = tf - 1; r <= 6 && f >= 1; r++, f--) attacks |= (1ULL << (r * 8 + f));
    for (r = tr - 1, f = tf - 1; r >= 1 && f >= 1; r--, f--) attacks |= (1ULL << (r * 8 + f));
    for (r = tr - 1, f = tf + 1; r >= 1 && f <= 6; r--, f++) attacks |= (1ULL << (r * 8 + f));
    return attacks;
}

static u64 bishop_attacks_on_the_fly(int sq, u64 occupancy) {
    u64 attacks = 0ULL;
    int r, f;
    int tr = sq / 8;
    int tf = sq % 8;
    for (r = tr + 1, f = tf + 1; r <= 7 && f <= 7; r++, f++) { attacks |= (1ULL << (r * 8 + f)); if (occupancy & (1ULL << (r * 8 + f))) break; }
    for (r = tr + 1, f = tf - 1; r <= 7 && f >= 0; r++, f--) { attacks |= (1ULL << (r * 8 + f)); if (occupancy & (1ULL << (r * 8 + f))) break; }
    for (r = tr - 1, f = tf - 1; r >= 0 && f >= 0; r--, f--) { attacks |= (1ULL << (r * 8 + f)); if (occupancy & (1ULL << (r * 8 + f))) break; }
    for (r = tr - 1, f = tf + 1; r >= 0 && f <= 7; r--, f++) { attacks |= (1ULL << (r * 8 + f)); if (occupancy & (1ULL << (r * 8 + f))) break; }
    return attacks;
}

// --- Funções para a Torre ---
static u64 mask_rook_attacks_on_the_fly(int sq) {
    u64 attacks = 0ULL;
    int r, f;
    int tr = sq / 8;
    int tf = sq % 8;
    for (r = tr + 1; r <= 6; r++) attacks |= (1ULL << (r * 8 + tf));
    for (r = tr - 1; r >= 1; r--) attacks |= (1ULL << (r * 8 + tf));
    for (f = tf + 1; f <= 6; f++) attacks |= (1ULL << (tr * 8 + f));
    for (f = tf - 1; f >= 1; f--) attacks |= (1ULL << (tr * 8 + f));
    return attacks;
}

static u64 rook_attacks_on_the_fly(int sq, u64 occupancy) {
    u64 attacks = 0ULL;
    int r, f;
    int tr = sq / 8;
    int tf = sq % 8;
    for (r = tr + 1; r <= 7; r++) { attacks |= (1ULL << (r * 8 + tf)); if (occupancy & (1ULL << (r * 8 + tf))) break; }
    for (r = tr - 1; r >= 0; r--) { attacks |= (1ULL << (r * 8 + tf)); if (occupancy & (1ULL << (r * 8 + tf))) break; }
    for (f = tf + 1; f <= 7; f++) { attacks |= (1ULL << (tr * 8 + f)); if (occupancy & (1ULL << (tr * 8 + f))) break; }
    for (f = tf - 1; f >= 0; f--) { attacks |= (1ULL << (tr * 8 + f)); if (occupancy & (1ULL << (tr * 8 + f))) break; }
    return attacks;
}


// ============================================================================
// IMPLEMENTAÇÃO DA CLASSE ATAQUES
// ============================================================================

void Ataques::init() {
    if (g_bispo_attacks != nullptr && g_torre_attacks != nullptr) {
        return;
    }

    std::cout << "Inicializando tabelas de ataque..." << std::endl;

    // --- Inicialização do Bispo ---
    size_t total_size_bispo = 0;
    for (int sq = 0; sq < 64; ++sq) {
        g_bispo_masks[sq] = mask_bishop_attacks_on_the_fly(sq);
        g_bispo_table_indices[sq] = total_size_bispo;
        total_size_bispo += (1ULL << BISPO_RELEVANTE_BITS[sq]);
    }
    g_bispo_attacks = new u64[total_size_bispo];

    for (int sq = 0; sq < 64; ++sq) {
        u64 mask = g_bispo_masks[sq];
        int relevant_bits = BISPO_RELEVANTE_BITS[sq];
        size_t num_permutations = (1ULL << relevant_bits);

        for (size_t i = 0; i < num_permutations; ++i) {
            u64 occupancy = 0ULL;
            u64 temp_mask = mask;
            for (int bit_index = 0; bit_index < relevant_bits; ++bit_index) {
                int lsb_sq = get_lsb_index(temp_mask);
                temp_mask &= temp_mask - 1;
                if (i & (1ULL << bit_index)) {
                    occupancy |= (1ULL << lsb_sq);
                }
            }
            int shift = 64 - relevant_bits;
            size_t magic_index = (occupancy * BISPO_MAGICS[sq]) >> shift;
            g_bispo_attacks[g_bispo_table_indices[sq] + magic_index] = bishop_attacks_on_the_fly(sq, occupancy);
        }
    }

    // --- Inicialização da Torre ---
    size_t total_size_torre = 0;
    for (int sq = 0; sq < 64; ++sq) {
        g_torre_masks[sq] = mask_rook_attacks_on_the_fly(sq);
        g_torre_table_indices[sq] = total_size_torre;
        total_size_torre += (1ULL << TORRE_RELEVANTE_BITS[sq]);
    }
    g_torre_attacks = new u64[total_size_torre];

    for (int sq = 0; sq < 64; ++sq) {
        u64 mask = g_torre_masks[sq];
        int relevant_bits = TORRE_RELEVANTE_BITS[sq];
        size_t num_permutations = (1ULL << relevant_bits);

        for (size_t i = 0; i < num_permutations; ++i) {
            u64 occupancy = 0ULL;
            u64 temp_mask = mask;
            for (int bit_index = 0; bit_index < relevant_bits; ++bit_index) {
                int lsb_sq = get_lsb_index(temp_mask);
                temp_mask &= temp_mask - 1;
                if (i & (1ULL << bit_index)) {
                    occupancy |= (1ULL << lsb_sq);
                }
            }
            int shift = 64 - relevant_bits;
            size_t magic_index = (occupancy * TORRE_MAGICS[sq]) >> shift;
            g_torre_attacks[g_torre_table_indices[sq] + magic_index] = rook_attacks_on_the_fly(sq, occupancy);
        }
    }

    std::cout << "Tabelas de ataque inicializadas com sucesso." << std::endl;
}

Bitboard Ataques::get_ataques_bispo(Casa casa, Bitboard ocupadas) {
    if (g_bispo_attacks == nullptr) {
        std::cerr << "ERRO: Ataques::init() nao foi chamado!" << std::endl;
        return 0ULL;
    }
    const int sq = to_u8(casa);
    ocupadas &= g_bispo_masks[sq];
    const int shift = 64 - BISPO_RELEVANTE_BITS[sq];
    const size_t magic_index = (ocupadas * BISPO_MAGICS[sq]) >> shift;
    return g_bispo_attacks[g_bispo_table_indices[sq] + magic_index];
}

Bitboard Ataques::get_ataques_torre(Casa casa, Bitboard ocupadas) {
    if (g_torre_attacks == nullptr) {
        std::cerr << "ERRO: Ataques::init() nao foi chamado!" << std::endl;
        return 0ULL;
    }
    const int sq = to_u8(casa);
    ocupadas &= g_torre_masks[sq];
    const int shift = 64 - TORRE_RELEVANTE_BITS[sq];
    const size_t magic_index = (ocupadas * TORRE_MAGICS[sq]) >> shift;
    return g_torre_attacks[g_torre_table_indices[sq] + magic_index];
}

Bitboard Ataques::get_ataques_dama(Casa casa, Bitboard ocupadas) {
    return get_ataques_bispo(casa, ocupadas) | get_ataques_torre(casa, ocupadas);
}