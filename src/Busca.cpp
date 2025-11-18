#include "Busca.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include "BuscaAux.h"


#include <iostream>
#include <sstream>
#include <algorithm> // Para std::sort
#include <chrono>
#include <cmath>     // Para std::abs
#include <limits> // para std::numeric_limits<int>::max()

std::vector<Movimento> pv_Testes;
std::vector<Movimento> pv_local;

// Funções auxiliares (copiadas do seu código para garantir consistência)
static std::string reconstruir_pv(const std::vector<Movimento>& pv) {
    std::ostringstream os;
    for (const auto& mv : pv) os << mv.to_uci_string() << " ";
    return os.str();
}

static std::string formatar_score(int score) {
    std::ostringstream os;
    if (std::abs(score) > MATE_THRESHOLD) {
        int mate_in = (score > 0) ? (MATE_SCORE - score + 1) / 2 : -(MATE_SCORE + score - 1) / 2;
        os << "mate " << mate_in;
    }
    else { os << "cp " << score; }
    return os.str();
}


// --- Implementação da Classe Busca ---

Busca::Busca() : tt(64), nos_buscados(0), p_parar_busca(nullptr), busca_infinita(false) {}

// === Busca::procurar_melhor_lance (iterative deepening, imprime PV) ===
void Busca::procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms_param, std::atomic<bool>& parar) {
    bool original_tempo_infinito = (tempo_alvo_ms_param <= 0);
    this->busca_infinita = original_tempo_infinito;
    if (this->busca_infinita) this->tempo_alvo_ms = std::numeric_limits<int>::max();
    else this->tempo_alvo_ms = tempo_alvo_ms_param;

    bool short_time_mode = (!this->busca_infinita && tempo_alvo_ms_param < 1000);

    parar.store(false);
    this->p_parar_busca = &parar;

    this->tempo_inicio = std::chrono::steady_clock::now();
    this->nos_buscados = 0;

    tt.limpar();
    for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
        killer_moves[i][0] = Movimento();
        killer_moves[i][1] = Movimento();
    }

    Movimento best_global{};
    std::vector<Movimento> best_pv_global;

    for (int depth = 1; depth <= profundidade_max; ++depth) {
        std::vector<Movimento> pv_round;
        int score = alphabeta(tab, depth, -INFINITO, INFINITO, pv_round, 0);

        if (parar.load() && depth > 1) break;

        if (!pv_round.empty()) {
            best_global = pv_round[0];
            best_pv_global = pv_round;
        }

        auto agora = std::chrono::steady_clock::now();
        auto tempo_decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(agora - tempo_inicio).count();
        int nps = (tempo_decorrido > 0) ? (int)(nos_buscados * 1000 / tempo_decorrido) : 0;

        std::cout << "info depth " << depth
            << " score " << formatar_score(score)
            << " nodes " << nos_buscados
            << " nps " << nps
            << " time " << tempo_decorrido
            << " pv " << reconstruir_pv(best_pv_global)
            << std::endl;

        if (std::abs(score) > MATE_THRESHOLD) break;
        if (short_time_mode && depth >= 1) { parar.store(true); break; }
    }

    if (best_global == Movimento()) {
        ListaMovimentosPilha fallback;
        GeradorMovimentos::gerar_movimentos(tab, fallback);
        if (!fallback.empty()) best_global = fallback.lances[0];
    }

    std::cout << "bestmove " << best_global.to_uci_string() << std::endl;
    parar.store(true);
}
/*
// Substitua sua função alphabeta por esta
int Busca::alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, std::vector<Movimento>& pv_out, int ply) {
    pv_out.clear();
    nos_buscados++;

    // Verificação de parada (tempo ou comando "stop")
    if ((nos_buscados & 2047) == 0 && !busca_infinita) {
        if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - tempo_inicio).count() >= tempo_alvo_ms) {
            if (p_parar_busca) p_parar_busca->store(true);
        }
    }
    if (p_parar_busca && p_parar_busca->load()) return 0;

    Bitboard chave_atual = tab.get_chave_zobrist();

    // Leitura da TT
    const EntradaTT* entrada_tt = tt.ler(chave_atual);
    if (entrada_tt != nullptr && entrada_tt->profundidade >= profundidade) {
        int pontuacao_tt = entrada_tt->pontuacao;
        if (std::abs(pontuacao_tt) > MATE_THRESHOLD) {
            pontuacao_tt = (pontuacao_tt > 0) ? pontuacao_tt - ply : pontuacao_tt + ply;
        }
        if (entrada_tt->flag == FlagTT::Exato) {
            pv_out.push_back(entrada_tt->melhor_lance);
            return pontuacao_tt;
        }
        if (entrada_tt->flag == FlagTT::LimiteInferior && pontuacao_tt >= beta) return beta;
        if (entrada_tt->flag == FlagTT::LimiteSuperior && pontuacao_tt <= alfa) return alfa;
        if (entrada_tt->flag == FlagTT::LimiteInferior) alfa = std::max(alfa, pontuacao_tt);
        if (entrada_tt->flag == FlagTT::LimiteSuperior) beta = std::min(beta, pontuacao_tt);
    }

    if (profundidade == 0) {
        return quiesce(tab, alfa, beta, pv_out, ply);
    }

    ListaMovimentosPilha lista_lances;
    GeradorMovimentos::gerar_movimentos(tab, lista_lances);

    if (lista_lances.empty()) {
        if (tab.casa_esta_atacada(tab.get_casa_rei(tab.get_lado_a_jogar()), (tab.get_lado_a_jogar() == Cor::Branco ? Cor::Preto : Cor::Branco)))
            return -MATE_SCORE + ply;
        return 0;
    }

    // Ordenação de Movimentos com Loop de Pontuação
    int pontuacoes_lances[MAX_LANCES_POR_POSICAO] = { 0 };
    Movimento lance_hash = (entrada_tt != nullptr) ? entrada_tt->melhor_lance : Movimento();
    const int valores_pc[] = { 100, 320, 330, 500, 975, 0 };
    const Movimento& killer1 = killer_moves[ply][0];
    const Movimento& killer2 = killer_moves[ply][1];
    for (int i = 0; i < lista_lances.contador; ++i) {
        const Movimento& mv = lista_lances.lances[i];
        if (mv == lance_hash) pontuacoes_lances[i] = 100000;
        else if (mv.peca_capturada != TipoPeca::NUM_TIPOS) {
            Peca p = tab.get_peca_em(mv.de);
            pontuacoes_lances[i] = 80000 + (valores_pc[to_u8(mv.peca_capturada)] * 10 - valores_pc[to_u8(tipo_da_peca(p))]);
        }
        else if (mv == killer1) pontuacoes_lances[i] = 60000;
        else if (mv == killer2) pontuacoes_lances[i] = 50000;
    }

    FlagTT flag = FlagTT::LimiteSuperior;
    Movimento melhor_lance_local{};

    for (int i = 0; i < lista_lances.contador; ++i) {
        int melhor_indice = i;
        for (int j = i + 1; j < lista_lances.contador; ++j) {
            if (pontuacoes_lances[j] > pontuacoes_lances[melhor_indice]) melhor_indice = j;
        }
        std::swap(lista_lances.lances[i], lista_lances.lances[melhor_indice]);
        std::swap(pontuacoes_lances[i], pontuacoes_lances[melhor_indice]);

        const Movimento& mv = lista_lances.lances[i];

        std::vector<Movimento> pv_filhos;
        EstadoTabuleiro estado = tab.fazer_movimento(mv);

		pv_Testes.push_back(mv);

        int score = -alphabeta(tab, profundidade - 1, -beta, -alfa, pv_filhos, ply + 1);

		//std::cout << "Teste PV: " << reconstruir_pv(pv_Testes) << " Score: " << score << std::endl;

        //std::cout << "Filhos PV (Alphabeta): " << reconstruir_pv(pv_filhos) << " Score: " << score << std::endl;

		pv_Testes.clear();

        tab.desfazer_movimento(mv, estado);

        if (p_parar_busca && p_parar_busca->load()) return 0;

        if (score >= beta) {
            if (mv.peca_capturada == TipoPeca::NUM_TIPOS) {
                killer_moves[ply][1] = killer_moves[ply][0];
                killer_moves[ply][0] = mv;
            }
            pv_out.clear();
            pv_out.push_back(mv);
            pv_out.insert(pv_out.end(), pv_filhos.begin(), pv_filhos.end());
            tt.salvar(chave_atual, profundidade, beta, FlagTT::LimiteInferior, mv, ply);
            return beta;
        }

        if (score > alfa) {
            alfa = score;
            melhor_lance_local = mv;
            flag = FlagTT::Exato;

            // --- LÓGICA DE PV CORRIGIDA ---
            // Sempre que o alfa melhora, este é o nosso novo melhor caminho.
            pv_out.clear();
            pv_out.push_back(mv);
            pv_out.insert(pv_out.end(), pv_filhos.begin(), pv_filhos.end());
        }
    }

    tt.salvar(chave_atual, profundidade, alfa, flag, melhor_lance_local, ply);
    return alfa;
}
*/

int Busca::alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, std::vector<Movimento>& pv_out, int ply) {
    pv_out.clear();
    nos_buscados++;

    if ((nos_buscados & 2047) == 0 && !busca_infinita) {
        if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - tempo_inicio).count() >= tempo_alvo_ms) {
            if (p_parar_busca) p_parar_busca->store(true);
        }
    }
    if (p_parar_busca && p_parar_busca->load()) return 0;

    Bitboard chave_atual = tab.get_chave_zobrist();

    const EntradaTT* entrada_tt = tt.ler(chave_atual);
    if (entrada_tt != nullptr && entrada_tt->profundidade >= profundidade) {
        int pontuacao_tt = entrada_tt->pontuacao;
        if (std::abs(pontuacao_tt) > MATE_THRESHOLD) {
            pontuacao_tt = (pontuacao_tt > 0) ? pontuacao_tt - ply : pontuacao_tt + ply;
        }
        if (entrada_tt->flag == FlagTT::Exato) {
            pv_out.push_back(entrada_tt->melhor_lance);
            return pontuacao_tt;
        }
        if (entrada_tt->flag == FlagTT::LimiteInferior && pontuacao_tt >= beta) return beta;
        if (entrada_tt->flag == FlagTT::LimiteSuperior && pontuacao_tt <= alfa) return alfa;
        if (entrada_tt->flag == FlagTT::LimiteInferior) alfa = std::max(alfa, pontuacao_tt);
        if (entrada_tt->flag == FlagTT::LimiteSuperior) beta = std::min(beta, pontuacao_tt);
    }

    if (profundidade == 0) {
        return quiesce(tab, alfa, beta, pv_out, ply);
    }

    ListaMovimentosPilha lista_lances;
    GeradorMovimentos::gerar_movimentos(tab, lista_lances);

    if (lista_lances.empty()) {
        if (tab.casa_esta_atacada(tab.get_casa_rei(tab.get_lado_a_jogar()), (tab.get_lado_a_jogar() == Cor::Branco ? Cor::Preto : Cor::Branco)))
            return -MATE_SCORE + ply;
        return 0;
    }

    int pontuacoes_lances[MAX_LANCES_POR_POSICAO] = { 0 };
    Movimento lance_hash = (entrada_tt != nullptr) ? entrada_tt->melhor_lance : Movimento();
    const int valores_pc[] = { 100, 320, 330, 500, 975, 0 };
    const Movimento& killer1 = killer_moves[ply][0];
    const Movimento& killer2 = killer_moves[ply][1];
    for (int i = 0; i < lista_lances.contador; ++i) {
        const Movimento& mv = lista_lances.lances[i];
        if (mv == lance_hash) pontuacoes_lances[i] = 100000;
        else if (mv.peca_capturada != TipoPeca::NUM_TIPOS) {
            Peca p = tab.get_peca_em(mv.de);
            pontuacoes_lances[i] = 80000 + (valores_pc[to_u8(mv.peca_capturada)] * 10 - valores_pc[to_u8(tipo_da_peca(p))]);
        }
        else if (mv == killer1) pontuacoes_lances[i] = 60000;
        else if (mv == killer2) pontuacoes_lances[i] = 50000;
    }

    FlagTT flag = FlagTT::LimiteSuperior;
    Movimento melhor_lance_local{};
    int melhor_pontuacao = -MATE_SCORE;

    for (int i = 0; i < lista_lances.contador; ++i) {
        int melhor_indice = i;
        for (int j = i + 1; j < lista_lances.contador; ++j) {
            if (pontuacoes_lances[j] > pontuacoes_lances[melhor_indice]) melhor_indice = j;
        }
        std::swap(lista_lances.lances[i], lista_lances.lances[melhor_indice]);
        std::swap(pontuacoes_lances[i], pontuacoes_lances[melhor_indice]);

        const Movimento& mv = lista_lances.lances[i];

        std::vector<Movimento> pv_filhos;
        EstadoTabuleiro estado = tab.fazer_movimento(mv);
        int pontuacao = -alphabeta(tab, profundidade - 1, -beta, -alfa, pv_filhos, ply + 1);
        tab.desfazer_movimento(mv, estado);

        if (p_parar_busca && p_parar_busca->load()) return 0;

        if (pontuacao > melhor_pontuacao) {
            melhor_pontuacao = pontuacao;
            melhor_lance_local = mv;

            pv_out.clear();
            pv_out.push_back(mv);
            pv_out.insert(pv_out.end(), pv_filhos.begin(), pv_filhos.end());

            if (pontuacao >= beta) {
                if (mv.peca_capturada == TipoPeca::NUM_TIPOS) {
                    killer_moves[ply][1] = killer_moves[ply][0];
                    killer_moves[ply][0] = mv;
                }
                tt.salvar(chave_atual, profundidade, beta, FlagTT::LimiteInferior, mv, ply);
                return beta;
            }

            if (pontuacao > alfa) {
                alfa = pontuacao;
                flag = FlagTT::Exato;
            }
        }
    }

    tt.salvar(chave_atual, profundidade, alfa, flag, melhor_lance_local, ply);
    return alfa;
}

/*
int Busca::quiesce(Tabuleiro& tab, int alfa, int beta, std::vector<Movimento>& pv_out, int ply) {
    pv_out.clear();
    nos_buscados++;

    if (p_parar_busca && p_parar_busca->load()) return 0;

    const Cor nossa_cor = tab.get_lado_a_jogar();
    const Cor cor_rival = (nossa_cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
    const Casa casa_rei_nosso = tab.get_casa_rei(nossa_cor);
    const bool em_xeque = tab.casa_esta_atacada(casa_rei_nosso, cor_rival);

    int stand_pat_score = -MATE_SCORE;

    // Lógica de "Stand-Pat": afeta apenas o 'alfa' para a poda.
    if (!em_xeque) {
        int avaliacao_estatica = Avaliacao::avaliar(tab);
        stand_pat_score = (nossa_cor == Cor::Branco) ? avaliacao_estatica : -avaliacao_estatica;
        if (stand_pat_score >= beta) return beta;
        if (stand_pat_score > alfa) alfa = stand_pat_score;
    }

    MovePickerQuiesce picker(tab, em_xeque);
    Movimento mv;

    // --- SUA IDEIA IMPLEMENTADA LOCALMENTE ---
    // Variável para rastrear a pontuação da melhor *sequência de lances* (tática).
    // Ignora o stand-pat e começa do zero (ou do pior caso, se em xeque).
    int melhor_pontuacao_tatica = em_xeque ? -MATE_SCORE : stand_pat_score;
    // Vetor LOCAL para armazenar o PV associado a essa melhor linha tática.
    std::vector<Movimento> pv_melhor_linha_tatica;

    while (mv = picker.next_move(), mv.de != mv.para) {
        if (!em_xeque && (mv.flag & MovimentoFlag::Promocao) != MovimentoFlag::Promocao) {
            if (SEE::calcular_see(tab, mv) < 0) continue;
        }

        std::vector<Movimento> pv_filhos;
        EstadoTabuleiro estado = tab.fazer_movimento(mv);
        int pontuacao = -quiesce(tab, -beta, -alfa, pv_filhos, ply + 1);
        tab.desfazer_movimento(mv, estado);

        if (p_parar_busca && p_parar_busca->load()) return 0;

        // Passo 1: Rastrear a melhor LINHA TÁTICA.
        // Se a pontuação desta sequência for a melhor tática que já vimos, salvamos seu PV.
        if (pontuacao > melhor_pontuacao_tatica) {
            melhor_pontuacao_tatica = pontuacao;
            pv_melhor_linha_tatica.clear();
            pv_melhor_linha_tatica.push_back(mv);
            pv_melhor_linha_tatica.insert(pv_melhor_linha_tatica.end(), pv_filhos.begin(), pv_filhos.end());
        }

        // Passo 2: Usar a pontuação para a poda ALFA-BETA.
        if (pontuacao > alfa) {
            alfa = pontuacao;
            if (pontuacao >= beta) {
                // No corte beta, o PV da linha de refutação é o mais importante.
                pv_out = pv_melhor_linha_tatica;
                return beta;
            }
        }
    }

    if (em_xeque && pv_melhor_linha_tatica.empty()) {
        return -MATE_SCORE + ply;
    }

    // A MÁGICA FINAL: A função retorna 'alfa' para a busca, mas preenche 'pv_out'
    // com a melhor linha tática que encontrou, mesmo que a pontuação dessa linha
    // seja menor que o 'alfa' final (que pode ter vindo do stand-pat).
    pv_out = pv_melhor_linha_tatica;
    return alfa;
}
*/

int Busca::quiesce(Tabuleiro& tab, int alfa, int beta, std::vector<Movimento>& pv_out, int ply) {
    pv_out.clear();
    nos_buscados++;

    if (p_parar_busca && p_parar_busca->load()) return 0;

    const Cor nossa_cor = tab.get_lado_a_jogar();
    const Cor cor_rival = (nossa_cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
    const Casa casa_rei_nosso = tab.get_casa_rei(nossa_cor);
    const bool em_xeque = tab.casa_esta_atacada(casa_rei_nosso, cor_rival);

    int stand_pat_score = -MATE_SCORE;

    // Lógica de "Stand-Pat": afeta apenas o 'alfa' para a poda.
    if (!em_xeque) {
        int avaliacao_estatica = Avaliacao::avaliar(tab);
        stand_pat_score = (nossa_cor == Cor::Branco) ? avaliacao_estatica : -avaliacao_estatica;
        if (stand_pat_score >= beta) return beta;
        if (stand_pat_score > alfa) alfa = stand_pat_score;
    }

    MovePickerQuiesce picker(tab, em_xeque);
    Movimento mv;

    // --- SUA LÓGICA VENCEDORA IMPLEMENTADA DE FORMA SEGURA ---
    // A melhor pontuação encontrada entre os LANCES TÁTICOS, ignorando o stand-pat.
    // ESTA É A CORREÇÃO CRÍTICA: inicializar com o pior valor possível.
    int melhor_score_nos_lances = -MATE_SCORE;
    // O PV LOCAL associado à melhor linha tática.
    std::vector<Movimento> pv_local;

    while (mv = picker.next_move(), mv.de != mv.para) {
        if (!em_xeque && (mv.flag & MovimentoFlag::Promocao) != MovimentoFlag::Promocao) {
            if (SEE::calcular_see(tab, mv) < 0) continue;
        }

        std::vector<Movimento> pv_filhos;
        EstadoTabuleiro estado = tab.fazer_movimento(mv);
        int score = -quiesce(tab, -beta, -alfa, pv_filhos, ply + 1);
        tab.desfazer_movimento(mv, estado);

        if (p_parar_busca && p_parar_busca->load()) return 0;

        // ==========================================================
            // ===== INÍCIO DO BLOCO DE DEBUG =====
            // Espionando o que o motor pensa no nó crucial (após d4e5)
            // ply == 1 é o primeiro nível da quiescência, onde as Pretas respondem.
            if (ply == 1) {
                std::cout << "  [Debug Quiesce Ply=1] Resposta Preta: "
                    << mv.to_uci_string()
                    << " | Score Final da Linha (do ponto de vista das Brancas): " << score
                    << std::endl;
            }
        // ===== FIM DO BLOCO DE DEBUG =====
        // ==========================================================


        // --- ATUALIZAÇÃO SEPARADA (O CORAÇÃO DA SUA IDEIA) ---
        // 1. Atualiza o 'alfa' para a poda.
        if (score > alfa) {
            alfa = score;
        }

        // 2. Atualiza a melhor LINHA TÁTICA encontrada.
        // A condição `score > melhor_score_nos_lances` agora funciona porque
        // `melhor_score_nos_lances` começou em -MATE_SCORE.
        if (score > melhor_score_nos_lances) {
            melhor_score_nos_lances = score;
            pv_local.clear();
            pv_local.push_back(mv);
            pv_local.insert(pv_local.end(), pv_filhos.begin(), pv_filhos.end());
        }

        if (alfa >= beta) {
            pv_out = pv_local; // Retorna o PV da linha que causou o corte.
            return beta;
        }
    }

    if (em_xeque && pv_local.empty()) {
        return -MATE_SCORE + ply;
    }

    // No final, pv_out recebe a melhor linha tática encontrada.
    pv_out = pv_local;
    return alfa;
}
/*
// Substitua sua função quiesce por esta
int Busca::quiesce(Tabuleiro& tab, int alfa, int beta, std::vector<Movimento>& pv_out, int ply) {
    pv_out.clear();
    nos_buscados++;

    if ((nos_buscados & 2047) == 0 && !busca_infinita) {
        if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - tempo_inicio).count() >= tempo_alvo_ms) {
            if (p_parar_busca) p_parar_busca->store(true);
        }
    }
    if (p_parar_busca && p_parar_busca->load()) return 0;

    int stand_pat = Avaliacao::avaliar(tab) * (tab.get_lado_a_jogar() == Cor::Branco ? 1 : -1);

    if (stand_pat >= beta) {
        //std::cout << "Corte Beta em Quiesce com lance no pv_Testes " << reconstruir_pv(pv_Testes) << std::endl;
        return beta;
    }
    if (stand_pat > alfa) alfa = stand_pat;

    ListaMovimentosPilha lista_capturas;
    GeradorMovimentos::gerar_capturas(tab, lista_capturas);

    // Ordenação de capturas com Loop de Pontuação (MVV-LVA)
    int pontuacoes_lances[MAX_LANCES_POR_POSICAO] = { 0 };
    const int valores_pc[] = { 100, 320, 330, 500, 975, 0 };
    for (int i = 0; i < lista_capturas.contador; ++i) {
        Peca peca_movida = tab.get_peca_em(lista_capturas.lances[i].de);
        pontuacoes_lances[i] = valores_pc[to_u8(lista_capturas.lances[i].peca_capturada)] * 10 - valores_pc[to_u8(tipo_da_peca(peca_movida))];
    }

    for (int i = 0; i < lista_capturas.contador; ++i) {
        int melhor_indice = i;
        for (int j = i + 1; j < lista_capturas.contador; ++j) {
            if (pontuacoes_lances[j] > pontuacoes_lances[melhor_indice]) melhor_indice = j;
        }
        std::swap(lista_capturas.lances[i], lista_capturas.lances[melhor_indice]);
        std::swap(pontuacoes_lances[i], pontuacoes_lances[melhor_indice]);

        const Movimento& mv = lista_capturas.lances[i];

        EstadoTabuleiro estado = tab.fazer_movimento(mv);
        std::vector<Movimento> pv_filhos;

		pv_Testes.push_back(mv);
        
        int score = -quiesce(tab, -beta, -alfa, pv_filhos, ply + 1);

        std::cout << "Teste PV (Quiesce): " << reconstruir_pv(pv_Testes) << " Score: " << score << std::endl;

		//std::cout << "Filhos PV (Quiesce): " << reconstruir_pv(pv_filhos) << " Score: " << score << std::endl;

		pv_Testes.resize(ply);

        tab.desfazer_movimento(mv, estado);

        if (p_parar_busca && p_parar_busca->load()) return 0;

        if (score >= beta) {
			//std::cout << "Corte Beta em Quiesce com lance " << mv.to_uci_string() << " Score: " << score << std::endl;
            pv_out.clear();
            pv_out.push_back(mv);
            pv_out.insert(pv_out.end(), pv_filhos.begin(), pv_filhos.end());
            return beta;
        }
        if (score > alfa) {
            alfa = score;

            // --- LÓGICA DE PV CORRIGIDA ---
            pv_out.clear();
            pv_out.push_back(mv);
            pv_out.insert(pv_out.end(), pv_filhos.begin(), pv_filhos.end());
        }
    }

    return alfa;
}
*/

// Em Busca.cpp
/*
// [NOVO CÓDIGO - ADAPTADO DO STOCKFISH]
int Busca::quiesce(Tabuleiro& tab, int alfa, int beta, std::vector<Movimento>& pv_out, int ply) {
    pv_out.clear();
    nos_buscados++;

    if ((nos_buscados & 2047) == 0 && !busca_infinita) {
        if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - tempo_inicio).count() >= tempo_alvo_ms) {
            if (p_parar_busca) p_parar_busca->store(true);
        }
    }
    if (p_parar_busca && p_parar_busca->load()) return 0;

    const Cor nossa_cor = tab.get_lado_a_jogar();
    const Cor cor_rival = (nossa_cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
    const Casa casa_rei_nosso = tab.get_casa_rei(nossa_cor);
    const bool em_xeque = tab.casa_esta_atacada(casa_rei_nosso, cor_rival);

    int melhor_pontuacao;

    if (!em_xeque) {
        int avaliacao_estatica = Avaliacao::avaliar(tab);
        melhor_pontuacao = (nossa_cor == Cor::Branco) ? avaliacao_estatica : -avaliacao_estatica;

        if (melhor_pontuacao >= beta) {
            return beta;
        }
        if (melhor_pontuacao > alfa) {
            alfa = melhor_pontuacao;
        }
    }
    else {
        melhor_pontuacao = -MATE_SCORE;
    }

    MovePickerQuiesce picker(tab, em_xeque);
    Movimento mv;
    

    // Usamos mv.de != mv.para como uma verificação rápida para um movimento não nulo.
    // O construtor padrão de Movimento tem de == para.
    while (mv = picker.next_move(), mv.de != mv.para) {

        // A poda por SEE só se aplica a capturas e não deve ser feita em xeque (onde precisamos checar todas as evasões).
        if (!em_xeque && (mv.flag & MovimentoFlag::Promocao) != MovimentoFlag::Promocao) {
            if (SEE::calcular_see(tab, mv) < 0) {
                continue;
            }
        }

        EstadoTabuleiro estado = tab.fazer_movimento(mv);
        std::vector<Movimento> pv_filhos;

        pv_Testes.push_back(mv);        

        int pontuacao = -quiesce(tab, -beta, -alfa, pv_filhos, ply + 1);

        std::cout << "Teste PV (Quiesce): " << reconstruir_pv(pv_Testes) << " Score: " << pontuacao << std::endl;

        pv_Testes.resize(ply);

        tab.desfazer_movimento(mv, estado);

        if (p_parar_busca && p_parar_busca->load()) return 0;

        if (pontuacao > melhor_pontuacao) {
            melhor_pontuacao = pontuacao;

            if (pontuacao >= beta) {
                pv_out.clear();
                pv_out.push_back(mv);
                pv_out.insert(pv_out.end(), pv_filhos.begin(), pv_filhos.end());
                //std::cout << "beta (quiesce) " << reconstruir_pv(pv_out) << " Score: " << pontuacao << std::endl;
                pv_local.clear();
                pv_local = pv_Testes;
                pv_local.resize(ply);
                std::cout << "pv_local (quiesce) " << reconstruir_pv(pv_local) << " Score: " << pontuacao << std::endl;
                return beta;
            }

            if (pontuacao > alfa) {
                alfa = pontuacao;
                pv_out.clear();
                pv_out.push_back(mv);
                pv_out.insert(pv_out.end(), pv_filhos.begin(), pv_filhos.end());
                //std::cout << "alfa (quiesce) " << reconstruir_pv(pv_out) << " Score: " << pontuacao << std::endl;
                pv_local.clear();
                pv_local = pv_Testes;
                pv_local.resize(ply);
                std::cout << "pv_local (quiesce) " << reconstruir_pv(pv_local) << " Score: " << pontuacao << std::endl;
            }
           
            
            
        }
    }

    if (pv_out.empty()) {
        std::cout << "pv_local (quiesce) " << reconstruir_pv(pv_local) << std::endl;
        pv_out = pv_local;
    }

    if (em_xeque && melhor_pontuacao == -MATE_SCORE) {
        return -MATE_SCORE + ply;
    }

    return alfa;
}
*/
// === Ajuste em Busca::alphabeta: chama quiesce quando profundidade == 0 ===

// Substitua o bloco que tratava profundidade == 0 por este:
// if (profundidade == 0) {
//     int score = Avaliacao::avaliar(tab);
//     return (tab.get_lado_a_jogar() == Cor::Branco) ? score : -score;
// }
//
// por:

/*
    if (profundidade == 0) {
        // chame quiesce em vez de avaliação direta
        return quiesce(tab, alfa, beta, ply);
    }
*/

// Nota: no seu arquivo .cpp, aplique a substituição acima exatamente no lugar onde
// a verificação de profundidade == 0 ocorria. A versão completa de alphabeta
// (que você já me mostrou) deve agora invocar quiesce conforme mostrado.
