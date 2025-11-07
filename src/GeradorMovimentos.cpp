#include "GeradorMovimentos.h"
#include <intrin.h> // Essencial para a função _BitScanForward64 no MSVC
#include "ataques.h"
#include "ataques_precalculados.h"
#include "bit_utils.h"

// Usamos um namespace anônimo para "esconder" as funções auxiliares e constantes.
// Elas só serão visíveis dentro deste arquivo .cpp, evitando poluição do escopo global.
namespace {

    // ===================================================================================
    // GERADORES DE MOVIMENTOS POR PEÇA
    // ===================================================================================

    /**
     * @brief Adiciona movimentos de peão à lista, tratando promoções.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     * @param[in] de A casa de origem do peão.
     * @param[in] para A casa de destino do peão.
     */
     /**
  * @brief Adiciona movimentos de peão à lista, tratando promoções e capturas.
  * @param[in,out] lista A lista de movimentos a ser preenchida.
  * @param[in] de A casa de origem do peão.
  * @param[in] para A casa de destino do peão.
  * @param[in] peca_capturada O tipo da peça capturada, ou NUM_TIPOS se não for captura.
  */
    
    //void add_movimento_peao(ListaMovimentos& lista, Casa de, Casa para, TipoPeca peca_capturada) {
    void add_movimento_peao(ListaMovimentosPilha& lista, Casa de, Casa para, TipoPeca peca_capturada) {
        const u8 linha_para = to_u8(para) / 8;
        MovimentoFlag flag_captura = (peca_capturada != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;

        // Se o peão alcança a última fileira, gera os 4 movimentos de promoção.
        if (linha_para == 7 || linha_para == 0) {
            lista.emplace_back(de, para, MovimentoFlag::Promocao | flag_captura, TipoPeca::Dama, peca_capturada);
            lista.emplace_back(de, para, MovimentoFlag::Promocao | flag_captura, TipoPeca::Torre, peca_capturada);
            lista.emplace_back(de, para, MovimentoFlag::Promocao | flag_captura, TipoPeca::Cavalo, peca_capturada);
            lista.emplace_back(de, para, MovimentoFlag::Promocao | flag_captura, TipoPeca::Bispo, peca_capturada);
        }
        else {
            // Se for um movimento normal, apenas passa as informações.
            lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, peca_capturada);
        }
    }

    /**
 * @brief Gera todos os movimentos de peões brancos.
 * @param[in] tab O estado atual do tabuleiro.
 * @param[in,out] lista A lista de movimentos a ser preenchida.
 */
    inline void gerar_movimentos_peoes_brancas(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Bitboard peoes = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);
        const Bitboard rivais = tab.get_pecas_por_cor(Cor::Preto);

        // 1. Avanço simples
        Bitboard avancos = (peoes << 8) & ~ocupadas;
        for (Bitboard b = avancos; b; pop_lsb(b)) {
            Casa para = bit_para_casa(b);
            Casa de = static_cast<Casa>(to_u8(para) - 8);
            add_movimento_peao(lista, de, para, TipoPeca::NUM_TIPOS); // Sem captura
        }

        // 2. Avanço duplo
        Bitboard avancos_duplos = ((peoes & FILEIRA_2) << 16) & ~ocupadas & ~(ocupadas << 8);
        for (Bitboard b = avancos_duplos; b; pop_lsb(b)) {
            Casa para = bit_para_casa(b);
            Casa de = static_cast<Casa>(to_u8(para) - 16);
            lista.emplace_back(de, para, MovimentoFlag::AvancoDuploPeao); // Sem captura
        }

        // 3. Capturas
        for (Bitboard b = peoes; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);
            Bitboard ataques = ataques_peao_bb[to_u8(Cor::Branco)][to_u8(de)] & rivais;
            while (ataques) {
                Casa para = bit_para_casa(ataques);
                TipoPeca capturada = tipo_da_peca(tab.get_peca_em(para)); // Descobre a peça
                add_movimento_peao(lista, de, para, capturada); // Passa a peça
                pop_lsb(ataques);
            }
        }

        // 4. Captura En Passant
        Casa casa_ep = tab.get_casa_en_passant();
        if (casa_ep != Casa::CasaNula) {
            Bitboard peoes_ep = peoes & ataques_peao_bb[to_u8(Cor::Preto)][to_u8(casa_ep)];
            for (Bitboard b = peoes_ep; b; pop_lsb(b)) {
                Casa de = bit_para_casa(b);
                // Captura En Passant é sempre um peão.
                lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant | MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, TipoPeca::Peao);
            }
        }
    }

    /**
 * @brief Gera todos os movimentos de peões pretos.
 * @param[in] tab O estado atual do tabuleiro.
 * @param[in,out] lista A lista de movimentos a ser preenchida.
 */
    inline void gerar_movimentos_peoes_pretas(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Bitboard peoes = tab.get_pecas(Cor::Preto, TipoPeca::Peao);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);
        const Bitboard rivais = tab.get_pecas_por_cor(Cor::Branco);

        // 1. Avanço simples
        Bitboard avancos = (peoes >> 8) & ~ocupadas;
        for (Bitboard b = avancos; b; pop_lsb(b)) {
            Casa para = bit_para_casa(b);
            Casa de = static_cast<Casa>(to_u8(para) + 8);
            add_movimento_peao(lista, de, para, TipoPeca::NUM_TIPOS); // Sem captura
        }

        // 2. Avanço duplo
        Bitboard avancos_duplos = ((peoes & FILEIRA_7) >> 16) & ~ocupadas & ~(ocupadas >> 8);
        for (Bitboard b = avancos_duplos; b; pop_lsb(b)) {
            Casa para = bit_para_casa(b);
            Casa de = static_cast<Casa>(to_u8(para) + 16);
            lista.emplace_back(de, para, MovimentoFlag::AvancoDuploPeao); // Sem captura
        }

        // 3. Capturas
        for (Bitboard b = peoes; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);
            Bitboard ataques = ataques_peao_bb[to_u8(Cor::Preto)][to_u8(de)] & rivais;
            while (ataques) {
                Casa para = bit_para_casa(ataques);
                TipoPeca capturada = tipo_da_peca(tab.get_peca_em(para)); // Descobre a peça
                add_movimento_peao(lista, de, para, capturada); // Passa a peça
                pop_lsb(ataques);
            }
        }

        // 4. Captura En Passant
        Casa casa_ep = tab.get_casa_en_passant();
        if (casa_ep != Casa::CasaNula) {
            Bitboard peoes_ep = peoes & ataques_peao_bb[to_u8(Cor::Branco)][to_u8(casa_ep)];
            for (Bitboard b = peoes_ep; b; pop_lsb(b)) {
                Casa de = bit_para_casa(b);
                // Captura En Passant é sempre um peão.
                lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant | MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, TipoPeca::Peao);
            }
        }
    }

    /**
     * @brief Gera os movimentos de peão para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    inline void gerar_movimentos_peoes(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        if (tab.get_lado_a_jogar() == Cor::Branco)
            gerar_movimentos_peoes_brancas(tab, lista);
        else
            gerar_movimentos_peoes_pretas(tab, lista);
    }

    /**
     * @brief Gera os movimentos de cavalo para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    inline void gerar_movimentos_cavaleiros(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard cavaleiros = tab.get_pecas(cor, TipoPeca::Cavalo);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);

        for (Bitboard b = cavaleiros; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            Bitboard destinos = ataques_cavalo_bb[to_u8(de)] & ~pecas_amigas;
            while (destinos) {
                const Casa para = bit_para_casa(destinos);

				// --- INÍCIO: Tratamento de captura ---
                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;
				// --- FIM : Tratamento de captura ---
                 
                // Adiciona o movimento com informações de captura, se houver
                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);
                
                pop_lsb(destinos);
            }
        }
    }

    /**
     * @brief Gera os movimentos de bispo para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_bispos(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard bispos = tab.get_pecas(cor, TipoPeca::Bispo);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);

        for (Bitboard b = bispos; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            //Bitboard destinos = Ataques::get_ataques_bispo(de, ocupadas) & ~pecas_amigas;
            // --- INÍCIO DA CORREÇÃO ---
            const Bitboard ocupadas_sem_o_bispo = ocupadas ^ (1ULL << to_u8(de));
            Bitboard destinos = Ataques::get_ataques_bispo(de, ocupadas_sem_o_bispo) & ~pecas_amigas;
            // --- FIM DA CORREÇÃO ---
            while (destinos) {
                const Casa para = bit_para_casa(destinos);

                // --- INÍCIO: Tratamento de captura ---
                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;
                // --- FIM : Tratamento de captura ---

                // Adiciona o movimento com informações de captura, se houver
                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);
                pop_lsb(destinos);
            }
        }
    }

    /**
     * @brief Gera os movimentos de torre para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_torres(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard torres = tab.get_pecas(cor, TipoPeca::Torre);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);

        for (Bitboard b = torres; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            // --- INÍCIO DA CORREÇÃO ---
            const Bitboard ocupadas_sem_a_torre = ocupadas ^ (1ULL << to_u8(de));
            Bitboard destinos = Ataques::get_ataques_torre(de, ocupadas_sem_a_torre) & ~pecas_amigas;
            // --- FIM DA CORREÇÃO ---
            //Bitboard destinos = Ataques::get_ataques_torre(de, ocupadas) & ~pecas_amigas;
            while (destinos) {
                const Casa para = bit_para_casa(destinos);

                // --- INÍCIO: Tratamento de captura ---
                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;
                // --- FIM : Tratamento de captura ---

                // Adiciona o movimento com informações de captura, se houver
                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);
                pop_lsb(destinos);
            }
        }
    }

    /**
     * @brief Gera os movimentos de dama para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_dama(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard damas = tab.get_pecas(cor, TipoPeca::Dama);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);

        for (Bitboard d = damas; d; pop_lsb(d)) {
            const Casa de = bit_para_casa(d);
            // --- INÍCIO DA CORREÇÃO ---
            const Bitboard ocupadas_sem_a_dama = ocupadas ^ (1ULL << to_u8(de));
            Bitboard destinos = Ataques::get_ataques_dama(de, ocupadas_sem_a_dama) & ~pecas_amigas;
            // --- FIM DA CORREÇÃO ---
            //Bitboard destinos = Ataques::get_ataques_dama(de, ocupadas) & ~pecas_amigas;
            while (destinos) {
                const Casa para = bit_para_casa(destinos);

                // --- INÍCIO: Tratamento de captura ---
                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;
                // --- FIM : Tratamento de captura ---

                // Adiciona o movimento com informações de captura, se houver
                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);
                pop_lsb(destinos);
            }
        }
    }

    /**
 * @brief Gera os movimentos de rei para o jogador atual, incluindo o roque.
 * @details Realiza a verificação de legalidade para o roque, garantindo que o rei
 *          não esteja em xeque e não passe por casas atacadas.
 * @param[in] tab O estado atual do tabuleiro.
 * @param[in,out] lista A lista de movimentos a ser preenchida.
 */
    void gerar_movimentos_rei(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Cor rival = (cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);

        // Se não houver rei (posição inválida), não faz nada.
        const Bitboard rei_bb = tab.get_pecas(cor, TipoPeca::Rei);
        if (!rei_bb) return;

        const Casa de = bit_para_casa(rei_bb);

        // 1. Movimentos normais do rei (1 casa em qualquer direção)
        Bitboard destinos = ataques_rei_bb[to_u8(de)] & ~pecas_amigas;
        while (destinos) {
            const Casa para = bit_para_casa(destinos);

            // Trata a captura, se houver
            const Peca peca_no_destino = tab.get_peca_em(para);
            const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
            const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;

            lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);
            pop_lsb(destinos);
        }

        // 2. Lógica do Roque (agora com verificação de ataques)
        const Bitboard ocupadas = tab.get_ocupadas();

        // Só podemos considerar o roque se o rei não estiver em xeque atualmente.
        if (!tab.casa_esta_atacada(de, rival)) {
            const DireitosRoque direitos = tab.get_direitos_roque();

            if (cor == Cor::Branco) {
                // Roque Curto (Brancas): casas F1 e G1 devem estar vazias e não atacadas.
                if (direitos.branco_roque_curto && !(ocupadas & (1ULL << to_u8(Casa::F1) | 1ULL << to_u8(Casa::G1))) &&
                    !tab.casa_esta_atacada(Casa::F1, rival) && !tab.casa_esta_atacada(Casa::G1, rival)) {
                    lista.emplace_back(Casa::E1, Casa::G1, MovimentoFlag::Roque);
                }
                // Roque Longo (Brancas): B1, C1, D1 vazias; C1 e D1 não atacadas.
                if (direitos.branco_roque_longo && !(ocupadas & (1ULL << to_u8(Casa::B1) | 1ULL << to_u8(Casa::C1) | 1ULL << to_u8(Casa::D1))) &&
                    !tab.casa_esta_atacada(Casa::C1, rival) && !tab.casa_esta_atacada(Casa::D1, rival)) {
                    lista.emplace_back(Casa::E1, Casa::C1, MovimentoFlag::Roque);
                }
            }
            else { // Cor::Preto
                // Roque Curto (Pretas)
                if (direitos.preto_roque_curto && !(ocupadas & (1ULL << to_u8(Casa::F8) | 1ULL << to_u8(Casa::G8))) &&
                    !tab.casa_esta_atacada(Casa::F8, rival) && !tab.casa_esta_atacada(Casa::G8, rival)) {
                    lista.emplace_back(Casa::E8, Casa::G8, MovimentoFlag::Roque);
                }
                // Roque Longo (Pretas)
                if (direitos.preto_roque_longo && !(ocupadas & (1ULL << to_u8(Casa::B8) | 1ULL << to_u8(Casa::C8) | 1ULL << to_u8(Casa::D8))) &&
                    !tab.casa_esta_atacada(Casa::C8, rival) && !tab.casa_esta_atacada(Casa::D8, rival)) {
                    lista.emplace_back(Casa::E8, Casa::C8, MovimentoFlag::Roque);
                }
            }
        }
    }


} // Fim do namespace anônimo

// ===================================================================================
// IMPLEMENTAÇÃO DA FUNÇÃO PÚBLICA PRINCIPAL
// ===================================================================================

/**
 * @brief Gera todos os movimentos pseudo-legais para a posição atual do tabuleiro.
 *
 * @details Um movimento pseudo-legal é um movimento que segue as regras de
 * movimentação das peças, mas que pode deixar o próprio rei em xeque.
 * A verificação de legalidade final é feita na função que executa o movimento.
 *
 * @param[in] tab O estado do tabuleiro para o qual os movimentos serão gerados.
 * @param[out] lista A lista de movimentos que será preenchida com os movimentos gerados.
 *                   A lista é limpa no início desta função.
 */
void GeradorMovimentos::gerar_movimentos(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
    // Limpa a lista para garantir que ela não contenha movimentos de uma chamada anterior.
    lista.clear();

    // Chama os geradores específicos para cada tipo de peça.
    gerar_movimentos_peoes(tab, lista);
    gerar_movimentos_cavaleiros(tab, lista);
    gerar_movimentos_bispos(tab, lista);
    gerar_movimentos_torres(tab, lista);
    gerar_movimentos_dama(tab, lista);
    gerar_movimentos_rei(tab, lista);
}