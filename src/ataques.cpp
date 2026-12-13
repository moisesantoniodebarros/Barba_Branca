#include "ataques.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

    struct Magic {
        u64 mask;
        u64 magic;
        u64* attacks;
        unsigned shift;
    };

    static Magic BishopMagics[64];
    static Magic RookMagics[64];

    static u64 g_bispo_attacks[5248];    // 0x1480
    static u64 g_torre_attacks[102400];  // 0x19000
    static bool g_inicializado = false;

    constexpr u64 kBishopMagics[64] = {
        0x9008020828250010ULL, 0x2402080210a2050cULL, 0x801840a102001cc0ULL, 0x1044240080001840ULL,
        0x4030822802002ULL,    0xc021014840840001ULL, 0x1802280904101140ULL, 0x300808841202000ULL,
        0x40106448080842ULL,   0xa100282a10a00ULL,    0x8408080081020020ULL, 0xb08041c00801000ULL,
        0x1441044081000ULL,    0x1400a08248400c0ULL,  0x2000a22090049000ULL, 0x8281204402180a00ULL,
        0x14a17020084108ULL,   0x914802208a108203ULL, 0x400020400d200ULL,    0x1a08220c04001403ULL,
        0x201006811400031ULL,  0x111000090029000ULL,  0x4002452084c38ULL,    0x8001001140421032ULL,
        0x86082c0020a12ULL,    0x11a020030900240ULL,  0x4002300308008120ULL, 0x201280004004030ULL,
        0xc1010000314000ULL,   0x210100220080c0ULL,   0x8110200808880ULL,    0x2008240cc0080ULL,
        0xe4103008b0908a00ULL, 0x2081404023030ULL,    0x802080101480ULL,     0x4002060080080180ULL,
        0xac00020200a0280ULL,  0x54080200002080ULL,   0x8a2108400010c00ULL,  0x920088014402ULL,
        0x1100840520014041ULL, 0x4403051530012000ULL, 0x8000109808020c00ULL, 0x49002018048100ULL,
        0x814c52202003420ULL,  0x44029809100200ULL,   0x840c1440c82c00ULL,   0xc008086000100ULL,
        0x3a84008608a09000ULL, 0x200424410080062ULL,  0x802044608440020ULL,  0x808821442020010ULL,
        0x4009001821011000ULL, 0x4100100250a10000ULL, 0x804501002208024ULL,  0x44c4080384028c88ULL,
        0x1810440144062001ULL, 0x820c844040128c2ULL,  0xc02480104011100ULL,  0x8084004421200ULL,
        0x3401000240084840ULL, 0x8184184080084ULL,    0x20000460380a0080ULL, 0x4140442808410061ULL
    };

    constexpr u64 kRookMagics[64] = {
        0x8980002082904000ULL, 0x1c0002000403008ULL,  0x80081004200080ULL,   0x1900083000220500ULL,
        0xb080069400280080ULL, 0x100040042080900ULL,  0x3080418009000200ULL, 0x1000a0028428300ULL,
        0x1000800040008130ULL, 0x140400050002000ULL,  0x422480100780a001ULL, 0x8041002029001001ULL,
        0x681001004180101ULL,  0x2002001002004825ULL, 0x22800200800100ULL,   0x40800244800100ULL,
        0x808000c00024ULL,     0x810040022100ULL,     0x20008021811000ULL,   0x2001010020100128ULL,
        0x2020828008000401ULL, 0x1418808004001200ULL, 0x1000440002104811ULL, 0x2400020020440181ULL,
        0x8040002180128240ULL, 0x802000c0100248ULL,   0x1010080020002401ULL, 0x90043080080080ULL,
        0x808010100283024ULL,  0x4a004600288430ULL,   0x4004430080800200ULL, 0x540440200004481ULL,
        0x400834004800220ULL,  0x2200422000401004ULL, 0x401024811002000ULL,  0x302500101002018ULL,
        0x801800800402ULL,     0x800200801401ULL,     0x4000101204004108ULL, 0x6008001c4800100ULL,
        0x2200401080208003ULL, 0x545004a0004002ULL,   0x14710020010042ULL,   0x400420020320008ULL,
        0x830110008010024ULL,  0x2006008850020024ULL, 0x8041000200210014ULL, 0x100004084020001ULL,
        0x13400480002880ULL,   0x42228140030500ULL,   0x240c410812200100ULL, 0x4080806800300080ULL,
        0x152801402080080ULL,  0x2004820004008080ULL, 0xc009000402000100ULL, 0x900048401084200ULL,
        0x1220010810042ULL,    0x814802100c001ULL,    0x212914009022001ULL,  0xe000042010010009ULL,
        0x2008420702882ULL,    0x1202003004880106ULL, 0x8000009008020164ULL, 0x4801000040220081ULL
    };

    inline int distancia_chebyshev(int s1, int s2) {
        const int f1 = s1 % 8, r1 = s1 / 8;
        const int f2 = s2 % 8, r2 = s2 / 8;
        return std::max(std::abs(f1 - f2), std::abs(r1 - r2));
    }

    u64 gerar_ataques_on_the_fly(int sq, u64 occupied, bool is_bishop) {
        u64 attacks = 0ULL;
        static const int bishop_dirs[] = { -9, -7, 7, 9 };
        static const int rook_dirs[] = { -8, -1, 1, 8 };
        const int* dirs = is_bishop ? bishop_dirs : rook_dirs;

        for (int i = 0; i < 4; ++i) {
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

    u64 gerar_mascara_relevante(int sq, bool is_bishop) {
        u64 attacks = 0ULL;
        int r = sq / 8, f = sq % 8;

        if (is_bishop) {
            for (int i = r + 1, j = f + 1; i < 7 && j < 7; ++i, ++j) attacks |= (1ULL << (i * 8 + j));
            for (int i = r + 1, j = f - 1; i < 7 && j > 0; ++i, --j) attacks |= (1ULL << (i * 8 + j));
            for (int i = r - 1, j = f + 1; i > 0 && j < 7; --i, ++j) attacks |= (1ULL << (i * 8 + j));
            for (int i = r - 1, j = f - 1; i > 0 && j > 0; --i, --j) attacks |= (1ULL << (i * 8 + j));
        }
        else {
            for (int i = r + 1; i < 7; ++i) attacks |= (1ULL << (i * 8 + f));
            for (int i = r - 1; i > 0; --i) attacks |= (1ULL << (i * 8 + f));
            for (int i = f + 1; i < 7; ++i) attacks |= (1ULL << (r * 8 + i));
            for (int i = f - 1; i > 0; --i) attacks |= (1ULL << (r * 8 + i));
        }
        return attacks;
    }

    void preencher_tabela_magicos(bool is_bishop, Magic magics[], u64 table[], const u64 magic_numbers[64]) {
        size_t table_offset = 0;

        for (int s = 0; s < 64; ++s) {
            Magic& m = magics[s];
            m.mask = gerar_mascara_relevante(s, is_bishop);

            int pop_count = 0;
            for (u64 bb = m.mask; bb; bb &= bb - 1) pop_count++;

            m.shift = 64 - pop_count;
            m.magic = magic_numbers[s];
            m.attacks = table + table_offset;

            u64 b = 0;
            int size = 0;
            do {
                size_t idx = static_cast<size_t>((b * m.magic) >> m.shift);
                m.attacks[idx] = gerar_ataques_on_the_fly(s, b, is_bishop);
                size++;
                b = (b - m.mask) & m.mask;
            } while (b);

            table_offset += static_cast<size_t>(size);
        }
    }

} // namespace

void Ataques::init() {
    if (g_inicializado) return;

    preencher_tabela_magicos(true, BishopMagics, g_bispo_attacks, kBishopMagics);
    preencher_tabela_magicos(false, RookMagics, g_torre_attacks, kRookMagics);

    g_inicializado = true;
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