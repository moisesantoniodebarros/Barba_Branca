#pragma once

#ifndef ATAQUES_H
#define ATAQUES_H

#include "tipos.h" // Supondo que este header defina Bitboard e Casa

class Ataques {
public:
    /**
     * @brief Inicializa todas as tabelas de ataque pré-calculadas (bispo, torre).
     * Deve ser chamada uma única vez no início do programa.
     */
    static void init();

    /**
     * @brief Obtém o bitboard de ataque para um bispo em uma dada casa.
     * @param casa A casa onde o bispo está.
     * @param ocupadas Um bitboard com todas as peças no tabuleiro (brancas e pretas).
     * @return Um bitboard com todas as casas que o bispo ataca.
     */
    static Bitboard get_ataques_bispo(Casa casa, Bitboard ocupadas);

    /**
     * @brief Obtém o bitboard de ataque para uma torre em uma dada casa.
     * @param casa A casa onde a torre está.
     * @param ocupadas Um bitboard com todas as peças no tabuleiro.
     * @return Um bitboard com todas as casas que a torre ataca.
     */
    static Bitboard get_ataques_torre(Casa casa, Bitboard ocupadas);

    /**
     * @brief Obtém o bitboard de ataque para uma dama em uma dada casa.
     * @param casa A casa onde a dama está.
     * @param ocupadas Um bitboard com todas as peças no tabuleiro.
     * @return Um bitboard com todas as casas que a dama ataca.
     */
    static Bitboard get_ataques_dama(Casa casa, Bitboard ocupadas);


};

#endif // ATAQUES_H


