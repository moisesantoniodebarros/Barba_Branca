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
// 1. HELPERS E CONSTANTES
// =========================================================

constexpr int VALOR_MATE = 30000;
constexpr int MATE_IN_MAX_PLY = VALOR_MATE - MAX_PROFUNDIDADE_BUSCA;
constexpr int INFINITO_LOCAL = 32000;

const int VALOR_PECA_SEE[6] = { 100, 320, 330, 500, 900, 20000 };

static inline Cor lado_oposto(Cor c) {
    return (c == Cor::Branco) ? Cor::Preto : Cor::Branco;
}

// Verifica xeque usando a função existente no tabuleiro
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

// Helper para formatar score UCI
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
// 3. MOVE PICKER
// =========================================================

struct ScoredMove {
    Movimento mov;
    int score;
};

class MovePicker {
public:
    // Construtor Busca Normal
    MovePicker(const Tabuleiro& tab, Movimento tt_move, Movimento killer1, Movimento killer2)
        : current_index(0)
    {
        GeradorMovimentos::gerar_movimentos(tab, lista_raw);
        count = lista_raw.contador;
        for (int i = 0; i < count; ++i) {
            moves[i].mov = lista_raw.lances[i];
            moves[i].score = calcular_score(moves[i].mov, tab, tt_move, killer1, killer2);
        }
    }

    // Construtor Busca Quiescente (MODIFICADO)
    // Se estiver em xeque, gera TUDO. Se não, só capturas.
    MovePicker(const Tabuleiro& tab, bool em_xeque)
        : current_index(0)
    {
        if (em_xeque) {
            GeradorMovimentos::gerar_movimentos(tab, lista_raw); // Gera evasões
        }
        else {
            GeradorMovimentos::gerar_capturas(tab, lista_raw);   // Só capturas
        }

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
            if (moves[i].score > moves[best_idx].score) {
                best_idx = i;
            }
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

    int calcular_score(const Movimento& m, const Tabuleiro& tab, const Movimento& tt_move, const Movimento& k1, const Movimento& k2) {
        if (tt_move.de != tt_move.para && m == tt_move) return 2000000;
        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab.get_peca_em(m.de)));
            return 100000 + (vitima * 10) - agressor;
        }
        if (k1.de != k1.para && m == k1) return 900000;
        if (k2.de != k2.para && m == k2) return 800000;
        if ((m.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum) return get_val(m.peca_promocao) + 20000;
        return 0;
    }

    int calcular_score_quiesce(const Movimento& m, const Tabuleiro& tab) {
        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab.get_peca_em(m.de)));
            return 100000 + (vitima * 10) - agressor;
        }
        // Se for evasão quieta (quando em xeque), damos prioridade baixa
        return 0;
    }
};

// =========================================================
// 4. IMPLEMENTAÇÃO DA BUSCA
// =========================================================

Busca::Busca()
    : tt(64), nodes(0), stop_flag(nullptr), busca_infinita(false), ptr_historico(nullptr)
{
    limpar_memoria();
}

void Busca::limpar_memoria() {
    tt.limpar();
    memset(history_moves, 0, sizeof(history_moves));
    for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
        killer_moves[i][0] = killer_moves[i][1] = Movimento();
        pv_length[i] = 0;
    }
}

void Busca::procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms, std::atomic<bool>& parar, const std::vector<Bitboard>& historico) {
    stop_flag = &parar;
    stop_flag->store(false);
    ptr_historico = &historico;

    tempo_limite_ms = tempo_alvo_ms;
    busca_infinita = (tempo_alvo_ms <= 0);
    tempo_inicio = std::chrono::steady_clock::now();
    nodes = 0;

    tt.nova_busca();

    for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
        killer_moves[i][0] = Movimento();
        killer_moves[i][1] = Movimento();
        pv_length[i] = 0;
    }

    Movimento best_move_root = Movimento();

    // Iterative Deepening
    for (int depth = 1; depth <= profundidade_max; ++depth) {
        int score = alphabeta(tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
        if (verificar_parada()) break;

        if (pv_length[0] > 0) {
            best_move_root = pv_table[0][0];
        }
        else {
            const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
            if (e && e->melhor_lance.de != e->melhor_lance.para) best_move_root = e->melhor_lance;
        }

        long long tempo_gasto = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - tempo_inicio).count();
        long long nps = (tempo_gasto > 0) ? (nodes * 1000 / tempo_gasto) : 0;

        std::cout << "info depth " << depth
            << " score " << formatar_score_uci(score)
            << " nodes " << nodes
            << " nps " << nps
            << " time " << tempo_gasto
            << " pv ";
        for (int i = 0; i < pv_length[0]; ++i) std::cout << pv_table[0][i].to_uci_string() << " ";
        std::cout << std::endl;

        // Se encontrou mate, verifica se é um mate "válido" para a profundidade atual
        // Isso evita parar prematuramente em mates "fake" do horizonte
        if (std::abs(score) > MATE_IN_MAX_PLY) {
            int dist = VALOR_MATE - std::abs(score);
            // Só para se o mate for iminente (dentro do horizonte pesquisado)
            if (dist <= depth) break;
        }
    }

    if (best_move_root.de == best_move_root.para) {
        ListaMovimentosPilha l;
        GeradorMovimentos::gerar_movimentos(tab, l);
        if (l.contador > 0) best_move_root = l.lances[0];
    }
    std::cout << "bestmove " << best_move_root.to_uci_string() << std::endl;
}

int Busca::alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, int ply, bool cut_node) {
    if (ply >= MAX_PROFUNDIDADE_BUSCA) return Avaliacao::avaliar(tab);
    if ((nodes & 2047) == 0) verificar_parada();
    if (stop_flag->load()) return 0;

    pv_length[ply] = 0;
    nodes++;

    if (is_draw(tab, ply)) return 0;

    bool em_xeque = esta_em_xeque(tab);
    if (em_xeque) profundidade++;

    if (profundidade <= 0) {
        return quiesce(tab, alfa, beta, ply);
    }

    Bitboard key = tab.get_chave_zobrist();
    const EntradaTT* tte = tt.ler(key);
    Movimento tt_move = Movimento();

    if (tte) {
        tt_move = tte->melhor_lance;
        if (tte->profundidade >= profundidade) {
            int score_tt = score_from_tt(tte->pontuacao, ply);
            if (tte->flag == FlagTT::Exato) return score_tt;
            if (tte->flag == FlagTT::LimiteInferior && score_tt >= beta) return score_tt;
            if (tte->flag == FlagTT::LimiteSuperior && score_tt <= alfa) return score_tt;
        }
    }

    MovePicker picker(tab, tt_move, killer_moves[ply][0], killer_moves[ply][1]);
    Movimento m;
    int moves_searched = 0;
    int best_score = -INFINITO_LOCAL;
    Movimento best_move = Movimento();
    FlagTT tt_flag = FlagTT::LimiteSuperior;

    while (true) {
        m = picker.next();
        if (m.de == m.para) break;

        EstadoTabuleiro st = tab.fazer_movimento(m);
        moves_searched++;

        int score = -alphabeta(tab, profundidade - 1, -beta, -alfa, ply + 1, !cut_node);

        tab.desfazer_movimento(m, st);
        if (stop_flag->load()) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;
            if (score > alfa) {
                alfa = score;
                tt_flag = FlagTT::Exato;
                pv_table[ply][0] = m;
                for (int j = 0; j < pv_length[ply + 1]; ++j)
                    pv_table[ply][j + 1] = pv_table[ply + 1][j];
                pv_length[ply] = pv_length[ply + 1] + 1;

                if (score >= beta) {
                    if (m.peca_capturada == TipoPeca::NUM_TIPOS) {
                        killer_moves[ply][1] = killer_moves[ply][0];
                        killer_moves[ply][0] = m;
                    }
                    tt.salvar(key, profundidade, score_to_tt(beta, ply), FlagTT::LimiteInferior, m, ply);
                    return beta;
                }
            }
        }
    }

    if (moves_searched == 0) {
        if (em_xeque) return -VALOR_MATE + ply;
        return 0;
    }

    tt.salvar(key, profundidade, score_to_tt(best_score, ply), tt_flag, best_move, ply);
    return alfa;
}

int Busca::quiesce(Tabuleiro& tab, int alfa, int beta, int ply) {
    if ((nodes & 2047) == 0) verificar_parada();
    if (stop_flag->load()) return 0;
    nodes++;

    // Verifica xeque na Quiesce (Crucial para não ter cegueira tática)
    bool em_xeque = esta_em_xeque(tab);

    // Se NÃO estiver em xeque, podemos usar Stand-Pat
    if (!em_xeque) {
        int stand_pat = Avaliacao::avaliar(tab);
        if (ply >= MAX_PROFUNDIDADE_BUSCA) return stand_pat;
        if (stand_pat >= beta) return beta;
        if (stand_pat > alfa) alfa = stand_pat;
    }

    // MovePicker configurado com flag de xeque
    MovePicker picker(tab, em_xeque);
    Movimento m;
    int moves_searched = 0;

    while (true) {
        m = picker.next();
        if (m.de == m.para) break;

        // Poda SEE apenas se NÃO estivermos em xeque (segurança)
        if (!em_xeque && SEE_Local::calcular(tab, m) < 0) continue;

        EstadoTabuleiro st = tab.fazer_movimento(m);
        moves_searched++;

        int score = -quiesce(tab, -beta, -alfa, ply + 1);
        tab.desfazer_movimento(m, st);

        if (score >= beta) return beta;
        if (score > alfa) alfa = score;
    }

    // Tratamento de Mate na Quiesce (Se estava em xeque e não achou lances)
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
    if (ptr_historico && !ptr_historico->empty()) {
        Bitboard key = tab.get_chave_zobrist();
        int hist_size = static_cast<int>(ptr_historico->size());
        int start = (std::max)(0, hist_size - tab.get_contador_regra50());
        for (int i = hist_size - 2; i >= start; i -= 2) {
            if ((*ptr_historico)[i] == key) return true;
        }
    }
    return false;
}

Movimento Busca::obter_lance_tuning(Tabuleiro& tab, int profundidade_max) {
    // 1. Configuração de Segurança (Evita Crash de nullptr)
    std::atomic<bool> flag_dummy(false);
    this->stop_flag = &flag_dummy;
    this->busca_infinita = true;
    this->tempo_inicio = std::chrono::steady_clock::now();

    // 2. Limpeza para nova busca
    tt.nova_busca();
    nodes = 0;

    // Zera PV e Killers
    for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
        pv_length[i] = 0;
        killer_moves[i][0] = killer_moves[i][1] = Movimento();
    }

    // 3. Execução da Busca
    int score;

    // Se o tuning pedir profundidade 0, rodamos APENAS a Quiesce (só capturas boas)
    if (profundidade_max <= 0) {
        // Quiesce retorna o score, mas precisamos extrair o movimento.
        // Como a função quiesce original não preenche pv_table na raiz de forma garantida
        // para extração externa sem um wrapper, chamamos alphabeta com depth 0 
        // que cai no if(depth<=0) -> quiesce, mas gerencia melhor o fluxo.
        score = alphabeta(tab, 0, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
    }
    else {
        // Busca Normal (AlphaBeta -> Quiesce nas folhas)
        score = alphabeta(tab, profundidade_max, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);
    }

    // 4. Recuperação do Melhor Lance
    Movimento melhor = Movimento();

    // Tenta pegar da Variação Principal (PV) - Fonte mais confiável
    if (pv_length[0] > 0) {
        melhor = pv_table[0][0];
    }
    // Se falhar, tenta da Tabela de Transposição
    else {
        const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
        if (e && e->melhor_lance.de != e->melhor_lance.para) {
            melhor = e->melhor_lance;
        }
    }

    // 5. Fallback de Segurança (Se não achou nada, gera qualquer legal)
    if (melhor.de == melhor.para) {
        ListaMovimentosPilha l;
        GeradorMovimentos::gerar_movimentos(tab, l);
        if (l.contador > 0) melhor = l.lances[0];
    }

    // 6. Limpeza do ponteiro (Essencial!)
    this->stop_flag = nullptr;

    return melhor;
}