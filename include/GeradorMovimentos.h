#pragma once

#ifndef GERADOR_MOVIMENTOS_H
#define GERADOR_MOVIMENTOS_H

#include "Tabuleiro.h"
#include "movimento.h"

// Usamos um namespace porque o gerador não precisa guardar estado.
// É apenas uma coleção de funções que operam em um Tabuleiro.
namespace GeradorMovimentos {

    // A função pública principal.
    // Recebe um tabuleiro (const, pois não vamos modificá-lo) e preenche uma lista de movimentos.
    //void gerar_movimentos(const Tabuleiro& tab, ListaMovimentos& lista);
    void gerar_movimentos(const Tabuleiro& tab, ListaMovimentosPilha& lista);

    void gerar_capturas(const Tabuleiro& tab, ListaMovimentosPilha& lista);

}

#endif // GERADOR_MOVIMENTOS_H
