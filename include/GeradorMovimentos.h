#pragma once

#ifndef GERADOR_MOVIMENTOS_H
#define GERADOR_MOVIMENTOS_H

#include "Tabuleiro.h"
#include "movimento.h"

/**
 * @namespace GeradorMovimentos
 * @brief Coleção de funções para gerar movimentos pseudo-legais e legais.
 * @details Este módulo não mantém estado. Ele apenas lê o tabuleiro e preenche uma lista.
 */
namespace GeradorMovimentos {

    /**
     * @brief Gera todos os movimentos LEGAIS para a posição atual.
     * @details O gerador é inteligente: verifica xeques e cravadas (pins) antes de gerar,
     *          produzindo apenas movimentos que não violam as regras.
     *
     * @param[in] tab O estado atual do tabuleiro (somente leitura).
     * @param[out] lista A lista onde os movimentos serão armazenados (será limpa antes).
     */
    void gerar_movimentos(const Tabuleiro& tab, ListaMovimentosPilha& lista);

    /**
     * @brief Gera apenas movimentos de CAPTURA (e promoções).
     * @details Otimizado para a Busca Quiescente (Quiesce Search).
     *
     * @param[in] tab O estado atual do tabuleiro.
     * @param[out] lista A lista de movimentos.
     */
    void gerar_capturas(const Tabuleiro& tab, ListaMovimentosPilha& lista);

}

#endif // GERADOR_MOVIMENTOS_H