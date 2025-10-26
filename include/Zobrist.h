#pragma once

#ifndef ZOBRIST_H
#define ZOBRIST_H

#include "tipos.h"

namespace Zobrist {
    // Declarações 'extern' dizem que essas variáveis existem, mas são definidas em outro lugar (no .cpp).

    // Chaves para cada peça em cada casa [tipo_de_peca_com_cor][casa]
    extern Bitboard peca_keys[to_u8(Peca::NUM_PECAS)][64];

    // Chave para cada uma das 4 permissões de roque (K, Q, k, q)
    extern Bitboard roque_keys[16];

    // Chave para cada coluna possível de en passant (a-h)
    extern Bitboard enpassant_keys[8];

    // Chave para indicar que é a vez das Pretas jogarem
    extern Bitboard lado_preto_key;

    // Função que vai preencher as tabelas com números aleatórios
    void init();
}

#endif // ZOBRIST_H
