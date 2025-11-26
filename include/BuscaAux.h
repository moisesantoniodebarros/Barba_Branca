#pragma once
#ifndef BUSCA_AUX_H
#define BUSCA_AUX_H

#include "tabuleiro.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h" // Para valores das peças
#include "bit_utils.h"


#include <algorithm>

// ===================================================================
// AVALIAÇÃO DE TROCA ESTÁTICA (SEE)
// ===================================================================
namespace SEE {
    // Valores internos para cálculo rápido (Peão..Rei)
    // Nota: Dama=975, Rei=Arbitrariamente alto para não ser trocado
    const int VALORES_SEE[6] = { 100, 320, 330, 500, 975, 20000 };

    /**
     * @brief Encontra a peça atacante de menor valor para uma casa.
     */
    inline Casa get_menor_atacante(const Tabuleiro& tab, Casa casa, Cor cor, Bitboard& atacantes_bb) {
        for (int i = 0; i < to_u8(TipoPeca::Rei); ++i) {
            TipoPeca tp = static_cast<TipoPeca>(i);
            Bitboard atacantes_por_tipo = atacantes_bb & tab.get_pecas(cor, tp);
            if (atacantes_por_tipo) {
                return bit_para_casa(atacantes_por_tipo);
            }
        }
        // Rei é o último recurso
        if (atacantes_bb & tab.get_pecas(cor, TipoPeca::Rei)) {
            return tab.get_casa_rei(cor);
        }
        return Casa::CasaNula;
    }

    /**
     * @brief Calcula se uma troca é favorável (Static Exchange Evaluation).
     * @return >0 se ganha material, <0 se perde, 0 se igual.
     */
    inline int calcular_see(const Tabuleiro& tab, const Movimento& mov) {
        if (mov.peca_capturada == TipoPeca::NUM_TIPOS) return 0;

        int valores_troca[32];
        int indice = 0;

        // 1. Captura inicial
        valores_troca[indice] = VALORES_SEE[to_u8(mov.peca_capturada)];

        Peca peca_atacante = tab.get_peca_em(mov.de);
        int valor_atacante = VALORES_SEE[to_u8(tipo_da_peca(peca_atacante))];

        Casa casa_alvo = mov.para;
        Bitboard ocupadas = tab.get_ocupadas();

        // Remove peças do movimento inicial da ocupação simulada
        ocupadas ^= (1ULL << to_u8(mov.de)) | (1ULL << to_u8(mov.para));

        Cor lado_a_jogar = (tab.get_lado_a_jogar() == Cor::Branco) ? Cor::Preto : Cor::Branco;

        while (true) {
            // Verifica se atingimos o limite do array antes de incrementar
            if (indice >= 31) break;

            indice++;

            Bitboard atacantes = tab.get_atacantes_de(casa_alvo, lado_a_jogar, ocupadas);
            if (!atacantes) break;

            Casa casa_from = get_menor_atacante(tab, casa_alvo, lado_a_jogar, atacantes);
            if (casa_from == Casa::CasaNula) break;

            // Atualiza ocupação (remove a peça que recapturou)
            ocupadas ^= (1ULL << to_u8(casa_from));

            // Valor da troca: O valor da peça que estava lá menos o valor da nova peça
            valores_troca[indice] = valor_atacante - valores_troca[indice - 1];

            // Prepara próxima iteração
            valor_atacante = VALORES_SEE[to_u8(tipo_da_peca(tab.get_peca_em(casa_from)))];
            lado_a_jogar = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
        }

        // Propaga os valores de trás para frente (Minimax)
        while (indice > 0) {
            valores_troca[indice - 1] = -std::max(-valores_troca[indice - 1], valores_troca[indice]);
            indice--;
        }
        return valores_troca[0];
    }
}

// ===================================================================
// SELEÇÃO DE MOVIMENTOS (MOVE PICKER)
// ===================================================================
/**
 * @class MovePickerQuiesce
 * @brief Gera e ordena movimentos para a busca quiescente sob demanda.
 */
class MovePickerQuiesce {
private:
    ListaMovimentosPilha lances;
    int pontuacoes[MAX_LANCES_POR_POSICAO];
    int indice_atual = 0;

public:
    MovePickerQuiesce(const Tabuleiro& tab, bool em_xeque) {
        // Se estiver em xeque, gera tudo (precisa escapar). Se não, só capturas.
        if (em_xeque) {
            GeradorMovimentos::gerar_movimentos(tab, lances);
        }
        else {
            GeradorMovimentos::gerar_capturas(tab, lances);
        }

        score_moves(tab);
    }

    void score_moves(const Tabuleiro& tab) {
        for (int i = 0; i < lances.contador; ++i) {
            const Movimento& mv = lances.lances[i];
            int score = 0;

            // MVV-LVA (Most Valuable Victim - Least Valuable Attacker)
            if (mv.peca_capturada != TipoPeca::NUM_TIPOS) {
                Peca atacante = tab.get_peca_em(mv.de);
                score = (SEE::VALORES_SEE[to_u8(mv.peca_capturada)] * 10) -
                    SEE::VALORES_SEE[to_u8(tipo_da_peca(atacante))];
            }

            if ((mv.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao) {
                score += SEE::VALORES_SEE[to_u8(mv.peca_promocao)] + 1000;
            }

            pontuacoes[i] = score;
        }
    }

    // Retorna o próximo melhor movimento
    Movimento next_move() {
        if (indice_atual >= lances.contador) return Movimento(); // Movimento nulo indica fim

        int melhor = indice_atual;
        for (int j = indice_atual + 1; j < lances.contador; ++j) {
            if (pontuacoes[j] > pontuacoes[melhor]) {
                melhor = j;
            }
        }

        // Swap simples
        std::swap(lances.lances[indice_atual], lances.lances[melhor]);
        std::swap(pontuacoes[indice_atual], pontuacoes[melhor]);

        return lances.lances[indice_atual++];
    }
};

#endif // BUSCA_AUX_H