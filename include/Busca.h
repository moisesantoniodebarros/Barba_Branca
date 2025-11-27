#pragma once
#ifndef BUSCA_H
#define BUSCA_H

#include "Movimento.h"
#include "Tabuleiro.h"
#include "TabelaTransposicao.h"
#include "Tipos.h"

#include <atomic>
#include <chrono>
#include <vector>

/**
 * @class Busca
 * @brief Motor de decisão utilizando Negamax, AlphaBeta e Move Ordering avançado.
 */
class Busca {
public:
    Busca();
    ~Busca() = default;

    /**
     * @brief Ponto de entrada principal chamado pelo UCI.
     */
    void procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms, std::atomic<bool>& parar, const std::vector<Bitboard>& historico);

    void limpar_memoria();

    Movimento obter_lance_tuning(Tabuleiro& tab, int depth);

private:
    // --- Algoritmos de Busca ---

    /**
     * @brief A função recursiva principal (Negamax).
     */
    int alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, int ply, bool cut_node);

    /**
     * @brief Busca de estabilidade (apenas capturas) para evitar efeito horizonte.
     */
    int quiesce(Tabuleiro& tab, int alfa, int beta, int ply);

    // --- Auxiliares de Controle ---

    /**
     * @brief Verifica tempo e interrupções do usuário.
     * @return true se a busca deve parar imediatamente.
     */
    bool verificar_parada();

    /**
     * @brief Detecta empates por repetição ou regra dos 50 lances.
     */
    bool is_draw(const Tabuleiro& tab, int ply) const;

    // --- Membros de Dados ---

    TabelaTransposicao tt;

    // Heurísticas de Ordenação
    Movimento killer_moves[MAX_PROFUNDIDADE_BUSCA][2];
    int history_moves[14][64]; // [Peca][Casa] - Heurística de Histórico Simples
    Movimento pv_table[MAX_PROFUNDIDADE_BUSCA][MAX_PROFUNDIDADE_BUSCA];
    int pv_length[MAX_PROFUNDIDADE_BUSCA];

    // Controle de Execução
    uint64_t nodes;
    std::chrono::steady_clock::time_point tempo_inicio;
    int tempo_limite_ms;
    std::atomic<bool>* stop_flag;
    bool busca_infinita;

    // Contexto
    const std::vector<Bitboard>* ptr_historico;
};

#endif // BUSCA_H