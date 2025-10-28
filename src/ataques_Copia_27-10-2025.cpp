#include "ataques.h"
#include "tipos.h"
#include <cstdint>
#include <vector>
#include <cstring>
#include <intrin.h>
#include <cassert>
#include <cstdio>
#include <iostream>
#include <iomanip>
#include <Windows.h>
#include <random>

using u64 = std::uint64_t;

// ===== CONSTANTES PRÉ-COMPUTADAS CORRIGIDAS =====
/*
// Bits relevantes para bispo por casa
static const int bishop_relevant_bits[64] = {
    6, 5, 5, 5, 5, 5, 5, 6,
    5, 5, 5, 5, 5, 5, 5, 5,
    5, 5, 7, 7, 7, 7, 5, 5,
    5, 5, 7, 9, 9, 7, 5, 5,
    5, 5, 7, 9, 9, 7, 5, 5,
    5, 5, 7, 7, 7, 7, 5, 5,
    5, 5, 5, 5, 5, 5, 5, 5,
    6, 5, 5, 5, 5, 5, 5, 6
};*/

// Bits relevantes para bispo por casa - CORRIGIDOS
static const int bishop_relevant_bits[64] = {
    7, 6, 6, 6, 6, 6, 6, 7,
    6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 8, 8, 8, 8, 6, 6,
    6, 6, 8, 10, 10, 8, 6, 6,
    6, 6, 8, 10, 10, 8, 6, 6,
    6, 6, 8, 8, 8, 8, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6,
    7, 6, 6, 6, 6, 6, 6, 7
};

/*
// Números mágicos para bispo - CORRIGIDOS (fonte confiável: Stockfish)
static const u64 bishop_magic[64] = {
    0x007FBFBFBFBFBFFEULL, 0x0000A060401007FAULL, 0x0001004008020000ULL, 0x0000806004000000ULL,
    0x0000102040800000ULL, 0x0000081020400000ULL, 0x0000040810200000ULL, 0x0000020408600000ULL,
    0x0000806004000000ULL, 0x0000402010008000ULL, 0x0000201004008000ULL, 0x0000100802004000ULL,
    0x0000080401002000ULL, 0x0000040200801000ULL, 0x0000020100400800ULL, 0x0000010080200400ULL,
    0x0000804000802000ULL, 0x0000402000401000ULL, 0x0000201000200800ULL, 0x0000100800100400ULL,
    0x0000080400080200ULL, 0x0000040200040100ULL, 0x0000020100020080ULL, 0x0000010080010040ULL,
    0x0000802000804000ULL, 0x0000401000402000ULL, 0x0000200800201000ULL, 0x0000100400100800ULL,
    0x0000080200080400ULL, 0x0000040100040200ULL, 0x0000020080020100ULL, 0x0000010040010080ULL,
    0x0000801000802000ULL, 0x0000400800401000ULL, 0x0000200400200800ULL, 0x0000100200100400ULL,
    0x0000080100080200ULL, 0x0000040080040100ULL, 0x0000020040020080ULL, 0x0000010020010040ULL,
    0x0000800800801000ULL, 0x0000400400400800ULL, 0x0000200200200400ULL, 0x0000100100100200ULL,
    0x0000080080080100ULL, 0x0000040040040080ULL, 0x0000020020020040ULL, 0x0000010010010020ULL,
    0x0000800400800800ULL, 0x0000400200400400ULL, 0x0000200100200200ULL, 0x0000100080100100ULL,
    0x0000080040080080ULL, 0x0000040020040040ULL, 0x0000020010020020ULL, 0x0000010008010010ULL,
    0x0000800200800400ULL, 0x0000400100400200ULL, 0x0000200080200100ULL, 0x0000100040100080ULL,
    0x0000080020080040ULL, 0x0000040010040020ULL, 0x0000020008020010ULL, 0x0000010004010008ULL
};

// Números mágicos para bispo - CORRETOS
static const u64 bishop_magic[64] = {
    0x007fbfbfbfbfbfffULL, 0x0000a060401007fcULL, 0x0001004008020000ULL, 0x0000806004000000ULL,
    0x0000100402000000ULL, 0x0000080401000000ULL, 0x0000040100080000ULL, 0x0000020100804000ULL,
    0x0000008040002000ULL, 0x0000004080001000ULL, 0x0000002040000800ULL, 0x0000001042000400ULL,
    0x0000001002000300ULL, 0x0000000801000180ULL, 0x00000004008000c0ULL, 0x0000000200400040ULL,
    0x0000000080200020ULL, 0x0000000040100010ULL, 0x0000000020080008ULL, 0x0000000010040004ULL,
    0x0000000008020002ULL, 0x0000000004010001ULL, 0x0000000000802000ULL, 0x0000000000401000ULL,
    0x0000000000200800ULL, 0x0000000000100400ULL, 0x0000000000080200ULL, 0x0000000000040100ULL,
    0x0000000000020080ULL, 0x0000000000010040ULL, 0x0000000000008020ULL, 0x0000000000004010ULL,
    0x0000000000002008ULL, 0x0000000000001004ULL, 0x0000000000000802ULL, 0x0000000000000401ULL,
    0x00000000000001feULL, 0x00000000000000fdULL, 0x00000000000000fbULL, 0x00000000000000f7ULL,
    0x00000000000000efULL, 0x00000000000000dfULL, 0x00000000000000bfULL, 0x000000000000007fULL,
    0x000000000000fe00ULL, 0x000000000000fd00ULL, 0x000000000000fb00ULL, 0x000000000000f700ULL,
    0x000000000000ef00ULL, 0x000000000000df00ULL, 0x000000000000bf00ULL, 0x0000000000007f00ULL,
    0x0000000000fe0000ULL, 0x0000000000fd0000ULL, 0x0000000000fb0000ULL, 0x0000000000f70000ULL,
    0x0000000000ef0000ULL, 0x0000000000df0000ULL, 0x0000000000bf0000ULL, 0x00000000007f0000ULL,
    0x00000000fe000000ULL, 0x00000000fd000000ULL, 0x00000000fb000000ULL, 0x00000000f7000000ULL
};

// Números mágicos para bispo - TESTADOS E SEM COLISÕES
static const u64 bishop_magic[64] = {
    0x89A1121896040240ULL, 0x2004844802002010ULL, 0x2068080051921000ULL, 0x62880A0220200808ULL,
    0x4042004000000000ULL, 0x1008220202000110ULL, 0xC00444222012000AULL, 0x2880880120002000ULL,
    0x4000960888040000ULL, 0x2020011004000000ULL, 0x8040002812500400ULL, 0x800A824040200001ULL,
    0x4808101000202000ULL, 0x1021042000100400ULL, 0x4020044040110006ULL, 0x900C801040000880ULL,
    0x80080080040080ULL, 0x2010080802020001ULL, 0x4402000880481002ULL, 0x4022020041008010ULL,
    0x8100012008400104ULL, 0x4000802040001000ULL, 0x4410044420008001ULL, 0x4444040220801000ULL,
    0x2100208010004005ULL, 0x1080200100400208ULL, 0x6004220281201001ULL, 0x1040044002408020ULL,
    0x1204440080A21000ULL, 0x20408104002000ULL, 0x100020408010200ULL, 0x200410824040102ULL,
    0x2410084100402008ULL, 0x41004020004000ULL, 0x4822004200481000ULL, 0x8009002104010004ULL,
    0x2080020080040080ULL, 0x4000808020040000ULL, 0x2000480802001000ULL, 0x8010004010004808ULL,
    0x8080100200400080ULL, 0x4409000200802000ULL, 0x4020004040008010ULL, 0x8002008040010020ULL,
    0x8410042020008100ULL, 0x204020080100200ULL, 0x100200400801002ULL, 0x8040100200804000ULL,
    0x2080020080040080ULL, 0x4000808020040000ULL, 0x2000480802001000ULL, 0x8010004010004808ULL,
    0x8080100200400080ULL, 0x4409000200802000ULL, 0x4020004040008010ULL, 0x8002008040010020ULL,
    0x8410042020008100ULL, 0x204020080100200ULL, 0x100200400801002ULL, 0x8040100200804000ULL,
    0x2080020080040080ULL, 0x4000808020040000ULL, 0x2000480802001000ULL, 0x8010004010004808ULL
};*/


// Números mágicos para bispos - TESTADOS E SEM COLSÕES
static const u64 bishop_magic[64] = {
    0x89a1121896040240ULL, 0x2004844802002010ULL, 0x2068080051921000ULL, 0x62880a0220200808ULL,
    0x4042004000000000ULL, 0x1008220202000110ULL, 0xc00444222012000aULL, 0x2880880120004010ULL,
    0x4004920884081000ULL, 0x201c401040c0084ULL,  0x840800910a0010ULL,  0x82080240060ULL,
    0x2000840504006000ULL, 0x30010c4108405004ULL, 0x1008005410080802ULL, 0x8144042209100900ULL,
    0x208081020014400ULL,  0x4800201208ca00ULL,   0xf18140408012008ULL, 0x1004002802102001ULL,
    0x841000820080811ULL,  0x40200200a42008ULL,   0x800054042000ULL,    0x88010400410c9000ULL,
    0x520040470104290ULL,  0x1004040051500081ULL, 0x2002081833080021ULL, 0x400c00c010142ULL,
    0x941408200c002000ULL, 0x658810000806011ULL,  0x188071040440a00ULL, 0x4800404002011c00ULL,
    0x104442040404200ULL,  0x511080202091021ULL,  0x4022401120400ULL,   0x80c0040400080120ULL,
    0x8040010040820802ULL, 0x480810700020090ULL,  0x102008e00040242ULL,  0x809005202050100ULL,
    0x8002024220104080ULL, 0x4310088041300000ULL, 0x19001802081400ULL,  0x200014208040080ULL,
    0x3308082008200100ULL, 0x41010500040c020ULL,  0x4012020c04210308ULL, 0x208220a202004080ULL,
    0x111040120082000ULL,  0x6803040141280a00ULL, 0x2101004202410000ULL, 0x8200000041108022ULL,
    0x21082088000ULL,      0x2410204010040ULL,    0x40100400809000ULL,  0x822088220820214ULL,
    0x40808090012004ULL,   0x910224410218e009ULL, 0x4028144220150080ULL, 0x90014004842410ULL,
    0x1000042304105ULL,    0x10008830412a00ULL,   0x2520081090008908ULL, 0x40102000a0a60140ULL,
};
/*
static const u64 bishop_magic[64] = {
    0x200a100467030021ULL, 0x3220004408811150ULL, 0x0010084200404646ULL, 0x080a082200800101ULL,
    0x0004042014000008ULL, 0x1000806002400000ULL, 0x34208804100c0200ULL, 0x100102820080c008ULL,
    0x4000042100460281ULL, 0x2200100082000485ULL, 0x1000080124401001ULL, 0x0041c80040082001ULL,
    0x48820400a00204a0ULL, 0x1080401004004004ULL, 0x8080004441004020ULL, 0x010088808080a001ULL,
    0x4120004002120121ULL, 0x4804008200301102ULL, 0x0020800800810001ULL, 0x4108020100400100ULL,
    0x0200040600100204ULL, 0x0015000020080280ULL, 0x92204020601800c0ULL, 0x2c82004020120090ULL,
    0x1001011010022815ULL, 0x002201002003000aULL, 0x8900808008002002ULL, 0x2000808004000401ULL,
    0x2010005000200020ULL, 0x2002008000080042ULL, 0x0202214004080010ULL, 0x484086000b030121ULL,
    0x2402094400210810ULL, 0x0080080300021002ULL, 0x1802100400408002ULL, 0x0010002020080009ULL,
    0x5000810001010005ULL, 0x10021000400a0802ULL, 0x10040088a0023090ULL, 0x0184009060020082ULL,
    0x0042004420114041ULL, 0x09900c0120042202ULL, 0x1401011010000404ULL, 0x1134020042000402ULL,
    0x00600200c0100802ULL, 0x2000808080060301ULL, 0x1000810400080401ULL, 0x0801210400080112ULL,
    0x1603240400840018ULL, 0x8289800800860010ULL, 0x1100042044100408ULL, 0x0004411444040008ULL,
    0xb000400110428014ULL, 0x0002004204820001ULL, 0x0820002200a11813ULL, 0x4220022420408001ULL,
    0x0040420800410c00ULL, 0x0001010300421200ULL, 0x004140200c040402ULL, 0x0500000840401240ULL,
    0x000000c001014100ULL, 0x0240802810041048ULL, 0x2002100610084081ULL, 0x4004080542c08205ULL
};
*/

// ===== VARIÁVEIS GLOBAIS =====

static u64 bishop_mask[64];
static u64* bishop_attack_table = nullptr;
static std::size_t bishop_table_offsets[64];
static int bishop_table_size = 0;
static int bishop_table_shifts[64];

// ===== FUNÇÕES DE GERAÇÃO DE NÚMEROS ALEATÓRIOS =====

// Ou usando gerador melhor:
Bitboard random_uint64() {
    static Bitboard seed = 1070372ULL;
    seed ^= seed >> 12;
    seed ^= seed << 25;
    seed ^= seed >> 27;
    return seed * 2685821657736338717ULL;
}

Bitboard random_uint64_sparse() {
    return random_uint64() & random_uint64() & random_uint64();  // Poucos bits setados
}

// ===== ENCONTRAR NÚMERO MÁGICO =====
Bitboard Ataques::find_magic(int square) {
    Bitboard mask = Ataques::mask_bishop_attacks(square);
    int bits = popcount_u64(mask);
    int size = 1 << bits;

    for (int k = 0; k < 100000000; k++) {
        Bitboard magic = random_uint64_sparse();
        if (k % 1000000 == 0)
            std::cout << "Tentando magic para casa " << square << ", tentativa: " << k << "\n";

        // Teste DIRETO igual ao init() - não use test_magic separado
        Bitboard* used_attacks = new Bitboard[size]();
        bool fail = false;
        
        Bitboard occupancy = 0;
        do {
            // Calcula índice EXATAMENTE como no init()
            int idx = (occupancy * magic) >> (64 - bits);
            
            if (idx >= size) { 
                fail = true; 
                break; 
            }
            
            // Calcula ataques EXATAMENTE como no init()
            Bitboard attacks = bishop_attacks_on_the_fly(square, occupancy);
            
            // Verifica colisão EXATAMENTE como no init()
            if (used_attacks[idx] != 0 && used_attacks[idx] != attacks) {
                fail = true;
                break;
            }
            
            used_attacks[idx] = attacks;
            occupancy = (occupancy - mask) & mask;
        } while (occupancy && !fail);
        
        delete[] used_attacks;
        
        if (!fail) {
            std::cout << "Magic ENCONTRADO para casa " << square << ": 0x" << std::hex << magic << std::dec << "\n";
            return magic;
        }
    }
    
    std::cout << "FALHA: Não encontrou magic para casa " << square << "\n";
    return 0;
}
/*
Bitboard Ataques::find_magic(int square) {
    Bitboard mask = mask_bishop_attacks(square);
    int bits = Ataques::popcount_u64(mask);
    Bitboard magic, occupancy;
    Bitboard used[4096];

    for (int k = 0; k < 100000000; k++) {
        magic = random_uint64_sparse(); // Poucos bits setados

        memset(used, 0, sizeof(used));
        bool fail = false;

        occupancy = 0;
        do {
            int idx = (occupancy * magic) >> (64 - bits);
            if (used[idx] == 0) used[idx] = occupancy;
            else if (used[idx] != occupancy) { fail = true; break; }			
            occupancy = (occupancy - mask) & mask;
        } while (occupancy);

        if (test_magic(square, magic) == false) { fail = true; }

        if (!fail) {

            return magic;

        }
    }
    return 0; // Falha
}
*/

bool Ataques::test_magic(int square, Bitboard magic) {
    Bitboard mask = mask_bishop_attacks(square);
    int bits = popcount_u64(mask);
    int size = 1 << bits;

    // Alocar com tamanho correto
    Bitboard* used = new Bitboard[size]();

    Bitboard occupancy = 0;
    bool no_collisions = true;
	int TM_Contador = 0;
    do {
		TM_Contador++;
        //resto da divisão 
        if (TM_Contador % 1000000 == 0) {
			std::cout << "Testando magic para casa " << square << ", tentativas: " << TM_Contador << "\r";
		}
        int idx = (occupancy * magic) >> (64 - bits);

        // Verificar limites
        if (idx >= size) {
            no_collisions = false;
            break;
        }

        if (used[idx] != 0 && used[idx] != occupancy) {
            no_collisions = false;
            break;
        }

        used[idx] = occupancy;
        occupancy = (occupancy - mask) & mask;
    } while (occupancy);

    delete[] used;
    return no_collisions;
}

/*
bool Ataques::test_magic(int square, Bitboard magic) {
    Bitboard mask = mask_bishop_attacks(square);
    int bits = Ataques::popcount_u64(mask);
    Bitboard used[4096] = { 0 };
    Bitboard occupancy = 0;

    do {
        int idx = (occupancy * magic) >> (64 - bits);
        if (used[idx] && used[idx] != occupancy) return false; // Colisão
        used[idx] = occupancy;
        occupancy = (occupancy - mask) & mask;
    } while (occupancy);

    return true; // Sem colisões
}*/

// Array global para armazenar os números mágicos
static u64 bishop_magics[64] = { 0 };

// Função para gerar e preencher o array
void Ataques::generate_all_magics() {
    printf("Gerando números mágicos para todas as casas...\n");

    for (int square = 0; square < 64; square++) {
        bishop_magics[square] = Ataques::find_magic(square);
        printf("Casa %d: 0x%016llxULL\n", square, bishop_magics[square]);
    }
}

// Função para mostrar o array formatado
void Ataques::print_magics_formatted() {
    printf("\nstatic const u64 bishop_magic[64] = {\n");

    for (int i = 0; i < 64; i++) {
        if (i % 4 == 0) printf("    ");
        printf("0x%016llxULL", bishop_magics[i]);

        if (i < 63) {
            printf(", ");
            if (i % 4 == 3) printf("\n");
        }
    }

    printf("\n};\n");
}

// ===== FUNÇÕES HELPER =====

int Ataques::popcount_u64(u64 x) {
#if defined(_MSC_VER)
    return static_cast<int>(__popcnt64(x));
#else
    return __builtin_popcountll(x);
#endif
}

int Ataques::bit_scan_forward(u64 b) {
    assert(b != 0);
    unsigned long idx;
    _BitScanForward64(&idx, b);
    return static_cast<int>(idx);
}

int Ataques::bit_scan_reverse(u64 b) {
    assert(b != 0);
    unsigned long idx;
    _BitScanReverse64(&idx, b);
    return static_cast<int>(idx);
}

// ===== FUNÇÕES DE ATAQUE DO BISPO =====
/*
u64 Ataques::mask_bishop_attacks(int sq) {
    const int r = sq / 8;
    const int f = sq % 8;
    u64 attacks = 0ULL;

    // Nordeste (NE) - excluindo bordas
    for (int rr = r + 1, ff = f + 1; rr <= 6 && ff <= 6; ++rr, ++ff) {
        attacks |= (1ULL << (rr * 8 + ff));
    }
    // Noroeste (NW) - excluindo bordas
    for (int rr = r + 1, ff = f - 1; rr <= 6 && ff >= 1; ++rr, --ff) {
        attacks |= (1ULL << (rr * 8 + ff));
    }
    // Sudeste (SE) - excluindo bordas
    for (int rr = r - 1, ff = f + 1; rr >= 1 && ff <= 6; --rr, ++ff) {
        attacks |= (1ULL << (rr * 8 + ff));
    }
    // Sudoeste (SW) - excluindo bordas
    for (int rr = r - 1, ff = f - 1; rr >= 1 && ff >= 1; --rr, --ff) {
        attacks |= (1ULL << (rr * 8 + ff));
    }

    return attacks;
}*/

u64 Ataques::mask_bishop_attacks(int sq) {
    const int r = sq / 8;
    const int f = sq % 8;
    u64 attacks = 0ULL;

    // Nordeste (NE) - INCLUINDO bordas
    for (int rr = r + 1, ff = f + 1; rr <= 7 && ff <= 7; ++rr, ++ff) {
        attacks |= (1ULL << (rr * 8 + ff));
    }
    // Noroeste (NW) - INCLUINDO bordas
    for (int rr = r + 1, ff = f - 1; rr <= 7 && ff >= 0; ++rr, --ff) {
        attacks |= (1ULL << (rr * 8 + ff));
    }
    // Sudeste (SE) - INCLUINDO bordas
    for (int rr = r - 1, ff = f + 1; rr >= 0 && ff <= 7; --rr, ++ff) {
        attacks |= (1ULL << (rr * 8 + ff));
    }
    // Sudoeste (SW) - INCLUINDO bordas
    for (int rr = r - 1, ff = f - 1; rr >= 0 && ff >= 0; --rr, --ff) {
        attacks |= (1ULL << (rr * 8 + ff));
    }

    // Remove a casa atual da máscara (importante!)
    attacks &= ~(1ULL << sq);

    return attacks;
}

u64 Ataques::bishop_attacks_on_the_fly(int sq, u64 occ) {
    const int r = sq / 8;
    const int f = sq % 8;
    u64 attacks = 0ULL;

    // Nordeste (NE) - incluindo bordas
    for (int rr = r + 1, ff = f + 1; rr <= 7 && ff <= 7; ++rr, ++ff) {
        const int s = rr * 8 + ff;
        attacks |= (1ULL << s);
        if (occ & (1ULL << s)) break;
    }
    // Noroeste (NW) - incluindo bordas
    for (int rr = r + 1, ff = f - 1; rr <= 7 && ff >= 0; ++rr, --ff) {
        const int s = rr * 8 + ff;
        attacks |= (1ULL << s);
        if (occ & (1ULL << s)) break;
    }
    // Sudeste (SE) - incluindo bordas
    for (int rr = r - 1, ff = f + 1; rr >= 0 && ff <= 7; --rr, ++ff) {
        const int s = rr * 8 + ff;
        attacks |= (1ULL << s);
        if (occ & (1ULL << s)) break;
    }
    // Sudoeste (SW) - incluindo bordas
    for (int rr = r - 1, ff = f - 1; rr >= 0 && ff >= 0; --rr, --ff) {
        const int s = rr * 8 + ff;
        attacks |= (1ULL << s);
        if (occ & (1ULL << s)) break;
    }

    return attacks;
}

/*
u64 Ataques::set_occupancy_from_index(int index, u64 mask) {
    u64 occupancy = 0ULL;
    int bitCount = popcount_u64(mask);

    for (int i = 0; i < bitCount; ++i) {
        const int square = bit_scan_forward(mask);
        mask &= mask - 1; // Remove o bit menos significativo

        if (index & (1 << i)) {
            occupancy |= (1ULL << square);
        }
    }

    return occupancy;
}*/

u64 Ataques::set_occupancy_from_index(int index, u64 mask) {
    u64 occupancy = 0ULL;
    int bitCount = popcount_u64(mask);
    u64 temp_mask = mask; // ✅ Usar cópia temporária

    for (int i = 0; i < bitCount; ++i) {
        const int square = bit_scan_forward(temp_mask);
        temp_mask &= temp_mask - 1; // ✅ Modifica apenas a cópia

        if (index & (1 << i)) {
            occupancy |= (1ULL << square);
        }
    }
    return occupancy;
}

// ===== VERIFICAÇÃO DE MAGIC NUMBERS =====

bool verificar_magic_number(int sq, u64 magic) {
    const u64 mask = Ataques::mask_bishop_attacks(sq);
    const int bits = bishop_relevant_bits[sq];
    const int size = 1 << bits;
    
    std::vector<u64> used(size, 0ULL);

    for (int i = 0; i < size; ++i) {
        const u64 occ = Ataques::set_occupancy_from_index(i, mask);
        const u64 attacks = Ataques::bishop_attacks_on_the_fly(sq, occ);
        const u64 index = (occ * magic) >> (64 - bits);

        if (used[index] != 0ULL && used[index] != attacks) {
            return false; // Colisão detectada
        }
        used[index] = attacks;
    }
    return true;
}

void Ataques::debug_masks_and_magics() {
    printf("=== Debug Detalhado - Máscaras e Números Mágicos ===\n");

    for (int sq = 0; sq < 64; ++sq) {
        u64 mask = mask_bishop_attacks(sq);
        int relevant_bits = bishop_relevant_bits[sq];
        int actual_bits = popcount_u64(mask);

        printf("Casa %2d: relevant_bits=%d, actual_bits=%d, mask=%016llX\n",
            sq, relevant_bits, actual_bits, (unsigned long long)mask);

        // Verificar se o número de bits bate
        if (relevant_bits != actual_bits) {
            printf("  ERRO: Bits relevantes não correspondem! Esperado=%d, Obtido=%d\n",
                relevant_bits, actual_bits);
        }

        // Testar algumas ocupações básicas
        u64 test_occ = 0ULL;
        u64 attacks = bishop_attacks_on_the_fly(sq, test_occ);
        u64 magic_attacks = get_ataques_bispo(static_cast<Casa>(sq), test_occ);

        if (attacks != magic_attacks) {
            printf("  ERRO: Ataques não batem! Esperado=%016llX, Obtido=%016llX\n",
                (unsigned long long)attacks, (unsigned long long)magic_attacks);
        }
    }
}



// ===== INICIALIZAÇÃO E TESTES =====

// ===== DEBUG DETALHADO DA TABELA =====
/*
void Ataques::debug_table_filling() {
    printf("=== Debug - Preenchimento da Tabela ===\n");

    for (int sq = 0; sq < 1; ++sq) { // Testar apenas casa 0 primeiro
        const u64 mask = bishop_mask[sq];
        const int relevant_bits = bishop_relevant_bits[sq];
        const std::size_t offset = bishop_table_offsets[sq];
        const int entries = (1 << relevant_bits);

        printf("Casa %d: offset=%zu, entries=%d, mask=%016llX\n",
            sq, offset, entries, (unsigned long long)mask);

        // Testar algumas ocupações específicas
        for (int i = 0; i < std::min(10, entries); ++i) {
            const u64 occ = set_occupancy_from_index(i, mask);
            const u64 expected = bishop_attacks_on_the_fly(sq, occ);
            const u64 magic_index = (occ * bishop_magic[sq]) >> bishop_table_shifts[sq];
            const u64 obtained = bishop_attack_table[offset + magic_index];

            printf("  Index %d: occ=%016llX, magic_idx=%llu, expected=%016llX, got=%016llX %s\n",
                i, (unsigned long long)occ, (unsigned long long)magic_index,
                (unsigned long long)expected, (unsigned long long)obtained,
                (expected == obtained) ? "OK" : "ERRO!");

            if (expected != obtained) {
                printf("    >>> COLISÃO DETECTADA! <<<\n");
            }
        }
    }
}*/

void Ataques::init() {
    if (bishop_attack_table != nullptr) return;

    printf("=== Inicializando tabelas de ataques do bispo ===\n");

    

    // DEBUG: Verificar máscaras primeiro
	//Ataques::debug_masks_and_magics();
    

    // 1. Construir máscaras e calcular tamanhos
    bishop_table_size = 0;
    for (int sq = 0; sq < 64; ++sq) {
        bishop_mask[sq] = mask_bishop_attacks(sq);
        bishop_table_shifts[sq] = 64 - bishop_relevant_bits[sq];
        bishop_table_offsets[sq] = bishop_table_size;
        bishop_table_size += (1 << bishop_relevant_bits[sq]);
    }

    printf("Tamanho total da tabela: %d entradas\n", bishop_table_size);

    // 2. Alocar e inicializar tabela
    bishop_attack_table = new u64[bishop_table_size];
    std::memset(bishop_attack_table, 0, sizeof(u64) * bishop_table_size);

    // 3. Preencher tabela com ataques mágicos
    for (int sq = 0; sq < 64; ++sq) {
        const u64 mask = bishop_mask[sq];
        const int relevant_bits = bishop_relevant_bits[sq];
        const std::size_t offset = bishop_table_offsets[sq];
        const int entries = (1 << relevant_bits);

        std::vector<u64> used_entries(entries, 0ULL); // Para detectar colisões
        for (int index = 0; index < entries; ++index) {
            const u64 occupancy = set_occupancy_from_index(index, mask);
            const u64 attacks = bishop_attacks_on_the_fly(sq, occupancy);
            const u64 magic_index = (occupancy * bishop_magic[sq]) >> bishop_table_shifts[sq];

            if (magic_index >= static_cast<u64>(entries)) {
                printf("ERRO: Índice mágico fora dos limites para casa %d: %llu >= %d\n",
                    sq, magic_index, entries);
                continue;
            }

            // Verificar colisão
            if (used_entries[magic_index] != 0ULL && used_entries[magic_index] != attacks) {
                printf("COLISÃO DETECTADA casa %d: idx=%llu, occ=%016llX\n",
                    sq, magic_index, (unsigned long long)occupancy);
            }

            used_entries[magic_index] = attacks; //verificar colisaõ

            bishop_attack_table[offset + magic_index] = attacks;
        }
    }
    
    printf("Tabelas inicializadas com sucesso! ✓\n");
}

void Ataques::debug_check_first_squares() {
    printf("=== Debug - Primeiras casas ===\n");
    for (int sq = 0; sq < 8; ++sq) {
        // Testar com ocupação vazia
        const u64 occ = 0ULL;
        const u64 expected = bishop_attacks_on_the_fly(sq, occ);
        const u64 masked_occ = occ & bishop_mask[sq];
        const u64 magic_index = (masked_occ * bishop_magic[sq]) >> bishop_table_shifts[sq];
        const u64 got = bishop_attack_table[bishop_table_offsets[sq] + magic_index];

        printf("Casa %2d: esperado=%016llX obtido=%016llX %s\n",
            sq,
            (unsigned long long)expected,
            (unsigned long long)got,
            (expected == got) ? "OK" : "ERRO!");

        if (expected != got) {
            printf("  Mask: %016llX\n", (unsigned long long)bishop_mask[sq]);
            printf("  Magic index: %llu\n", (unsigned long long)magic_index);
            printf("  Offset: %zu\n", bishop_table_offsets[sq]);
        }
    }
}

void Ataques::testar_bishop_attacks() {
    printf("=== Testando ataques do bispo ===\n");
    int total_errors = 0;
    int total_tests = 0;

    for (int sq = 0; sq < 64; ++sq) {
        const u64 mask = bishop_mask[sq];
        const int entries = (1 << bishop_relevant_bits[sq]);
        int errors_sq = 0;

        for (int i = 0; i < entries; ++i) {
            const u64 occ = set_occupancy_from_index(i, mask);
            const u64 expected = bishop_attacks_on_the_fly(sq, occ);
            const u64 obtained = Ataques::get_ataques_bispo(static_cast<Casa>(sq), occ);

            total_tests++;

            if (expected != obtained) {
                if (errors_sq == 0) {
                    printf("ERRO casa %2d, occupancy=%016llX\n", sq, (unsigned long long)occ);
                    printf("  Esperado: %016llX\n", (unsigned long long)expected);
                    printf("  Obtido:   %016llX\n", (unsigned long long)obtained);
                    printf("  Mask:     %016llX\n", (unsigned long long)mask);

                    // Debug adicional
                    const u64 magic_index = (occ * bishop_magic[sq]) >> bishop_table_shifts[sq];
                    printf("  Magic index: %llu\n", (unsigned long long)magic_index);
                }
                errors_sq++;
                total_errors++;

                if (errors_sq >= 3) break; // Limita saída por casa
            }
        }

        if (errors_sq > 0) {
            printf("Casa %2d: %d erros encontrados\n", sq, errors_sq);
        }
    }

    printf("=== Resultado dos testes ===\n");
    printf("Total de testes: %d\n", total_tests);
    printf("Total de erros: %d\n", total_errors);

    if (total_errors == 0) {
        printf("Todos os testes passaram! ✓\n");
    }
    else {
        printf("ALGUNS TESTES FALHARAM! ✗\n");
        printf("Problema provável: números mágicos inválidos\n");
    }
}

// ===== FUNÇÕES DE CONSULTA PÚBLICA =====

Bitboard Ataques::get_ataques_bispo(Casa casa, Bitboard ocupadas) {
    if (bishop_attack_table == nullptr) {
        init();
    }

    const int sq = to_u8(casa);
    const u64 masked_occupancy = ocupadas & bishop_mask[sq];
    const u64 magic_index = (masked_occupancy * bishop_magic[sq]) >> bishop_table_shifts[sq];

    return bishop_attack_table[bishop_table_offsets[sq] + magic_index];
}

// Implementação placeholder para torre
static const Bitboard ataques_total_torre[64] = {
    0x01010101010101FEULL, 0x02020202020202FDULL, 0x04040404040404FBULL, 0x08080808080808F7ULL,
    0x10101010101010EFULL, 0x20202020202020DFULL, 0x40404040404040BFULL, 0x808080808080807FULL,
    0x010101010101FE01ULL, 0x020202020202FD02ULL, 0x040404040404FB04ULL, 0x080808080808F708ULL,
    0x101010101010EF10ULL, 0x202020202020DF20ULL, 0x404040404040BF40ULL, 0x8080808080807F80ULL,
    0x0101010101FE0101ULL, 0x0202020202FD0202ULL, 0x0404040404FB0404ULL, 0x0808080808F70808ULL,
    0x1010101010EF1010ULL, 0x2020202020DF2020ULL, 0x4040404040BF4040ULL, 0x80808080807F8080ULL,
    0x01010101FE010101ULL, 0x02020202FD020202ULL, 0x04040404FB040404ULL, 0x08080808F7080808ULL,
    0x10101010EF101010ULL, 0x20202020DF202020ULL, 0x40404040BF404040ULL, 0x808080807F808080ULL,
    0x010101FE01010101ULL, 0x020202FD02020202ULL, 0x040404FB04040404ULL, 0x080808F708080808ULL,
    0x101010EF10101010ULL, 0x202020DF20202020ULL, 0x404040BF40404040ULL, 0x8080807F80808080ULL,
    0x0101FE0101010101ULL, 0x0202FD0202020202ULL, 0x0404FB0404040404ULL, 0x0808F70808080808ULL,
    0x1010EF1010101010ULL, 0x2020DF2020202020ULL, 0x4040BF4040404040ULL, 0x80807F8080808080ULL,
    0x01FE010101010101ULL, 0x02FD020202020202ULL, 0x04FB040404040404ULL, 0x08F7080808080808ULL,
    0x10EF101010101010ULL, 0x20DF202020202020ULL, 0x40BF404040404040ULL, 0x807F808080808080ULL,
    0xFE01010101010101ULL, 0xFD02020202020202ULL, 0xFB04040404040404ULL, 0xF708080808080808ULL,
    0xEF10101010101010ULL, 0xDF20202020202020ULL, 0xBF40404040404040ULL, 0x7F80808080808080ULL
};

Bitboard Ataques::get_ataques_torre(Casa casa, Bitboard ocupadas) {
    // Implementação simplificada - substituir por magics para melhor performance
    return ataques_total_torre[to_u8(casa)];
}

Bitboard Ataques::get_ataques_dama(Casa casa, Bitboard ocupadas) {
    return get_ataques_bispo(casa, ocupadas) | get_ataques_torre(casa, ocupadas);
}