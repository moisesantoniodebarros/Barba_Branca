#pragma once

#ifndef AVALIACAO_H
#define AVALIACAO_H

#include "tabuleiro.h"

/**
 * @class Avaliacao
 * @brief Fornece funções estáticas para avaliar uma posição de xadrez.
 * @details Esta classe não mantém estado. Sua principal função, `avaliar`,
 *          recebe uma posição e retorna uma pontuação em centipawns.
 */
class Avaliacao {
public:
    /**
     * @brief Avalia a posição atual do tabuleiro e retorna uma pontuação.
     * @details A pontuação é do ponto de vista do jogador que tem a vez.
     *          Uma pontuação positiva indica uma vantagem para o lado a jogar,
     *          enquanto uma pontuação negativa indica uma desvantagem.
     * @param tab O tabuleiro a ser avaliado.
     * @return A pontuação da posição em centipawns.
     */
    static int avaliar(const Tabuleiro& tab);

private:
    // Valores de material para cada tipo de peça em centipawns
    static const int valores_material[to_u8(TipoPeca::NUM_TIPOS)];

    // Tabelas Posição-Peça (PSTs) para cada tipo de peça, da perspectiva das Brancas
    static const int pst_peao[64];
    static const int pst_cavalo[64];
    static const int pst_bispo[64];
    static const int pst_torre[64];
    static const int pst_rei[64]; // PST para o rei (importante para segurança)
};

#endif // AVALIACAO_H
