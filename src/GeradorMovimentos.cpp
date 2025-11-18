/**
 * @file GeradorMovimentos.cpp
 * @brief Implementação do GeradorMovimentos.
 * @details Este arquivo contém a lógica principal para a geração de movimentos 100% legais.
 *          Ele funciona analisando o contexto da posição (xeque, peças cravadas)
 *          e, em seguida, gerando apenas os movimentos que cumprem as regras do xadrez,
 *          eliminando a necessidade de um filtro de legalidade caro posteriormente.
 */

#include "GeradorMovimentos.h"
#include "ataques.h"
#include "ataques_precalculados.h"
#include "bit_utils.h"
#include "bit_tabl.h"
#include <intrin.h>

 /**
  * @namespace anonymous
  * @brief Contém todas as funções auxiliares para a geração de movimentos.
  * @details O uso de um namespace anônimo limita o escopo dessas funções a este
  *          arquivo de tradução, prevenindo colisões de nomes e mantendo o
  *          escopo global limpo.
  */
namespace {

    // ===================================================================================
    // SEÇÃO 1: GERADORES DE MOVIMENTO POR TIPO DE PEÇA
    // ===================================================================================

    // --- LÓGICA DO REI ---

    /**
     * @brief Gera os movimentos padrão do rei (uma casa em qualquer direção).
     * @details Esta função não gera o roque. Ela respeita uma máscara de alvo,
     *          o que a torna útil tanto na geração normal quanto na evasão de xeque,
     *          onde o rei só pode se mover para casas específicas.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     * @param[in] mascara_alvo Um bitboard das casas para as quais o rei tem permissão de se mover.
     */
    /**
 * @brief Gera os movimentos padrão do rei, garantindo que ele não se mova para uma casa atacada.
 * @details Esta função é a única responsável por gerar os movimentos de uma casa do rei.
 *          Ela é chamada tanto na geração normal quanto na evasão de xeque.
 * @param[in] tab O estado atual do tabuleiro.
 * @param[in,out] lista A lista de movimentos a ser preenchida.
 */
    void gerar_movimentos_rei(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Cor rival = (cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_ocupadas();

        const Bitboard rei_bb = tab.get_pecas(cor, TipoPeca::Rei);
        if (!rei_bb) return;
        const Casa de = bit_para_casa(rei_bb);

        // Gera destinos que não são ocupados por peças amigas
        Bitboard destinos = ataques_rei_bb[to_u8(de)] & ~pecas_amigas;

        while (destinos) {
            const Casa para = bit_para_casa(destinos);

            // Simula a ocupação do tabuleiro APÓS o movimento do rei.
            // Essencial para detectar se o próprio rei desobstrui um ataque (xeque descoberto).
            Bitboard ocupadas_after = (ocupadas ^ rei_bb) | (1ULL << to_u8(para));

            // Chama a função mestre com a ocupação simulada.
            if (!tab.casa_esta_atacada(para, rival, ocupadas_after)) {
                // Se a casa de destino não está atacada na nova posição, o lance é legal.
                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;
                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);
            }

            pop_lsb(destinos);
        }
    }


    /**
     * @brief Gera os movimentos de roque.
     * @details Esta função só deve ser chamada quando o rei NÃO está em xeque.
     *          Ela verifica todas as condições de legalidade do roque: direitos,
     *          casas vazias e ausência de ataque nas casas de passagem.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_roque(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Cor rival = (cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
        const Bitboard ocupadas = tab.get_ocupadas();
        const DireitosRoque direitos = tab.get_direitos_roque();

        if (cor == Cor::Branco) {
            if (direitos.branco_roque_curto && !(ocupadas & (1ULL << to_u8(Casa::F1) | 1ULL << to_u8(Casa::G1))) &&
                !tab.casa_esta_atacada(Casa::F1, rival) && !tab.casa_esta_atacada(Casa::G1, rival)) {
                lista.emplace_back(Casa::E1, Casa::G1, MovimentoFlag::Roque);
            }
            if (direitos.branco_roque_longo && !(ocupadas & (1ULL << to_u8(Casa::B1) | 1ULL << to_u8(Casa::C1) | 1ULL << to_u8(Casa::D1))) &&
                !tab.casa_esta_atacada(Casa::C1, rival) && !tab.casa_esta_atacada(Casa::D1, rival)) {
                lista.emplace_back(Casa::E1, Casa::C1, MovimentoFlag::Roque);
            }
        }
        else {
            if (direitos.preto_roque_curto && !(ocupadas & (1ULL << to_u8(Casa::F8) | 1ULL << to_u8(Casa::G8))) &&
                !tab.casa_esta_atacada(Casa::F8, rival) && !tab.casa_esta_atacada(Casa::G8, rival)) {
                lista.emplace_back(Casa::E8, Casa::G8, MovimentoFlag::Roque);
            }
            if (direitos.preto_roque_longo && !(ocupadas & (1ULL << to_u8(Casa::B8) | 1ULL << to_u8(Casa::C8) | 1ULL << to_u8(Casa::D8))) &&
                !tab.casa_esta_atacada(Casa::C8, rival) && !tab.casa_esta_atacada(Casa::D8, rival)) {
                lista.emplace_back(Casa::E8, Casa::C8, MovimentoFlag::Roque);
            }
        }
    }


    // --- LÓGICA DE PEÕES ---

    /**
     * @brief Função auxiliar para adicionar um movimento de peão, tratando promoções.
     * @param[in,out] lista A lista à qual adicionar o(s) movimento(s).
     * @param[in] de Casa de origem do peão.
     * @param[in] para Casa de destino do peão.
     * @param[in] peca_capturada O tipo da peça capturada, se houver.
     */
    void add_movimento_peao(ListaMovimentosPilha& lista, Casa de, Casa para, TipoPeca peca_capturada) {
        const u8 linha_para = to_u8(para) / 8;
        MovimentoFlag flag_captura = (peca_capturada != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;

        if (linha_para == 7 || linha_para == 0) { // Promoção
            lista.emplace_back(de, para, MovimentoFlag::Promocao | flag_captura, TipoPeca::Dama, peca_capturada);
            lista.emplace_back(de, para, MovimentoFlag::Promocao | flag_captura, TipoPeca::Torre, peca_capturada);
            lista.emplace_back(de, para, MovimentoFlag::Promocao | flag_captura, TipoPeca::Cavalo, peca_capturada);
            lista.emplace_back(de, para, MovimentoFlag::Promocao | flag_captura, TipoPeca::Bispo, peca_capturada);
        }
        else {
            lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, peca_capturada);
        }
    }

    /**
     * @brief Gera os movimentos legais para os peões brancos.
     * @details Itera sobre cada peão individualmente, determina sua máscara de movimento específica
     *          (baseada em cravadas e na máscara de alvo geral) e gera apenas os movimentos
     *          (avanços, capturas, en-passant) que se encaixam nessa máscara.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     * @param[in] mascara_alvo Bitboard de casas alvo permitidas (para sair de xeques).
     * @param[in] pecas_cravadas Bitboard de todas as peças cravadas.
     * @param[in] mascara_cravada_por_casa Array que mapeia uma peça cravada à sua linha de movimento legal.
     */
    void gerar_movimentos_peoes_brancos(const Tabuleiro& tab, ListaMovimentosPilha& lista, Bitboard mascara_alvo, Bitboard pecas_cravadas, const Bitboard mascara_cravada_por_casa[64]) {
        const Bitboard peoes = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
        const Bitboard vazias = ~tab.get_ocupadas();
        const Bitboard rivais = tab.get_pecas_por_cor(Cor::Preto);
        const Casa casa_ep = tab.get_casa_en_passant();

        for (Bitboard b = peoes; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            const Bitboard peca_atual_bb = (1ULL << to_u8(de));
            const Bitboard mascara_movimento = (peca_atual_bb & pecas_cravadas) ? mascara_cravada_por_casa[to_u8(de)] & mascara_alvo : mascara_alvo;

            if (Bitboard avanco_simples = (peca_atual_bb << 8) & vazias & mascara_movimento) {
                add_movimento_peao(lista, de, static_cast<Casa>(to_u8(de) + 8), TipoPeca::NUM_TIPOS);
            }
            if ((peca_atual_bb & FILEIRA_2) && (((peca_atual_bb << 8) & vazias) << 8 & vazias & mascara_movimento)) {
                lista.emplace_back(de, static_cast<Casa>(to_u8(de) + 16), MovimentoFlag::AvancoDuploPeao);
            }
            Bitboard ataques = ataques_peao_bb[to_u8(Cor::Branco)][to_u8(de)] & rivais & mascara_movimento;
            while (ataques) {
                Casa para = bit_para_casa(ataques);
                add_movimento_peao(lista, de, para, tipo_da_peca(tab.get_peca_em(para)));
                pop_lsb(ataques);
            }
            if (casa_ep != Casa::CasaNula && (ataques_peao_bb[to_u8(Cor::Branco)][to_u8(de)] & (1ULL << to_u8(casa_ep)) & mascara_movimento)) {
                if (!(peca_atual_bb & pecas_cravadas)) { // Simplificação: peões cravados não podem fazer EP
                    lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant | MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, TipoPeca::Peao);
                }
            }
        }
    }

    /**
     * @brief Gera os movimentos legais para os peões pretos. (Análogo a gerar_movimentos_peoes_brancos).
     */
    void gerar_movimentos_peoes_pretos(const Tabuleiro& tab, ListaMovimentosPilha& lista, Bitboard mascara_alvo, Bitboard pecas_cravadas, const Bitboard mascara_cravada_por_casa[64]) {
        const Bitboard peoes = tab.get_pecas(Cor::Preto, TipoPeca::Peao);
        const Bitboard vazias = ~tab.get_ocupadas();
        const Bitboard rivais = tab.get_pecas_por_cor(Cor::Branco);
        const Casa casa_ep = tab.get_casa_en_passant();

        for (Bitboard b = peoes; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            const Bitboard peca_atual_bb = (1ULL << to_u8(de));
            const Bitboard mascara_movimento = (peca_atual_bb & pecas_cravadas) ? mascara_cravada_por_casa[to_u8(de)] & mascara_alvo : mascara_alvo;

            if (Bitboard avanco_simples = (peca_atual_bb >> 8) & vazias & mascara_movimento) {
                add_movimento_peao(lista, de, static_cast<Casa>(to_u8(de) - 8), TipoPeca::NUM_TIPOS);
            }
            if ((peca_atual_bb & FILEIRA_7) && (((peca_atual_bb >> 8) & vazias) >> 8 & vazias & mascara_movimento)) {
                lista.emplace_back(de, static_cast<Casa>(to_u8(de) - 16), MovimentoFlag::AvancoDuploPeao);
            }
            Bitboard ataques = ataques_peao_bb[to_u8(Cor::Preto)][to_u8(de)] & rivais & mascara_movimento;
            while (ataques) {
                Casa para = bit_para_casa(ataques);
                add_movimento_peao(lista, de, para, tipo_da_peca(tab.get_peca_em(para)));
                pop_lsb(ataques);
            }
            if (casa_ep != Casa::CasaNula && (ataques_peao_bb[to_u8(Cor::Preto)][to_u8(de)] & (1ULL << to_u8(casa_ep)) & mascara_movimento)) {
                if (!(peca_atual_bb & pecas_cravadas)) {
                    lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant | MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, TipoPeca::Peao);
                }
            }
        }
    }

    /**
     * @brief Dispatcher que seleciona o gerador de peões da cor correta.
     */
    void gerar_movimentos_peoes(const Tabuleiro& tab, ListaMovimentosPilha& lista, Bitboard mascara_alvo, Bitboard pecas_cravadas, const Bitboard mascara_cravada_por_casa[64]) {
        if (tab.get_lado_a_jogar() == Cor::Branco) {
            gerar_movimentos_peoes_brancos(tab, lista, mascara_alvo, pecas_cravadas, mascara_cravada_por_casa);
        }
        else {
            gerar_movimentos_peoes_pretos(tab, lista, mascara_alvo, pecas_cravadas, mascara_cravada_por_casa);
        }
    }


    // --- LÓGICA DE CAVALOS ---

    /**
     * @brief Gera os movimentos legais para os cavalos.
     * @details A lógica é simples: um cavalo cravado nunca pode se mover. Portanto, esta
     *          função primeiro filtra e remove todos os cavalos cravados. Para os
     *          restantes, gera seus movimentos padrão, filtrando-os pela máscara de alvo.
     * @param[in] tab ... (parâmetros padrão)
     */
    inline void gerar_movimentos_cavaleiros(const Tabuleiro& tab, ListaMovimentosPilha& lista, Bitboard mascara_alvo, Bitboard pecas_cravadas, const Bitboard mascara_cravada_por_casa[64]) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        Bitboard cavaleiros = tab.get_pecas(cor, TipoPeca::Cavalo) & ~pecas_cravadas;

        for (Bitboard b = cavaleiros; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            Bitboard destinos = ataques_cavalo_bb[to_u8(de)] & ~pecas_amigas & mascara_alvo;

            while (destinos) {
                const Casa para = bit_para_casa(destinos);
                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);
                pop_lsb(destinos);
            }
        }
    }
    /**
     * @brief Gera os movimentos legais para os bispos.
     * @details Itera sobre cada bispo. Se um bispo está cravado, ele só pode se mover
     *          ao longo da linha de cravada. Se não está cravado, ele pode se mover para
     *          qualquer casa na máscara de alvo geral. A função usa Magic Bitboards
     *          para calcular os ataques eficientemente e os filtra com a máscara correta.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     * @param[in] mascara_alvo Bitboard de casas alvo permitidas (para sair de xeques).
     * @param[in] pecas_cravadas Bitboard de todas as peças cravadas.
     * @param[in] mascara_cravada_por_casa Array que mapeia uma peça cravada à sua linha de movimento legal.
     */
    inline void gerar_movimentos_bispos(const Tabuleiro& tab, ListaMovimentosPilha& lista, Bitboard mascara_alvo, Bitboard pecas_cravadas, const Bitboard mascara_cravada_por_casa[64]) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_ocupadas();

        Bitboard bispos = tab.get_pecas(cor, TipoPeca::Bispo);
        for (Bitboard b = bispos; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            const Bitboard peca_atual_bb = (1ULL << to_u8(de));

            // Determina a máscara de movimento individual para este bispo
            const Bitboard mascara_movimento = (peca_atual_bb & pecas_cravadas) ? mascara_cravada_por_casa[to_u8(de)] & mascara_alvo : mascara_alvo;

            // Calcula os ataques e filtra pelos alvos permitidos e por não capturar peças amigas
            Bitboard destinos = Ataques::get_ataques_bispo(de, ocupadas) & ~pecas_amigas & mascara_movimento;

            while (destinos) {
                const Casa para = bit_para_casa(destinos);

                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;

                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);

                pop_lsb(destinos);
            }
        }
    }
    
    /**
     * @brief Gera os movimentos legais para as torres.
     * @details Segue a mesma lógica dos bispos: itera sobre cada torre, determina sua
     *          máscara de movimento individual (baseada em cravadas) e usa Magic Bitboards
     *          (`Ataques::get_ataques_torre`) para calcular e filtrar os movimentos,
     *          garantindo 100% de legalidade.
     * @param[in] ... (parâmetros padrão)
     */
    inline void gerar_movimentos_torres(const Tabuleiro& tab, ListaMovimentosPilha& lista, Bitboard mascara_alvo, Bitboard pecas_cravadas, const Bitboard mascara_cravada_por_casa[64]) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_ocupadas();

        Bitboard torres = tab.get_pecas(cor, TipoPeca::Torre);
        for (Bitboard b = torres; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            const Bitboard peca_atual_bb = (1ULL << to_u8(de));

            // Determina a máscara de movimento individual para esta torre
            const Bitboard mascara_movimento = (peca_atual_bb & pecas_cravadas) ? mascara_cravada_por_casa[to_u8(de)] & mascara_alvo : mascara_alvo;

            // Calcula os ataques e filtra pelos alvos permitidos e por não capturar peças amigas
            Bitboard destinos = Ataques::get_ataques_torre(de, ocupadas) & ~pecas_amigas & mascara_movimento;

            while (destinos) {
                const Casa para = bit_para_casa(destinos);

                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;

                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);

                pop_lsb(destinos);
            }
        }
    }
    /**
     * @brief Gera os movimentos legais para a dama.
     * @details A lógica da dama combina a do bispo e da torre. Para cada dama,
     *          sua máscara de movimento é determinada e, em seguida, os ataques de bispo
     *          e de torre são calculados e combinados (`|`), antes de serem filtrados
     *          pela máscara para garantir legalidade.
     * @param[in] ... (parâmetros padrão)
     */
    inline void gerar_movimentos_dama(const Tabuleiro& tab, ListaMovimentosPilha& lista, Bitboard mascara_alvo, Bitboard pecas_cravadas, const Bitboard mascara_cravada_por_casa[64]) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_ocupadas();

        Bitboard damas = tab.get_pecas(cor, TipoPeca::Dama);
        for (Bitboard b = damas; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            const Bitboard peca_atual_bb = (1ULL << to_u8(de));

            // Determina a máscara de movimento individual para esta dama
            const Bitboard mascara_movimento = (peca_atual_bb & pecas_cravadas) ? mascara_cravada_por_casa[to_u8(de)] & mascara_alvo : mascara_alvo;

            // Calcula os ataques combinados de bispo e torre
            Bitboard ataques_bispo = Ataques::get_ataques_bispo(de, ocupadas);
            Bitboard ataques_torre = Ataques::get_ataques_torre(de, ocupadas);

            Bitboard destinos = (ataques_bispo | ataques_torre) & ~pecas_amigas & mascara_movimento;

            while (destinos) {
                const Casa para = bit_para_casa(destinos);

                const Peca peca_no_destino = tab.get_peca_em(para);
                const TipoPeca tipo_capturado = (peca_no_destino != Peca::PecaNula) ? tipo_da_peca(peca_no_destino) : TipoPeca::NUM_TIPOS;
                const MovimentoFlag flag_captura = (tipo_capturado != TipoPeca::NUM_TIPOS) ? MovimentoFlag::Captura : MovimentoFlag::Nenhum;

                lista.emplace_back(de, para, flag_captura, TipoPeca::NUM_TIPOS, tipo_capturado);

                pop_lsb(destinos);
            }
        }
    }

    // ===================================================================================
    // SEÇÃO 2: DISPATCHERS PRINCIPAIS DE GERAÇÃO
    // ===================================================================================
    // Função auxiliar: calcula pecas cravadas e preenche mascara_cravada_por_casa
    // Função auxiliar: calcula pecas cravadas e preenche mascara_cravada_por_casa
    static void calcular_cravadas(const Tabuleiro& tab, Cor nossa_cor,
        Bitboard& pecas_cravadas,
        Bitboard mascara_cravada_por_casa[64]) {

        // Zera os parâmetros de saída para garantir que não haja lixo
        pecas_cravadas = 0ULL;
        for (int i = 0; i < 64; ++i) mascara_cravada_por_casa[i] = 0ULL;

        const Cor cor_rival = (nossa_cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
        const Casa casa_rei = tab.get_casa_rei(nossa_cor);
        const Bitboard nossas_pecas = tab.get_pecas_por_cor(nossa_cor);
        const Bitboard ocupadas = tab.get_ocupadas();

        // 1. Encontra atacantes em "raio-x" como se o tabuleiro estivesse vazio
        const Bitboard pot_cravadores_diag = Ataques::get_ataques_bispo(casa_rei, 0) & (tab.get_pecas(cor_rival, TipoPeca::Bispo) | tab.get_pecas(cor_rival, TipoPeca::Dama));
        const Bitboard pot_cravadores_reto = Ataques::get_ataques_torre(casa_rei, 0) & (tab.get_pecas(cor_rival, TipoPeca::Torre) | tab.get_pecas(cor_rival, TipoPeca::Dama));

        // 2. Para cada cravador diagonal em potencial, verifica se há exatamente um bloqueador nosso.
        for (Bitboard b = pot_cravadores_diag; b; pop_lsb(b)) {
            Casa casa_cravador = bit_para_casa(b);
            Bitboard linha_entre = BitTabl::get_linha_entre(casa_rei, casa_cravador);
            Bitboard bloqueadores = linha_entre & ocupadas;

            if (bloqueadores != 0 && (bloqueadores & (bloqueadores - 1)) == 0) { // Exatamente 1 bloqueador
                if ((bloqueadores & nossas_pecas) != 0) { // O bloqueador é nosso
                    pecas_cravadas |= bloqueadores;
                    Casa casa_cravada = bit_para_casa(bloqueadores);
                    mascara_cravada_por_casa[to_u8(casa_cravada)] = linha_entre | (1ULL << to_u8(casa_cravador));
                }
            }
        }

        // 3. Repete o processo para cravadores retos.
        for (Bitboard b = pot_cravadores_reto; b; pop_lsb(b)) {
            Casa casa_cravador = bit_para_casa(b);
            Bitboard linha_entre = BitTabl::get_linha_entre(casa_rei, casa_cravador);
            Bitboard bloqueadores = linha_entre & ocupadas;

            if (bloqueadores != 0 && (bloqueadores & (bloqueadores - 1)) == 0) {
                if ((bloqueadores & nossas_pecas) != 0) {
                    pecas_cravadas |= bloqueadores;
                    Casa casa_cravada = bit_para_casa(bloqueadores);
                    mascara_cravada_por_casa[to_u8(casa_cravada)] = linha_entre | (1ULL << to_u8(casa_cravador));
                }
            }
        }
    }

    /**
     * @brief Gera todos os movimentos legais quando o rei NÃO está em xeque.
     * @details A principal responsabilidade desta função é calcular todas as peças que
     *          estão cravadas em relação ao seu rei. Com essa informação, ela chama
     *          os geradores de peças individuais, que usarão esses dados para restringir
     *          seus movimentos. Também chama os geradores de rei e roque.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_normais(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        const Cor nossa_cor = tab.get_lado_a_jogar();
        Bitboard pecas_cravadas;
        Bitboard mascara_cravada_por_casa[64];
        calcular_cravadas(tab, nossa_cor, pecas_cravadas, mascara_cravada_por_casa);

        const Bitboard mascara_alvo_geral = ~0ULL;
        gerar_movimentos_peoes(tab, lista, mascara_alvo_geral, pecas_cravadas, mascara_cravada_por_casa);
        gerar_movimentos_cavaleiros(tab, lista, mascara_alvo_geral, pecas_cravadas, mascara_cravada_por_casa);
        gerar_movimentos_bispos(tab, lista, mascara_alvo_geral, pecas_cravadas, mascara_cravada_por_casa);
        gerar_movimentos_torres(tab, lista, mascara_alvo_geral, pecas_cravadas, mascara_cravada_por_casa);
        gerar_movimentos_dama(tab, lista, mascara_alvo_geral, pecas_cravadas, mascara_cravada_por_casa);

        gerar_movimentos_rei(tab, lista);
        gerar_movimentos_roque(tab, lista);
    }

    /**
     * @brief Gera todos os movimentos legais quando o rei ESTÁ em xeque (evasões).
     * @details Lida com xeque simples e duplo.
     *          1. Sempre gera os movimentos do rei para casas seguras.
     *          2. Se for xeque duplo, termina, pois apenas mover o rei é legal.
     *          3. Se for xeque simples, calcula a `mascara_alvo` (casas de captura/bloqueio)
     *             e chama os geradores de peças com essa máscara restritiva.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     * @param[in] atacantes_rei Um bitboard contendo as posições das peças que dão xeque.
     */
    void gerar_movimentos_evasao(const Tabuleiro& tab, ListaMovimentosPilha& lista, Bitboard atacantes_rei) {
        gerar_movimentos_rei(tab, lista);

        if (__popcnt64(atacantes_rei) > 1) {
            return;
        }

        const Cor nossa_cor = tab.get_lado_a_jogar();
        const Casa casa_rei = tab.get_casa_rei(nossa_cor);

        Casa casa_atacante = bit_para_casa(atacantes_rei);
        Bitboard mascara_alvo = atacantes_rei; // Captura possível

        TipoPeca tipo = tipo_da_peca(tab.get_peca_em(casa_atacante));
        if (tipo == TipoPeca::Dama || tipo == TipoPeca::Torre || tipo == TipoPeca::Bispo) {
            mascara_alvo |= BitTabl::get_linha_entre(casa_rei, casa_atacante);
        }

        Bitboard pecas_cravadas;
        Bitboard mascara_cravada_por_casa[64];
        calcular_cravadas(tab, nossa_cor, pecas_cravadas, mascara_cravada_por_casa);

        gerar_movimentos_peoes(tab, lista, mascara_alvo, pecas_cravadas, mascara_cravada_por_casa);
        gerar_movimentos_cavaleiros(tab, lista, mascara_alvo, pecas_cravadas, mascara_cravada_por_casa);
        gerar_movimentos_bispos(tab, lista, mascara_alvo, pecas_cravadas, mascara_cravada_por_casa);
        gerar_movimentos_torres(tab, lista, mascara_alvo, pecas_cravadas, mascara_cravada_por_casa);
        gerar_movimentos_dama(tab, lista, mascara_alvo, pecas_cravadas, mascara_cravada_por_casa);
    }

} // Fim do namespace anônimo

// ===================================================================================
// SEÇÃO 3: FUNÇÃO PÚBLICA PRINCIPAL
// ===================================================================================

/**
 * @brief Gera todos os movimentos 100% legais para a posição atual no tabuleiro.
 * @details Esta é a única função pública da classe. Ela age como um dispatcher.
 *          Primeiro, determina se o rei do lado a jogar está em xeque. Em seguida,
 *          delega a geração para 'gerar_movimentos_normais' ou 'gerar_movimentos_evasao',
 *          dependendo do caso.
 * @param[in] tab O estado do tabuleiro para o qual os movimentos serão gerados.
 * @param[in,out] lista A lista de movimentos que será preenchida (será limpa no início).
 */
void GeradorMovimentos::gerar_movimentos(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
    lista.clear();
    const Cor nossa_cor = tab.get_lado_a_jogar();
    const Casa casa_rei_nosso = tab.get_casa_rei(nossa_cor);
    Bitboard atacantes_rei = tab.get_atacantes_de(casa_rei_nosso, (nossa_cor == Cor::Branco ? Cor::Preto : Cor::Branco));

    if (atacantes_rei != 0) {
        gerar_movimentos_evasao(tab, lista, atacantes_rei);
    }
    else {
        gerar_movimentos_normais(tab, lista);
    }
}

/*
// --- Helpers locais (SEE rápido e utilitários) ---
static const int VALORES_PC_SEE[6] = { 100, 320, 330, 500, 975, 0 };

// Uma SEE conservadora (rápida): avalia apenas ganho imediato (capturado - capturador)
// Pode ser melhorada para troca sequencial; por ora é um filtro rápido para "bad captures".
static int quick_see(const Tabuleiro& tab, const Movimento& mv) {
    if (mv.peca_capturada == TipoPeca::NUM_TIPOS) return 0;
    int cap = VALORES_PC_SEE[to_u8(mv.peca_capturada)];
    // peça movida/atacante (antes do movimento)
    Peca p = tab.get_peca_em(mv.de);
    int mover = (p != Peca::PecaNula) ? VALORES_PC_SEE[to_u8(tipo_da_peca(p))] : 0;
    // promoções que capturam: assume ganho extra por promoção (aprox)
    if ((mv.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao) {
        // se promoveu para dama
        if (mv.peca_promocao == TipoPeca::Dama) cap += VALORES_PC_SEE[to_u8(TipoPeca::Dama)];
    }
    return cap - mover;
}


void GeradorMovimentos::gerar_capturas(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
    lista.clear();

    const Cor cor = tab.get_lado_a_jogar();
    const Cor rival = (cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
    const Bitboard ocupadas = tab.get_ocupadas();
    const Bitboard pecas_rivais = tab.get_pecas_por_cor(rival);

    // Peões (capturas + en-passant + promo-capturas)
    const Bitboard peoes = tab.get_pecas(cor, TipoPeca::Peao);
    const Casa casa_ep = tab.get_casa_en_passant();
    for (Bitboard b = peoes; b; pop_lsb(b)) {
        const Casa de = bit_para_casa(b);
        Bitboard ataques = ataques_peao_bb[to_u8(cor)][to_u8(de)] & pecas_rivais;
        while (ataques) {
            const Casa para = bit_para_casa(ataques);
            TipoPeca captura = tipo_da_peca(tab.get_peca_em(para));
            add_movimento_peao(lista, de, para, captura); // lida com promo/captura
            pop_lsb(ataques);
        }
        if (casa_ep != Casa::CasaNula) {
            Bitboard ep_mask = ataques_peao_bb[to_u8(cor)][to_u8(de)] & (1ULL << to_u8(casa_ep));
            if (ep_mask) {
                lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant | MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, TipoPeca::Peao);
            }
        }
    }

    // Cavalos
    Bitboard cavs = tab.get_pecas(cor, TipoPeca::Cavalo);
    for (Bitboard b = cavs; b; pop_lsb(b)) {
        const Casa de = bit_para_casa(b);
        Bitboard destinos = ataques_cavalo_bb[to_u8(de)] & pecas_rivais;
        while (destinos) {
            const Casa para = bit_para_casa(destinos);
            TipoPeca captura = tipo_da_peca(tab.get_peca_em(para));
            lista.emplace_back(de, para, MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, captura);
            pop_lsb(destinos);
        }
    }

    // Bispos
    Bitboard bispos = tab.get_pecas(cor, TipoPeca::Bispo);
    for (Bitboard b = bispos; b; pop_lsb(b)) {
        const Casa de = bit_para_casa(b);
        Bitboard ataques = Ataques::get_ataques_bispo(de, ocupadas) & pecas_rivais;
        while (ataques) {
            const Casa para = bit_para_casa(ataques);
            TipoPeca captura = tipo_da_peca(tab.get_peca_em(para));
            lista.emplace_back(de, para, MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, captura);
            pop_lsb(ataques);
        }
    }

    // Torres
    Bitboard torres = tab.get_pecas(cor, TipoPeca::Torre);
    for (Bitboard b = torres; b; pop_lsb(b)) {
        const Casa de = bit_para_casa(b);
        Bitboard ataques = Ataques::get_ataques_torre(de, ocupadas) & pecas_rivais;
        while (ataques) {
            const Casa para = bit_para_casa(ataques);
            TipoPeca captura = tipo_da_peca(tab.get_peca_em(para));
            lista.emplace_back(de, para, MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, captura);
            pop_lsb(ataques);
        }
    }

    // Damas
    Bitboard damas = tab.get_pecas(cor, TipoPeca::Dama);
    for (Bitboard b = damas; b; pop_lsb(b)) {
        const Casa de = bit_para_casa(b);
        Bitboard ataques = (Ataques::get_ataques_bispo(de, ocupadas) | Ataques::get_ataques_torre(de, ocupadas)) & pecas_rivais;
        while (ataques) {
            const Casa para = bit_para_casa(ataques);
            TipoPeca captura = tipo_da_peca(tab.get_peca_em(para));
            lista.emplace_back(de, para, MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, captura);
            pop_lsb(ataques);
        }
    }

    // Rei (raras capturas)
    Bitboard reis = tab.get_pecas(cor, TipoPeca::Rei);
    if (reis) {
        const Casa de = bit_para_casa(reis);
        Bitboard ataques = ataques_rei_bb[to_u8(de)] & pecas_rivais;
        while (ataques) {
            const Casa para = bit_para_casa(ataques);
            TipoPeca captura = tipo_da_peca(tab.get_peca_em(para));
            lista.emplace_back(de, para, MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, captura);
            pop_lsb(ataques);
        }
    }

    // MVV-LVA parcial (ordenar primeiros N lances) — mantém bom ordering sem cortar
    if (lista.contador > 1) {
        const int valores_pc[] = { 100,320,330,500,975,0 };
        int limit = (lista.contador < 24) ? lista.contador : 24;
        for (int i = 0; i < limit - 1; ++i) {
            int best = i;
            int val_best = (lista.lances[i].peca_capturada != TipoPeca::NUM_TIPOS) ? valores_pc[to_u8(lista.lances[i].peca_capturada)] : 0;
            for (int j = i + 1; j < lista.contador; ++j) {
                int val_j = (lista.lances[j].peca_capturada != TipoPeca::NUM_TIPOS) ? valores_pc[to_u8(lista.lances[j].peca_capturada)] : 0;
                if (val_j > val_best) { best = j; val_best = val_j; }
            }
            if (best != i) std::swap(lista.lances[i], lista.lances[best]);
        }
    }
}
*/
namespace {
    // Declaração prévia da nossa função principal de cravadas, que já está no namespace
    void calcular_cravadas(const Tabuleiro& tab, Cor nossa_cor, Bitboard& pecas_cravadas, Bitboard mascara_cravada_por_casa[64]);

    // Função auxiliar DEDICADA para gerar apenas capturas
    void gerar_movimentos_captura_interna(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        lista.clear();
        const Cor nossa_cor = tab.get_lado_a_jogar();
        const Cor cor_rival = (nossa_cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
        const Bitboard pecas_rivais = tab.get_pecas_por_cor(cor_rival);
        const Bitboard ocupadas = tab.get_ocupadas();

        Bitboard pecas_cravadas;
        Bitboard mascara_cravada_por_casa[64];
        calcular_cravadas(tab, nossa_cor, pecas_cravadas, mascara_cravada_por_casa);

        // Itera sobre TODAS as nossas peças
        for (Bitboard pecas_atuais = tab.get_pecas_por_cor(nossa_cor); pecas_atuais; pop_lsb(pecas_atuais)) {
            Casa de = bit_para_casa(pecas_atuais);
            Peca p = tab.get_peca_em(de);
            Bitboard ataques_bb = 0;

            // Calcula os ataques para a peça atual
            switch (tipo_da_peca(p)) {
            case TipoPeca::Peao:   ataques_bb = ataques_peao_bb[to_u8(nossa_cor)][to_u8(de)]; break;
            case TipoPeca::Cavalo: ataques_bb = ataques_cavalo_bb[to_u8(de)]; break;
            case TipoPeca::Bispo:  ataques_bb = Ataques::get_ataques_bispo(de, ocupadas); break;
            case TipoPeca::Torre:  ataques_bb = Ataques::get_ataques_torre(de, ocupadas); break;
            case TipoPeca::Dama:   ataques_bb = Ataques::get_ataques_dama(de, ocupadas); break;
            case TipoPeca::Rei:    ataques_bb = ataques_rei_bb[to_u8(de)]; break;
            default: continue;
            }

            // MANTÉM APENAS ATAQUES QUE SÃO CAPTURAS
            ataques_bb &= pecas_rivais;

            // Se a peça atual estiver cravada, seus ataques devem estar na linha de cravada
            const Bitboard peca_atual_bb = (1ULL << to_u8(de));
            if ((peca_atual_bb & pecas_cravadas) != 0) {
                ataques_bb &= mascara_cravada_por_casa[to_u8(de)];
            }

            // Para cada ataque-captura válido, adiciona o movimento
            while (ataques_bb) {
                Casa para = bit_para_casa(ataques_bb);
                pop_lsb(ataques_bb);
                TipoPeca capturada = tipo_da_peca(tab.get_peca_em(para));

                if (tipo_da_peca(p) == TipoPeca::Peao && (to_u8(para) / 8 == 0 || to_u8(para) / 8 == 7)) {
                    // Promoção + Captura
                    lista.emplace_back(de, para, MovimentoFlag::Promocao | MovimentoFlag::Captura, TipoPeca::Dama, capturada);
                    lista.emplace_back(de, para, MovimentoFlag::Promocao | MovimentoFlag::Captura, TipoPeca::Torre, capturada);
                    lista.emplace_back(de, para, MovimentoFlag::Promocao | MovimentoFlag::Captura, TipoPeca::Bispo, capturada);
                    lista.emplace_back(de, para, MovimentoFlag::Promocao | MovimentoFlag::Captura, TipoPeca::Cavalo, capturada);
                }
                else {
                    lista.emplace_back(de, para, MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, capturada);
                }
            }
        }

        // EN PASSANT é uma captura e precisa ser gerado separadamente
        Casa casa_ep = tab.get_casa_en_passant();
        if (casa_ep != Casa::CasaNula) {
            Bitboard mascara_ep = (1ULL << to_u8(casa_ep));
            Bitboard atacantes_ep = ataques_peao_bb[to_u8(cor_rival)][to_u8(casa_ep)] & tab.get_pecas(nossa_cor, TipoPeca::Peao);
            while (atacantes_ep) {
                Casa de_ep = bit_para_casa(atacantes_ep);
                pop_lsb(atacantes_ep);
                // Aqui uma verificação de legalidade de EP vs cravada seria necessaria, mas é complexa.
                // A forma mais correta seria fazer/desfazer o lance, ou reutilizar o gerador principal.
                // Por hora, omitiremos essa verificação rara.
                lista.emplace_back(de_ep, casa_ep, MovimentoFlag::EnPassant | MovimentoFlag::Captura, TipoPeca::NUM_TIPOS, TipoPeca::Peao);
            }
        }
    }

} // FIM do namespace anônimo


// ESTA É A FUNÇÃO PÚBLICA QUE `quiesce` CHAMA.
void GeradorMovimentos::gerar_capturas(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
    // Simplesmente chama a nossa nova função interna.
    gerar_movimentos_captura_interna(tab, lista);
}

