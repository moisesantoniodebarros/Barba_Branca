#pragma once
#ifndef PESOS_H
#define PESOS_H

#include "Avaliacao.h" 

struct GlobalPesos {
    // PEÕES
    Termo PeaoCentroForte;
    Termo PeaoCentroMedio;
    Termo PeaoPassado[8];
    Termo PeaoIsolado;
    Termo PeaoDobrado;
    Termo PeaoAtrasado;
    Termo PeaoConectado;
    Termo PeaoPhalanx;

    // MOBILIDADE
    int FatorMobilidadeCavalo;
    int FatorMobilidadeBispo;
    int FatorMobilidadeTorre;
    int FatorMobilidadeDama;

    // DAMA
    int PenalidadeDamaPrecoce;

    // Torres
    Termo TorreColunaAberta;     // Sem peões na coluna
    Termo TorreColunaSemiAberta; // Apenas peões inimigos na coluna

    // Cavalos
    Termo CavaloPostoAvancado;   // Cavalo protegido por peão no campo inimigo

    // Bispos
    Termo BonusParDeBispos;      // Ter os dois bispos

    // MATERIAL
    Termo ValCavalo;
    Termo ValBispo;
    Termo ValTorre;
    Termo ValDama;

    GlobalPesos() {
        // --- VALORES OTIMIZADOS PELO SPSA (Iteração 999) ---
        
        //for (int i = 0; i < 8; ++i) PeaoPassado[i] = { i * 5, i * 10 };

        // =========================================
        // COPIE E COLE ISSO NO CONSTRUTOR DE Pesos.h
        // =========================================

        // --- PEOES ---
        PeaoCentroForte = { 43, 49 };
        PeaoCentroMedio = { -71, 5 };
        PeaoIsolado = { -15, -17 };
        PeaoDobrado = { -44, -25 };
        PeaoAtrasado = { -10, -10 };
        PeaoConectado = { -8, 10 };
        PeaoPhalanx = { 9, 15 };

        for (int i = 0; i < 8; ++i) PeaoPassado[i] = { i * 5, i * 10 };

        // --- MOBILIDADE ---
        FatorMobilidadeCavalo = 153;
        FatorMobilidadeBispo = 101;
        FatorMobilidadeTorre = 13;
        FatorMobilidadeDama = 99;

        // --- DAMA ---
        PenalidadeDamaPrecoce = 149;

        // --- ESTRATEGIA ---
        TorreColunaAberta = { 45, 29 };
        TorreColunaSemiAberta = { 57, 10 };
        CavaloPostoAvancado = { 3, 20 };
        BonusParDeBispos = { 41, 49 };

        // --- MATERIAL ---
        ValCavalo = { 371, 280 };
        ValBispo = { 245, 300 };
        ValTorre = { 489, 550 };
        ValDama = { 900, 950 };
       // =========================================
    }
};

extern GlobalPesos PESOS;

#endif