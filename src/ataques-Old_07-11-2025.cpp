#include "ataques.h"
#include <iostream>
#include <vector>
#include <cassert> // Para assert
#include <algorithm> // para std::max
#include <cmath>     // para std::abs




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
// FUNÇÃO AUXILIAR NECESSÁRIA - ADICIONE ISTO NO SEU ARQUIVO
// ============================================================================
/**
 * @brief Calcula a distância de Chebyshev ("distância de rei") entre duas casas.
 * @details Retorna o número máximo de passos em qualquer eixo (fileira ou coluna).
 *          Para um movimento de peça deslizante de 1 passo, a distância é sempre 1.
 *          Para um "wrap-around" (ex: da coluna H para a A), a distância será > 1.
 * @param s1 Índice da primeira casa (0-63).
 * @param s2 Índice da segunda casa (0-63).
 * @return A distância de Chebyshev.
 */
static int distancia_chebyshev(int s1, int s2) {
    const int f1 = s1 % 8; // fileira 1
    const int r1 = s1 / 8; // coluna 1
    const int f2 = s2 % 8; // fileira 2
    const int r2 = s2 / 8; // coluna 2
    return std::max(std::abs(f1 - f2), std::abs(r1 - r2));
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

/*
static const u64 BISPO_MAGICS[64] = {
    0x40040844404084ULL, 0x2004208100080200ULL, 0x1000808020004010ULL, 0x822008080400400ULL,
    0x80400404020040ULL, 0x4010040820042000ULL, 0x2028010008104000ULL, 0x4010008008040400ULL,
    0x2001002084010008ULL, 0x21000408204200ULL, 0x28020020080400ULL, 0x4040408080200020ULL,
    0x8080404010002000ULL, 0x4020001020040808ULL, 0x810002000408080ULL, 0x1004004000802010ULL,
    0x800080082004000ULL, 0x40202000401000ULL, 0x204800400400800ULL, 0x100040080100200ULL,
    0x200020010080100ULL, 0x80010004020040ULL, 0x8004008004002001ULL, 0x200100080800402ULL,
    0x1000800800400ULL, 0x82000401000200ULL, 0x1040040002082000ULL, 0x80200200040080ULL,
    0x40080010020040ULL, 0x8080040002001000ULL, 0x8008004000800ULL, 0x2000404004080100ULL,
    0x200040080080400ULL, 0x800000800400ULL, 0x402000200040080ULL, 0x20800400080800ULL,
    0x4008040040020001ULL, 0x10020001004000ULL, 0x80082000400200ULL, 0x20400400800800ULL,
    0x400800802000400ULL, 0x2002008080040ULL, 0x801002000400ULL, 0x20004010004008ULL,
    0x400080200100200ULL, 0x80080800400020ULL, 0x40010002008400ULL, 0x800040010020400ULL,
    0x80200040080400ULL, 0x400200040810ULL, 0x210100080200040ULL, 0x1020040200040100ULL,
    0x804020000100400ULL, 0x200400020801000ULL, 0x4104000400200010ULL, 0x4040100002000402ULL,
    0x820400200040100ULL, 0x4020080080400ULL, 0x20820010000800ULL, 0x480801000400ULL,
};

static const int BISPO_RELEVANTE_BITS[64] = {
    6, 5, 5, 5, 5, 5, 5, 6,
    5, 5, 5, 5, 5, 5, 5, 5,
    5, 5, 7, 7, 7, 7, 5, 5,
    5, 5, 7, 9, 9, 7, 5, 5,
    5, 5, 7, 9, 9, 7, 5, 5,
    5, 5, 7, 7, 7, 7, 5, 5,
    5, 5, 5, 5, 5, 5, 5, 5,
    6, 5, 5, 5, 5, 5, 5, 6
};

// --- Constantes para a TORRE ---
static const u64 TORRE_MAGICS[64] = {
    0x8a80104000800020ULL, 0x140002000100040ULL, 0x2801880a0017001ULL, 0x100081001000400ULL,
    0x200020010080420ULL, 0x3001c0002010008ULL, 0x8480008002000100ULL, 0x2080088004402900ULL,
    0x800098204000ULL, 0x2004400100020008ULL, 0x100808020004000ULL, 0x128000200801000ULL,
    0x400082008000400ULL, 0x1000080080400ULL, 0x80088004001000ULL, 0x800048000801000ULL,
    0x800040801000ULL, 0x4000401004000ULL, 0x8010002001000ULL, 0x8008002040000ULL,
    0x10400008008000ULL, 0x41000010004000ULL, 0x800200200040100ULL, 0x8080100002004000ULL,
    0x20100008004000ULL, 0x1000400002080ULL, 0x80100200100400ULL, 0x4004000020801ULL,
    0x20000200010004ULL, 0x80400020001001ULL, 0x2100090004010ULL, 0x2001000200801ULL,
    0x10000001040200ULL, 0x200010020800400ULL, 0x4000100080200ULL, 0x80008008004000ULL,
    0x200008010004000ULL, 0x80000204000100ULL, 0x100002000400800ULL, 0x40008001000200ULL,
    0x400080008001000ULL, 0x4000800080080ULL, 0x220001000200080ULL, 0x810001000200400ULL,
    0x80004000100200ULL, 0x80008000410200ULL, 0x40008010000800ULL, 0x80000408010000ULL,
    0x2000040010002000ULL, 0x4008080004000ULL, 0x80040020001000ULL, 0x8001020004000ULL,
    0x4010000400080ULL, 0x400040008002000ULL, 0x4008008001000ULL, 0x8004000200810ULL,
    0x20000800400800ULL, 0x8000010020004ULL, 0x1000008020200ULL, 0x2000400820001ULL,
};

static const int TORRE_RELEVANTE_BITS[64] = {
    12, 11, 11, 11, 11, 11, 11, 12,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    11, 10, 10, 10, 10, 10, 10, 11,
    12, 11, 11, 11, 11, 11, 11, 12
};
*/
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

/*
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
*/

// --- Funções para o Bispo ---
/*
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
*/
// VERSÃO CORRIGIDA E MAIS ROBUSTA
/*
static u64 bishop_attacks_on_the_fly(int sq, u64 occupancy) {
    u64 attacks = 0ULL;
    const int dirs[] = { -9, -7, 7, 9 }; // Sudoeste, Sudeste, Noroeste, Nordeste

    for (int dir : dirs) {
        int current_sq = sq;
        while (true) {
            current_sq += dir;

            // Verifica se saímos do tabuleiro ou demos a volta (wrap-around)
            // A distância entre a casa anterior e a nova deve ser 1 (coluna) ou 2 (fileira).
            int prev_sq = current_sq - dir;
            int dist_coluna = abs((prev_sq % 8) - (current_sq % 8));
            if (current_sq < 0 || current_sq > 63 || dist_coluna > 1) {
                break;
            }

            // Adiciona a casa ao bitboard de ataques
            attacks |= (1ULL << current_sq);

            // Se a casa tem uma peça, para a busca nesta direção
            if ((1ULL << current_sq) & occupancy) {
                break;
            }
        }
    }
    return attacks;
}
*/
/*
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
*/
// VERSÃO CORRIGIDA E MAIS ROBUSTA
/*
static u64 rook_attacks_on_the_fly(int sq, u64 occupancy) {
    u64 attacks = 0ULL;
    const int dirs[] = { -8, -1, 1, 8 }; // Sul, Oeste, Leste, Norte

    for (int dir : dirs) {
        int current_sq = sq;
        while (true) {
            current_sq += dir;

            int prev_sq = current_sq - dir;
            int dist_coluna = abs((prev_sq % 8) - (current_sq % 8));
            int dist_fileira = abs((prev_sq / 8) - (current_sq / 8));

            if (current_sq < 0 || current_sq > 63 || (dist_coluna > 0 && dist_fileira > 0)) {
                break; // Saiu do tabuleiro ou wrap-around
            }

            attacks |= (1ULL << current_sq);

            if ((1ULL << current_sq) & occupancy) {
                break;
            }
        }
    }
    return attacks;
}


static u64 mask_bishop_attacks_on_the_fly(int sq) {
    u64 attacks = 0ULL;
    int r, f;
    int tr = sq / 8;
    int tf = sq % 8;

    // Gera ataques em todas as 4 direções diagonais, parando UM PASSO ANTES da borda.
    for (r = tr + 1, f = tf + 1; r < 7 && f < 7; r++, f++) attacks |= (1ULL << (r * 8 + f));
    for (r = tr + 1, f = tf - 1; r < 7 && f > 0; r++, f--) attacks |= (1ULL << (r * 8 + f));
    for (r = tr - 1, f = tf + 1; r > 0 && f < 7; r--, f++) attacks |= (1ULL << (r * 8 + f));
    for (r = tr - 1, f = tf - 1; r > 0 && f > 0; r--, f--) attacks |= (1ULL << (r * 8 + f));

    return attacks;
}

static u64 mask_rook_attacks_on_the_fly(int sq) {
    u64 attacks = 0ULL;
    int r, f;
    int tr = sq / 8;
    int tf = sq % 8;

    // Gera ataques em todas as 4 direções retas, parando UM PASSO ANTES da borda.
    for (r = tr + 1; r < 7; r++) attacks |= (1ULL << (r * 8 + tf));
    for (r = tr - 1; r > 0; r--) attacks |= (1ULL << (r * 8 + tf));
    for (f = tf + 1; f < 7; f++) attacks |= (1ULL << (tr * 8 + f));
    for (f = tf - 1; f > 0; f--) attacks |= (1ULL << (tr * 8 + f));

    return attacks;
}
*/
// ============================================================================
// IMPLEMENTAÇÃO DA CLASSE ATAQUES
// ============================================================================

/*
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
*/

// ============================================================================
// NOVAS FUNÇÕES HELPER (ADAPTADAS DO STOCKFISH) - Use estas!
// ============================================================================

// Constantes para as bordas (útil para a máscara)
constexpr u64 NOT_FILE_A = 0xfefefefefefefefeULL; // ~FileABB
constexpr u64 NOT_FILE_H = 0x7f7f7f7f7f7f7f7fULL; // ~FileHBB

// Gera ataques "on-the-fly" - Lógica idêntica à do Stockfish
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

            // --- INÍCIO DA CORREÇÃO ---
            // A verificação agora usa a nossa função auxiliar e tipos primitivos.
            // A distância > 1 detecta perfeitamente o "wrap-around".
            if (s < 0 || s > 63 || distancia_chebyshev(s, prev_sq) > 1) {
                break;
            }
            // --- FIM DA CORREÇÃO ---

            attacks |= (1ULL << s);
            if (occupied & (1ULL << s)) {
                break;
            }
        }
    }
    return attacks;
}

// Gera a máscara de bloqueadores relevantes - Lógica idêntica à do Stockfish
static u64 gerar_mascara_relevante(int sq, bool is_bishop) {
    u64 attacks = 0ULL;
    int r = sq / 8;
    int f = sq % 8;

    u64 bordas = ((1ULL << f) | (0xFFULL << (r * 8))) & ~(1ULL << sq); // Remove a propria casa
    bordas = ~bordas; // inverte, agora as bordas são 0
    bordas &= (NOT_FILE_A & NOT_FILE_H); // remove bordas A e H

    u64 ataques_vazios = gerar_ataques_on_the_fly(sq, 0, is_bishop);

    return ataques_vazios & bordas;
}

// ============================================================================
// VERSÃO FINAL DE ATAQUES::INIT (ADAPTADA DO STOCKFISH) - Substitua a sua!
// ============================================================================
void Ataques::init() {
    if (g_bispo_attacks != nullptr && g_torre_attacks != nullptr) return;

    std::cout << "Inicializando tabelas de ataque..." << std::endl;

    // --- Alocação de Memória ---
    size_t total_size_bispo = 0;
    for (int sq = 0; sq < 64; ++sq) {
        g_bispo_table_indices[sq] = total_size_bispo;
        total_size_bispo += (1ULL << BISPO_RELEVANTE_BITS[sq]);
    }
    g_bispo_attacks = new u64[total_size_bispo];

    size_t total_size_torre = 0;
    for (int sq = 0; sq < 64; ++sq) {
        g_torre_table_indices[sq] = total_size_torre;
        total_size_torre += (1ULL << TORRE_RELEVANTE_BITS[sq]);
    }
    g_torre_attacks = new u64[total_size_torre];

    // --- Preenchimento das Tabelas (ALGORITMO STOCKFISH) ---
    for (int sq = 0; sq < 64; ++sq) {
        // --- Bispo ---
        g_bispo_masks[sq] = gerar_mascara_relevante(sq, true);
        u64 mask = g_bispo_masks[sq];
        int relevant_bits = BISPO_RELEVANTE_BITS[sq];

        u64 occupancy = 0ULL;
        do {
            size_t magic_index = (occupancy * BISPO_MAGICS[sq]) >> (64 - relevant_bits);
            g_bispo_attacks[g_bispo_table_indices[sq] + magic_index] = gerar_ataques_on_the_fly(sq, occupancy, true);
            occupancy = (occupancy - mask) & mask;
        } while (occupancy);

        // --- Torre ---
        g_torre_masks[sq] = gerar_mascara_relevante(sq, false);
        mask = g_torre_masks[sq];
        relevant_bits = TORRE_RELEVANTE_BITS[sq];

        occupancy = 0ULL;
        do {
            size_t magic_index = (occupancy * TORRE_MAGICS[sq]) >> (64 - relevant_bits);
            g_torre_attacks[g_torre_table_indices[sq] + magic_index] = gerar_ataques_on_the_fly(sq, occupancy, false);
            occupancy = (occupancy - mask) & mask;
        } while (occupancy);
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
    
    //return bishop_attacks_on_the_fly(to_u8(casa), ocupadas);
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
    
    //return rook_attacks_on_the_fly(to_u8(casa), ocupadas);
}

Bitboard Ataques::get_ataques_dama(Casa casa, Bitboard ocupadas) {
    return get_ataques_bispo(casa, ocupadas) | get_ataques_torre(casa, ocupadas);
}