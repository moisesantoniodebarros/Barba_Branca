#pragma once

#ifndef BIT_UTILS_H
#define BIT_UTILS_H

#include "tipos.h"
#include <intrin.h>

/**
 * @file bit_utils.h
 * @brief Contém funções utilitárias de baixo nível para manipulação de bitboards.
 *        Otimizado com inlining forçado.
 */

// --- MACRO DE OTIMIZAÇÃO PARA INLINING FORÇADO ---
// Define FORCE_INLINE para __forceinline no compilador da Microsoft (MSVC)
// ou para __attribute__((always_inline)) no GCC e Clang.
#ifdef _MSC_VER
    #define FORCE_INLINE __forceinline
#else
    #define FORCE_INLINE __attribute__((always_inline))
#endif
// --- FIM DA MACRO ---


/**
  * @brief Encontra o índice da primeira casa (LSB) em um bitboard.
  */
// APLICAÇÃO DA MACRO
FORCE_INLINE Casa bit_para_casa(Bitboard b) {
    unsigned long index;
    _BitScanForward64(&index, b);
    return static_cast<Casa>(index);
}

/**
 * @brief Remove (zera) o bit menos significativo (LSB) de um bitboard.
 */
// APLICAÇÃO DA MACRO
FORCE_INLINE void pop_lsb(Bitboard& b) {
    b &= b - 1;
}

#endif // BIT_UTILS_H