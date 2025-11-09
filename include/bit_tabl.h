#pragma once

#ifndef BIT_TABL_H
#define BIT_TABL_H

#include "tipos.h"

/**
 * @class BitTabl
 * @brief Fornece acesso a tabelas de bitboards pré-calculadas.
 * @details Contém informações que não mudam durante o jogo, como
 *          as linhas de bits entre duas casas.
 */
class BitTabl {
public:
    /**
     * @brief Inicializa todas as tabelas. Deve ser chamado uma vez no início do programa.
     */
    static void init();

    /**
     * @brief Retorna um bitboard com as casas que estão estritamente entre c1 e c2.
     * @details Não inclui as casas c1 e c2. Retorna 0 se c1 e c2 não estiverem
     *          na mesma linha, coluna ou diagonal.
     * @param c1 A primeira casa.
     * @param c2 A segunda casa.
     * @return Um bitboard das casas intermediárias.
     */
    static Bitboard get_linha_entre(Casa c1, Casa c2);
};

#endif // BIT_TABL_H
