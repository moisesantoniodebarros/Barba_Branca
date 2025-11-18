#include "Avaliacao.h"
#include "bit_utils.h"


#include <immintrin.h> // Para _mm_popcnt_u64, se disponível, ou <intrin.h>



// Helper para espelhar o índice de uma casa para as Pretas
// A1 (0) se torna A8 (56), H1 (7) se torna H8 (63), etc.
inline constexpr int espelhar_casa(int casa_idx) {
    return casa_idx ^ 56;
}

// =========================================================
// DEFINIÇÃO DOS VALORES E TABELAS
// =========================================================

// Valores de material em centipawns
const int Avaliacao::valores_material[to_u8(TipoPeca::NUM_TIPOS)] = {
    100, 320, 330, 500, 975, 0 // Peão, Cavalo, Bispo, Torre, Dama, Rei
};

// --- TABELAS POSIÇÃO-PEÇA (PIECE-SQUARE TABLES) ---
// Todas as tabelas são da perspectiva das Brancas.
// Para as Pretas, o índice da casa é espelhado.

const int Avaliacao::pst_peao[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
     5,  5, 10, 25, 25, 10,  5,  5,
     0,  0,  0, 20, 20,  0,  0,  0,
     5, -5,-10,  0,  0,-10, -5,  5,
     5, 10, 10,-20,-20, 10, 10,  5,
     0,  0,  0,  0,  0,  0,  0,  0
};

const int Avaliacao::pst_cavalo[64] = {
    -50,-40,-30,-30,-30,-30,-40,-50,
    -40,-20,  0,  0,  0,  0,-20,-40,
    -30,  0, 10, 15, 15, 10,  0,-30,
    -30,  5, 15, 20, 20, 15,  5,-30,
    -30,  0, 15, 20, 20, 15,  0,-30,
    -30,  5, 10, 15, 15, 10,  5,-30,
    -40,-20,  0,  5,  5,  0,-20,-40,
    -50,-40,-30,-30,-30,-30,-40,-50,
};

const int Avaliacao::pst_bispo[64] = {
    -20,-10,-10,-10,-10,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5, 10, 10,  5,  0,-10,
    -10,  5,  5, 10, 10,  5,  5,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10, 10, 10, 10, 10, 10, 10,-10,
    -10,  5,  0,  0,  0,  0,  5,-10,
    -20,-10,-10,-10,-10,-10,-10,-20,
};

const int Avaliacao::pst_torre[64] = {
      0,  0,  0,  0,  0,  0,  0,  0,
      5, 10, 10, 10, 10, 10, 10,  5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
      0,  0,  0,  5,  5,  0,  0,  0
};

// Tabela de Rei: incentiva o rei a ficar seguro no início
// e a se tornar uma peça ativa no final.
const int Avaliacao::pst_rei[64] = {
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -20,-30,-30,-40,-40,-30,-30,-20,
    -10,-20,-20,-20,-20,-20,-20,-10,
     20, 20,  0,  0,  0,  0, 20, 20,
     20, 30, 10,  0,  0, 10, 30, 20
};


// =========================================================
// IMPLEMENTAÇÃO DA FUNÇÃO DE AVALIAÇÃO
// =========================================================

int Avaliacao::avaliar(const Tabuleiro& tab) {
    int score = 0;
    int score_material = 0;
    int score_posicional = 0;

    // Itera por todos os tipos de peças, de Peão a Rei
    for (int i = 0; i < to_u8(TipoPeca::NUM_TIPOS); i++) {
        TipoPeca tipo = static_cast<TipoPeca>(i);
        Bitboard pecas_brancas = tab.get_pecas(Cor::Branco, tipo);
        Bitboard pecas_pretas = tab.get_pecas(Cor::Preto, tipo);

        // 1. Cálculo de Material
        score_material += (_mm_popcnt_u64(pecas_brancas) - _mm_popcnt_u64(pecas_pretas)) * valores_material[i];

        // 2. Cálculo Posicional (PSTs)
        for (Bitboard b = pecas_brancas; b; pop_lsb(b)) {
            Casa casa = bit_para_casa(b);
            switch (tipo) {
            case TipoPeca::Peao:   score_posicional += pst_peao[to_u8(casa)]; break;
            case TipoPeca::Cavalo: score_posicional += pst_cavalo[to_u8(casa)]; break;
            case TipoPeca::Bispo:  score_posicional += pst_bispo[to_u8(casa)]; break;
            case TipoPeca::Torre:  score_posicional += pst_torre[to_u8(casa)]; break;
            case TipoPeca::Rei:    score_posicional += pst_rei[to_u8(casa)]; break;
            default: break;
            }
        }

        for (Bitboard b = pecas_pretas; b; pop_lsb(b)) {
            Casa casa = bit_para_casa(b);
            // Para as pretas, espelhamos a casa para usar a mesma tabela
            switch (tipo) {
            case TipoPeca::Peao:   score_posicional -= pst_peao[espelhar_casa(to_u8(casa))]; break;
            case TipoPeca::Cavalo: score_posicional -= pst_cavalo[espelhar_casa(to_u8(casa))]; break;
            case TipoPeca::Bispo:  score_posicional -= pst_bispo[espelhar_casa(to_u8(casa))]; break;
            case TipoPeca::Torre:  score_posicional -= pst_torre[espelhar_casa(to_u8(casa))]; break;
            case TipoPeca::Rei:    score_posicional -= pst_rei[espelhar_casa(to_u8(casa))]; break;
            default: break;
            }
        }
    }

    score = score_material + score_posicional;

    // A avaliação é sempre do ponto de vista das Brancas. A busca (Minimax)
    // inverterá o sinal se for a vez das Pretas.
    return score;
}