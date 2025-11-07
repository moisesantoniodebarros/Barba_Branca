#pragma once

#ifndef ATAQUES_PRECALCULADOS_H
#define ATAQUES_PRECALCULADOS_H

#include "tipos.h"

#include <cstdint>
#include <array>

// Usar um namespace anônimo garante que estas constantes não "vazem" para outros
// arquivos, evitando conflitos. São visíveis apenas onde este header for incluído.
namespace {

    // ===================================================================================
    // TABELAS DE ATAQUE PRÉ-CALCULADAS
    // ===================================================================================

    /** @brief Tabela de ataques pré-calculada para o Cavalo. */
    constexpr Bitboard ataques_cavalo_bb[64] = {
        0x0000000000020400, 0x0000000000050800, 0x00000000000A1100, 0x0000000000142200,
        0x0000000000284400, 0x0000000000508800, 0x0000000000A01000, 0x0000000000402000,
        0x0000000002040004, 0x0000000005080008, 0x000000000A110011, 0x0000000014220022,
        0x0000000028440044, 0x0000000050880088, 0x00000000A0100010, 0x0000000040200020,
        0x0000000204000402, 0x0000000508000805, 0x0000000A1100110A, 0x0000001422002214,
        0x0000002844004428, 0x0000005088008850, 0x000000A0100010A0, 0x0000004020002040,
        0x0000020400040200, 0x0000050800080500, 0x00000A1100110A00, 0x0000142200221400,
        0x0000284400442800, 0x0000508800885000, 0x0000A0100010A000, 0x0000402000204000,
        0x0002040004020000, 0x0005080008050000, 0x000A1100110A0000, 0x0014220022140000,
        0x0028440044280000, 0x0050880088500000, 0x00A0100010A00000, 0x0040200020400000,
        0x0204000402000000, 0x0508000805000000, 0x0A1100110A000000, 0x1422002214000000,
        0x2844004428000000, 0x5088008850000000, 0xA0100010A0000000, 0x4020002040000000,
        0x0400040200000000, 0x0800080500000000, 0x1100110A00000000, 0x2200221400000000,
        0x4400442800000000, 0x8800885000000000, 0x100010A000000000, 0x2000204000000000,
        0x0004020000000000, 0x0008050000000000, 0x00110A0000000000, 0x0022140000000000,
        0x0044280000000000, 0x0088500000000000, 0x0010A00000000000, 0x0020400000000000
    };

    // Namespace para encapsular as funções auxiliares e constantes de geração.
    namespace GeradorConstexpr {

        // Constantes para as colunas 'A' e 'H' para evitar o "wrap-around".
        constexpr Bitboard FILE_A_BB = 0x0101010101010101ULL;
        constexpr Bitboard FILE_H_BB = 0x8080808080808080ULL;

        /**
         * @brief Gera o bitboard de ataque para um rei em uma única casa.
         * @details Esta função é o núcleo da lógica. Ela calcula todos os 8 movimentos
         *          possíveis, aplicando máscaras para evitar o wrap-around das colunas.
         *          Por ser `constexpr`, pode ser executada em tempo de compilação.
         * @param sq A casa (0-63) onde o rei está.
         * @return O bitboard com todas as casas que o rei ataca.
         */
        constexpr Bitboard gerar_ataques_rei_para_casa(int sq) {
            Bitboard rei_bb = 1ULL << sq;
            Bitboard ataques = 0ULL;

            // Movimentos verticais e horizontais
            ataques |= (rei_bb << 8); // Norte
            ataques |= (rei_bb >> 8); // Sul

            // Evita wrap-around: um rei na coluna H não pode mover para a direita.
            if ((rei_bb & FILE_H_BB) == 0) {
                ataques |= (rei_bb << 1);  // Leste
                ataques |= (rei_bb << 9);  // Nordeste
                ataques |= (rei_bb >> 7);  // Sudeste
            }

            // Evita wrap-around: um rei na coluna A não pode mover para a esquerda.
            if ((rei_bb & FILE_A_BB) == 0) {
                ataques |= (rei_bb >> 1);  // Oeste
                ataques |= (rei_bb << 7);  // Noroeste
                ataques |= (rei_bb >> 9);  // Sudoeste
            }

            return ataques;
        }

        /**
         * @brief Gera a tabela de lookup completa com os ataques do rei para as 64 casas.
         * @return Um std::array com os 64 bitboards de ataque do rei.
         */
        constexpr std::array<Bitboard, 64> gerar_tabela_ataques_rei() {
            std::array<Bitboard, 64> tabela{}; // Inicializa com zeros
            for (int i = 0; i < 64; ++i) {
                tabela[i] = gerar_ataques_rei_para_casa(i);
            }
            return tabela;
        }

    } // fim do namespace GeradorConstexpr


    // --- A Tabela de Lookup Final ---

    /**
     * @brief Tabela de ataques pré-calculada para o Rei.
     * @details Este array contém, para cada casa do tabuleiro (índice 0-63), um bitboard
     *          com todas as casas que um rei naquela casa atacaria. O `constexpr`
     *          garante que toda a tabela seja gerada pelo compilador, sem custo em tempo de execução.
     */
    constexpr std::array<Bitboard, 64> ataques_rei_bb = GeradorConstexpr::gerar_tabela_ataques_rei();
    
    /** @brief Tabela de ataques pré-calculada para o Rei.3838 */
    /*
    constexpr Bitboard ataques_rei_bb[64] = {
        0x0000000000000203, 0x0000000000000507, 0x0000000000000A0E, 0x000000000000141C,
        0x0000000000003838, 0x0000000000005070, 0x000000000000A0E0, 0x00000000000040C0,
        0x0000000002030200, 0x0000000005070500, 0x000000000A0E0A00, 0x00000000141C1400,
        0x0000000028382800, 0x0000000050705000, 0x00000000A0E0A000, 0x0000000040C04000,
        0x0000000203020300, 0x0000000507050700, 0x0000000A0E0A0E00, 0x000000141C141C00,
        0x0000002838283800, 0x0000005070507000, 0x000000A0E0A0E000, 0x00000040C040C000,
        0x0000020302030000, 0x0000050705070000, 0x00000A0E0A0E0000, 0x0000141C141C0000,
        0x0000283828380000, 0x0000507050700000, 0x0000A0E0A0E00000, 0x000040C040C00000,
        0x0002030203000000, 0x0005070507000000, 0x000A0E0A0E000000, 0x00141C141C000000,
        0x0028382838000000, 0x0050705070000000, 0x00A0E0A0E0000000, 0x0040C040C0000000,
        0x0203020300000000, 0x0507050700000000, 0x0A0E0A0E00000000, 0x141C141C00000000,
        0x2838283800000000, 0x5070507000000000, 0xA0E0A0E000000000, 0xC040C04000000000,
        0x0302030000000000, 0x0705070000000000, 0x0E0A0E0000000000, 0x1C141C0000000000,
        0x3828380000000000, 0x7050700000000000, 0xE0A0E00000000000, 0xC040C00000000000,
        0x0203000000000000, 0x0507000000000000, 0x0A0E000000000000, 0x141C000000000000,
        0x2838000000000000, 0x5070000000000000, 0xA0E0000000000000, 0x40C0000000000000
    };
    */
    /** @brief Tabela de ataques de peão (capturas diagonais). */
    constexpr Bitboard ataques_peao_bb[to_u8(Cor::NUM_CORES)][64] = {
        // BRANCO
        { 0x0000000000000200,0x0000000000000500,0x0000000000000A00,0x0000000000001400,0x0000000000002800,0x0000000000005000,0x000000000000A000,0x0000000000004000, 0x0000000000020000,0x0000000000050000,0x00000000000A0000,0x0000000000140000,0x0000000000280000,0x0000000000500000,0x0000000000A00000,0x0000000000400000, 0x0000000002000000,0x0000000005000000,0x000000000A000000,0x0000000014000000,0x0000000028000000,0x0000000050000000,0x00000000A0000000,0x0000000040000000, 0x0000000200000000,0x0000000500000000,0x0000000A00000000,0x0000001400000000,0x0000002800000000,0x0000005000000000,0x000000A000000000,0x0000004000000000, 0x0000020000000000,0x0000050000000000,0x00000A0000000000,0x0000140000000000,0x0000280000000000,0x0000500000000000,0x0000A00000000000,0x0000400000000000, 0x0002000000000000,0x0005000000000000,0x000A000000000000,0x0014000000000000,0x0028000000000000,0x0050000000000000,0x00A0000000000000,0x0040000000000000, 0x0200000000000000,0x0500000000000000,0x0A00000000000000,0x1400000000000000,0x2800000000000000,0x5000000000000000,0xA000000000000000,0x4000000000000000, 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, },
        // PRETO
        { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x0000000000000002,0x0000000000000005,0x000000000000000A,0x0000000000000014,0x0000000000000028,0x0000000000000050,0x00000000000000A0,0x0000000000000040, 0x0000000000000200,0x0000000000000500,0x0000000000000A00,0x0000000000001400,0x0000000000002800,0x0000000000005000,0x000000000000A000,0x0000000000004000, 0x0000000000020000,0x0000000000050000,0x00000000000A0000,0x0000000000140000,0x0000000000280000,0x0000000000500000,0x0000000000A00000,0x0000000000400000, 0x0000000002000000,0x0000000005000000,0x000000000A000000,0x0000000014000000,0x0000000028000000,0x0000000050000000,0x00000000A0000000,0x0000000040000000, 0x0000000200000000,0x0000000500000000,0x0000000A00000000,0x0000001400000000,0x0000002800000000,0x0000005000000000,0x000000A000000000,0x0000004000000000, 0x0000020000000000,0x0000050000000000,0x00000A0000000000,0x0000140000000000,0x0000280000000000,0x0000500000000000,0x0000A00000000000,0x0000400000000000, 0x0002000000000000,0x0005000000000000,0x000A000000000000,0x0014000000000000,0x0028000000000000,0x0050000000000000,0x00A0000000000000,0x0040000000000000, }
    };

    constexpr Bitboard FILEIRA_2 = 0x000000000000FF00ULL;
    constexpr Bitboard FILEIRA_7 = 0x00FF000000000000ULL;

    /**
     * @brief Máscara para atualizar os direitos de roque.
     * @details Se uma peça se move de ou para uma dessas casas (ex: E1, H1, A8),
     *          o direito de roque correspondente é removido.
     */
    constexpr u8 G_permissoes_roque_mask[64] = {
        13, 15, 15, 15, 12, 15, 15, 14,
        15, 15, 15, 15, 15, 15, 15, 15,
        15, 15, 15, 15, 15, 15, 15, 15,
        15, 15, 15, 15, 15, 15, 15, 15,
        15, 15, 15, 15, 15, 15, 15, 15,
        15, 15, 15, 15, 15, 15, 15, 15,
        15, 15, 15, 15, 15, 15, 15, 15,
        7, 15, 15, 15,  3, 15, 15, 11
    };

} // fim do namespace anônimo

#endif // ATAQUES_PRECALCULADOS_H