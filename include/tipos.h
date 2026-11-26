#pragma once

#ifndef TIPOS_H
#define TIPOS_H

#include <cstdint> // Para usar std::uint64_t, etc.


// --- Constantes de Busca ---
constexpr int INFINITO = 999999;
constexpr int MATE_SCORE = 32000;
constexpr int MATE_THRESHOLD = 31000;
constexpr int MAX_PROFUNDIDADE_BUSCA = 128;

// A palavra 'inline' permite definir no header sem dar erro
inline const char* casa_para_str[64] = {
    "a1", "b1", "c1", "d1", "e1", "f1", "g1", "h1",
    "a2", "b2", "c2", "d2", "e2", "f2", "g2", "h2",
    "a3", "b3", "c3", "d3", "e3", "f3", "g3", "h3",
    "a4", "b4", "c4", "d4", "e4", "f4", "g4", "h4",
    "a5", "b5", "c5", "d5", "e5", "f5", "g5", "h5",
    "a6", "b6", "c6", "d6", "e6", "f6", "g6", "h6",
    "a7", "b7", "c7", "d7", "e7", "f7", "g7", "h7",
    "a8", "b8", "c8", "d8", "e8", "f8", "g8", "h8"
};


// =========================================================
// Tipos Primitivos Fixos
// =========================================================

using Bitboard = std::uint64_t;
using u8 = std::uint8_t;
using u64 = std::uint64_t;

// =========================================================
// Enum Class para Tipos de Xadrez (Seguros e Modernos)
// =========================================================

/** @brief Define a cor de um jogador ou peça. */
enum class Cor : u8 {
    Branco,
    Preto,
    NUM_CORES
};

/** @brief Define as 64 casas do tabuleiro, de A1 a H8. */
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

/** @brief Define os 6 tipos de peças, sem cor. */
enum class TipoPeca : u8 {
    Peao = 0,
    Cavalo = 1,
    Bispo = 2,
    Torre = 3,
    Dama = 4,
    Rei = 5,
    NUM_TIPOS
};

/** @brief Define uma peça específica com cor. */
enum class Peca : u8 {
    PecaNula = 0,
    PeaoBranco, CavaloBranco, BispoBranco, TorreBranco, DamaBranco, ReiBranco,
    PeaoPreto, CavaloPreto, BispoPreto, TorrePreto, DamaPreto, ReiPreto,
    NUM_PECAS
};

// =========================================================
// Estruturas de Estado
// =========================================================

/**
 * @struct DireitosRoque
 * @brief Representa as permissões de roque para ambos os jogadores.
 * @details Esta struct oferece uma maneira type-safe e legível de acessar
 *          as permissões de roque, em vez de manipular bits diretamente.
 */
struct DireitosRoque {
    bool branco_roque_curto = false;
    bool branco_roque_longo = false;
    bool preto_roque_curto = false;
    bool preto_roque_longo = false;

    /** @brief Construtor padrão, inicializa sem direitos de roque. */
    DireitosRoque() = default;

    /**
     * @brief Construtor explícito a partir de uma máscara de bits.
     * @param[in] mask A máscara de bits onde:
     *                 - bit 0 (1): Roque curto branco ('K')
     *                 - bit 1 (2): Roque longo branco ('Q')
     *                 - bit 2 (4): Roque curto preto ('k')
     *                 - bit 3 (8): Roque longo preto ('q')
     */
    explicit DireitosRoque(u8 mask) {
        branco_roque_curto = (mask & 1);
        branco_roque_longo = (mask & 2);
        preto_roque_curto = (mask & 4);
        preto_roque_longo = (mask & 8);
    }
};

// =========================================================
// Funções Auxiliares (Helpers) para conversão
// =========================================================

/** @brief Converte um enum para seu valor numérico subjacente (u8). */
inline constexpr u8 to_u8(Cor c) { return static_cast<u8>(c); }
inline constexpr u8 to_u8(Casa c) { return static_cast<u8>(c); }
inline constexpr u8 to_u8(TipoPeca tp) { return static_cast<u8>(tp); }
inline constexpr u8 to_u8(Peca p) { return static_cast<u8>(p); }

/** @brief Obtém a Cor de uma Peca. */
inline constexpr Cor cor_da_peca(Peca p) {
    return (to_u8(p) >= to_u8(Peca::PeaoBranco) && to_u8(p) <= to_u8(Peca::ReiBranco)) ? Cor::Branco : Cor::Preto;
}

/** @brief Obtém o TipoPeca de uma Peca (ex: PeaoBranco -> Peao). */
inline constexpr TipoPeca tipo_da_peca(Peca p) {
    return static_cast<TipoPeca>((to_u8(p) - 1) % to_u8(TipoPeca::NUM_TIPOS));
}

#endif // TIPOS_H