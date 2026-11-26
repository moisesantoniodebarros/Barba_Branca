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

class Busca {
public:
    Busca();
    ~Busca() = default;

    void procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms,
        std::atomic<bool>& parar, const std::vector<Bitboard>& historico, int tempo_hard_ms = 0);

    void limpar_memoria();

    Movimento obter_lance_tuning(Tabuleiro& tab, int depth);

    std::atomic<uint64_t> qsearch_estouros{ 0 };
    std::atomic<uint64_t> qsearch_chamadas{ 0 };

    uint64_t get_qsearch_estouros() const { return qsearch_estouros.load(); }
    uint64_t get_qsearch_chamadas() const { return qsearch_chamadas.load(); }
    void reset_contadores_qsearch() {
        qsearch_estouros.store(0);
        qsearch_chamadas.store(0);
    }

private:
    int alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, int ply, bool cut_node, bool allow_null = true);
    int quiesce(Tabuleiro& tab, int alfa, int beta, int ply);

    bool verificar_parada();
    bool is_draw(const Tabuleiro& tab, int ply) const;
    int extrair_pv_da_tt(const Tabuleiro& tab, int profundidade);

    Bitboard busca_stack[MAX_PROFUNDIDADE_BUSCA];
    TabelaTransposicao tt;

    Movimento killer_moves[MAX_PROFUNDIDADE_BUSCA][2];
    int history_moves[2][64][64];

    Movimento pv_table[MAX_PROFUNDIDADE_BUSCA][MAX_PROFUNDIDADE_BUSCA];
    int pv_length[MAX_PROFUNDIDADE_BUSCA];

    uint64_t nodes;
    std::chrono::steady_clock::time_point tempo_inicio;
    int tempo_limite_ms;
    int tempo_soft_ms;
    std::atomic<bool>* stop_flag;
    bool busca_infinita;

    const std::vector<Bitboard>* ptr_historico;
    long long tempo_ultimo_reporte = 0;
};

#endif // BUSCA_H