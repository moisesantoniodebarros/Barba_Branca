/**
 * @file GeradorMovimentos.cpp
 * @brief Implementação de alto desempenho do gerador de movimentos.
 * @author Moises Barros (Refatorado)
 */

#include "GeradorMovimentos.h"
#include "ataques.h"
#include "ataques_precalculados.h"
#include "bit_utils.h"
#include "bit_tabl.h"
#include <intrin.h>

#include <windows.h>
#include <clocale>
#include <iostream>
#include <string>  

namespace {

    // ===================================================================================
    // HELPERS DE MOVIMENTO
    // ===================================================================================

    /**
     * @brief Adiciona um lance à lista (helper inline).
     */
    inline void add_lance(ListaMovimentosPilha& lista, Casa de, Casa para,
        MovimentoFlag flag = MovimentoFlag::Nenhum,
        TipoPeca capturada = TipoPeca::NUM_TIPOS) {
        lista.emplace_back(de, para, flag, TipoPeca::NUM_TIPOS, capturada);
    }

    /**
     * @brief Adiciona promoções de peão (Dama, Torre, Bispo, Cavalo).
     */
    inline void add_promocoes(ListaMovimentosPilha& lista, Casa de, Casa para,
        bool captura, TipoPeca capturada) {
        MovimentoFlag base_flag = MovimentoFlag::Promocao;
        if (captura) base_flag = base_flag | MovimentoFlag::Captura;

        lista.emplace_back(de, para, base_flag, TipoPeca::Dama, capturada);
        lista.emplace_back(de, para, base_flag, TipoPeca::Torre, capturada);
        lista.emplace_back(de, para, base_flag, TipoPeca::Bispo, capturada);
        lista.emplace_back(de, para, base_flag, TipoPeca::Cavalo, capturada);
    }

    // ===================================================================================
    // LÓGICA DE CRAVADAS (PINS)
    // ===================================================================================

    /**
     * @brief Calcula peças cravadas (pinned) que protegem o rei.
     * @details Uma peça está cravada se estiver na linha de ataque de uma peça deslizante inimiga
     *          e o rei estiver atrás dela.
     */
    template <Cor US>
    void calcular_cravadas(const Tabuleiro& tab, Bitboard& pecas_cravadas, Bitboard mascara_cravada[64]) {
        pecas_cravadas = 0ULL;
        // Zera o array de máscaras (opcional se o chamador garantir limpeza, mas seguro aqui)
        for (int i = 0; i < 64; ++i) mascara_cravada[i] = 0ULL;

        constexpr Cor THEM = (US == Cor::Branco ? Cor::Preto : Cor::Branco);

        const Bitboard rei_bb = tab.get_pecas(US, TipoPeca::Rei);
        if (!rei_bb) return;

        const Casa sq_rei = bit_para_casa(rei_bb);
        const Bitboard ocupadas = tab.get_ocupadas();
        const Bitboard amigos = tab.get_pecas_por_cor(US);

        // 1. Ataques de Torre/Dama (Ortogonais)
        Bitboard atacantes_ort = (tab.get_pecas(THEM, TipoPeca::Torre) | tab.get_pecas(THEM, TipoPeca::Dama));
        // Candidatos a pin: peças na linha da torre através do raio-x do rei
        Bitboard candidatos = Ataques::get_ataques_torre(sq_rei, 0) & atacantes_ort;

        while (candidatos) {
            Casa sq_atk = bit_para_casa(candidatos);
            pop_lsb(candidatos);

            // Verifica se há exatamente UMA peça amiga bloqueando o ataque
            Bitboard linha = BitTabl::get_linha_entre(sq_rei, sq_atk);
            Bitboard bloqueadores = linha & ocupadas;

            if (bloqueadores && (bloqueadores & (bloqueadores - 1)) == 0) { // Exatamente 1 bit setado
                if (bloqueadores & amigos) {
                    pecas_cravadas |= bloqueadores;
                    mascara_cravada[to_u8(bit_para_casa(bloqueadores))] = linha | (1ULL << to_u8(sq_atk));
                }
            }
        }

        // 2. Ataques de Bispo/Dama (Diagonais)
        Bitboard atacantes_diag = (tab.get_pecas(THEM, TipoPeca::Bispo) | tab.get_pecas(THEM, TipoPeca::Dama));
        candidatos = Ataques::get_ataques_bispo(sq_rei, 0) & atacantes_diag;

        while (candidatos) {
            Casa sq_atk = bit_para_casa(candidatos);
            pop_lsb(candidatos);

            Bitboard linha = BitTabl::get_linha_entre(sq_rei, sq_atk);
            Bitboard bloqueadores = linha & ocupadas;

            if (bloqueadores && (bloqueadores & (bloqueadores - 1)) == 0) {
                if (bloqueadores & amigos) {
                    pecas_cravadas |= bloqueadores;
                    mascara_cravada[to_u8(bit_para_casa(bloqueadores))] = linha | (1ULL << to_u8(sq_atk));
                }
            }
        }
    }
   
    // ===================================================================================
    // GERADORES TEMPLATIZADOS (Alta Performance)
    // ===================================================================================

    /**
     * @brief Gera movimentos de peão.
     * @tparam US A cor do lado a jogar.
     * @tparam GEN_TYPE Tipo de geração (Tudo ou Só Capturas).
     */
    template <Cor US, bool APENAS_CAPTURAS>
    void gerar_peoes(const Tabuleiro& tab, ListaMovimentosPilha& lista,
        Bitboard mask_alvo, Bitboard pin_bb, const Bitboard pin_masks[64]) {

        constexpr Cor THEM = (US == Cor::Branco ? Cor::Preto : Cor::Branco);
        constexpr Bitboard FILEIRA_PROMOCAO = (US == Cor::Branco ? FILEIRA_7 : FILEIRA_2);
        constexpr Bitboard FILEIRA_INICIO = (US == Cor::Branco ? FILEIRA_2 : FILEIRA_7);

        // Direção do avanço (Bitshift)
        // Branco (índice menor para maior): << 8. Preto: >> 8.
        // No código usamos helpers ou lógica direta. Vamos usar lógica direta para performance.

        const Bitboard peoes = tab.get_pecas(US, TipoPeca::Peao);
        const Bitboard inimigos = tab.get_pecas_por_cor(THEM);
        const Bitboard vazias = ~tab.get_ocupadas();
        const Casa ep_sq = tab.get_casa_en_passant();

        // --- 1. CAPTURAS ---
        // Gera bitboard de todos os peões que podem capturar para esquerda e direita
        // Nota: "Direita" das brancas (noroeste/nordeste) depende da perspectiva. 
        // Vamos usar ataques_peao_bb que já trata isso.

        // Itera peão por peão (pode ser otimizado com shifts globais, mas assim é seguro para pins)
        for (Bitboard b = peoes; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);
            Bitboard ataques = ataques_peao_bb[to_u8(US)][to_u8(de)];

            // Filtra por máscara de alvo e inimigos
            Bitboard capturas_validas = ataques & inimigos & mask_alvo;

            // Se cravado, restringe à linha do pin
            if ((1ULL << to_u8(de)) & pin_bb) {
                capturas_validas &= pin_masks[to_u8(de)];
            }

            while (capturas_validas) {
                Casa para = bit_para_casa(capturas_validas);
                pop_lsb(capturas_validas);

                if ((1ULL << to_u8(de)) & FILEIRA_PROMOCAO) {
                    add_promocoes(lista, de, para, true, tipo_da_peca(tab.get_peca_em(para)));
                }
                else {
                    add_lance(lista, de, para, MovimentoFlag::Captura, tipo_da_peca(tab.get_peca_em(para)));
                }
            }

            // --- EN PASSANT ---
            // --- EN PASSANT ---
            if (ep_sq != Casa::CasaNula) {              

                // Verifica se o ataque do peão atinge a casa EP e se EP está dentro da máscara alvo
                if (ataques & (1ULL << to_u8(ep_sq))) {                   

                    // calcula a casa do peão que será capturado via en-passant
                    Casa cap_sq = (US == Cor::Branco) ? static_cast<Casa>(to_u8(ep_sq) - 8)
                        : static_cast<Casa>(to_u8(ep_sq) + 8);

                    // Simulação robusta: remova o peão de 'de', remova o peão capturado em cap_sq,
                    // e coloque o peão atacante em ep_sq.
                    Bitboard ocupadas_sim = tab.get_ocupadas();
                    ocupadas_sim &= ~(1ULL << to_u8(de));       // remove o peão que se move
                    ocupadas_sim &= ~(1ULL << to_u8(cap_sq));   // remove o peão capturado (estava em cap_sq)
                    ocupadas_sim |= (1ULL << to_u8(ep_sq));    // coloca o peão em ep_sq

                    // Checa se o rei do lado que move ficou em cheque após a simulação
                    Casa rei_sq = tab.get_casa_rei(US);

                    // Verifica ataques de torre/linha (torre + dama)
                    Bitboard inimigos_torres_damas = tab.get_pecas(THEM, TipoPeca::Torre) | tab.get_pecas(THEM, TipoPeca::Dama);
                    Bitboard ataques_torre = Ataques::get_ataques_torre(rei_sq, ocupadas_sim);

                    // Verifica ataques de bispo/diagonal (bispo + dama)
                    Bitboard inimigos_bispos_damas = tab.get_pecas(THEM, TipoPeca::Bispo) | tab.get_pecas(THEM, TipoPeca::Dama);
                    Bitboard ataques_bispo = Ataques::get_ataques_bispo(rei_sq, ocupadas_sim);

                    bool rei_em_xeque = false;
                    if ((ataques_torre & inimigos_torres_damas) || (ataques_bispo & inimigos_bispos_damas)) {
                        rei_em_xeque = true;                        
                    }

                    // Se rei NÃO estiver em xeque após a simulação, então EP é legal
                    if (!rei_em_xeque) {
                        add_lance(lista, de, ep_sq, MovimentoFlag::EnPassant | MovimentoFlag::Captura, TipoPeca::Peao);                        
                    }
                    else {
                        
                    }
                }
            }

        }

        // --- 2. MOVIMENTOS SILENCIOSOS (AVANÇOS) ---
        if (!APENAS_CAPTURAS) {
            for (Bitboard b = peoes; b; pop_lsb(b)) {
                Casa de = bit_para_casa(b);
                Casa para_um = (US == Cor::Branco) ? static_cast<Casa>(to_u8(de) + 8)
                    : static_cast<Casa>(to_u8(de) - 8);

                // Se a casa à frente está vazia
                if ((1ULL << to_u8(para_um)) & vazias) {
                    // Verifica pin e máscara alvo
                    bool viavel_um = (mask_alvo & (1ULL << to_u8(para_um)));
                    if ((1ULL << to_u8(de)) & pin_bb) {
                        if (!(pin_masks[to_u8(de)] & (1ULL << to_u8(para_um)))) viavel_um = false;
                    }

                    if (viavel_um) {
                        if ((1ULL << to_u8(de)) & FILEIRA_PROMOCAO) {
                            add_promocoes(lista, de, para_um, false, TipoPeca::NUM_TIPOS);
                        }
                        else {
                            add_lance(lista, de, para_um);
                        }
                    }

                    // Avanço Duplo
                    if (((1ULL << to_u8(de)) & FILEIRA_INICIO) && viavel_um) { // Só tenta se o primeiro passo foi possível (caminho livre)
                        Casa para_dois = (US == Cor::Branco) ? static_cast<Casa>(to_u8(de) + 16)
                            : static_cast<Casa>(to_u8(de) - 16);
                        if ((1ULL << to_u8(para_dois)) & vazias) {
                            if (mask_alvo & (1ULL << to_u8(para_dois))) {
                                // Verifica pin para o segundo passo
                                if (!((1ULL << to_u8(de)) & pin_bb) || (pin_masks[to_u8(de)] & (1ULL << to_u8(para_dois)))) {
                                    add_lance(lista, de, para_dois, MovimentoFlag::AvancoDuploPeao);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    /**
     * @brief Gera movimentos de Cavalos.
     */
    template <Cor US, bool APENAS_CAPTURAS>
    void gerar_cavalos(const Tabuleiro& tab, ListaMovimentosPilha& lista,
        Bitboard mask_alvo, Bitboard pin_bb) {
        constexpr Cor THEM = (US == Cor::Branco ? Cor::Preto : Cor::Branco);

        // Cavalos cravados NÃO podem mover (exceto se pin for inexistente no xadrez padrão)
        Bitboard cavalos = tab.get_pecas(US, TipoPeca::Cavalo) & ~pin_bb;
        Bitboard inimigos = tab.get_pecas_por_cor(THEM);

        for (Bitboard b = cavalos; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);
            Bitboard atks = ataques_cavalo_bb[to_u8(de)];

            // Interseção com alvos permitidos
            Bitboard validos = atks & mask_alvo;

            // Filtra: Se apenas capturas, deve atacar inimigo. Senão, apenas não atacar amigo.
            if (APENAS_CAPTURAS) validos &= inimigos;
            else                 validos &= ~tab.get_pecas_por_cor(US);

            while (validos) {
                Casa para = bit_para_casa(validos);
                pop_lsb(validos);

                TipoPeca capturada = TipoPeca::NUM_TIPOS;
                if ((1ULL << to_u8(para)) & inimigos) {
                    capturada = tipo_da_peca(tab.get_peca_em(para));
                    add_lance(lista, de, para, MovimentoFlag::Captura, capturada);
                }
                else {
                    add_lance(lista, de, para);
                }
            }
        }
    }

    /**
     * @brief Gera movimentos de peças deslizantes (Bispo, Torre, Dama).
     */
    template <Cor US, TipoPeca PT, bool APENAS_CAPTURAS>
    void gerar_deslizantes(const Tabuleiro& tab, ListaMovimentosPilha& lista,
        Bitboard mask_alvo, Bitboard pin_bb, const Bitboard pin_masks[64]) {

        constexpr Cor THEM = (US == Cor::Branco ? Cor::Preto : Cor::Branco);
        Bitboard pecas = tab.get_pecas(US, PT);
        Bitboard ocupadas = tab.get_ocupadas();
        Bitboard inimigos = tab.get_pecas_por_cor(THEM);

        for (Bitboard b = pecas; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);

            Bitboard atks;
            if (PT == TipoPeca::Bispo)      atks = Ataques::get_ataques_bispo(de, ocupadas);
            else if (PT == TipoPeca::Torre) atks = Ataques::get_ataques_torre(de, ocupadas);
            else                            atks = Ataques::get_ataques_dama(de, ocupadas); // Dama

            Bitboard validos = atks & mask_alvo;

            // Restrição de Pin
            if ((1ULL << to_u8(de)) & pin_bb) {
                validos &= pin_masks[to_u8(de)];
            }

            if (APENAS_CAPTURAS) validos &= inimigos;
            else                 validos &= ~tab.get_pecas_por_cor(US);

            while (validos) {
                Casa para = bit_para_casa(validos);
                pop_lsb(validos);

                TipoPeca capturada = TipoPeca::NUM_TIPOS;
                if ((1ULL << to_u8(para)) & inimigos) {
                    capturada = tipo_da_peca(tab.get_peca_em(para));
                    add_lance(lista, de, para, MovimentoFlag::Captura, capturada);
                }
                else {
                    add_lance(lista, de, para);
                }
            }
        }
    }

    /**
     * @brief Gera movimentos do Rei (incluindo Roque se APENAS_CAPTURAS for false).
     */
    template <Cor US, bool APENAS_CAPTURAS>
    void gerar_rei(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        constexpr Cor THEM = (US == Cor::Branco ? Cor::Preto : Cor::Branco);

        Bitboard rei_bb = tab.get_pecas(US, TipoPeca::Rei);
        if (!rei_bb) return;

        Casa de = bit_para_casa(rei_bb);
        Bitboard atks = ataques_rei_bb[to_u8(de)];

        // Movimentos normais e capturas
        Bitboard inimigos = tab.get_pecas_por_cor(THEM);
        Bitboard amigos = tab.get_pecas_por_cor(US);
        Bitboard ocupadas = tab.get_ocupadas();

        Bitboard validos = atks;
        if (APENAS_CAPTURAS) validos &= inimigos;
        else                 validos &= ~amigos;

        while (validos) {
            Casa para = bit_para_casa(validos);
            pop_lsb(validos);

            // Verifica se casa destino está atacada
            // Precisamos remover o rei da ocupação para ver ataques de raio-x
            Bitboard ocupadas_sem_rei = ocupadas ^ (1ULL << to_u8(de));

            if (!tab.casa_esta_atacada(para, THEM, ocupadas_sem_rei)) {
                if ((1ULL << to_u8(para)) & inimigos) {
                    TipoPeca capturada = tipo_da_peca(tab.get_peca_em(para));
                    add_lance(lista, de, para, MovimentoFlag::Captura, capturada);
                }
                else {
                    add_lance(lista, de, para);
                }
            }
        }

        // Roque (Nunca é captura)
        if (!APENAS_CAPTURAS) {
            // Verifica se está em xeque na origem
            if (tab.casa_esta_atacada(de, THEM, ocupadas)) return;

            DireitosRoque direitos = tab.get_direitos_roque();

            // Lógica dependente da cor
            if (US == Cor::Branco) {
                // Curto (G1)
                if (direitos.branco_roque_curto) {
                    bool caminho_livre = !(ocupadas & ((1ULL << to_u8(Casa::F1)) | (1ULL << to_u8(Casa::G1))));
                    if (caminho_livre) {
                        if (!tab.casa_esta_atacada(Casa::F1, THEM, ocupadas) &&
                            !tab.casa_esta_atacada(Casa::G1, THEM, ocupadas)) {
                            add_lance(lista, Casa::E1, Casa::G1, MovimentoFlag::Roque);
                        }
                    }
                }
                // Longo (C1)
                if (direitos.branco_roque_longo) {
                    bool caminho_livre = !(ocupadas & ((1ULL << to_u8(Casa::B1)) | (1ULL << to_u8(Casa::C1)) | (1ULL << to_u8(Casa::D1))));
                    if (caminho_livre) {
                        if (!tab.casa_esta_atacada(Casa::D1, THEM, ocupadas) &&
                            !tab.casa_esta_atacada(Casa::C1, THEM, ocupadas)) {
                            add_lance(lista, Casa::E1, Casa::C1, MovimentoFlag::Roque);
                        }
                    }
                }
            }
            else {
                // Preto Curto (G8)
                if (direitos.preto_roque_curto) {
                    bool caminho_livre = !(ocupadas & ((1ULL << to_u8(Casa::F8)) | (1ULL << to_u8(Casa::G8))));
                    if (caminho_livre) {
                        if (!tab.casa_esta_atacada(Casa::F8, THEM, ocupadas) &&
                            !tab.casa_esta_atacada(Casa::G8, THEM, ocupadas)) {
                            add_lance(lista, Casa::E8, Casa::G8, MovimentoFlag::Roque);
                        }
                    }
                }
                // Preto Longo (C8)
                if (direitos.preto_roque_longo) {
                    bool caminho_livre = !(ocupadas & ((1ULL << to_u8(Casa::B8)) | (1ULL << to_u8(Casa::C8)) | (1ULL << to_u8(Casa::D8))));
                    if (caminho_livre) {
                        if (!tab.casa_esta_atacada(Casa::D8, THEM, ocupadas) &&
                            !tab.casa_esta_atacada(Casa::C8, THEM, ocupadas)) {
                            add_lance(lista, Casa::E8, Casa::C8, MovimentoFlag::Roque);
                        }
                    }
                }
            }
        }
    }

    // ===================================================================================
    // DISPATCHER CENTRAL
    // ===================================================================================

    template <Cor US, bool APENAS_CAPTURAS>
    void gerar_tudo(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        constexpr Cor THEM = (US == Cor::Branco ? Cor::Preto : Cor::Branco);

        // 1. Verifica Xeque e Define Máscara de Alvo
        Casa rei_sq = tab.get_casa_rei(US);
        // O bitboard de atacantes precisa ser calculado
        Bitboard atacantes = tab.get_atacantes_de(rei_sq, THEM);

        Bitboard mask_alvo = ~0ULL; // Default: Todo o tabuleiro
        int num_atacantes = (int)__popcnt64(atacantes);

        if (num_atacantes > 0) {
            if (num_atacantes > 1) {
                // Xeque Duplo: Somente movimentos de Rei são permitidos
                gerar_rei<US, APENAS_CAPTURAS>(tab, lista);
                return;
            }
            else {
                // Xeque Simples: Capturar atacante ou bloquear
                Casa sq_atk = bit_para_casa(atacantes);
                mask_alvo = (1ULL << to_u8(sq_atk)); // Captura

                // Se for ataque deslizante (Torre/Bispo/Dama), pode bloquear
                if (tab.get_pecas(THEM, TipoPeca::Cavalo) & atacantes ||
                    tab.get_pecas(THEM, TipoPeca::Peao) & atacantes) {
                    // Ataque de contato não pode ser bloqueado
                }
                else {
                    mask_alvo |= BitTabl::get_linha_entre(rei_sq, sq_atk);
                }
            }
        }

        // 2. Calcula Cravadas (Pins)
        Bitboard pin_bb;
        Bitboard pin_masks[64];
        calcular_cravadas<US>(tab, pin_bb, pin_masks);

        // 3. Gera Movimentos (respeitando pins e target mask)
        gerar_peoes<US, APENAS_CAPTURAS>(tab, lista, mask_alvo, pin_bb, pin_masks);
        gerar_cavalos<US, APENAS_CAPTURAS>(tab, lista, mask_alvo, pin_bb);
        gerar_deslizantes<US, TipoPeca::Bispo, APENAS_CAPTURAS>(tab, lista, mask_alvo, pin_bb, pin_masks);
        gerar_deslizantes<US, TipoPeca::Torre, APENAS_CAPTURAS>(tab, lista, mask_alvo, pin_bb, pin_masks);
        gerar_deslizantes<US, TipoPeca::Dama, APENAS_CAPTURAS>(tab, lista, mask_alvo, pin_bb, pin_masks);

        // Rei gera seus próprios movimentos (já verifica alvos seguros)
        // Se estiver em xeque, gerar_rei ainda é chamado para fugas
        // Se não estiver, inclui roque
        gerar_rei<US, APENAS_CAPTURAS>(tab, lista);
    }

} // namespace anonymous

// ===================================================================================
// IMPLEMENTAÇÃO DA API PÚBLICA
// ===================================================================================

namespace GeradorMovimentos {

    void gerar_movimentos(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        lista.clear();
        if (tab.get_lado_a_jogar() == Cor::Branco) {
            gerar_tudo<Cor::Branco, false>(tab, lista);
        }
        else {
            gerar_tudo<Cor::Preto, false>(tab, lista);
        }
    }

    void gerar_capturas(const Tabuleiro& tab, ListaMovimentosPilha& lista) {
        lista.clear();
        if (tab.get_lado_a_jogar() == Cor::Branco) {
            gerar_tudo<Cor::Branco, true>(tab, lista);
        }
        else {
            gerar_tudo<Cor::Preto, true>(tab, lista);
        }
    }

}