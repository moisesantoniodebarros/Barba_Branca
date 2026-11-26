#include "Busca.h"
#include "ataques_precalculados.h"
#include "Ataques.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include "bit_utils.h"

#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <chrono>
#include <sstream>
#include <thread>

// =========================================================
// 1. CONSTANTES E TABELAS
// =========================================================

constexpr int VALOR_MATE = 30000;
constexpr int MAX_PLY_SAFE = (MAX_PROFUNDIDADE_BUSCA < 96) ? MAX_PROFUNDIDADE_BUSCA : 96;
constexpr int MATE_IN_MAX_PLY = VALOR_MATE - MAX_PROFUNDIDADE_BUSCA;
constexpr int INFINITO_LOCAL = 32000;

const int VALOR_PECA_SEE[6] = { 100, 320, 330, 500, 900, 20000 };

static int LMR_TABLE[64][64];

static void init_lmr_table() {
    static bool inicializada = false;
    if (inicializada) return;
    for (int d = 1; d < 64; ++d) {
        for (int m = 1; m < 64; ++m) {
            LMR_TABLE[d][m] = static_cast<int>(0.75 + std::log(d) * std::log(m) / 2.25);
        }
    }
    inicializada = true;
}

struct SearchWorker {
    int id = 0;
    uint64_t nodes_local = 0;
    uint64_t nodes_flushed = 0;

    Bitboard busca_stack[MAX_PROFUNDIDADE_BUSCA]{};
    Movimento killer_moves[MAX_PROFUNDIDADE_BUSCA][2]{};
    int history_moves[2][64][64]{};

    Movimento pv_table[MAX_PROFUNDIDADE_BUSCA][MAX_PROFUNDIDADE_BUSCA]{};
    int pv_length[MAX_PROFUNDIDADE_BUSCA]{};

    void limpar_tudo() {
        std::memset(history_moves, 0, sizeof(history_moves));
        limpar_busca();
    }

    void limpar_busca() {
        nodes_local = 0;
        nodes_flushed = 0;
        for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
            killer_moves[i][0] = killer_moves[i][1] = Movimento();
            pv_length[i] = 0;
        }
    }
};

static inline Cor lado_oposto(Cor c) {
    return (c == Cor::Branco) ? Cor::Preto : Cor::Branco;
}

static inline bool esta_em_xeque(const Tabuleiro& tab) {
    return tab.casa_esta_atacada(
        tab.get_casa_rei(tab.get_lado_a_jogar()),
        lado_oposto(tab.get_lado_a_jogar())
    );
}

static inline bool lance_da_xeque(const Tabuleiro& tab, const Movimento& m) {
    if ((m.flag & (MovimentoFlag::Roque | MovimentoFlag::Promocao)) != MovimentoFlag::Nenhum) {
        return true;
    }

    Cor us = tab.get_lado_a_jogar();
    Cor them = lado_oposto(us);
    Casa k_them = tab.get_casa_rei(them);
    Bitboard k_bb = (1ULL << to_u8(k_them));

    Bitboard occ = (tab.get_ocupadas() & ~(1ULL << to_u8(m.de))) | (1ULL << to_u8(m.para));
    Bitboard para_bb = (1ULL << to_u8(m.para));
    TipoPeca pt = tipo_da_peca(tab.get_peca_em(m.de));

    switch (pt) {
    case TipoPeca::Peao:
        if (ataques_peao_bb[to_u8(us)][to_u8(m.para)] & k_bb) return true;
        break;
    case TipoPeca::Cavalo:
        if (ataques_cavalo_bb[to_u8(m.para)] & k_bb) return true;
        break;
    case TipoPeca::Bispo:
        if (Ataques::get_ataques_bispo(k_them, occ) & para_bb) return true;
        break;
    case TipoPeca::Torre:
        if (Ataques::get_ataques_torre(k_them, occ) & para_bb) return true;
        break;
    case TipoPeca::Dama:
        if ((Ataques::get_ataques_bispo(k_them, occ) | Ataques::get_ataques_torre(k_them, occ)) & para_bb) return true;
        break;
    default:
        break;
    }

    Bitboard sem_de = ~(1ULL << to_u8(m.de));
    if (Ataques::get_ataques_bispo(k_them, occ) &
        (tab.get_pecas(us, TipoPeca::Bispo) | tab.get_pecas(us, TipoPeca::Dama)) & sem_de) {
        return true;
    }
    if (Ataques::get_ataques_torre(k_them, occ) &
        (tab.get_pecas(us, TipoPeca::Torre) | tab.get_pecas(us, TipoPeca::Dama)) & sem_de) {
        return true;
    }

    return false;
}

static int score_to_tt(int score, int ply) {
    if (score >= MATE_IN_MAX_PLY) return score + ply;
    if (score <= -MATE_IN_MAX_PLY) return score - ply;
    return score;
}

static int score_from_tt(int score, int ply) {
    if (score >= MATE_IN_MAX_PLY) return score - ply;
    if (score <= -MATE_IN_MAX_PLY) return score + ply;
    return score;
}

static std::string formatar_score_uci(int score) {
    std::ostringstream os;
    if (std::abs(score) > MATE_IN_MAX_PLY) {
        int lances = (VALOR_MATE - std::abs(score) + 1) / 2;
        if (score < 0) lances = -lances;
        os << "mate " << lances;
    }
    else {
        os << "cp " << score;
    }
    return os.str();
}

// =========================================================
// 2. STATIC EXCHANGE EVALUATION (SEE)
// =========================================================
namespace SEE_Local {
    inline int valor_peca(TipoPeca tp) {
        if (tp == TipoPeca::NUM_TIPOS) return 0;
        return VALOR_PECA_SEE[to_u8(tp)];
    }

    inline Casa get_menor_atacante(const Tabuleiro& tab, Cor cor, Bitboard atacantes_bb) {
        Bitboard peoes = atacantes_bb & tab.get_pecas(cor, TipoPeca::Peao);
        if (peoes) return bit_para_casa(peoes);
        Bitboard cavalos = atacantes_bb & tab.get_pecas(cor, TipoPeca::Cavalo);
        if (cavalos) return bit_para_casa(cavalos);
        Bitboard bispos = atacantes_bb & tab.get_pecas(cor, TipoPeca::Bispo);
        if (bispos) return bit_para_casa(bispos);
        Bitboard torres = atacantes_bb & tab.get_pecas(cor, TipoPeca::Torre);
        if (torres) return bit_para_casa(torres);
        Bitboard damas = atacantes_bb & tab.get_pecas(cor, TipoPeca::Dama);
        if (damas) return bit_para_casa(damas);
        Bitboard rei = atacantes_bb & tab.get_pecas(cor, TipoPeca::Rei);
        if (rei) return bit_para_casa(rei);
        return Casa::CasaNula;
    }

    inline int calcular(const Tabuleiro& tab, const Movimento& mov) {
        bool is_promo = ((mov.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum);
        if (mov.peca_capturada == TipoPeca::NUM_TIPOS && !is_promo) return 0;

        int valores_troca[32] = {};
        int indice = 0;

        valores_troca[0] = valor_peca(mov.peca_capturada);
        Peca p_inicial = tab.get_peca_em(mov.de);
        int valor_atacante = valor_peca(tipo_da_peca(p_inicial));

        if (is_promo) {
            int val_promo = valor_peca(mov.peca_promocao);
            valores_troca[0] += (val_promo - valor_atacante);
            valor_atacante = val_promo;
        }

        Casa casa_alvo = mov.para;
        Bitboard ocupadas = tab.get_ocupadas();
        ocupadas &= ~(1ULL << to_u8(mov.de));
        if ((mov.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum) {
            Casa cap_sq = (tab.get_lado_a_jogar() == Cor::Branco)
                ? static_cast<Casa>(to_u8(mov.para) - 8)
                : static_cast<Casa>(to_u8(mov.para) + 8);
            ocupadas &= ~(1ULL << to_u8(cap_sq));
        }
        ocupadas |= (1ULL << to_u8(mov.para));

        Cor lado_atual = lado_oposto(tab.get_lado_a_jogar());

        while (true) {
            if (indice >= 31) break;
            Bitboard atacantes = tab.get_atacantes_de(casa_alvo, lado_atual, ocupadas) & ocupadas;
            if (!atacantes) break;
            Casa casa_from = get_menor_atacante(tab, lado_atual, atacantes);
            if (casa_from == Casa::CasaNula) break;

            ocupadas &= ~(1ULL << to_u8(casa_from));
            indice++;
            valores_troca[indice] = valor_atacante - valores_troca[indice - 1];
            valor_atacante = valor_peca(tipo_da_peca(tab.get_peca_em(casa_from)));
            lado_atual = lado_oposto(lado_atual);
        }
        while (indice > 0) {
            valores_troca[indice - 1] = -(std::max)(-valores_troca[indice - 1], valores_troca[indice]);
            indice--;
        }
        return valores_troca[0];
    }
}

// =========================================================
// 3. MOVE PICKER SEGURO, LEVE E COM SEE
// =========================================================

class MovePicker {
public:
    MovePicker(const Tabuleiro& tab, Movimento tt_move, Movimento killer1, Movimento killer2, const int history[2][64][64])
        : current_index(0)
    {
        GeradorMovimentos::gerar_movimentos(tab, lista_raw);
        count = lista_raw.contador;
        Cor lado = tab.get_lado_a_jogar();
        for (int i = 0; i < count; ++i) {
            scores[i] = calcular_score(lista_raw.lances[i], tab, tt_move, killer1, killer2, history[to_u8(lado)]);
        }
    }

    MovePicker(const Tabuleiro& tab, bool em_xeque)
        : current_index(0)
    {
        if (em_xeque) GeradorMovimentos::gerar_movimentos(tab, lista_raw);
        else GeradorMovimentos::gerar_capturas(tab, lista_raw);

        count = lista_raw.contador;
        for (int i = 0; i < count; ++i) {
            scores[i] = calcular_score_quiesce(lista_raw.lances[i], tab);
        }
    }

    Movimento next() {
        if (current_index >= count) return Movimento();
        int best_idx = current_index;
        for (int i = current_index + 1; i < count; ++i) {
            if (scores[i] > scores[best_idx]) best_idx = i;
        }
        if (best_idx != current_index) {
            std::swap(lista_raw.lances[current_index], lista_raw.lances[best_idx]);
            std::swap(scores[current_index], scores[best_idx]);
        }
        return lista_raw.lances[current_index++];
    }

private:
    ListaMovimentosPilha lista_raw;
    int scores[MAX_LANCES_POR_POSICAO];
    int count;
    int current_index;

    int get_val(TipoPeca tp) {
        if (tp == TipoPeca::NUM_TIPOS) return 0;
        return VALOR_PECA_SEE[to_u8(tp)];
    }

    int calcular_score(const Movimento& m, const Tabuleiro& tab, const Movimento& tt_move,
        const Movimento& k1, const Movimento& k2, const int hist_lado[64][64]) {
        if (tt_move.de != tt_move.para && m == tt_move) return 20000000;

        if ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao && m.peca_promocao == TipoPeca::Dama) {
            int bonus = (m.peca_capturada != TipoPeca::NUM_TIPOS) ? get_val(m.peca_capturada) : 0;
            return 15000000 + bonus;
        }

        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab.get_peca_em(m.de)));
            int mvv_lva = (vitima * 10) - agressor;

            if (agressor <= vitima || SEE_Local::calcular(tab, m) >= 0) {
                return 10000000 + mvv_lva;
            }
            else {
                return -100000 + mvv_lva;
            }
        }

        if (k1.de != k1.para && m == k1) return 8000000;
        if (k2.de != k2.para && m == k2) return 7000000;

        return hist_lado[to_u8(m.de)][to_u8(m.para)];
    }

    int calcular_score_quiesce(const Movimento& m, const Tabuleiro& tab) {
        if ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao && m.peca_promocao == TipoPeca::Dama) {
            int bonus = (m.peca_capturada != TipoPeca::NUM_TIPOS) ? get_val(m.peca_capturada) : 0;
            return 200000 + bonus;
        }
        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab.get_peca_em(m.de)));
            return 100000 + (vitima * 10) - agressor;
        }
        return 0;
    }
};

// =========================================================
// 4. MECANISMO DE BUSCA PRINCIPAL (LAZY SMP)
// =========================================================

Busca::Busca()
    : tt(64)
{
    init_lmr_table();
    set_threads(1);
    limpar_memoria();
}

Busca::~Busca() = default;

void Busca::set_threads(int n) {
    n = std::clamp(n, 1, 64);
    int atual = static_cast<int>(workers.size());
    if (n == atual) return;

    if (n < atual) {
        workers.resize(n);
    }
    else {
        for (int i = atual; i < n; ++i) {
            auto w = std::make_unique<SearchWorker>();
            w->id = i;
            w->limpar_tudo();
            workers.push_back(std::move(w));
        }
    }
}

void Busca::redimensionar_tt(size_t tamanho_mb) {
    tt.redimensionar(tamanho_mb);
}

void Busca::limpar_memoria() {
    tt.limpar();
    for (auto& w : workers) {
        w->limpar_tudo();
    }
}

void Busca::executar_worker_auxiliar(int worker_id, Tabuleiro tab_local, int profundidade_max) {
    SearchWorker& w = *workers[worker_id];
    w.limpar_busca();

    int ultimo_score = 0;

    for (int depth = 1; depth <= profundidade_max; ++depth) {
        if (stop_flag->load(std::memory_order_relaxed)) break;

        // Diversificação Lazy SMP: parte dos helpers avança 1 ply antes para popular a TT
        if (depth >= 4 && ((depth + worker_id) % 2 == 0)) continue;

        if (depth < 6) {
            ultimo_score = alphabeta(w, tab_local, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
        }
        else {
            int delta = 30 + (worker_id % 4) * 5;
            int alpha = std::max(-INFINITO_LOCAL, ultimo_score - delta);
            int beta = std::min(INFINITO_LOCAL, ultimo_score + delta);

            while (true) {
                int score = alphabeta(w, tab_local, depth, alpha, beta, 0, false, true);
                if (stop_flag->load(std::memory_order_relaxed)) break;

                if (score <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(-INFINITO_LOCAL, alpha - delta);
                    delta += delta;
                }
                else if (score >= beta) {
                    beta = std::min(INFINITO_LOCAL, beta + delta);
                    delta += delta;
                }
                else {
                    ultimo_score = score;
                    break;
                }

                if (delta > 300) {
                    ultimo_score = alphabeta(w, tab_local, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
                    break;
                }
            }
        }
    }

    if (w.nodes_local > w.nodes_flushed) {
        total_nodes.fetch_add(w.nodes_local - w.nodes_flushed, std::memory_order_relaxed);
        w.nodes_flushed = w.nodes_local;
    }
}

void Busca::procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms,
    std::atomic<bool>& parar, const std::vector<Bitboard>& historico, int tempo_hard_ms) {

    if (workers.empty()) set_threads(1);

    stop_flag = &parar;
    stop_flag->store(false);
    ptr_historico = &historico;

    busca_infinita = (tempo_alvo_ms <= 0);
    tempo_soft_ms = tempo_alvo_ms;
    tempo_limite_ms = (tempo_hard_ms > tempo_alvo_ms) ? tempo_hard_ms : tempo_alvo_ms;
    tempo_inicio = std::chrono::steady_clock::now();
    total_nodes.store(0, std::memory_order_relaxed);
    tempo_ultimo_reporte = 0;

    tt.nova_busca();

    SearchWorker& w0 = *workers[0];
    w0.limpar_busca();

    // Dispara threads auxiliares (Lazy SMP) se Threads > 1
    std::vector<std::thread> helper_threads;
    const int num_workers = static_cast<int>(workers.size());
    if (num_workers > 1) {
        helper_threads.reserve(num_workers - 1);
        for (int i = 1; i < num_workers; ++i) {
            helper_threads.emplace_back(&Busca::executar_worker_auxiliar, this, i, tab, profundidade_max);
        }
    }

    Movimento best_move_root = Movimento();
    int ultimo_score_completo = 0;

    // Iterative Deepening na Thread 0
    for (int depth = 1; depth <= profundidade_max; ++depth) {
        int score = 0;

        if (depth < 6) {
            score = alphabeta(w0, tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
        }
        else {
            int delta = 30;
            int alpha = std::max(-INFINITO_LOCAL, ultimo_score_completo - delta);
            int beta = std::min(INFINITO_LOCAL, ultimo_score_completo + delta);

            while (true) {
                score = alphabeta(w0, tab, depth, alpha, beta, 0, false, true);
                if (stop_flag->load(std::memory_order_relaxed)) break;

                if (score <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(-INFINITO_LOCAL, alpha - delta);
                    delta += delta;
                }
                else if (score >= beta) {
                    beta = std::min(INFINITO_LOCAL, beta + delta);
                    delta += delta;
                }
                else {
                    break;
                }

                if (delta > 300) {
                    score = alphabeta(w0, tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
                    break;
                }
            }
        }

        if (stop_flag->load(std::memory_order_relaxed) || verificar_parada()) {
            break;
        }

        if (w0.pv_length[0] <= 0) {
            w0.pv_length[0] = extrair_pv_da_tt(w0, tab, depth);
        }

        Movimento novo_best = Movimento();
        if (w0.pv_length[0] > 0) {
            novo_best = w0.pv_table[0][0];
        }
        else {
            EntradaTT e;
            if (tt.ler(tab.get_chave_zobrist(), e) && e.melhor_lance.de != e.melhor_lance.para) {
                novo_best = e.melhor_lance;
            }
        }

        bool instavel = (depth >= 5) &&
            ((best_move_root.de != best_move_root.para && novo_best != best_move_root) ||
                (score + 30 < ultimo_score_completo));

        ultimo_score_completo = score;
        if (novo_best.de != novo_best.para) {
            best_move_root = novo_best;
        }

        if (w0.nodes_local > w0.nodes_flushed) {
            total_nodes.fetch_add(w0.nodes_local - w0.nodes_flushed, std::memory_order_relaxed);
            w0.nodes_flushed = w0.nodes_local;
        }

        long long tempo_gasto = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - tempo_inicio).count();
        uint64_t nos_agora = total_nodes.load(std::memory_order_relaxed);
        long long nps = (tempo_gasto > 0) ? static_cast<long long>(nos_agora * 1000ULL / static_cast<uint64_t>(tempo_gasto)) : 0;

        std::cout << "info depth " << depth
            << " score " << formatar_score_uci(ultimo_score_completo)
            << " nodes " << nos_agora
            << " nps " << nps
            << " hashfull " << tt.get_hashfull()
            << " time " << tempo_gasto
            << " pv ";
        for (int i = 0; i < w0.pv_length[0]; ++i) std::cout << w0.pv_table[0][i].to_uci_string() << " ";
        std::cout << std::endl;

        if (std::abs(ultimo_score_completo) > MATE_IN_MAX_PLY) {
            int dist = VALOR_MATE - std::abs(ultimo_score_completo);
            if (dist <= depth) break;
        }

        if (!busca_infinita && depth >= 4) {
            long long limite_suave = instavel ? (tempo_soft_ms * 13LL / 10LL) : tempo_soft_ms;
            if (tempo_gasto >= limite_suave) {
                break;
            }
        }
    }

    // Encerra e aguarda TODAS as threads auxiliares antes de enviar bestmove
    stop_flag->store(true, std::memory_order_relaxed);
    for (auto& t : helper_threads) {
        if (t.joinable()) t.join();
    }

    // Trava de segurança final na raiz
    ListaMovimentosPilha lances_legais;
    GeradorMovimentos::gerar_movimentos(tab, lances_legais);

    bool lance_eh_legal = false;
    if (best_move_root.de != best_move_root.para) {
        for (int i = 0; i < lances_legais.contador; ++i) {
            if (best_move_root == lances_legais.lances[i]) {
                lance_eh_legal = true;
                break;
            }
        }
    }

    if (!lance_eh_legal) {
        EntradaTT e;
        if (tt.ler(tab.get_chave_zobrist(), e) && e.melhor_lance.de != e.melhor_lance.para) {
            for (int i = 0; i < lances_legais.contador; ++i) {
                if (e.melhor_lance == lances_legais.lances[i]) {
                    best_move_root = e.melhor_lance;
                    lance_eh_legal = true;
                    break;
                }
            }
        }
    }

    if (!lance_eh_legal && lances_legais.contador > 0) {
        best_move_root = lances_legais.lances[0];
    }

    std::cout << "bestmove " << best_move_root.to_uci_string() << std::endl;
}

int Busca::alphabeta(SearchWorker& w, Tabuleiro& tab, int profundidade, int alfa, int beta, int ply, bool cut_node, bool allow_null) {
    if (ply >= MAX_PLY_SAFE) return Avaliacao::avaliar(tab);

    if ((w.nodes_local & 4095) == 0) {
        if (w.nodes_local > w.nodes_flushed) {
            total_nodes.fetch_add(w.nodes_local - w.nodes_flushed, std::memory_order_relaxed);
            w.nodes_flushed = w.nodes_local;
        }
        if (w.id == 0) {
            verificar_parada();
            auto agora = std::chrono::steady_clock::now();
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(agora - tempo_inicio).count();
            if (ms > 1000 && ms - tempo_ultimo_reporte >= 1000 && ply == 0) {
                tempo_ultimo_reporte = ms;
                uint64_t nos_agora = total_nodes.load(std::memory_order_relaxed);
                long long nps_real = static_cast<long long>((nos_agora * 1000ULL) / static_cast<uint64_t>(ms + 1));
                std::cout << "info nodes " << nos_agora
                    << " nps " << nps_real
                    << " hashfull " << tt.get_hashfull()
                    << " time " << ms << std::endl;
            }
        }
    }
    if (stop_flag->load(std::memory_order_relaxed)) return 0;

    w.pv_length[ply] = 0;

    if (ply > 0) {
        if (is_draw(w, tab, ply)) return 0;
    }

    Bitboard key = tab.get_chave_zobrist();
    w.busca_stack[ply] = key;

    bool em_xeque = esta_em_xeque(tab);
    if (em_xeque && ply < MAX_PLY_SAFE - 8) profundidade++;

    if (profundidade <= 0) return quiesce(w, tab, alfa, beta, ply);

    w.nodes_local++;

    bool is_pv = (beta - alfa > 1);

    // Consulta à TT thread-safe por valor
    EntradaTT tte_local;
    bool tt_hit = tt.ler(key, tte_local);
    Movimento tt_move = tt_hit ? tte_local.melhor_lance : Movimento();
    if (tt_hit && !is_pv && ply > 0 && tte_local.profundidade >= profundidade) {
        int score_tt = score_from_tt(tte_local.pontuacao, ply);
        if (tte_local.flag == FlagTT::Exato) return score_tt;
        if (tte_local.flag == FlagTT::LimiteInferior && score_tt >= beta) return score_tt;
        if (tte_local.flag == FlagTT::LimiteSuperior && score_tt <= alfa) return score_tt;
    }

    // Internal Iterative Reductions (IIR)
    if (profundidade >= 4 && tt_move.de == tt_move.para && !em_xeque) {
        profundidade--;
    }

    int stat_eval = 0;
    bool eval_calculado = false;
    auto obter_eval = [&]() {
        if (!eval_calculado) {
            stat_eval = Avaliacao::avaliar(tab);
            eval_calculado = true;
        }
        return stat_eval;
        };

    if (!is_pv && !em_xeque && ply > 0) {
        stat_eval = obter_eval();

        // 1. REVERSE FUTILITY PRUNING
        if (profundidade <= 4 && stat_eval - (95 * profundidade) >= beta) {
            return beta;
        }

        // 2. NULL MOVE PRUNING (sem duplo Null Move)
        if (allow_null && profundidade >= 3 && stat_eval >= beta && tab.tem_pecas_nao_peao(tab.get_lado_a_jogar())) {
            int R = 3 + profundidade / 4 + std::min((stat_eval - beta) / 200, 3);
            EstadoTabuleiro st_null;
            tab.fazer_lance_nulo(st_null);
            int score = -alphabeta(w, tab, profundidade - 1 - R, -beta, -beta + 1, ply + 1, !cut_node, false);
            tab.desfazer_lance_nulo(st_null);

            if (stop_flag->load(std::memory_order_relaxed)) return 0;

            if (score >= beta) {
                return (score >= MATE_IN_MAX_PLY) ? beta : score;
            }
        }
    }

    MovePicker picker(tab, tt_move, w.killer_moves[ply][0], w.killer_moves[ply][1], w.history_moves);
    Movimento m;
    int moves_searched = 0;
    int best_score = -INFINITO_LOCAL;
    Movimento best_move = Movimento();
    FlagTT tt_flag = FlagTT::LimiteSuperior;

    Movimento quiets_searched[MAX_LANCES_POR_POSICAO];
    int quiets_count = 0;

    Cor lado = tab.get_lado_a_jogar();

    while (true) {
        m = picker.next();
        if (m.de == m.para) break;

        bool is_capture = (m.peca_capturada != TipoPeca::NUM_TIPOS);
        bool is_promotion = ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao);
        bool is_quiet = !is_capture && !is_promotion;

        if (!is_pv && !em_xeque && is_quiet && profundidade <= 3) {
            bool da_xeque = lance_da_xeque(tab, m);

            int lmp_threshold = 4 + 2 * profundidade * profundidade;
            if (moves_searched >= lmp_threshold && !da_xeque) {
                continue;
            }

            if (moves_searched > 0 && alfa < MATE_IN_MAX_PLY && alfa > -MATE_IN_MAX_PLY) {
                if (obter_eval() + (120 * profundidade) <= alfa && !da_xeque) {
                    continue;
                }
            }
        }

        EstadoTabuleiro st = tab.fazer_movimento(m);
        moves_searched++;

        if (is_quiet && quiets_count < MAX_LANCES_POR_POSICAO) {
            quiets_searched[quiets_count++] = m;
        }

        int score;

        if (moves_searched == 1) {
            score = -alphabeta(w, tab, profundidade - 1, -beta, -alfa, ply + 1, false, true);
        }
        else {
            int reducao = 0;
            if (profundidade >= 3 && moves_searched > 2 && is_quiet && !em_xeque) {
                int d_idx = std::min(63, profundidade);
                int m_idx = std::min(63, moves_searched);
                reducao = LMR_TABLE[d_idx][m_idx];

                if (!is_pv) reducao++;
                if (cut_node) reducao++;

                if (m == w.killer_moves[ply][0] || m == w.killer_moves[ply][1]) reducao--;
                if (esta_em_xeque(tab)) reducao--;

                int hist_val = w.history_moves[to_u8(lado)][to_u8(m.de)][to_u8(m.para)];
                reducao -= hist_val / 4096;

                reducao = std::clamp(reducao, 0, profundidade - 2);
            }

            score = -alphabeta(w, tab, profundidade - 1 - reducao, -(alfa + 1), -alfa, ply + 1, true, true);

            if (score > alfa && reducao > 0) {
                score = -alphabeta(w, tab, profundidade - 1, -(alfa + 1), -alfa, ply + 1, !cut_node, true);
            }

            if (score > alfa && score < beta) {
                score = -alphabeta(w, tab, profundidade - 1, -beta, -alfa, ply + 1, false, true);
            }
        }

        tab.desfazer_movimento(m, st);
        if (stop_flag->load(std::memory_order_relaxed)) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;

            if (score > alfa) {
                alfa = score;
                tt_flag = FlagTT::Exato;

                if (is_pv) {
                    w.pv_table[ply][0] = m;
                    int lances_a_copiar = 0;
                    if (ply + 1 < MAX_PLY_SAFE) {
                        lances_a_copiar = w.pv_length[ply + 1];
                        if (lances_a_copiar >= MAX_PLY_SAFE - ply) {
                            lances_a_copiar = MAX_PLY_SAFE - ply - 1;
                        }
                        for (int j = 0; j < lances_a_copiar; ++j) {
                            w.pv_table[ply][j + 1] = w.pv_table[ply + 1][j];
                        }
                    }
                    w.pv_length[ply] = lances_a_copiar + 1;
                }

                if (score >= beta) {
                    tt_flag = FlagTT::LimiteInferior;

                    if (is_quiet) {
                        if (w.killer_moves[ply][0] != m) {
                            w.killer_moves[ply][1] = w.killer_moves[ply][0];
                            w.killer_moves[ply][0] = m;
                        }

                        int bonus = std::min(profundidade * profundidade, 400);
                        int& hist_entry = w.history_moves[to_u8(lado)][to_u8(m.de)][to_u8(m.para)];
                        hist_entry += bonus - hist_entry * std::abs(bonus) / 16384;

                        for (int i = 0; i < quiets_count - 1; ++i) {
                            const Movimento& qm = quiets_searched[i];
                            int& bad_hist = w.history_moves[to_u8(lado)][to_u8(qm.de)][to_u8(qm.para)];
                            bad_hist -= (bonus / 2) + bad_hist * std::abs(bonus / 2) / 16384;
                        }
                    }

                    tt.salvar(key, profundidade, score_to_tt(beta, ply), FlagTT::LimiteInferior, m, ply);
                    return beta;
                }
            }
        }
    }

    if (moves_searched == 0) {
        return em_xeque ? (-VALOR_MATE + ply) : 0;
    }

    tt.salvar(key, profundidade, score_to_tt(best_score, ply), tt_flag, best_move, ply);
    return alfa;
}

int Busca::quiesce(SearchWorker& w, Tabuleiro& tab, int alfa, int beta, int ply) {
    qsearch_chamadas.fetch_add(1, std::memory_order_relaxed);
    if (ply >= MAX_PLY_SAFE) {
        qsearch_estouros.fetch_add(1, std::memory_order_relaxed);
        if (esta_em_xeque(tab)) return -VALOR_MATE + ply;
        return Avaliacao::avaliar(tab);
    }
    if ((w.nodes_local & 2047) == 0 && w.id == 0) verificar_parada();
    if (stop_flag->load(std::memory_order_relaxed)) return 0;
    w.nodes_local++;

    bool em_xeque = esta_em_xeque(tab);

    if (!em_xeque) {
        int stand_pat = Avaliacao::avaliar(tab);
        if (stand_pat >= beta) return beta;
        if (stand_pat > alfa) alfa = stand_pat;
    }

    MovePicker picker(tab, em_xeque);
    Movimento m;
    int moves_searched = 0;

    while (true) {
        m = picker.next();
        if (m.de == m.para) break;

        if (!em_xeque && SEE_Local::calcular(tab, m) < 0) continue;

        EstadoTabuleiro st = tab.fazer_movimento(m);
        moves_searched++;

        int score = -quiesce(w, tab, -beta, -alfa, ply + 1);
        tab.desfazer_movimento(m, st);
        if (stop_flag->load(std::memory_order_relaxed)) return 0;

        if (score >= beta) return beta;
        if (score > alfa) alfa = score;
    }

    if (em_xeque && moves_searched == 0) {
        return -VALOR_MATE + ply;
    }

    return alfa;
}

bool Busca::verificar_parada() {
    if (busca_infinita) return false;
    auto agora = std::chrono::steady_clock::now();
    long long decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(agora - tempo_inicio).count();
    if (decorrido >= tempo_limite_ms) {
        stop_flag->store(true, std::memory_order_relaxed);
    }
    return stop_flag->load(std::memory_order_relaxed);
}

bool Busca::is_draw(const SearchWorker& w, const Tabuleiro& tab, int ply) const {
    if (tab.get_contador_regra50() >= 100) return true;
    if (tab.tem_material_insuficiente()) return true;

    Bitboard key = tab.get_chave_zobrist();

    for (int i = ply - 2; i >= 0; i -= 2) {
        if (w.busca_stack[i] == key) return true;
    }

    if (ptr_historico && !ptr_historico->empty()) {
        int hist_size = static_cast<int>(ptr_historico->size());
        int start = std::max(0, hist_size - 1 - static_cast<int>(tab.get_contador_regra50()));

        int first = hist_size - 1 - ((ply & 1) ? 1 : 2);
        for (int i = first; i >= start; i -= 2) {
            if ((*ptr_historico)[i] == key) {
                return true;
            }
        }
    }

    return false;
}

int Busca::extrair_pv_da_tt(SearchWorker& w, const Tabuleiro& tab, int profundidade) {
    Tabuleiro tmp = tab;
    int count = 0;
    Bitboard chaves_pv[MAX_PROFUNDIDADE_BUSCA];

    while (count < profundidade && count < MAX_PLY_SAFE) {
        Bitboard k = tmp.get_chave_zobrist();
        bool repetiu = false;
        for (int i = 0; i < count; ++i) {
            if (chaves_pv[i] == k) { repetiu = true; break; }
        }
        if (repetiu) break;

        EntradaTT e;
        if (!tt.ler(k, e) || e.melhor_lance.de == e.melhor_lance.para) break;

        ListaMovimentosPilha legais;
        GeradorMovimentos::gerar_movimentos(tmp, legais);
        bool legal = false;
        for (int i = 0; i < legais.contador; ++i) {
            if (e.melhor_lance == legais.lances[i]) { legal = true; break; }
        }
        if (!legal) break;

        chaves_pv[count] = k;
        w.pv_table[0][count] = e.melhor_lance;
        tmp.fazer_movimento(e.melhor_lance);
        count++;
    }

    return count;
}

Movimento Busca::obter_lance_tuning(Tabuleiro& tab, int profundidade_max) {
    if (workers.empty()) set_threads(1);
    std::atomic<bool> flag_dummy(false);
    this->stop_flag = &flag_dummy;
    this->busca_infinita = true;
    this->tempo_inicio = std::chrono::steady_clock::now();
    total_nodes.store(0, std::memory_order_relaxed);

    tt.nova_busca();
    SearchWorker& w0 = *workers[0];
    w0.limpar_busca();

    if (profundidade_max <= 0) {
        alphabeta(w0, tab, 0, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
    }
    else {
        alphabeta(w0, tab, profundidade_max, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
    }

    Movimento melhor = Movimento();
    if (w0.pv_length[0] > 0) {
        melhor = w0.pv_table[0][0];
    }
    else {
        EntradaTT e;
        if (tt.ler(tab.get_chave_zobrist(), e) && e.melhor_lance.de != e.melhor_lance.para) {
            melhor = e.melhor_lance;
        }
    }

    if (melhor.de == melhor.para) {
        ListaMovimentosPilha l;
        GeradorMovimentos::gerar_movimentos(tab, l);
        if (l.contador > 0) melhor = l.lances[0];
    }

    this->stop_flag = nullptr;
    return melhor;
}