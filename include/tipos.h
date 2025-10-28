#ifndef TIPOS_H
#define TIPOS_H

#include <cstdint> // Para usar std::uint64_t, etc.

// =========================================================
// Tipos Primitivos Fixos
// =========================================================

using Bitboard = std::uint64_t;
using u8 = std::uint8_t;
using u64 = std::uint64_t;

// =========================================================
// Enum Class para Tipos de Xadrez (Seguros e Modernos)
// =========================================================

// 1. Cor (Branco/Preto)
enum class Cor : u8 {
    Branco,
    Preto,
    NUM_CORES
};

// 2. Casas do Tabuleiro (A1=0, H8=63)
enum class Casa : u8 {
    A1, B1, C1, D1, E1, F1, G1, H1,
    A2, B2, C2, D2, E2, F2, G2, H2,
    A3, B3, C3, D3, E3, F3, G3, H3,
    A4, B4, C4, D4, E4, F4, G4, H4,
    A5, B5, C5, D5, E5, F5, G5, H5,
    A6, B6, C6, D6, E6, F6, G6, H6,
    A7, B7, C7, D7, E7, F7, G7, H7,
    A8, B8, C8, D8, E8, F8, G8, H8,
    CasaNula // Valor para representar uma casa nula ou inválida
};

// 3. Tipos de Peças (sem cor)
enum class TipoPeca : u8 {
    Peao = 0,
    Cavalo = 1,
    Bispo = 2,
    Torre = 3,
    Dama = 4,
    Rei = 5,
    NUM_TIPOS
};

// 4. Peças (com cor, para representar o que está em uma casa)
enum class Peca : u8 {
    PecaNula = 0,
    PeaoBranco, CavaloBranco, BispoBranco, TorreBranco, DamaBranco, ReiBranco,
    PeaoPreto, CavaloPreto, BispoPreto, TorrePreto, DamaPreto, ReiPreto,
    NUM_PECAS
};

// =========================================================
// Funções Auxiliares (Helpers) para conversão
// =========================================================

// Converte um enum para seu valor numérico subjacente (u8)
// Marcar como 'inline constexpr' é uma boa prática para funções em headers.
inline constexpr u8 to_u8(Cor c) { return static_cast<u8>(c); }
inline constexpr u8 to_u8(Casa c) { return static_cast<u8>(c); }
inline constexpr u8 to_u8(TipoPeca tp) { return static_cast<u8>(tp); }
inline constexpr u8 to_u8(Peca p) { return static_cast<u8>(p); }

// Obtém a Cor de uma Peca
inline constexpr Cor cor_da_peca(Peca p) {
    return (to_u8(p) >= to_u8(Peca::PeaoBranco) && to_u8(p) <= to_u8(Peca::ReiBranco)) ? Cor::Branco : Cor::Preto;
}

// Obtém o TipoPeca de uma Peca (ex: PeaoBranco -> Peao)
inline constexpr TipoPeca tipo_da_peca(Peca p) {
    return static_cast<TipoPeca>((to_u8(p) - 1) % to_u8(TipoPeca::NUM_TIPOS));
}

#endif // TIPOS_H