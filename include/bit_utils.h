#pragma once

#ifndef BIT_UTILS_H
#define BIT_UTILS_H

#include "Tipos.h"
#include <intrin.h>

// --- MACRO DE OTIMIZAÇÃO ---
#ifdef _MSC_VER
#define FORCE_INLINE __forceinline
#else
#define FORCE_INLINE __attribute__((always_inline))
#endif

// --- DECLARAÇÕES DE MÁSCARAS GLOBAIS (Se necessário) ---
// Como movemos a inicialização para AvaliacaoPeoes::inicializar_mascaras(),
// essas variáveis externas não devem ser necessárias globalmente se
// você estiver usando o AvaliacaoPeoes corretamente.
// Se precisar delas em outros lugares, descomente:
/*
extern Bitboard MaskColuna[8];
extern Bitboard MaskVizinhos[8];
extern Bitboard MaskFrente[2][64];
extern Bitboard MaskPassado[2][64];
*/

// --- FUNÇÕES INLINE DE ALTO DESEMPENHO ---

/**
  * @brief Encontra o índice da primeira casa (LSB) em um bitboard.
  */
FORCE_INLINE Casa bit_para_casa(Bitboard b) {
    if (b == 0) return Casa::CasaNula;
    unsigned long index;
    _BitScanForward64(&index, b);
    return static_cast<Casa>(index);
}

/**
 * @brief Remove (zera) o bit menos significativo (LSB) de um bitboard.
 */
FORCE_INLINE void pop_lsb(Bitboard& b) {
    b &= b - 1;
}

#endif // BIT_UTILS_H

//// Imprime um bitboard no formato 8x8 para visualização.
//void print_bitboard(Bitboard bb);