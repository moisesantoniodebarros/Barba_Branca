#pragma once

#ifndef TIPOS_H
#define TIPOS_H

#include <cstdint> // Para os tipos de tamanho fixo

// =========================================================
// Tipos Primitivos Fixos (Substituem os uint64, uint8, etc.)
// =========================================================

// Bitboard, o tipo fundamental para a representação do tabuleiro
using Bitboard = std::uint64_t;

// Índices e contadores
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;

// =========================================================
// Enum Class (Substituem os const int)
// =========================================================

// 1. Cor (Branco/Preto)
enum class Cor : u8 {
    BRANCO = 0,
    PRETO = 1,
    NUM_CORES = 2
};

// 2. Casas do Tabuleiro (Squares)
// Usamos a numeração 0-63 (A1=0, H8=63)
enum class Casa : u8 {
    A1, B1, C1, D1, E1, F1, G1, H1,
    A2, B2, C2, D2, E2, F2, G2, H2,
    A3, B3, C3, D3, E3, F3, G3, H3,
    A4, B4, C4, D4, E4, F4, G4, H4,
    A5, B5, C5, D5, E5, F5, G5, H5,
    A6, B6, C6, D6, E6, F6, G6, H6,
    A7, B7, C7, D7, E7, F7, G7, H7,
    A8, B8, C8, D8, E8, F8, G8, H8,
    CASA_NULA // Casa 64, para representar ausência de casa
};

// 3. Tipos de Peças (Piece Types)
// Peça sem cor. A cor será um atributo do motor.
enum class TipoPeca : u8 {
    PEAO = 0, // Peça 0-5 para Bitboards
    CAVALO = 1,
    BISPO = 2,
    TORRE = 3,
    DAMA = 4,
    REI = 5,
    NUM_TIPOS = 6
};

// 4. Peças com Cor (Piece - TipoPeca + Cor)
// Segue o padrão UCI (1-6 para Brancas, 7-12 para Pretas)
enum class Peca : u8 {
    PECA_NULA = 0,
    P_B, N_B, B_B, R_B, Q_B, K_B, // Brancas: 1 a 6
    P_P, N_P, B_P, R_P, Q_P, K_P, // Pretas: 7 a 12
    NUM_PECA_TIPOS = 13 // 0 a 12
};


#endif // TIPOS_H