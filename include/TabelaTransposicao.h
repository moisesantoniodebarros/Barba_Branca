#pragma once
#ifndef TABELA_TRANSPOSICAO_H
#define TABELA_TRANSPOSICAO_H

#include <vector>
#include "tipos.h"
#include "movimento.h"
#include <iostream>

// Tipo de flag para a entrada da TT, indicando a precisão da pontuação
enum class FlagTT : u8 {
    Nenhum,
    Exato,    // A pontuação é o valor exato (resultado de alfa < pontuação < beta)
    LimiteInferior, // A pontuação é um limite inferior (falha alta, pontuação >= beta)
    LimiteSuperior  // A pontuação é um limite superior (falha baixa, pontuação <= alfa)
};

// Estrutura para cada entrada na tabela de transposição
struct EntradaTT {
    Bitboard chave_zobrist = 0; // Chave Zobrist para verificação de colisão
    int profundidade = 0;       // Profundidade em que esta entrada foi salva
    int pontuacao = 0;          // A pontuação da posição
    FlagTT flag = FlagTT::Nenhum;       // O tipo da pontuação (exato, limite inferior/superior)
    Movimento melhor_lance;     // O melhor lance encontrado para esta posição
};

/**
 * @class TabelaTransposicao
 * @brief Uma tabela de hash para armazenar e recuperar os resultados da busca.
 */
class TabelaTransposicao {
public:
    /**
     * @brief Construtor que aloca a memória para a tabela.
     * @param tamanho_mb O tamanho da tabela em Megabytes.
     */
    explicit TabelaTransposicao(size_t tamanho_mb);

    /**
     * @brief Limpa (zera) toda a tabela de transposição.
     */
    void limpar();

    /**
     * @brief Salva uma nova entrada na tabela.
     * @details Se já existir uma entrada para a mesma chave, a nova substituirá a
     *          antiga apenas se for de uma busca mais profunda (always replace).
     * @param chave A chave Zobrist da posição.
     * @param profundidade A profundidade da busca que gerou o resultado.
     * @param pontuacao A pontuação calculada.
     * @param flag O tipo da pontuação (Exato, LimiteInferior, LimiteSuperior).
     * @param melhor_lance O melhor lance encontrado para a posição.
     */
    void salvar(Bitboard chave, int profundidade, int pontuacao, FlagTT flag, Movimento melhor_lance, int ply);

    /**
     * @brief Tenta ler uma entrada da tabela.
     * @param chave A chave Zobrist da posição a ser procurada.
     * @return Um ponteiro para a EntradaTT se uma entrada válida for encontrada,
     *         caso contrário, nullptr.
     */
    const EntradaTT* ler(Bitboard chave) const;

private:
    std::vector<EntradaTT> tabela;
    size_t num_entradas = 0;
};

#endif // TABELA_TRANSPOSICAO_H
