#pragma once

#ifndef MOVIMENTO_H
#define MOVIMENTO_H

#include "tipos.h"
#include <vector>
#include <string>

// Flags para marcar movimentos especiais (roque, en passant, etc.)
enum MovimentoFlag : u8 {
    Nenhum,
    EnPassant,
    Roque,
    Promocao
};

struct Movimento {
    Casa de;
    Casa para;
    TipoPeca promocao = TipoPeca::Dama; // Peça para a qual se promove (Dama por padrão)
    MovimentoFlag flag = MovimentoFlag::Nenhum;

    // Construtores para facilitar a criação de movimentos
    Movimento() = default;
    Movimento(Casa de, Casa para, MovimentoFlag flag = MovimentoFlag::Nenhum, TipoPeca promo = TipoPeca::Dama)
        : de(de), para(para), flag(flag), promocao(promo) {
    }

    // Função para converter o movimento em uma string (ex: "e2e4", "g1f3", "e7e8q")
    std::string to_uci_string() const;
};

// Usamos std::vector, a lista moderna do C++, para armazenar os movimentos.
// Ela cresce dinamicamente e gerencia a memória para nós.
using ListaMovimentos = std::vector<Movimento>;

//Nota: Deixamos a implementação de to_uci_string para depois, quando formos criar o movimento.cpp

#endif // MOVIMENTO_H
