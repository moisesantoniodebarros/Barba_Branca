
/**
 * @brief Implementação do ponto de entrada da busca.
 */
#include "Busca.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include <iostream>

const int INFINITO = 999999;
const int MATE_SCORE = 32000;

Movimento Busca::procurar_melhor_lance(Tabuleiro& tab, int profundidade) {
    Movimento melhor_lance{};
    melhor_lance.de = Casa::A1;
    melhor_lance.para = Casa::A1;

    int melhor_pontuacao = -INFINITO;
    int alfa = -INFINITO;
    int beta = INFINITO;

    ListaMovimentosPilha lista_lances;
    GeradorMovimentos::gerar_movimentos(tab, lista_lances);

    for (const Movimento& lance_atual : lista_lances) {
        EstadoTabuleiro estado_antigo = tab.fazer_movimento(lance_atual);
        int pontuacao = -alphabeta(tab, profundidade - 1, -beta, -alfa);
        tab.desfazer_movimento(lance_atual, estado_antigo);

        if (pontuacao > melhor_pontuacao) {
            melhor_pontuacao = pontuacao;
            melhor_lance = lance_atual;
        }

        if (pontuacao > alfa) alfa = pontuacao;
    }

    return melhor_lance;
}

int Busca::alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta) {
    if (profundidade == 0) {
        return Avaliacao::avaliar(tab);
    }

    ListaMovimentosPilha lista_lances;
    GeradorMovimentos::gerar_movimentos(tab, lista_lances);

    if (lista_lances.empty()) {
        Casa casa_rei = tab.get_casa_rei(tab.get_lado_a_jogar());
        Cor rival = (tab.get_lado_a_jogar() == Cor::Branco) ? Cor::Preto : Cor::Branco;

        if (tab.casa_esta_atacada(casa_rei, rival))
            return -MATE_SCORE + profundidade;
        else
            return 0;
    }

    for (const Movimento& lance_atual : lista_lances) {
        EstadoTabuleiro estado_antigo = tab.fazer_movimento(lance_atual);
        int pontuacao = -alphabeta(tab, profundidade - 1, -beta, -alfa);
        tab.desfazer_movimento(lance_atual, estado_antigo);

        if (pontuacao >= beta)
            return pontuacao;

        if (pontuacao > alfa)
            alfa = pontuacao;
    }

    return alfa;
}

