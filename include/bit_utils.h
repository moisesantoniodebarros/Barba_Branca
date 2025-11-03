#pragma once

#ifndef BIT_UTILS_H
#define BIT_UTILS_H

#include "tipos.h"   // Para as definições de Bitboard e Casa
#include <intrin.h> // Para os intrínsecos do compilador MSVC (_BitScanForward64)

/**
 * @file bit_utils.h
 * @brief Contém funções utilitárias de baixo nível para manipulação de bitboards.
 */

 /**
  * @brief Encontra o índice da primeira casa (LSB - Least Significant Bit) em um bitboard.
  * @details Utiliza uma instrução de hardware intrínseca para máxima performance.
  *          Assume que o bitboard de entrada não é zero.
  * @param[in] b O bitboard a ser escaneado.
  * @return A Casa (0-63) correspondente ao primeiro bit '1' encontrado.
  */
inline Casa bit_para_casa(Bitboard b) {
    unsigned long index;
    // _BitScanForward64 é uma função intrínseca do compilador da Microsoft
    // que se traduz em uma instrução de hardware BSF (Bit Scan Forward).
    _BitScanForward64(&index, b);
    return static_cast<Casa>(index);
}

/**
 * @brief Remove (zera) o bit menos significativo (LSB) de um bitboard.
 * @details Usa o truque de `b &= b - 1`, que é uma das operações de bit mais eficientes
 *          para limpar o LSB.
 * @param[in,out] b A referência para o bitboard a ser modificado.
 */
inline void pop_lsb(Bitboard& b) {
    b &= b - 1;
}

#endif // BIT_UTILS_H