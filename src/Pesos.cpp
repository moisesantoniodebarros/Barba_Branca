#include "Pesos.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <cmath>
#include <iostream>

// Instância Global
PesosGlobais PESOS;

// =========================================================
// CONSTRUTOR - INICIALIZAÇÃO DOS VALORES PADRÃO
// =========================================================
PesosGlobais::PesosGlobais() {

    // -----------------------------------------------------
    // 1. MATERIAL (Base)
    // -----------------------------------------------------
    ValPeao = { 100, 110 };
    ValCavalo = { 320, 280 };
    ValBispo = { 330, 300 };
    ValTorre = { 500, 550 };
    ValDama = { 900, 950 };

    // -----------------------------------------------------
    // 2. PIECE SQUARE TABLES (PST)
    // -----------------------------------------------------
    // Valores copiados da sua definição original

    const Termo defPstPeao[64] = {
        {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
        {50,50},{50,50},{50,50},{50,50},{50,50},{50,50},{50,50},{50,50},
        {10,10},{10,10},{20,20},{30,30},{30,30},{20,20},{10,10},{10,10},
        {5,5},{5,5},{10,20},{25,40},{25,40},{10,20},{5,5},{5,5},
        {0,10},{0,10},{0,20},{20,40},{20,40},{0,20},{0,10},{0,10},
        {5,10},{-5,10},{-10,20},{0,30},{0,30},{-10,20},{-5,10},{5,10},
        {5,10},{10,10},{10,10},{-20,20},{-20,20},{10,10},{10,10},{5,10},
        {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0}
    };

    const Termo defPstCavalo[64] = {
        {-50,-50},{-40,-40},{-30,-30},{-30,-30},{-30,-30},{-30,-30},{-40,-40},{-50,-50},
        {-40,-40},{-20,-20},{0,0},{0,0},{0,0},{0,0},{-20,-20},{-40,-40},
        {-30,-30},{0,0},{10,10},{15,15},{15,15},{10,10},{0,0},{-30,-30},
        {-30,-30},{5,5},{15,15},{20,20},{20,20},{15,15},{5,5},{-30,-30},
        {-30,-30},{0,0},{15,15},{20,20},{20,20},{15,15},{0,0},{-30,-30},
        {-30,-30},{5,5},{10,10},{15,15},{15,15},{10,10},{5,5},{-30,-30},
        {-40,-40},{-20,-20},{0,0},{5,5},{5,5},{0,0},{-20,-20},{-40,-40},
        {-50,-50},{-40,-40},{-30,-30},{-30,-30},{-30,-30},{-30,-30},{-40,-40},{-50,-50}
    };

    const Termo defPstBispo[64] = {
        {-20,-20},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-20,-20},
        {-10,-10},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{-10,-10},
        {-10,-10},{0,0},{5,5},{10,10},{10,10},{5,5},{0,0},{-10,-10},
        {-10,-10},{5,5},{5,5},{10,10},{10,10},{5,5},{5,5},{-10,-10},
        {-10,-10},{0,0},{10,10},{10,10},{10,10},{10,10},{0,0},{-10,-10},
        {-10,-10},{10,10},{10,10},{10,10},{10,10},{10,10},{10,10},{-10,-10},
        {-10,-10},{5,5},{0,0},{0,0},{0,0},{0,0},{5,5},{-10,-10},
        {-20,-20},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-20,-20}
    };

    const Termo defPstTorre[64] = {
        {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
        {5,5},{10,10},{10,10},{10,10},{10,10},{10,10},{10,10},{5,5},
        {-5,-5},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{-5,-5},
        {-5,-5},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{-5,-5},
        {-5,-5},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{-5,-5},
        {-5,-5},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{-5,-5},
        {-5,-5},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{-5,-5},
        {0,0},{0,0},{0,0},{5,5},{5,5},{0,0},{0,0},{0,0}
    };

    const Termo defPstDama[64] = {
        {-20,-20},{-10,-10},{-10,-10},{-5,-5},{-5,-5},{-10,-10},{-10,-10},{-20,-20},
        {-10,-10},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{-10,-10},
        {-10,-10},{0,0},{5,5},{5,5},{5,5},{5,5},{0,0},{-10,-10},
        {-5,-5},{0,0},{5,5},{5,5},{5,5},{5,5},{0,0},{-5,-5},
        {0,0},{0,0},{5,5},{5,5},{5,5},{5,5},{0,0},{0,0},
        {-10,-10},{5,5},{5,5},{5,5},{5,5},{5,5},{5,5},{-10,-10},
        {-10,-10},{0,0},{5,5},{0,0},{0,0},{5,5},{0,0},{-10,-10},
        {-20,-20},{-10,-10},{-10,-10},{-5,-5},{-5,-5},{-10,-10},{-10,-10},{-20,-20}
    };

    const Termo defPstRei[64] = {
        {-30,-50},{-40,-40},{-40,-30},{-50,-20},{-50,-20},{-40,-30},{-40,-40},{-30,-50},
        {-30,-30},{-40,-20},{-40,-10},{-50,0},{-50,0},{-40,-10},{-40,-20},{-30,-30},
        {-30,-30},{-40,-10},{-40,20},{-50,30},{-50,30},{-40,20},{-40,-10},{-30,-30},
        {-30,-30},{-40,-10},{-40,30},{-50,40},{-50,40},{-40,30},{-40,-10},{-30,-30},
        {-20,-30},{-30,-10},{-30,30},{-40,40},{-40,40},{-30,30},{-30,-10},{-20,-30},
        {-10,-30},{-20,-10},{-20,20},{-20,30},{-20,30},{-20,20},{-20,-10},{-10,-30},
        {20,-30},{20,-10},{0,0},{0,10},{0,10},{0,0},{20,-10},{20,-30},
        {20,-50},{30,-30},{10,-30},{0,-30},{0,-30},{10,-30},{30,-30},{20,-50}
    };

    // Copia para as variáveis membros
    for (int i = 0; i < 64; ++i) {
        PstPeao[i] = defPstPeao[i];
        PstCavalo[i] = defPstCavalo[i];
        PstBispo[i] = defPstBispo[i];
        PstTorre[i] = defPstTorre[i];
        PstDama[i] = defPstDama[i];
        PstRei[i] = defPstRei[i];
    }

    // -----------------------------------------------------
    // 3. MOBILIDADE E SEGURANÇA
    // -----------------------------------------------------
    FatorMobilidadeCavalo = 100;
    FatorMobilidadeBispo = 100;
    FatorMobilidadeTorre = 100;
    FatorMobilidadeDama = 100;

    const Termo defMobCav[9] = { {-20,-30},{-15,-20},{-10,-10},{-5,-5},{0,0},{5,5},{10,10},{15,15},{20,20} };
    for (int i = 0; i < 9; i++) MobilidadeCavalo[i] = defMobCav[i];

    const Termo defMobBis[14] = { {-20,-30},{-15,-20},{-10,-10},{-5,-5},{0,0},{5,5},{10,10},{15,15},{20,20},{25,25},{30,30},{35,35},{40,40},{45,45} };
    for (int i = 0; i < 14; i++) MobilidadeBispo[i] = defMobBis[i];

    const Termo defMobTor[15] = { {-20,-30},{-15,-20},{-10,-10},{-5,-5},{0,0},{5,5},{10,10},{15,15},{20,20},{25,25},{30,30},{35,35},{40,40},{45,45},{50,50} };
    for (int i = 0; i < 15; i++) MobilidadeTorre[i] = defMobTor[i];

    const Termo defMobDam[28] = {
        {-20,-30},{-15,-20},{-10,-10},{-5,-5},{-5,-5},{0,0},{0,0},{5,5},{5,5},
        {10,10},{10,10},{15,15},{15,15},{20,20},{20,20},{25,25},{25,25},{30,30},
        {30,30},{35,35},{35,35},{40,40},{40,40},{45,45},{45,45},{50,50},{50,50},{50,50}
    };
    for (int i = 0; i < 28; i++) MobilidadeDama[i] = defMobDam[i];

    // Segurança do Rei (Valores MG apenas, ou simplificado)
    const int defSegRei[16] = { 0,0,10,30,70,120,180,250,350,450,600,700,800,900,900,900 };
    for (int i = 0; i < 16; i++) TabelaSegurancaRei[i] = defSegRei[i];

    // Peso Atacante (Índice = TipoPeca)
    PesoAtacante[0] = { 0,0 }; // Nada
    PesoAtacante[1] = { 0,0 }; // Peão (usado?)
    PesoAtacante[2] = { 2,1 }; // Cavalo
    PesoAtacante[3] = { 2,1 }; // Bispo
    PesoAtacante[4] = { 3,2 }; // Torre
    PesoAtacante[5] = { 5,3 }; // Dama

    // -----------------------------------------------------
    // 4. ESTRUTURA DE PEÕES
    // -----------------------------------------------------
    Termo passados[8] = {
        {0,0}, {5,10}, {10,20}, {20,40}, {40,70}, {70,120}, {130,200}, {0,0}
    };
    for (int i = 0; i < 8; i++) PeaoPassado[i] = passados[i];

    PeaoIsolado = { -10, -15 };
    PeaoDobrado = { -10, -15 };
    PeaoConectado = { 5, 10 };
    PeaoPhalanx = { 5, 5 };
    PeaoCentroForte = { 15, 5 }; // Controle casas centrais
    PeaoCentroMedio = { 8, 0 };

    // -----------------------------------------------------
    // 5. BÔNUS E PENALIDADES
    // -----------------------------------------------------
    BonusParDeBispos = { 50, 50 };
    CavaloPostoAvancado = { 30, 20 };
    TorreColunaAberta = { 40, 20 };
    TorreColunaSemiAberta = { 20, 10 };

    PenalidadeDamaPrecoce = 128;
    PenalidadeBispoNaoDesenvolvido = 18;
    PenalidadeTorreDesconectada = 25;
    PenalidadeRoqueAtrasado = 20;
    PenalidadeCavaloBorda = 15;
    BonusControleCentro = 6;
	PenalidadeMoverDuasVezes = 25;
}

// =========================================================
// REGISTRO NO TUNER (SPSA)
// =========================================================
std::vector<int*> PesosGlobais::obter_lista_parametros() {
    std::vector<int*> p;

    // Material
    p.push_back(&ValCavalo.mg); p.push_back(&ValCavalo.eg);
    p.push_back(&ValBispo.mg);  p.push_back(&ValBispo.eg);
    p.push_back(&ValTorre.mg);  p.push_back(&ValTorre.eg);
    p.push_back(&ValDama.mg);   p.push_back(&ValDama.eg);

    // PSTs
    for (int i = 0; i < 64; ++i) { p.push_back(&PstPeao[i].mg); p.push_back(&PstPeao[i].eg); }
    for (int i = 0; i < 64; ++i) { p.push_back(&PstCavalo[i].mg); p.push_back(&PstCavalo[i].eg); }
    for (int i = 0; i < 64; ++i) { p.push_back(&PstBispo[i].mg); p.push_back(&PstBispo[i].eg); }
    for (int i = 0; i < 64; ++i) { p.push_back(&PstTorre[i].mg); p.push_back(&PstTorre[i].eg); }
    for (int i = 0; i < 64; ++i) { p.push_back(&PstDama[i].mg); p.push_back(&PstDama[i].eg); }
    for (int i = 0; i < 64; ++i) { p.push_back(&PstRei[i].mg); p.push_back(&PstRei[i].eg); }

    // Mobilidade
    p.push_back(&FatorMobilidadeCavalo);
    p.push_back(&FatorMobilidadeBispo);
    p.push_back(&FatorMobilidadeTorre);
    p.push_back(&FatorMobilidadeDama);

    for (auto& t : MobilidadeCavalo) { p.push_back(&t.mg); p.push_back(&t.eg); }
    for (auto& t : MobilidadeBispo) { p.push_back(&t.mg); p.push_back(&t.eg); }
    for (auto& t : MobilidadeTorre) { p.push_back(&t.mg); p.push_back(&t.eg); }
    for (auto& t : MobilidadeDama) { p.push_back(&t.mg); p.push_back(&t.eg); }

    // Segurança
    for (int& v : TabelaSegurancaRei) p.push_back(&v);
    for (int i = 1; i < 6; ++i) { p.push_back(&PesoAtacante[i].mg); p.push_back(&PesoAtacante[i].eg); }

    // Peões
    for (int i = 0; i < 8; ++i) { p.push_back(&PeaoPassado[i].mg); p.push_back(&PeaoPassado[i].eg); }
    p.push_back(&PeaoIsolado.mg);     p.push_back(&PeaoIsolado.eg);
    p.push_back(&PeaoDobrado.mg);     p.push_back(&PeaoDobrado.eg);
    p.push_back(&PeaoConectado.mg);   p.push_back(&PeaoConectado.eg);
    p.push_back(&PeaoPhalanx.mg);     p.push_back(&PeaoPhalanx.eg);
    p.push_back(&PeaoCentroForte.mg); p.push_back(&PeaoCentroForte.eg);
    p.push_back(&PeaoCentroMedio.mg); p.push_back(&PeaoCentroMedio.eg);

    // Bônus
    p.push_back(&BonusParDeBispos.mg);      p.push_back(&BonusParDeBispos.eg);
    p.push_back(&CavaloPostoAvancado.mg);   p.push_back(&CavaloPostoAvancado.eg);
    p.push_back(&TorreColunaAberta.mg);     p.push_back(&TorreColunaAberta.eg);
    p.push_back(&TorreColunaSemiAberta.mg); p.push_back(&TorreColunaSemiAberta.eg);

    p.push_back(&PenalidadeDamaPrecoce);
    p.push_back(&PenalidadeBispoNaoDesenvolvido);
    p.push_back(&PenalidadeTorreDesconectada);
    p.push_back(&PenalidadeRoqueAtrasado);
    p.push_back(&PenalidadeCavaloBorda);
    p.push_back(&BonusControleCentro);

    p.push_back(&PenalidadeMoverDuasVezes);

    return p;
}

// =========================================================
// SALVAR EM ARQUIVO
// =========================================================
bool PesosGlobais::salvar_em_arquivo(const std::string& caminho) {
    std::ofstream arq(caminho);
    if (!arq.is_open()) return false;

    // Helpers
    auto wTermo = [&](const std::string& key, const Termo& t) {
        arq << key << " " << t.mg << " " << t.eg << "\n";
        };
    auto wInt = [&](const std::string& key, int v) {
        arq << key << " " << v << "\n";
        };
    auto wArray = [&](const std::string& key, const Termo* arr, int tam) {
        for (int i = 0; i < tam; ++i) {
            arq << key << "_" << i << " " << arr[i].mg << " " << arr[i].eg << "\n";
        }
        };

    wTermo("ValPeao", ValPeao);
    wTermo("ValCavalo", ValCavalo);
    wTermo("ValBispo", ValBispo);
    wTermo("ValTorre", ValTorre);
    wTermo("ValDama", ValDama);

    wArray("PstPeao", PstPeao, 64);
    wArray("PstCavalo", PstCavalo, 64);
    wArray("PstBispo", PstBispo, 64);
    wArray("PstTorre", PstTorre, 64);
    wArray("PstDama", PstDama, 64);
    wArray("PstRei", PstRei, 64);

    wInt("FatorMobCav", FatorMobilidadeCavalo);
    wInt("FatorMobBis", FatorMobilidadeBispo);
    wInt("FatorMobTor", FatorMobilidadeTorre);
    wInt("FatorMobDam", FatorMobilidadeDama);

    wArray("MobCavalo", MobilidadeCavalo, 9);
    wArray("MobBispo", MobilidadeBispo, 14);
    wArray("MobTorre", MobilidadeTorre, 15);
    wArray("MobDama", MobilidadeDama, 28);

    for (int i = 0; i < 16; ++i) arq << "SegRei_" << i << " " << TabelaSegurancaRei[i] << "\n";
    wArray("PesoAtk", PesoAtacante, 6);

    wArray("PeaoPassado", PeaoPassado, 8);
    wTermo("PeaoIsolado", PeaoIsolado);
    wTermo("PeaoDobrado", PeaoDobrado);
    wTermo("PeaoConectado", PeaoConectado);
    wTermo("PeaoPhalanx", PeaoPhalanx);
    wTermo("PeaoCentroForte", PeaoCentroForte);
    wTermo("PeaoCentroMedio", PeaoCentroMedio);

    wTermo("BonusParBispos", BonusParDeBispos);
    wTermo("PostoAvancado", CavaloPostoAvancado);
    wTermo("TorreAberta", TorreColunaAberta);
    wTermo("TorreSemi", TorreColunaSemiAberta);

    wInt("PenDamaPrecoce", PenalidadeDamaPrecoce);
    wInt("PenBispoNaoDes", PenalidadeBispoNaoDesenvolvido);
    wInt("PenTorreDesc", PenalidadeTorreDesconectada);
    wInt("PenRoqueAtras", PenalidadeRoqueAtrasado);
    wInt("PenCavaloBorda", PenalidadeCavaloBorda);
    wInt("BonusCentro", BonusControleCentro);
	wInt("PenMoverDuasVezes", PenalidadeMoverDuasVezes);

    return true;
}

// =========================================================
// CARREGAR DE ARQUIVO
// =========================================================
bool PesosGlobais::carregar_de_arquivo(const std::string& caminho) {
    std::ifstream arq(caminho);
    if (!arq.is_open()) return false;

    std::string chave;
    while (arq >> chave) {
        // Material
        if (chave == "ValPeao") { arq >> ValPeao.mg >> ValPeao.eg; }
        else if (chave == "ValCavalo") { arq >> ValCavalo.mg >> ValCavalo.eg; }
        else if (chave == "ValBispo") { arq >> ValBispo.mg >> ValBispo.eg; }
        else if (chave == "ValTorre") { arq >> ValTorre.mg >> ValTorre.eg; }
        else if (chave == "ValDama") { arq >> ValDama.mg >> ValDama.eg; }

        // Fatores de Mobilidade
        else if (chave == "FatorMobCav") arq >> FatorMobilidadeCavalo;
        else if (chave == "FatorMobBis") arq >> FatorMobilidadeBispo;
        else if (chave == "FatorMobTor") arq >> FatorMobilidadeTorre;
        else if (chave == "FatorMobDam") arq >> FatorMobilidadeDama;

        // Bônus/Penalidades Simples
        else if (chave == "BonusParBispos") { arq >> BonusParDeBispos.mg >> BonusParDeBispos.eg; }
        else if (chave == "PostoAvancado") { arq >> CavaloPostoAvancado.mg >> CavaloPostoAvancado.eg; }
        else if (chave == "TorreAberta") { arq >> TorreColunaAberta.mg >> TorreColunaAberta.eg; }
        else if (chave == "TorreSemi") { arq >> TorreColunaSemiAberta.mg >> TorreColunaSemiAberta.eg; }

        else if (chave == "PenDamaPrecoce") arq >> PenalidadeDamaPrecoce;
        else if (chave == "PenBispoNaoDes") arq >> PenalidadeBispoNaoDesenvolvido;
        else if (chave == "PenTorreDesc") arq >> PenalidadeTorreDesconectada;
        else if (chave == "PenRoqueAtras") arq >> PenalidadeRoqueAtrasado;
        else if (chave == "PenCavaloBorda") arq >> PenalidadeCavaloBorda;
        else if (chave == "BonusCentro") arq >> BonusControleCentro;
		else if (chave == "PenMoverDuasVezes") arq >> PenalidadeMoverDuasVezes;

        // Termos de Peões
        else if (chave == "PeaoIsolado") { arq >> PeaoIsolado.mg >> PeaoIsolado.eg; }
        else if (chave == "PeaoDobrado") { arq >> PeaoDobrado.mg >> PeaoDobrado.eg; }
        else if (chave == "PeaoConectado") { arq >> PeaoConectado.mg >> PeaoConectado.eg; }
        else if (chave == "PeaoPhalanx") { arq >> PeaoPhalanx.mg >> PeaoPhalanx.eg; }
        else if (chave == "PeaoCentroForte") { arq >> PeaoCentroForte.mg >> PeaoCentroForte.eg; }
        else if (chave == "PeaoCentroMedio") { arq >> PeaoCentroMedio.mg >> PeaoCentroMedio.eg; }

        // Arrays (Detecção via underscore '_')
        else {
            size_t underscore = chave.find_last_of('_');
            if (underscore != std::string::npos) {
                std::string base = chave.substr(0, underscore);
                int idx = 0;
                try { idx = std::stoi(chave.substr(underscore + 1)); }
                catch (...) { continue; }

                if (base == "PstPeao") { arq >> PstPeao[idx].mg >> PstPeao[idx].eg; }
                else if (base == "PstCavalo") { arq >> PstCavalo[idx].mg >> PstCavalo[idx].eg; }
                else if (base == "PstBispo") { arq >> PstBispo[idx].mg >> PstBispo[idx].eg; }
                else if (base == "PstTorre") { arq >> PstTorre[idx].mg >> PstTorre[idx].eg; }
                else if (base == "PstDama") { arq >> PstDama[idx].mg >> PstDama[idx].eg; }
                else if (base == "PstRei") { arq >> PstRei[idx].mg >> PstRei[idx].eg; }

                else if (base == "MobCavalo") { arq >> MobilidadeCavalo[idx].mg >> MobilidadeCavalo[idx].eg; }
                else if (base == "MobBispo") { arq >> MobilidadeBispo[idx].mg >> MobilidadeBispo[idx].eg; }
                else if (base == "MobTorre") { arq >> MobilidadeTorre[idx].mg >> MobilidadeTorre[idx].eg; }
                else if (base == "MobDama") { arq >> MobilidadeDama[idx].mg >> MobilidadeDama[idx].eg; }

                else if (base == "SegRei") { arq >> TabelaSegurancaRei[idx]; }
                else if (base == "PesoAtk") { arq >> PesoAtacante[idx].mg >> PesoAtacante[idx].eg; }

                else if (base == "PeaoPassado") { arq >> PeaoPassado[idx].mg >> PeaoPassado[idx].eg; }
            }
        }
    }
    return true;
}