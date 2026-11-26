#pragma once

#include "Tabuleiro.h"
#include "Pesos.h" // <--- Importa a definição de 'Termo' daqui agora

class Avaliacao {
public:
    static const int PesosFase[6];
    static const int FASE_MAXIMA;

    // Função Principal
    static int avaliar(const Tabuleiro& tab);
    static int calcular_fase(const Tabuleiro& tab);

    // Sub-avaliações (retornam Termo definido em Pesos.h)
    static Termo avaliar_mobilidade(const Tabuleiro& tab, Cor cor);
    static Termo avaliar_seguranca_rei(const Tabuleiro& tab, Cor cor);
    static Termo avaliar_desenvolvimento_e_abertura(const Tabuleiro& tab, Cor cor, int fase);
    static Termo avaliar_termos_adicionais(const Tabuleiro& tab, Cor cor, int fase);

private:
    // Arrays auxiliares internos ou funções helper podem ficar aqui
    // Nota: As tabelas PST (PstPeao, etc) não precisam mais estar declaradas aqui
    // pois agora são acessadas via PESOS global.
};

extern bool usa_nnue;