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

std::chrono::steady_clock::time_point ultimo_reporte_uci;
constexpr int CONTEMPT = 1; // era 25 centipawns (ajustável)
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
    // CONSTRUTOR 1: Busca Normal (Alpha-Beta) - Agora exige o 5º argumento (histórico)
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

    // CONSTRUTOR 2: Busca Quiescente (Quiesce) - Permanece com 2 argumentos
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

    // Função que o seu código usa para pegar o próximo lance ordenado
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

    // Score para Alpha-Beta (Com TT, Killers e Histórico)
    int calcular_score(const Movimento& m, const Tabuleiro& tab, const Movimento& tt_move,
        const Movimento& k1, const Movimento& k2, const int hist_lado[64][64]) {
        if (tt_move.de != tt_move.para && m == tt_move) return 10000000;
        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab.get_peca_em(m.de)));
            return 8000000 + (vitima * 10) - agressor;
        }
        if (k1.de != k1.para && m == k1) return 7000000;
        if (k2.de != k2.para && m == k2) return 6000000;
        // Lances quietos agora são ordenados pelo histórico acumulado
        return hist_lado[to_u8(m.de)][to_u8(m.para)];
    }

    // Score para Quiesce (Focado apenas em MVV-LVA)
    int calcular_score_quiesce(const Movimento& m, const Tabuleiro& tab) {
        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab.get_peca_em(m.de)));
            return 100000 + (vitima * 10) - agressor;
        }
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
    int ultimo_score_completo = 0; // Variável para armazenar apenas scores de profundidades finalizadas

    // Iterative Deepening
    for (int depth = 1; depth <= profundidade_max; ++depth) {

        // 1. Realiza a busca
        int score = alphabeta(tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false);

        // 2. VERIFICAÇÃO CRÍTICA: Se a busca foi interrompida DURANTE o alphabeta,
        // nós ignoramos o 'score' e a 'pv' desta iteração pois eles são lixo (0.00).
        if (stop_flag->load() || verificar_parada()) {
            break;
        }

        // Tenta pegar a PV da tabela PV normal
        if (pv_length[0] <= 0) {
            // Se a PV normal falhou (TT Hit), tentamos reconstruir via TT
            pv_length[0] = extrair_pv_da_tt(tab, depth);
        }

        // 3. Se chegou aqui, a profundidade foi concluída com sucesso.
        ultimo_score_completo = score;

        if (pv_length[0] > 0) {
            best_move_root = pv_table[0][0];
        }
        else {
            const EntradaTT* e = tt.ler(tab.get_chave_zobrist());
            if (e && e->melhor_lance.de != e->melhor_lance.para) best_move_root = e->melhor_lance;
        }

        long long tempo_gasto = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - tempo_inicio).count();
        long long nps = (tempo_gasto > 0) ? (nodes * 1000 / tempo_gasto) : 0;

        // 4. Imprime a info UCI apenas para profundidades COMPLETAS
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

    // 5. Fallback: se por algum motivo não temos um lance (parada imediata no depth 1)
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
int Busca::alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, int ply, bool cut_node) {
    if (ply >= MAX_PROFUNDIDADE_BUSCA) return Avaliacao::avaliar(tab);

    // --- [ITEM 3] COMUNICAÇÃO UCI INTELIGENTE (Sem travar o motor) ---
    if ((nodes & 4095) == 0) {
        verificar_parada();

        auto agora = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(agora - tempo_inicio).count();

        // Só imprime se passou mais de 1000ms DESDE O INÍCIO 
        // E se passaram pelo menos 1000ms DESDE O ÚLTIMO REPORTE
        if (ms > 1000 && ms - tempo_ultimo_reporte >= 1000 && ply == 0) {
            tempo_ultimo_reporte = ms; // Atualiza o cronômetro do reporte
            long long nps_real = (nodes * 1000) / (ms + 1);

            // Agora o info sai completo e o GUI (Arena/ChessBase) não engasga
            std::cout << "info nodes " << nodes
                << " nps " << nps_real
                << " hashfull " << tt.get_hashfull()
                << " time " << ms << std::endl;
        }
    }
    if (stop_flag->load()) return 0;

    pv_length[ply] = 0;
    nodes++;

	Bitboard key = tab.get_chave_zobrist(); //chave Zobrist pra TT e detecção de repetição
	busca_stack[ply] = key;// salva na pilha de busca pra detecção de repetição

    if (is_draw(tab, ply)) return CONTEMPT;

    bool em_xeque = esta_em_xeque(tab);
    if (em_xeque) profundidade++;

    if (profundidade <= 0) return quiesce(tab, alfa, beta, ply);

    // Tabela de Transposição
    //Bitboard key = tab.get_chave_zobrist();
    const EntradaTT* tte = tt.ler(key);
    Movimento tt_move = Movimento();
    if (tte){
        tt_move = tte->melhor_lance;
        if (tte->profundidade >= profundidade) {
            int score_tt = score_from_tt(tte->pontuacao, ply);
            if (tte->flag == FlagTT::Exato) return score_tt;
            if (tte->flag == FlagTT::LimiteInferior && score_tt >= beta) return score_tt;
            if (tte->flag == FlagTT::LimiteSuperior && score_tt <= alfa) return score_tt;
        }
    }

    // [NMP] Null Move Pruning Seguro
    // Adicionamos a trava: (int)_mm_popcnt_u64(tab.get_ocupadas()) > 5
    // Isso impede o motor de "pular a vez" em finais com poucas peças, evitando a cegueira de mate
    if (!em_xeque && profundidade >= 3 && ply > 0 && (int)_mm_popcnt_u64(tab.get_ocupadas()) > 5 && Avaliacao::avaliar(tab) >= beta) {
        int R = 3 + profundidade / 6;
        EstadoTabuleiro st_null;
        tab.fazer_lance_nulo(st_null);
        int score = -alphabeta(tab, profundidade - 1 - R, -beta, -beta + 1, ply + 1, true);
        tab.desfazer_lance_nulo(st_null);
        if (score >= beta) return (score >= MATE_IN_MAX_PLY) ? beta : score;
    }

    // MovePicker
    MovePicker picker(tab, tt_move, killer_moves[ply][0], killer_moves[ply][1], history_moves);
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

        int score;

        // --- PVS + LMR AGRESSIVO ---
        if (moves_searched == 1) {
            score = -alphabeta(tab, profundidade - 1, -beta, -alfa, ply + 1, false);
        }
        else {
            // LMR: Reduz profundidade de lances quietos no final da lista

            if (profundidade >= 3 && moves_searched > 3 && m.peca_capturada == TipoPeca::NUM_TIPOS && !esta_em_xeque(tab)) {
                // Redução baseada na profundidade e no número de lances já testados
                int reducao = 1 + (profundidade / 4) + (moves_searched / 10);
                if (reducao >= profundidade) reducao = profundidade - 1;

                score = -alphabeta(tab, profundidade - 1 - reducao, -(alfa + 1), -alfa, ply + 1, true);
            }
            else {
                score = alfa + 1;
            }

            if (score > alfa) {
                // Re-pesquisa Janela Nula
                score = -alphabeta(tab, profundidade - 1, -(alfa + 1), -alfa, ply + 1, true);
                if (score > alfa && score < beta) {
                    score = -alphabeta(tab, profundidade - 1, -beta, -alfa, ply + 1, false);
                }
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
                // Calculamos quantos lances podemos copiar com segurança
                int lances_a_copiar = 0;
                if (ply + 1 < MAX_PROFUNDIDADE_BUSCA) {
                    lances_a_copiar = pv_length[ply + 1];
                    // Garante que não vamos estourar a largura da linha da pv_table
                    if (lances_a_copiar >= MAX_PROFUNDIDADE_BUSCA - ply) {
                        lances_a_copiar = MAX_PROFUNDIDADE_BUSCA - ply - 1;
                    }

                    for (int j = 0; j < lances_a_copiar; ++j) {
                        pv_table[ply][j + 1] = pv_table[ply + 1][j];
                    }
                }
                pv_length[ply] = lances_a_copiar + 1;
                // -------------------------

                if (score >= beta) {
                    // Atualiza Killers e Histórico para melhorar ordenação futura
                    if (m.peca_capturada == TipoPeca::NUM_TIPOS) {
                        killer_moves[ply][1] = killer_moves[ply][0];
                        killer_moves[ply][0] = m;
                        // Aumenta o valor histórico deste lance
                        history_moves[to_u8(tab.get_lado_a_jogar())][to_u8(m.de)][to_u8(m.para)] += profundidade * profundidade;
                    }                    
                    tt.salvar(key, profundidade, score_to_tt(beta, ply), FlagTT::LimiteInferior, m, ply);
                    return beta;
                }
            }
        }
    }

    if (moves_searched == 0) return em_xeque ? (-VALOR_MATE + ply) : 0;
    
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
    // 1. Regra dos 50 lances
    if (tab.get_contador_regra50() >= 100) return true;

    // 2. Material Insuficiente
    if (tab.tem_material_insuficiente()) return true;

    Bitboard key = tab.get_chave_zobrist();

    // 3. DETECÇÃO DE CICLOS (Dentro da árvore de busca)
    // Verificamos se a posição atual já apareceu em algum "ply" anterior 
    // deste mesmo ramo. Começamos de ply-2 pois ply-1 é o lance do adversário.
    for (int i = ply - 2; i >= 0; i -= 2) {
        if (busca_stack[i] == key) return true;
    }

    // 4. HISTÓRICO REAL DA PARTIDA
    if (ptr_historico && !ptr_historico->empty()) {
        int hist_size = static_cast<int>(ptr_historico->size());
        int start = (std::max)(0, hist_size - tab.get_contador_regra50());

        int ocorrencias = 0;
        for (int i = hist_size - 2; i >= start; i -= 2) {
            if ((*ptr_historico)[i] == key) {
                ocorrencias++;

                // Lógica de Otimização:
                // Se estamos no meio da busca (ply > 0) e a posição já ocorreu
                // no passado da partida, tratamos como empate imediatamente 
                // para evitar que o motor fique "andando em círculos" entre
                // o passado e o futuro.
                if (ply > 0) return true;

                // Na raiz (ply == 0), só é empate se já aconteceu 2 vezes antes 
                // (esta seria a 3ª ocorrência real no tabuleiro).
                if (ocorrencias >= 2) return true;
            }
        }
    }

    return false;
}

int Busca::extrair_pv_da_tt(Tabuleiro& tab, int profundidade) {
    int count = 0;
    EstadoTabuleiro estados[MAX_PROFUNDIDADE_BUSCA]; // Pilha para guardar os estados

    while (count < profundidade && count < MAX_PROFUNDIDADE_BUSCA) {
        const EntradaTT* e = tt.ler(tab.get_chave_zobrist());

        // Se não tem lance na TT ou o lance é inválido, paramos
        if (!e || e->melhor_lance.de == e->melhor_lance.para) break;

        // Salva o lance na tabela PV
        pv_table[0][count] = e->melhor_lance;

        // Faz o movimento e guarda o estado retornado para poder desfazer depois
        estados[count] = tab.fazer_movimento(e->melhor_lance);

        count++;
    }

    // Desfaz os lances na ordem inversa (do último para o primeiro)
    for (int i = count - 1; i >= 0; --i) {
        tab.desfazer_movimento(pv_table[0][i], estados[i]);
    }

    return count;
}

/*
bool Busca::is_draw(const Tabuleiro& tab, int ply) const {
    if (tab.get_contador_regra50() >= 100) return true;
    if (tab.tem_material_insuficiente()) return true;

    if (ptr_historico && !ptr_historico->empty()) {
        Bitboard key = tab.get_chave_zobrist();
        int hist_size = static_cast<int>(ptr_historico->size());
        int start = (std::max)(0, hist_size - tab.get_contador_regra50());

        int ocorrencias = 0;
        // Percorremos o histórico
        for (int i = hist_size - 2; i >= start; i -= 2) {
            if ((*ptr_historico)[i] == key) {
                ocorrencias++;

                // --- A LÓGICA MESTRA ---

                // Se estamos na raiz da busca (ply == 0) e já aconteceu 1 vez antes, 
                // não é empate ainda (será a 2ª vez).
                // Mas se estamos dentro da busca (ply > 0), retornamos empate para
                // evitar que o motor fique calculando em círculos.
                if (ply > 0) return true;

                // Se já aconteceu 2 vezes no passado, a próxima (esta) é a 3ª. Empate real!
                if (ocorrencias >= 2) return true;
            }
        }
    }
    return false;
}
*/

/*
bool Busca::is_draw(const Tabuleiro& tab, int ply) const {
    // 1. Regra dos 50 lances (100 meio-lances)
    if (tab.get_contador_regra50() >= 100) return true;

    // 2. Material Insuficiente (A nova função)
    if (tab.tem_material_insuficiente()) return true;

    // 3. Repetição de lances
    if (ptr_historico && !ptr_historico->empty()) {
        Bitboard key = tab.get_chave_zobrist();
        int hist_size = static_cast<int>(ptr_historico->size());

        // Verificamos a partir do último lance que resetou a regra de 50 (peão ou captura)
        int start = (std::max)(0, hist_size - tab.get_contador_regra50());

        // Saltamos de 2 em 2 para verificar apenas posições onde era a vez do mesmo jogador
        for (int i = hist_size - 2; i >= start; i -= 2) {
            if ((*ptr_historico)[i] == key) return true;
        }
    }
    return false;
}
*/
/*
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
*/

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