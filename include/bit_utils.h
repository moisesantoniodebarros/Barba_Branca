#pragma once

#ifndef BIT_UTILS_H
#define BIT_UTILS_H

#include "Tipos.h"

#ifdef _MSC_VER
#include <intrin.h>
#define FORCE_INLINE __forceinline
#else
#include <x86intrin.h>
#define FORCE_INLINE inline __attribute__((always_inline))
#ifndef __popcnt64
#define __popcnt64(x) static_cast<unsigned long long>(__builtin_popcountll(x))
#endif
#endif

FORCE_INLINE Casa bit_para_casa(Bitboard b) {
    if (b == 0) return Casa::CasaNula;
#ifdef _MSC_VER
    unsigned long index;
    _BitScanForward64(&index, b);
    return static_cast<Casa>(index);
#else
    return static_cast<Casa>(__builtin_ctzll(b));
#endif
}

FORCE_INLINE void pop_lsb(Bitboard& b) {
    b &= b - 1;
}

#endif // BIT_UTILS_H