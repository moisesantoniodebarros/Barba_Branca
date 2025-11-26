#pragma once
#ifndef AVALIACAO_H
#define AVALIACAO_H

#include "Tabuleiro.h"
#include "Tipos.h"

/**
 * @struct Termo
 * @brief Estrutura para Avaliação Cônica (Tapered Evaluation).
 * @details Armazena pontuação de Meio-Jogo (mg) e Final (eg) simultaneamente.
 */
struct Termo {
    int mg; // Middle Game score
    int eg; // End Game score

    // Sobrecarga de operadores para facilitar a matemática vetorial
    Termo& operator+=(const Termo& rhs) {
        mg += rhs.mg;
        eg += rhs.eg;
        return *this;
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

/**
 * @class Avaliacao
 * @brief Classe estática responsável pela análise posicional e material.
 */
class Avaliacao {
public:
    /**
     * @brief Avalia a posição do tabuleiro.
     * @return Pontuação em centipawns relativa ao lado a jogar.
     */
    static int avaliar(const Tabuleiro& tab);

private:
    // --- Pesos de Fase (para interpolação) ---
    static const int PesosFase[6]; // P, N, B, R, Q, K
    static const int FASE_MAXIMA = 24;

    // --- Valores das Peças {MG, EG} ---
    static const Termo ValPecas[6];

    // --- Tabelas Posição-Peça (PST) ---
    // Definidas como Termo para terem valores diferentes na abertura e no final.
    static const Termo PstPeao[64];
    static const Termo PstCavalo[64];
    static const Termo PstBispo[64];
    static const Termo PstTorre[64];
    static const Termo PstDama[64];
    static const Termo PstRei[64];

    // --- Helpers ---

    /** @brief Calcula em que fase o jogo está (0=Final, 24=Abertura). */
    static int calcular_fase(const Tabuleiro& tab);

    /** @brief Avalia a segurança do rei (penalidades por exposição). */
    static Termo avaliar_seguranca_rei(const Tabuleiro& tab, Cor cor);
};

#endif // AVALIACAO_H