#pragma once

#include "Avaliacao.h" // Necessário para os valores das peças
#include "GeradorMovimentos.h"
#include "Tipos.h"
#include "bit_utils.h"
// ===================================================================
// FERRAMENTA 1: AVALIAÇÃO DE TROCA ESTÁTICA (SEE)
// ===================================================================
namespace SEE {
    // Array com os valores das peças para uso interno do SEE.
    // Retirado da sua classe Avaliacao para fácil acesso.
    const int VALORES_PC[to_u8(TipoPeca::NUM_TIPOS)] = { 100, 320, 330, 500, 975, 10000 };

    /**
     * @brief Encontra a peça de menor valor que ataca uma determinada casa.
     * @details Itera através dos tipos de peça, do peão à dama, e retorna a primeira
     *          peça atacante encontrada.
     * @param tab O tabuleiro.
     * @param casa A casa alvo do ataque.
     * @param cor A cor do lado que está atacando.
     * @param atacantes_bb Bitboard de todas as peças que atacam a casa (já calculado).
     * @return A casa da peça de menor valor que ataca, ou CasaNula se não houver.
     */
    Casa get_menor_atacante(const Tabuleiro& tab, Casa casa, Cor cor, Bitboard& atacantes_bb) {
        // Itera do peão à dama. O rei é tratado separadamente.
        for (int i = 0; i < to_u8(TipoPeca::Rei); ++i) {
            TipoPeca tp = static_cast<TipoPeca>(i);
            Bitboard atacantes_por_tipo = atacantes_bb & tab.get_pecas(cor, tp);
            if (atacantes_por_tipo) {
                return bit_para_casa(atacantes_por_tipo);
            }
        }
        // Verifica o rei por último
        if (atacantes_bb & tab.get_pecas(cor, TipoPeca::Rei)) {
            return tab.get_casa_rei(cor);
        }
        return Casa::CasaNula;
    }

    /**
     * @brief Calcula a pontuação da troca estática para um movimento de captura.
     * @return Um valor positivo se a captura for vantajosa, negativo se não for.
     */
    int calcular_see(const Tabuleiro& tab, const Movimento& mov) {
        if (mov.peca_capturada == TipoPeca::NUM_TIPOS) return 0;

        int pontuacao = 0;
        int proximo_valor_vitima = VALORES_PC[to_u8(tipo_da_peca(tab.get_peca_em(mov.de)))];

        // A pontuação inicial é o valor da peça capturada.
        int placar_ganho[32] = { 0 };
        placar_ganho[0] = VALORES_PC[to_u8(mov.peca_capturada)];

        Casa casa_alvo = mov.para;
        Cor cor_a_jogar = tab.get_lado_a_jogar();
        Bitboard ocupadas = tab.get_ocupadas();

        // Simula a primeira captura
        ocupadas ^= (1ULL << to_u8(mov.de) | 1ULL << to_u8(mov.para));

        // O lado a jogar agora é o oponente
        cor_a_jogar = (cor_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;

        int contador_troca = 1;
        while (true) {

            if (contador_troca >= 32) {
                break;
            }

            Bitboard atacantes = tab.get_atacantes_de(casa_alvo, cor_a_jogar, ocupadas);
            if (!atacantes) break;

            Casa casa_atacante = get_menor_atacante(tab, casa_alvo, cor_a_jogar, atacantes);
            if (casa_atacante == Casa::CasaNula) break;

            // Simula a recaptura, removendo a peça atacante do bitboard de ocupação.
            ocupadas ^= (1ULL << to_u8(casa_atacante));

            // A pontuação da troca é o ganho anterior menos o valor da peça que recapturou.
            placar_ganho[contador_troca] = proximo_valor_vitima - placar_ganho[contador_troca - 1];
            proximo_valor_vitima = VALORES_PC[to_u8(tipo_da_peca(tab.get_peca_em(casa_atacante)))];

            contador_troca++;
            cor_a_jogar = (cor_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
        }

        // Propaga os ganhos/perdas para determinar o resultado final (minimax da sequência).
        while (--contador_troca) {
            placar_ganho[contador_troca - 1] = -std::max(-placar_ganho[contador_troca - 1], placar_ganho[contador_troca]);
        }

        return placar_ganho[0];
    }
}

// ===================================================================
// FERRAMENTA 2: MOVE PICKER PARA A QUIESCÊNCIA
// ===================================================================
class MovePickerQuiesce {
private:
    ListaMovimentosPilha lances;
    int pontuacoes[MAX_LANCES_POR_POSICAO];
    int indice_atual = 0;

public:
    MovePickerQuiesce(const Tabuleiro& tab, bool em_xeque) {
        if (em_xeque) {
            GeradorMovimentos::gerar_movimentos(tab, lances);
        }
        else {
            GeradorMovimentos::gerar_capturas(tab, lances);
        }

        // --- NOVA LÓGICA DE PONTUAÇÃO CONSCIENTE DE AMEAÇAS ---

        const Cor nossa_cor = tab.get_lado_a_jogar();
        const Cor cor_rival = (nossa_cor == Cor::Branco) ? Cor::Preto : Cor::Branco;

        for (int i = 0; i < lances.contador; ++i) {
            const Movimento& mv = lances.lances[i];

            Peca peca_atacante = tab.get_peca_em(mv.de);
            TipoPeca tipo_atacante = tipo_da_peca(peca_atacante);
            int pontuacao_base = 0;

            // 1. PONTUAÇÃO BASE (MVV-LVA)
            if (mv.peca_capturada != TipoPeca::NUM_TIPOS) {
                pontuacao_base = (SEE::VALORES_PC[to_u8(mv.peca_capturada)] * 10) - SEE::VALORES_PC[to_u8(tipo_atacante)];
            }
            if ((mv.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao) {
                pontuacao_base += SEE::VALORES_PC[to_u8(mv.peca_promocao)];
            }

            // 2. BÔNUS DE RESOLUÇÃO DE AMEAÇA (SUA LÓGICA)
            // Verificamos se a peça que se move estava sob ataque.
            Bitboard atacantes_da_peca_que_move = tab.get_atacantes_de(mv.de, cor_rival);

            if (atacantes_da_peca_que_move) {
                // Encontra o atacante de menor valor
                Casa casa_menor_atacante = SEE::get_menor_atacante(tab, mv.de, cor_rival, atacantes_da_peca_que_move);

                if (casa_menor_atacante != Casa::CasaNula) {
                    Peca menor_atacante = tab.get_peca_em(casa_menor_atacante);

                    // Se o valor da nossa peça é maior que o do atacante, é uma ameaça real.
                    if (SEE::VALORES_PC[to_u8(tipo_atacante)] > SEE::VALORES_PC[to_u8(tipo_da_peca(menor_atacante))]) {
                        // O bônus é proporcional ao material que estamos salvando.
                        int material_salvo = SEE::VALORES_PC[to_u8(tipo_atacante)] - SEE::VALORES_PC[to_u8(tipo_da_peca(menor_atacante))];

                        // Adicionamos um bônus massivo para priorizar este lance.
                        // O valor 20000 garante que ele passe na frente de capturas normais.
                        pontuacao_base += 20000 + material_salvo;
                    }
                }
            }

            pontuacoes[i] = pontuacao_base;
        }
    }

    Movimento next_move() {
        if (indice_atual >= lances.contador) {
            return Movimento();
        }

        int melhor_indice = indice_atual;
        for (int j = indice_atual + 1; j < lances.contador; ++j) {
            if (pontuacoes[j] > pontuacoes[melhor_indice]) {
                melhor_indice = j;
            }
        }

        std::swap(lances.lances[indice_atual], lances.lances[melhor_indice]);
        std::swap(pontuacoes[indice_atual], pontuacoes[melhor_indice]);

        return lances.lances[indice_atual++];
    }
};
