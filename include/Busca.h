#pragma once
#ifndef BUSCA_H
#define BUSCA_H

#include "Movimento.h"
#include "Tabuleiro.h"
#include "TabelaTransposicao.h"
#include "Tipos.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <vector>

struct SearchWorker; // Estado privado por thread (definido em Busca.cpp)

class Busca {
public:
    Busca();
    ~Busca();

    void set_threads(int n);
    int get_threads() const { return static_cast<int>(workers.size()); }
    void redimensionar_tt(size_t tamanho_mb);

    void set_opening_variety(int cp);
    int get_opening_variety() const { return opening_variety_cp; }

    void set_contempt(int cp);
    int get_contempt() const { return contempt_cp; }

    void procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms,
        std::atomic<bool>& parar, const std::vector<Bitboard>& historico, int tempo_hard_ms = 0,
        uint64_t max_nodes = 0);

    void limpar_memoria();

    Movimento obter_lance_tuning(Tabuleiro& tab, int depth);

    Movimento buscar_datagen(Tabuleiro& tab, uint64_t max_nodes,
        const std::vector<Bitboard>& historico, int& out_score, int max_depth = 12);

    std::atomic<uint64_t> qsearch_estouros{ 0 };
    std::atomic<uint64_t> qsearch_chamadas{ 0 };

    uint64_t get_qsearch_estouros() const { return qsearch_estouros.load(); }
    uint64_t get_qsearch_chamadas() const { return qsearch_chamadas.load(); }
    void reset_contadores_qsearch() {
        qsearch_estouros.store(0);
        qsearch_chamadas.store(0);
    }

private:
    int alphabeta(SearchWorker& w, Tabuleiro& tab, int profundidade, int alfa, int beta, int ply,
        bool cut_node, bool allow_null = true, Movimento excluded_move = Movimento());    int quiesce(SearchWorker& w, Tabuleiro& tab, int alfa, int beta, int ply);

    void executar_worker_auxiliar(int worker_id, Tabuleiro tab_local, int profundidade_max);
    bool verificar_parada();
    bool is_draw(const SearchWorker& w, const Tabuleiro& tab, int ply) const;
    int extrair_pv_da_tt(SearchWorker& w, const Tabuleiro& tab, int profundidade);

    TabelaTransposicao tt;
    std::vector<std::unique_ptr<SearchWorker>> workers;

    std::atomic<uint64_t> total_nodes{ 0 };
    std::chrono::steady_clock::time_point tempo_inicio;
    int tempo_limite_ms = 0;
    int tempo_soft_ms = 0;
    std::atomic<bool>* stop_flag = nullptr;
    bool busca_infinita = false;

    const std::vector<Bitboard>* ptr_historico = nullptr;
    long long tempo_ultimo_reporte = 0;

    int opening_variety_cp = 0;

    uint64_t node_limit = 0;

    int draw_value(const Tabuleiro& tab) const;

    int contempt_cp = 0;
    int contempt_atual = 0;
    Cor root_color = Cor::Branco;
};

#endif // BUSCA_H