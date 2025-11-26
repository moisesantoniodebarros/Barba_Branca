#pragma once

#ifndef BIT_UTILS_H
#define BIT_UTILS_H

#include "tipos.h"
#include <intrin.h>

// Imprime um bitboard no formato 8x8 para visualização.
void print_bitboard(Bitboard bb) {
    std::cout << "\n";
    for (int linha = 7; linha >= 0; --linha) {
        std::cout << " " << (linha + 1) << " |";
        for (int coluna = 0; coluna <= 7; ++coluna) {
            Casa casa = static_cast<Casa>(linha * 8 + coluna);
            Bitboard mascara = (1ULL << to_u8(casa));
            std::cout << " " << ((bb & mascara) ? '1' : '.');
        }
        std::cout << std::endl;
    }
    std::cout << "   +----------------" << std::endl;
    std::cout << "     a b c d e f g h" << std::endl << std::endl;
}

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
    if (b == 0) return Casa::CasaNula;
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