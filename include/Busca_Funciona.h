#pragma once
#ifndef BUSCA_H
#define BUSCA_H

#include "movimento.h"
#include "tabuleiro.h"

class Busca {
public:
    Movimento procurar_melhor_lance(Tabuleiro& tab, int profundidade);

private:
    int alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta);
};

#endif // BUSCA_H
