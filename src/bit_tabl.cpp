/**
 * @file bit_tabl.cpp
 * @brief Implementação da inicialização das tabelas de bits auxiliares.
 */

#include "bit_tabl.h"
#include "ataques.h" // Usamos os ataques de torre e bispo para construir as linhas

 // Tabela global estática interna a este arquivo.
 // G_LinhaEntreBB[c1][c2] armazenará um bitboard das casas entre c1 e c2.
static Bitboard G_LinhaEntreBB[64][64] = {};

/**
 * @brief Inicializa a tabela G_LinhaEntreBB com os bitboards corretos.
 * @details A lógica correta para encontrar as casas entre c1 e c2 é:
 *          1. Verificar se c1 e c2 estão alinhadas (na mesma reta ou diagonal).
 *          2. Criar um bitboard de ocupação temporário contendo apenas c1 e c2.
 *          3. Calcular os ataques a partir de c1 e c2 usando a ocupação temporária. As
 *             peças irão "bloquear" o ataque uma da outra.
 *          4. A intersecção (&) dos dois conjuntos de ataques resultará exatamente
 *             nas casas que estão entre c1 e c2.
 */
void BitTabl::init() {
    for (int i = 0; i < 64; ++i) {
        for (int j = 0; j < 64; ++j) {

            // Inicializa com 0, garantindo que casas não alinhadas não retornem lixo.
            G_LinhaEntreBB[i][j] = 0ULL;
            if (i == j) continue;

            Casa c1 = static_cast<Casa>(i);
            Casa c2 = static_cast<Casa>(j);

            // A "ocupação" do tabuleiro contém apenas as duas peças em questão.
            Bitboard ocupacao_temp = (1ULL << i) | (1ULL << j);

            // --- CASO 1: Casas alinhadas em uma RETA (fileira ou coluna) ---
            // Verificamos se c2 está no raio-x de uma torre em c1 num tabuleiro vazio.
            if ((Ataques::get_ataques_torre(c1, 0) & (1ULL << j)) != 0) {
                Bitboard ataques1 = Ataques::get_ataques_torre(c1, ocupacao_temp);
                Bitboard ataques2 = Ataques::get_ataques_torre(c2, ocupacao_temp);
                G_LinhaEntreBB[i][j] = ataques1 & ataques2;
            }
            // --- CASO 2: Casas alinhadas em uma DIAGONAL ---
            // Verificamos se c2 está no raio-x de um bispo em c1 num tabuleiro vazio.
            else if ((Ataques::get_ataques_bispo(c1, 0) & (1ULL << j)) != 0) {
                Bitboard ataques1 = Ataques::get_ataques_bispo(c1, ocupacao_temp);
                Bitboard ataques2 = Ataques::get_ataques_bispo(c2, ocupacao_temp);
                G_LinhaEntreBB[i][j] = ataques1 & ataques2;
            }
        }
    }
}

/**
 * @brief Retorna um bitboard com as casas que estão estritamente entre c1 e c2.
 * @param c1 A primeira casa.
 * @param c2 A segunda casa.
 * @return Um bitboard das casas intermediárias pré-calculado.
 */
Bitboard BitTabl::get_linha_entre(Casa c1, Casa c2) {
    return G_LinhaEntreBB[to_u8(c1)][to_u8(c2)];
}