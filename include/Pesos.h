#pragma once
#include <vector>
#include <string>
#include <iostream>

struct Termo {
    int mg;
    int eg;

    // Operadores para facilitar a matemática
    Termo& operator+=(const Termo& rhs) { mg += rhs.mg; eg += rhs.eg; return *this; }
    Termo& operator-=(const Termo& rhs) { mg -= rhs.mg; eg -= rhs.eg; return *this; }
    Termo operator+(const Termo& rhs) const { return { mg + rhs.mg, eg + rhs.eg }; }
    Termo operator-(const Termo& rhs) const { return { mg - rhs.mg, eg - rhs.eg }; }
    bool operator==(const Termo& rhs) const { return mg == rhs.mg && eg == rhs.eg; }
};

struct PesosGlobais {
    // =========================================================
    // 1. MATERIAL
    // =========================================================
    Termo ValPeao = { 100, 110 };
    Termo ValCavalo = { 320, 280 };
    Termo ValBispo = { 330, 300 };
    Termo ValTorre = { 500, 550 };
    Termo ValDama = { 900, 950 };

    // =========================================================
    // 2. PIECE SQUARE TABLES (PST) - 64 casas
    // =========================================================
    // Inicializados com valores padrão no .cpp para não poluir o .h
    Termo PstPeao[64];
    Termo PstCavalo[64];
    Termo PstBispo[64];
    Termo PstTorre[64];
    Termo PstDama[64];
    Termo PstRei[64];

    // =========================================================
    // 3. MOBILIDADE E SEGURANÇA
    // =========================================================
    // Fatores percentuais (100 = 100% do valor da tabela base)
    int FatorMobilidadeCavalo = 100;
    int FatorMobilidadeBispo = 100;
    int FatorMobilidadeTorre = 100;
    int FatorMobilidadeDama = 100;

    // Tabelas de Mobilidade (Base) - Tamanhos fixos conforme seu código anterior
    Termo MobilidadeCavalo[9];
    Termo MobilidadeBispo[14];
    Termo MobilidadeTorre[15];
    Termo MobilidadeDama[28];

    // Tabela de Segurança do Rei (indexada por perigo)
    // Era: static const int TabelaPenalidadeRei[16]
    // Agora transformamos em Termo (MG/EG) ou mantemos int (MG apenas)
    // Para simplificar e permitir tuning fino, vamos usar int para MG (segurança é conceito MG)
    int TabelaSegurancaRei[16];

    // Peso dos atacantes (indexado por tipo de peça 0..5)
    Termo PesoAtacante[6];

    // =========================================================
    // 4. BÔNUS E PENALIDADES POSICIONAIS
    // =========================================================
    Termo BonusParDeBispos = { 50, 50 };
    Termo CavaloPostoAvancado = { 30, 20 }; // Ranks 4,5,6
    Termo TorreColunaAberta = { 40, 20 };
    Termo TorreColunaSemiAberta = { 20, 10 };

    // Penalidades Abertura
    int PenalidadeDamaPrecoce = 128; // MG
    int PenalidadeBispoNaoDesenvolvido = 18;  // MG
    int PenalidadeTorreDesconectada = 25;  // MG
    int PenalidadeRoqueAtrasado = 20;  // MG
    int PenalidadeCavaloBorda = 15;  // MG
    int BonusControleCentro = 6;   // MG

    // Penalidade por mover a mesma peça duas vezes na abertura
    int PenalidadeMoverDuasVezes = 25; // Valor inicial (MG)


    // =========================================================
    // ESTRUTURA DE PEÕES
    // =========================================================
    Termo PeaoPassado[8];      // Bônus por rank (0..7)
    Termo PeaoIsolado;         // Penalidade
    Termo PeaoDobrado;         // Penalidade
    Termo PeaoConectado;       // Bônus
    Termo PeaoPhalanx;         // Bônus (lado a lado)
    Termo PeaoCentroForte;     // d4/e4
    Termo PeaoCentroMedio;     // c4/f4


    // =========================================================
    // MÉTODOS DE CONTROLE
    // =========================================================

    // Construtor define os valores padrão
    PesosGlobais();

    // Retorna ponteiros para todas as variáveis inteiras para o SPSA
    std::vector<int*> obter_lista_parametros();

    // Persistência
    bool salvar_em_arquivo(const std::string& caminho);
    bool carregar_de_arquivo(const std::string& caminho);
};

extern PesosGlobais PESOS;