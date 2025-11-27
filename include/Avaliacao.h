#pragma once
#ifndef AVALIACAO_H
#define AVALIACAO_H

#include "Tabuleiro.h"
#include "Tipos.h"

/**
 * @struct Termo
 * @brief Estrutura para Avaliação Cônica (Tapered Evaluation).
 * @details Armazena pontuação de Meio-Jogo (mg) e Final (eg).
 */
struct Termo {
    int mg; // Middle Game
    int eg; // End Game

    Termo& operator+=(const Termo& rhs) {
        mg += rhs.mg; eg += rhs.eg; return *this;
    }
    Termo operator+(const Termo& rhs) const {
        return { mg + rhs.mg, eg + rhs.eg };
    }
    Termo operator-(const Termo& rhs) const {
        return { mg - rhs.mg, eg - rhs.eg };
    }
    Termo operator*(int i) const {
        return { mg * i, eg * i };
    }
};

class Avaliacao {
public:
    static int avaliar(const Tabuleiro& tab);

private:
    // --- Pesos e Tabelas (Nomes devem ser iguais ao .cpp) ---
    static const int PesosFase[6];
    static const int FASE_MAXIMA = 24;

    static const Termo ValPecas[6];

    // IMPORTANTE: Nomes em CamelCase e tipo Termo
    static const Termo PstPeao[64];
    static const Termo PstCavalo[64];
    static const Termo PstBispo[64];
    static const Termo PstTorre[64];
    static const Termo PstDama[64];
    static const Termo PstRei[64];

    // Bonus baseado no número de casas que a peça pode atacar
    static const Termo MobilidadeCavalo[9];  // 0 a 8 movimentos
    static const Termo MobilidadeBispo[14];  // 0 a 13 movimentos
    static const Termo MobilidadeTorre[15];  // 0 a 14 movimentos
    static const Termo MobilidadeDama[28];   // 0 a 27 movimentos


    static int calcular_fase(const Tabuleiro& tab);
    static Termo avaliar_seguranca_rei(const Tabuleiro& tab, Cor cor);

    static Termo avaliar_mobilidade(const Tabuleiro& tab, Cor cor);
};

#endif // AVALIACAO_H