#include "Zobrist.h"

// Gerador de números pseudo-aleatórios simples (LCG)
// É crucial que ele gere a MESMA sequência de números sempre que o programa roda,
// para que as chaves Zobrist sejam consistentes e depuráveis.
class Random {
private:
    Bitboard seed;
public:
    Random(Bitboard s) : seed(s) {}

    Bitboard get() {
        seed ^= seed >> 12;
        seed ^= seed << 25;
        seed ^= seed >> 27;
        return seed * 2685821657736338717ULL;
    }
};

namespace Zobrist {
    // Definição das variáveis declaradas no .h
    Bitboard peca_keys[to_u8(Peca::NUM_PECAS)][64];
    Bitboard roque_keys[16];
    Bitboard enpassant_keys[8];
    Bitboard lado_preto_key;

    // Implementação da função de inicialização
    void init() {
        Random rnd(1070372); // Uma semente fixa para garantir repetibilidade

        for (int i = 1; i < to_u8(Peca::NUM_PECAS); ++i) {
            for (int j = 0; j < 64; ++j) {
                peca_keys[i][j] = rnd.get();
            }
        }

        for (int i = 0; i < 16; ++i) {
            roque_keys[i] = rnd.get();
        }

        for (int i = 0; i < 8; ++i) {
            enpassant_keys[i] = rnd.get();
        }

        lado_preto_key = rnd.get();
    }
}