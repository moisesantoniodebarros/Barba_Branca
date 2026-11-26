#include "Busca.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include "bit_utils.h"

#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <chrono>
#include <sstream>

// =========================================================
// 1. CONSTANTES E TABELAS
// =========================================================

constexpr int CONTEMPT = 1;
constexpr int VALOR_MATE = 30000;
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

static inline Cor lado_oposto(Cor c) {
    return (c == Cor::Branco) ? Cor::Preto : Cor::Branco;
}

static inline bool esta_em_xeque(const Tabuleiro& tab) {
    return tab.casa_esta_atacada(
        tab.get_casa_rei(tab.get_lado_a_jogar()),
        lado_oposto(tab.get_lado_a_jogar())
    );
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

    inline Casa get_menor_atacante(const Tabuleiro& tab, Casa casa, Cor cor, Bitboard& atacantes_bb) {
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
        if (mov.peca_capturada == TipoPeca::NUM_TIPOS) return 0;

        int valores_troca[32];
        int indice = 0;
        valores_troca[indice] = valor_peca(mov.peca_capturada);
        Peca p_inicial = tab.get_peca_em(mov.de);
        int valor_atacante = valor_peca(tipo_da_peca(p_inicial));
        Casa casa_alvo = mov.para;
        Bitboard ocupadas = tab.get_ocupadas();
        ocupadas &= ~(1ULL << to_u8(mov.de));
        ocupadas |= (1ULL << to_u8(mov.para));
        Cor lado_atual = lado_oposto(tab.get_lado_a_jogar());

        while (true) {
            if (indice >= 31) break;
            indice++;
            Bitboard atacantes = tab.get_atacantes_de(casa_alvo, lado_atual, ocupadas);
            if (!atacantes) break;
            Casa casa_from = get_menor_atacante(tab, casa_alvo, lado_atual, atacantes);
            if (casa_from == Casa::CasaNula) break;
            ocupadas &= ~(1ULL << to_u8(casa_from));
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
// 3. MOVE PICKER SEGURO E RÁPIDO (100% LANCES LEGAIS)
// =========================================================

struct ScoredMove {
    Movimento mov;
    int score;
};

class MovePicker {
public:
    MovePicker(const Tabuleiro& tab, Movimento tt_move, Movimento killer1, Movimento killer2, const int history[2][64][64])
        : current_index(0)
    {
        GeradorMovimentos::gerar_movimentos(tab, lista_raw);
        count = lista_raw.contador;
        Cor lado = tab.get_lado_a_jogar();
        for (int i = 0; i < count; ++i) {
            moves[i].mov = lista_raw.lances[i];
            moves[i].score = calcular_score(moves[i].mov, tab, tt_move, killer1, killer2, history[to_u8(lado)]);
        }
    }

    MovePicker(const Tabuleiro& tab, bool em_xeque)
        : current_index(0)
    {
        if (em_xeque) GeradorMovimentos::gerar_movimentos(tab, lista_raw);
        else GeradorMovimentos::gerar_capturas(tab, lista_raw);

        count = lista_raw.contador;
        for (int i = 0; i < count; ++i) {
            moves[i].mov = lista_raw.lances[i];
            moves[i].score = calcular_score_quiesce(moves[i].mov, tab);
        }
    }

    Movimento next() {
        if (current_index >= count) return Movimento();
        int best_idx = current_index;
        for (int i = current_index + 1; i < count; ++i) {
            if (moves[i].score > moves[best_idx].score) best_idx = i;
        }
        std::swap(moves[current_index], moves[best_idx]);
        return moves[current_index++].mov;
    }

private:
    ListaMovimentosPilha lista_raw;
    ScoredMove moves[MAX_LANCES_POR_POSICAO];
    int count;
    int current_index;

    int get_val(TipoPeca tp) {
        if (tp == TipoPeca::NUM_TIPOS) return 0;
        return VALOR_PECA_SEE[to_u8(tp)];
    }

    int calcular_score(const Movimento& m, const Tabuleiro& tab, const Movimento& tt_move,
        const Movimento& k1, const Movimento& k2, const int hist_lado[64][64]) {
        // 1. Lance da TT: Maior prioridade absoluta (testado sempre primeiro)
        if (tt_move.de != tt_move.para && m == tt_move) return 20000000;

        // 2. Promoção a Dama
        if ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao && m.peca_promocao == TipoPeca::Dama) {
            return 15000000;
        }

        // 3. Capturas (MVV-LVA)
        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab.get_peca_em(m.de)));
            int mvv_lva = (vitima * 10) - agressor;

            if (agressor <= vitima) {
                return 10000000 + mvv_lva;
            }
            else {
                return 5000000 + mvv_lva;
            }
        }

        // 4. Killer Moves
        if (k1.de != k1.para && m == k1) return 8000000;
        if (k2.de != k2.para && m == k2) return 7000000;

        // 5. Histórico acumulado
        return hist_lado[to_u8(m.de)][to_u8(m.para)];
    }

    int calcular_score_quiesce(const Movimento& m, const Tabuleiro& tab) {
        if ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao && m.peca_promocao == TipoPeca::Dama) {
            return 200000;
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
// 4. MECANISMO DE BUSCA PRINCIPAL
// =========================================================

Busca::Busca()
    : tt(64), nodes(0), stop_flag(nullptr), busca_infinita(false), ptr_historico(nullptr)
{
    init_lmr_table();
    limpar_memoria();
}

void Busca::limpar_memoria() {
    tt.limpar();
    std::memset(history_moves, 0, sizeof(history_moves));
    for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
        killer_moves[i][0] = killer_moves[i][1] = Movimento();
        pv_length[i] = 0;
    }
}

/*
void Busca::procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms,
    std::atomic<bool>& parar, const std::vector<Bitboard>& historico) {
    stop_flag = &parar;
    stop_flag->store(false);
    ptr_historico = &historico;

    tempo_limite_ms = tempo_alvo_ms;
    busca_infinita = (tempo_alvo_ms <= 0);
    tempo_inicio = std::chrono::steady_clock::now();
    nodes = 0;
    tempo_ultimo_reporte = 0;

    tt.nova_busca();

    for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
        killer_moves[i][0] = killer_moves[i][1] = Movimento();
        pv_length[i] = 0;
    }

    Movimento best_move_root = Movimento();
    int ultimo_score_completo = 0;

    // Iterative Deepening
    for (int depth = 1; depth <= profundidade_max; ++depth) {
        int score = 0;

        if (depth < 7) {
            score = alphabeta(tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
        }
        else {
            int delta = 40;
            int alpha = std::max(-INFINITO_LOCAL, ultimo_score_completo - delta);
            int beta = std::min(INFINITO_LOCAL, ultimo_score_completo + delta);

            while (true) {
                score = alphabeta(tab, depth, alpha, beta, 0, false);
                if (stop_flag->load()) break;

                if (score <= alpha) {
                    alpha = std::max(-INFINITO_LOCAL, alpha - delta * 2);
                    delta += delta;
                }
                else if (score >= beta) {
                    beta = std::min(INFINITO_LOCAL, beta + delta * 2);
                    delta += delta;
                }
                else {
                    break;
                }

                if (delta > 400) {
                    score = alphabeta(tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
                    break;
                }
            }
        }

        if (stop_flag->load() || verificar_parada()) {
            break;
        }

        if (pv_length[0] <= 0) {
            pv_length[0] = extrair_pv_da_tt(tab, depth);
        }

        ultimo_score_completo = score;

        if (pv_length[0] > 0) {
            best_move_root = pv_table[0][0];
        }
        else {
            const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
            if (e && e->melhor_lance.de != e->melhor_lance.para) best_move_root = e->melhor_lance;
        }

        long long tempo_gasto = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - tempo_inicio).count();
        long long nps = (tempo_gasto > 0) ? (nodes * 1000 / tempo_gasto) : 0;

        std::cout << "info depth " << depth
            << " score " << formatar_score_uci(ultimo_score_completo)
            << " nodes " << nodes
            << " nps " << nps
            << " time " << tempo_gasto
            << " pv ";
        for (int i = 0; i < pv_length[0]; ++i) std::cout << pv_table[0][i].to_uci_string() << " ";
        std::cout << std::endl;

        if (std::abs(ultimo_score_completo) > MATE_IN_MAX_PLY) {
            int dist = VALOR_MATE - std::abs(ultimo_score_completo);
            if (dist <= depth) break;
        }
    }

    if (best_move_root.de == best_move_root.para) {
        const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
        if (e && e->melhor_lance.de != e->melhor_lance.para) {
            best_move_root = e->melhor_lance;
        }
        else {
            ListaMovimentosPilha l;
            GeradorMovimentos::gerar_movimentos(tab, l);
            if (l.contador > 0) best_move_root = l.lances[0];
        }
    }

    std::cout << "bestmove " << best_move_root.to_uci_string() << std::endl;
}
*/

void Busca::procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms,
    std::atomic<bool>& parar, const std::vector<Bitboard>& historico) {

#ifndef NDEBUG
    std::cout << "info string TURNO ATUAL DA BUSCA: "
        << (tab.get_lado_a_jogar() == Cor::Branco ? "BRANCAS" : "PRETAS")
        << std::endl;
#endif

    stop_flag = &parar;
    stop_flag->store(false);
    ptr_historico = &historico;

    tempo_limite_ms = tempo_alvo_ms;
    busca_infinita = (tempo_alvo_ms <= 0);
    tempo_inicio = std::chrono::steady_clock::now();
    nodes = 0;
    tempo_ultimo_reporte = 0;

    tt.nova_busca();

    for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
        killer_moves[i][0] = killer_moves[i][1] = Movimento();
        pv_length[i] = 0;
    }

    Movimento best_move_root = Movimento();
    int ultimo_score_completo = 0;

    // Iterative Deepening
    for (int depth = 1; depth <= profundidade_max; ++depth) {
        int score = 0;

        if (depth < 7) {
            score = alphabeta(tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
        }
        else {
            int delta = 40;
            int alpha = std::max(-INFINITO_LOCAL, ultimo_score_completo - delta);
            int beta = std::min(INFINITO_LOCAL, ultimo_score_completo + delta);

            while (true) {
                score = alphabeta(tab, depth, alpha, beta, 0, false);
                if (stop_flag->load()) break;

                if (score <= alpha) {
                    alpha = std::max(-INFINITO_LOCAL, alpha - delta * 2);
                    delta += delta;
                }
                else if (score >= beta) {
                    beta = std::min(INFINITO_LOCAL, beta + delta * 2);
                    delta += delta;
                }
                else {
                    break;
                }

                if (delta > 400) {
                    score = alphabeta(tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
                    break;
                }
            }
        }

        if (stop_flag->load() || verificar_parada()) {
            break;
        }

        if (pv_length[0] <= 0) {
            pv_length[0] = extrair_pv_da_tt(tab, depth);
        }

        ultimo_score_completo = score;

        if (pv_length[0] > 0) {
            best_move_root = pv_table[0][0];
        }
        else {
            const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
            if (e && e->melhor_lance.de != e->melhor_lance.para) best_move_root = e->melhor_lance;
        }

        long long tempo_gasto = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - tempo_inicio).count();
        long long nps = (tempo_gasto > 0) ? (nodes * 1000 / tempo_gasto) : 0;

        std::cout << "info depth " << depth
            << " score " << formatar_score_uci(ultimo_score_completo)
            << " nodes " << nodes
            << " nps " << nps
            << " time " << tempo_gasto
            << " pv ";
        for (int i = 0; i < pv_length[0]; ++i) std::cout << pv_table[0][i].to_uci_string() << " ";
        std::cout << std::endl;

        if (std::abs(ultimo_score_completo) > MATE_IN_MAX_PLY) {
            int dist = VALOR_MATE - std::abs(ultimo_score_completo);
            if (dist <= depth) break;
        }
    }

    // =========================================================================
    // TRAVA DE SEGURANÇA CONTRA LANCES ILEGAIS (Colisões de TT / Erros de Busca)
    // =========================================================================
    ListaMovimentosPilha lances_legais;
    GeradorMovimentos::gerar_movimentos(tab, lances_legais);

    bool lance_eh_legal = false;

    // 1. Verifica se o lance encontrado na raiz realmente é legal na posição atual
    if (best_move_root.de != best_move_root.para) {
        for (int i = 0; i < lances_legais.contador; ++i) {
            if (best_move_root == lances_legais.lances[i]) {
                lance_eh_legal = true;
                break;
            }
        }
    }

    // 2. Se for nulo ou ilegal (colisão na TT), tenta o lance gravado na TT, validando-o
    if (!lance_eh_legal) {
        std::cout << "info string DEBUG: Lance raiz " << best_move_root.to_uci_string() << " retornado pela busca era ILEGAL!\n";
        const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
        if (e && e->melhor_lance.de != e->melhor_lance.para) {
            for (int i = 0; i < lances_legais.contador; ++i) {
                if (e->melhor_lance == lances_legais.lances[i]) {
                    best_move_root = e->melhor_lance;
                    lance_eh_legal = true;
                    std::cout << "info string DEBUG: Recuperado lance legal da TT: " << best_move_root.to_uci_string() << "\n";
                    break;
                }
            }
        }
    }

    // 3. Fallback absoluto: se nada for válido, joga o primeiro lance legal da lista
    if (!lance_eh_legal && lances_legais.contador > 0) {
        best_move_root = lances_legais.lances[0];
    }

    // Auditoria final antes de enviar o bestmove
#ifndef NDEBUG
    Peca p_raiz = tab.get_peca_em(best_move_root.de);
    if (p_raiz == Peca::PecaNula || cor_da_peca(p_raiz) != tab.get_lado_a_jogar()) {
        std::cout << "info string ERRO CRITICO: Bestmove gerado (" << best_move_root.to_uci_string()
            << ") aponta para casa " << (int)to_u8(best_move_root.de)
            << " com peça inválida (" << (int)p_raiz << ")!\n";
    }
#endif

    std::cout << "bestmove " << best_move_root.to_uci_string() << std::endl;
}

int Busca::alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, int ply, bool cut_node) {
    if (ply >= MAX_PROFUNDIDADE_BUSCA) return Avaliacao::avaliar(tab);

    if ((nodes & 4095) == 0) {
        verificar_parada();
        auto agora = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(agora - tempo_inicio).count();
        if (ms > 1000 && ms - tempo_ultimo_reporte >= 1000 && ply == 0) {
            tempo_ultimo_reporte = ms;
            long long nps_real = (nodes * 1000) / (ms + 1);
            std::cout << "info nodes " << nodes
                << " nps " << nps_real
                << " hashfull " << tt.get_hashfull()
                << " time " << ms << std::endl;
        }
    }
    if (stop_flag->load()) return 0;

    pv_length[ply] = 0;

    if (ply > 0) {
        if (is_draw(tab, ply)) return CONTEMPT;
    }

    Bitboard key = tab.get_chave_zobrist();
    busca_stack[ply] = key;

    bool em_xeque = esta_em_xeque(tab);

    //if (em_xeque) profundidade++;
    if (em_xeque && ply < MAX_PROFUNDIDADE_BUSCA - 8) profundidade++;

    if (profundidade <= 0) return quiesce(tab, alfa, beta, ply);

    nodes++;

    // Consulta à TT
    const EntradaTT* tte = tt.ler(key);
    Movimento tt_move = Movimento();
    if (tte) {
        tt_move = tte->melhor_lance;
        if (ply > 0 && tte->profundidade >= profundidade) {
            int score_tt = score_from_tt(tte->pontuacao, ply);
            if (tte->flag == FlagTT::Exato) return score_tt;
            if (tte->flag == FlagTT::LimiteInferior && score_tt >= beta) return score_tt;
            if (tte->flag == FlagTT::LimiteSuperior && score_tt <= alfa) return score_tt;
        }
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

    bool is_pv = (beta - alfa > 1);

    // =========================================================
    // PODAS PRÉ-BUSCA SEGURAS
    // =========================================================
    if (!is_pv && !em_xeque && ply > 0) {
        stat_eval = obter_eval();

        // 1. REVERSE FUTILITY PRUNING (Margem segura, retorna beta)
        if (profundidade <= 3 && stat_eval - (100 * profundidade) >= beta) {
            return beta;
        }

        // 2. NULL MOVE PRUNING SEGURO (Evita zugzwang)
        if (profundidade >= 3 && stat_eval >= beta && tab.tem_pecas_nao_peao(tab.get_lado_a_jogar())) {
            int R = 3 + profundidade / 5;
            EstadoTabuleiro st_null;
            tab.fazer_lance_nulo(st_null);
            int score = -alphabeta(tab, profundidade - 1 - R, -beta, -beta + 1, ply + 1, !cut_node);
            tab.desfazer_lance_nulo(st_null);

            if (score >= beta) {
                return (score >= MATE_IN_MAX_PLY) ? beta : score;
            }
        }
    }

    // =========================================================
    // LOOP PRINCIPAL DE LANCES
    // =========================================================
    MovePicker picker(tab, tt_move, killer_moves[ply][0], killer_moves[ply][1], history_moves);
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

        // PODA: LATE MOVE PRUNING (Apenas d <= 3)
        if (!is_pv && !em_xeque && profundidade <= 3 && is_quiet) {
            int lmp_threshold = 4 + 3 * profundidade * profundidade;
            if (moves_searched >= lmp_threshold) {
                continue;
            }
        }

        // PODA: FUTILITY PRUNING NAS FOLHAS (d == 1)
        if (!is_pv && !em_xeque && profundidade == 1 && is_quiet && moves_searched > 0) {
            if (obter_eval() + 180 <= alfa) {
                continue;
            }
        }

        EstadoTabuleiro st = tab.fazer_movimento(m);
        moves_searched++;

        if (is_quiet && quiets_count < MAX_LANCES_POR_POSICAO) {
            quiets_searched[quiets_count++] = m;
        }

        int score;

        // 1. Pesquisa do Primeiro Lance (PV Search normal)
        if (moves_searched == 1) {
            score = -alphabeta(tab, profundidade - 1, -beta, -alfa, ply + 1, false);
        }
        else {
            // LMR (Late Move Reductions Modulado por Histórico)
            int reducao = 0;
            if (profundidade >= 3 && moves_searched > 2 && is_quiet && !em_xeque) {
                int d_idx = std::min(63, profundidade);
                int m_idx = std::min(63, moves_searched);
                reducao = LMR_TABLE[d_idx][m_idx];

                if (!is_pv) reducao++;

                // Modulação por Histórico: lances com bom histórico reduzem menos; lances fracos reduzem mais
                int hist_val = history_moves[to_u8(lado)][to_u8(m.de)][to_u8(m.para)];
                if (hist_val > 3000) reducao--;
                else if (hist_val < -2000) reducao++;

                reducao = std::clamp(reducao, 0, profundidade - 2);
            }

            // Pesquisa com redução e janela nula
            score = -alphabeta(tab, profundidade - 1 - reducao, -(alfa + 1), -alfa, ply + 1, true);

            // Re-pesquisa se superou alfa
            if (score > alfa && reducao > 0) {
                score = -alphabeta(tab, profundidade - 1, -(alfa + 1), -alfa, ply + 1, !cut_node);
            }

            // Re-pesquisa com janela aberta em nós PV
            if (score > alfa && score < beta) {
                score = -alphabeta(tab, profundidade - 1, -beta, -alfa, ply + 1, false);
            }
        }

        tab.desfazer_movimento(m, st);
        if (stop_flag->load()) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;

            if (score > alfa) {
                alfa = score;
                tt_flag = FlagTT::Exato;

                pv_table[ply][0] = m;
                int lances_a_copiar = 0;
                if (ply + 1 < MAX_PROFUNDIDADE_BUSCA) {
                    lances_a_copiar = pv_length[ply + 1];
                    if (lances_a_copiar >= MAX_PROFUNDIDADE_BUSCA - ply) {
                        lances_a_copiar = MAX_PROFUNDIDADE_BUSCA - ply - 1;
                    }
                    for (int j = 0; j < lances_a_copiar; ++j) {
                        pv_table[ply][j + 1] = pv_table[ply + 1][j];
                    }
                }
                pv_length[ply] = lances_a_copiar + 1;

                // BETA CUTOFF
                if (score >= beta) {
                    tt_flag = FlagTT::LimiteInferior;

                    if (is_quiet) {
                        if (killer_moves[ply][0] != m) {
                            killer_moves[ply][1] = killer_moves[ply][0];
                            killer_moves[ply][0] = m;
                        }

                        // Atualização de Histórico com Gravidade (History Gravity)
                        int bonus = profundidade * profundidade;
                        int& hist_entry = history_moves[to_u8(lado)][to_u8(m.de)][to_u8(m.para)];
                        hist_entry += bonus - hist_entry * std::abs(bonus) / 16384;

                        for (int i = 0; i < quiets_count - 1; ++i) {
                            const Movimento& qm = quiets_searched[i];
                            int& bad_hist = history_moves[to_u8(lado)][to_u8(qm.de)][to_u8(qm.para)];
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


int Busca::quiesce(Tabuleiro& tab, int alfa, int beta, int ply) {
    qsearch_chamadas.fetch_add(1, std::memory_order_relaxed);
    if (ply >= MAX_PROFUNDIDADE_BUSCA) {
        qsearch_estouros.fetch_add(1, std::memory_order_relaxed);
        if (esta_em_xeque(tab)) return -VALOR_MATE + ply;  // em xeque e sem ply = mate
        return Avaliacao::avaliar(tab);   // <-- ponto exato do estouro
    }
    if ((nodes & 2047) == 0) verificar_parada();
    if (stop_flag->load()) return 0;
    nodes++;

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

        int score = -quiesce(tab, -beta, -alfa, ply + 1);
        tab.desfazer_movimento(m, st);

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
    if (decorrido >= tempo_limite_ms) stop_flag->store(true);
    return stop_flag->load();
}

bool Busca::is_draw(const Tabuleiro& tab, int ply) const {
    if (tab.get_contador_regra50() >= 100) return true;
    if (tab.tem_material_insuficiente()) return true;

    Bitboard key = tab.get_chave_zobrist();

    for (int i = ply - 2; i >= 0; i -= 2) {
        if (busca_stack[i] == key) return true;
    }

    if (ptr_historico && !ptr_historico->empty()) {
        int hist_size = static_cast<int>(ptr_historico->size());
        int start = std::max(0, hist_size - tab.get_contador_regra50());

        int ocorrencias = 0;
        for (int i = hist_size - 2; i >= start; i -= 2) {
            if ((*ptr_historico)[i] == key) {
                ocorrencias++;
                if (ply > 0) return true;
                if (ocorrencias >= 2) return true;
            }
        }
    }

    return false;
}

int Busca::extrair_pv_da_tt(Tabuleiro& tab, int profundidade) {
    int count = 0;
    EstadoTabuleiro estados[MAX_PROFUNDIDADE_BUSCA];

    while (count < profundidade && count < MAX_PROFUNDIDADE_BUSCA) {
        const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
        if (!e || e->melhor_lance.de == e->melhor_lance.para) break;

        pv_table[0][count] = e->melhor_lance;
        estados[count] = tab.fazer_movimento(e->melhor_lance);
        count++;
    }

    for (int i = count - 1; i >= 0; --i) {
        tab.desfazer_movimento(pv_table[0][i], estados[i]);
    }

    return count;
}

Movimento Busca::obter_lance_tuning(Tabuleiro& tab, int profundidade_max) {
    std::atomic<bool> flag_dummy(false);
    this->stop_flag = &flag_dummy;
    this->busca_infinita = true;
    this->tempo_inicio = std::chrono::steady_clock::now();

    tt.nova_busca();
    nodes = 0;

    for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
        pv_length[i] = 0;
        killer_moves[i][0] = killer_moves[i][1] = Movimento();
    }

    if (profundidade_max <= 0) {
        alphabeta(tab, 0, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
    }
    else {
        alphabeta(tab, profundidade_max, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
    }

    Movimento melhor = Movimento();
    if (pv_length[0] > 0) {
        melhor = pv_table[0][0];
    }
    else {
        const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
        if (e && e->melhor_lance.de != e->melhor_lance.para) {
            melhor = e->melhor_lance;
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