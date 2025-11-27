#include "SPSA.h"
#include "Pesos.h"
#include "Busca.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include <iostream>
#include <random>
#include <cmath>
#include <iomanip>
#include <algorithm> // std::max, std::min

// =========================================================
// DEFINIÇÃO DOS PARÂMETROS PARA TUNING (TUDO)
// =========================================================
std::vector<int*> SPSA::obter_referencias_pesos() {
    std::vector<int*> p;

    // --- 1. PEÕES (Estrutura e Centro) ---
    p.push_back(&PESOS.PeaoCentroForte.mg);
    p.push_back(&PESOS.PeaoCentroForte.eg);
    p.push_back(&PESOS.PeaoCentroMedio.mg);
    p.push_back(&PESOS.PeaoIsolado.mg);
    p.push_back(&PESOS.PeaoIsolado.eg);
    p.push_back(&PESOS.PeaoDobrado.mg);
    p.push_back(&PESOS.PeaoConectado.mg);
    p.push_back(&PESOS.PeaoPhalanx.mg);

    // --- 2. MOBILIDADE ---
    p.push_back(&PESOS.FatorMobilidadeCavalo);
    p.push_back(&PESOS.FatorMobilidadeBispo);
    p.push_back(&PESOS.FatorMobilidadeTorre);
    p.push_back(&PESOS.FatorMobilidadeDama);

    // --- 3. DAMA ---
    p.push_back(&PESOS.PenalidadeDamaPrecoce);

    // --- 4. ESTRATÉGIA (Novas Variáveis) ---
    p.push_back(&PESOS.TorreColunaAberta.mg);
    p.push_back(&PESOS.TorreColunaAberta.eg);
    p.push_back(&PESOS.TorreColunaSemiAberta.mg);
    p.push_back(&PESOS.CavaloPostoAvancado.mg);
    p.push_back(&PESOS.BonusParDeBispos.mg);
    p.push_back(&PESOS.BonusParDeBispos.eg);

    // --- 5. MATERIAL (Meio-Jogo) ---
    p.push_back(&PESOS.ValCavalo.mg);
    p.push_back(&PESOS.ValBispo.mg);
    p.push_back(&PESOS.ValTorre.mg);
    // ValDama geralmente é fixo como referência, mas podemos tunar

    return p;
}

// =========================================================
// VERIFICAÇÃO DE FIM DE JOGO
// =========================================================
int verificar_fim_jogo_regras(const Tabuleiro& tab) {
    ListaMovimentosPilha legais;
    GeradorMovimentos::gerar_movimentos(tab, legais);

    if (legais.contador == 0) {
        bool xeque = tab.casa_esta_atacada(tab.get_casa_rei(tab.get_lado_a_jogar()),
            (tab.get_lado_a_jogar() == Cor::Branco ? Cor::Preto : Cor::Branco));

        if (xeque) return (tab.get_lado_a_jogar() == Cor::Branco) ? 2 : 1;
        else return 3;
    }

    if (tab.get_contador_regra50() >= 100) return 3;
    if (__popcnt64(tab.get_ocupadas()) == 2) return 3;

    return 0;
}

// =========================================================
// LOOP PRINCIPAL DO SPSA
// =========================================================
void SPSA::tunar(int iteracoes) {
    std::cout << "=== INICIANDO TUNING COMPLETO (" << iteracoes << " iteracoes) ===" << std::endl;

    auto parametros = obter_referencias_pesos();
    int n_params = (int)parametros.size();

    Busca motor;
    std::mt19937 rng(std::random_device{}());
    std::bernoulli_distribution dist(0.5);

    for (int k = 0; k < iteracoes; ++k) {
        double ck = c / std::pow(k + 1 + A, 0.101);
        double ak = a / std::pow(k + 1 + A, 0.602);

        std::vector<int> delta(n_params);
        std::vector<int> pesos_originais(n_params);

        for (int i = 0; i < n_params; ++i) {
            delta[i] = dist(rng) ? 1 : -1;
            pesos_originais[i] = *parametros[i];
        }

        double resultado = jogar_partida(delta, motor);

        // Log periódico resumido
        if (k % 10 == 0 || resultado != 0.5) {
            std::cout << "Iter " << std::setw(4) << k
                << " | Res: " << std::fixed << std::setprecision(1) << resultado
                << " | PeaoCentro: " << PESOS.PeaoCentroForte.mg
                << " | DamaPen: " << PESOS.PenalidadeDamaPrecoce
                << " | TorreAb: " << PESOS.TorreColunaAberta.mg << std::endl;
        }

        for (int i = 0; i < n_params; ++i) {
            if (resultado != 0.5) {
                double grad = (resultado - 0.5) / ck;
                // Aprendizado seguro
                double mudanca = ak * grad * delta[i] * 50.0;

                int novo_valor = pesos_originais[i] + (int)mudanca;

                // --- LIMITES DE SEGURANÇA (CLAMPING GERAL) ---
                // Evita que valores fiquem negativos absurdos ou gigantescos

                // Material (Min 100, Max 2000)
                if (parametros[i] == &PESOS.ValCavalo.mg || parametros[i] == &PESOS.ValBispo.mg || parametros[i] == &PESOS.ValTorre.mg) {
                    novo_valor = std::max(100, std::min(800, novo_valor));
                }
                // Mobilidade (0 a 200)
                else if (parametros[i] == &PESOS.FatorMobilidadeDama || parametros[i] == &PESOS.FatorMobilidadeCavalo) {
                    novo_valor = std::max(0, std::min(200, novo_valor));
                }
                // Bonus Estratégicos (0 a 200)
                else if (parametros[i] == &PESOS.TorreColunaAberta.mg || parametros[i] == &PESOS.BonusParDeBispos.mg) {
                    novo_valor = std::max(0, std::min(200, novo_valor));
                }
                // Penalidade Dama (0 a 500)
                else if (parametros[i] == &PESOS.PenalidadeDamaPrecoce) {
                    novo_valor = std::max(0, std::min(500, novo_valor));
                }

                *parametros[i] = novo_valor;
            }
            else {
                *parametros[i] = pesos_originais[i];
            }
        }
    }

    // --- RELATÓRIO FINAL COMPLETO ---
    std::cout << "\n// =========================================\n";
    std::cout << "// COPIE E COLE ISSO NO CONSTRUTOR DE Pesos.h\n";
    std::cout << "// =========================================\n\n";

    std::cout << "        // --- PEOES ---\n";
    std::cout << "        PeaoCentroForte = { " << PESOS.PeaoCentroForte.mg << ", " << PESOS.PeaoCentroForte.eg << " };\n";
    std::cout << "        PeaoCentroMedio = { " << PESOS.PeaoCentroMedio.mg << ", " << PESOS.PeaoCentroMedio.eg << " };\n";
    std::cout << "        PeaoIsolado     = { " << PESOS.PeaoIsolado.mg << ", " << PESOS.PeaoIsolado.eg << " };\n";
    std::cout << "        PeaoDobrado     = { " << PESOS.PeaoDobrado.mg << ", " << PESOS.PeaoDobrado.eg << " };\n";
    std::cout << "        PeaoAtrasado    = { " << PESOS.PeaoAtrasado.mg << ", " << PESOS.PeaoAtrasado.eg << " };\n";
    std::cout << "        PeaoConectado   = { " << PESOS.PeaoConectado.mg << ", " << PESOS.PeaoConectado.eg << " };\n";
    std::cout << "        PeaoPhalanx     = { " << PESOS.PeaoPhalanx.mg << ", " << PESOS.PeaoPhalanx.eg << " };\n\n";

    std::cout << "        // (PeaoPassado array omitido aqui para brevidade, mantendo valores base)\n\n";

    std::cout << "        // --- MOBILIDADE ---\n";
    std::cout << "        FatorMobilidadeCavalo = " << PESOS.FatorMobilidadeCavalo << ";\n";
    std::cout << "        FatorMobilidadeBispo  = " << PESOS.FatorMobilidadeBispo << ";\n";
    std::cout << "        FatorMobilidadeTorre  = " << PESOS.FatorMobilidadeTorre << ";\n";
    std::cout << "        FatorMobilidadeDama   = " << PESOS.FatorMobilidadeDama << ";\n\n";

    std::cout << "        // --- DAMA ---\n";
    std::cout << "        PenalidadeDamaPrecoce = " << PESOS.PenalidadeDamaPrecoce << ";\n\n";

    std::cout << "        // --- ESTRATEGIA ---\n";
    std::cout << "        TorreColunaAberta     = { " << PESOS.TorreColunaAberta.mg << ", " << PESOS.TorreColunaAberta.eg << " };\n";
    std::cout << "        TorreColunaSemiAberta = { " << PESOS.TorreColunaSemiAberta.mg << ", " << PESOS.TorreColunaSemiAberta.eg << " };\n";
    std::cout << "        CavaloPostoAvancado   = { " << PESOS.CavaloPostoAvancado.mg << ", " << PESOS.CavaloPostoAvancado.eg << " };\n";
    std::cout << "        BonusParDeBispos      = { " << PESOS.BonusParDeBispos.mg << ", " << PESOS.BonusParDeBispos.eg << " };\n\n";

    std::cout << "        // --- MATERIAL ---\n";
    std::cout << "        ValCavalo = { " << PESOS.ValCavalo.mg << ", " << PESOS.ValCavalo.eg << " };\n";
    std::cout << "        ValBispo  = { " << PESOS.ValBispo.mg << ", " << PESOS.ValBispo.eg << " };\n";
    std::cout << "        ValTorre  = { " << PESOS.ValTorre.mg << ", " << PESOS.ValTorre.eg << " };\n";
    std::cout << "        ValDama   = { " << PESOS.ValDama.mg << ", " << PESOS.ValDama.eg << " };\n";

    std::cout << "// =========================================\n";
}

// =========================================================
// PARTIDA DE SELF-PLAY
// =========================================================
double SPSA::jogar_partida(const std::vector<int>& delta, Busca& motor) {
    Tabuleiro tab;
    tab.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

    auto parametros = obter_referencias_pesos();
    std::vector<int> p_originais(parametros.size());
    for (size_t i = 0; i < parametros.size(); ++i) p_originais[i] = *parametros[i];

    int profundidade_jogo = 8;
    int lance_count = 0;
    int lances_random = 8;

    while (lance_count < 150) {
        int direcao = (tab.get_lado_a_jogar() == Cor::Branco) ? 1 : -1;
        int magnitude = 15;

        for (size_t i = 0; i < parametros.size(); ++i) {
            *parametros[i] = p_originais[i] + (direcao * delta[i] * magnitude);
        }

        Movimento best;

        if (lance_count < lances_random) {
            ListaMovimentosPilha legais;
            GeradorMovimentos::gerar_movimentos(tab, legais);
            if (legais.contador > 0) {
                std::mt19937 rng(std::random_device{}());
                std::uniform_int_distribution<int> dist(0, legais.contador - 1);
                best = legais.lances[dist(rng)];
            }
        }
        else {
            best = motor.obter_lance_tuning(tab, profundidade_jogo);
        }

        if (best.de == best.para) break;

        tab.fazer_movimento(best);
        lance_count++;

        int score_estatico = Avaliacao::avaliar(tab);
        if (tab.get_lado_a_jogar() == Cor::Preto) score_estatico = -score_estatico;

        if (score_estatico > 400) {
            for (size_t i = 0; i < parametros.size(); ++i) *parametros[i] = p_originais[i];
            return 1.0;
        }
        if (score_estatico < -400) {
            for (size_t i = 0; i < parametros.size(); ++i) *parametros[i] = p_originais[i];
            return 0.0;
        }

        int status = verificar_fim_jogo_regras(tab);
        if (status != 0) {
            for (size_t i = 0; i < parametros.size(); ++i) *parametros[i] = p_originais[i];
            if (status == 1) return 1.0;
            if (status == 2) return 0.0;
            return 0.5;
        }
    }

    for (size_t i = 0; i < parametros.size(); ++i) *parametros[i] = p_originais[i];
    return 0.5;
}