#pragma once
#ifndef TABELA_TRANSPOSICAO_H
#define TABELA_TRANSPOSICAO_H

#include <vector>
#include "tipos.h"
#include "movimento.h"
#include <cstdint> // Necessário para uint8_t

// Tipo de flag para a entrada da TT
enum class FlagTT : u8 {
    Nenhum,
    Exato,          // Alpha < Pontuacao < Beta
    LimiteInferior, // Pontuacao >= Beta (Falha Alta/Cutoff)
    LimiteSuperior  // Pontuacao <= Alpha (Falha Baixa/All-Node)
};

// Estrutura para cada entrada na tabela de transposição
struct EntradaTT {
    Bitboard chave_zobrist = 0;
    int profundidade = 0;
    int pontuacao = 0;
    FlagTT flag = FlagTT::Nenhum;
    Movimento melhor_lance;
    uint8_t idade = 0;          // <--- NOVO: Identificador da "geração" da busca
};

/**
 * @class TabelaTransposicao
 * @brief Tabela hash com substituição inteligente baseada em profundidade e idade.
 */
class TabelaTransposicao {
public:
    /**
     * @brief Construtor que aloca a memória para a tabela.
     */
    explicit TabelaTransposicao(size_t tamanho_mb);

    /**
     * @brief Limpa (zera) toda a tabela.
     * @warning Usar apenas no comando 'ucinewgame', pois apaga o aprendizado.
     */
    void limpar();

    /**
     * @brief Incrementa a idade da tabela.
     * @details Deve ser chamado no início de cada nova busca (procurar_melhor_lance).
     *          Isso invalida "logicamente" as entradas antigas sem precisar zerar a memória.
     */
    void nova_busca();

    /**
     * @brief Salva uma nova entrada na tabela.
     */
    void salvar(Bitboard chave, int profundidade, int pontuacao, FlagTT flag, Movimento melhor_lance, int ply);

    /**
     * @brief Tenta ler uma entrada da tabela.
     */
    const EntradaTT* ler(Bitboard chave) const;

    /**
     * @brief Retorna o preenchimento da tabela em permille (0-1000).
     */
    int get_hashfull() const; 

private:
    std::vector<EntradaTT> tabela;
    size_t num_entradas = 0;
    uint8_t idade_global = 0; // <--- NOVO: Controla a geração atual da busca
};

#endif // TABELA_TRANSPOSICAO_H