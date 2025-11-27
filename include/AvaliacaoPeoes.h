#pragma once
#ifndef AVALIACAO_PEOES_H
#define AVALIACAO_PEOES_H

#include "Tabuleiro.h"
#include "Avaliacao.h" // Para struct Termo

// Tamanho da Hash de Peões. Deve ser potência de 2.
// 16384 * sizeof(Entrada) ~= 256KB (Cabe no cache L2/L3 da CPU)
constexpr int PAWN_HASH_SIZE = 16384;

/**
 * @brief Entrada da Tabela de Transposição de Peões.
 */
struct EntradaPawnHash {
    Bitboard chave = 0;      ///< Chave Zobrist específica da configuração de peões
    Termo pontuacao = { 0, 0 }; ///< Pontuação armazenada {MG, EG}
};

/**
 * @class AvaliacaoPeoes
 * @brief Avaliador especializado em estrutura de peões.
 * @details Utiliza uma tabela hash para evitar recálculos custosos, já que a
 *          estrutura de peões muda com muito menos frequência que o restante do tabuleiro.
 */
class AvaliacaoPeoes {
public:
    /**
     * @brief Avalia a estrutura de peões (Brancas - Pretas).
     * @return Termo com pontuação {MG, EG} da perspectiva das Brancas.
     */
    static Termo avaliar(const Tabuleiro& tab);

    /**
     * @brief Limpa a tabela de hash. Chamar no 'ucinewgame'.
     */
    static void limpar_cache();

    /**
     * @brief Inicializa as máscaras de bits (Frente, Vizinhos, etc).
     * @warning Deve ser chamado uma vez na inicialização do motor.
     */
    static void inicializar_mascaras();

private:
    // A Tabela Hash
    static EntradaPawnHash tabela[PAWN_HASH_SIZE];

    /**
     * @brief Avalia um lado específico (isolados, passados, dobrados, centro).
     */
    static Termo avaliar_lado(const Tabuleiro& tab, Cor cor, Bitboard nossos_peoes, Bitboard peoes_oponentes);

    // Helper para calcular chave zobrist apenas dos peões
    static Bitboard calcular_hash_peoes(const Tabuleiro& tab);
};

#endif // AVALIACAO_PEOES_H