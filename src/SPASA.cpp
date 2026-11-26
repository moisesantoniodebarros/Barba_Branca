#include "SPSA.h"
#include "Pesos.h"
#include "Avaliacao.h"
#include "tabuleiro.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <cmath>
#include <random>
#include <iomanip>
#include <algorithm>

// =========================================================
// CONSTANTES DE AFINAÇÃO
// =========================================================

// Fator K da Sigmoide. Determina o quão "achatada" é a curva de probabilidade.
// K = 0.0035 significa que +200cp dá cerca de 75% de chance de vitória.
constexpr double K_SIGMOID = 0.0035;

// =========================================================
// CONSTRUTOR E MÉTODOS AUXILIARES
// =========================================================

SPSA::SPSA() {
    // Obtém os endereços de memória das variáveis que queremos ajustar
    ponteiros_pesos_reais = PESOS.obter_lista_parametros();

    // Inicializa o vetor de doubles com os valores atuais dos inteiros
    ler_pesos_da_engine();
}

void SPSA::ler_pesos_da_engine() {
    pesos_atuais.clear();
    pesos_atuais.reserve(ponteiros_pesos_reais.size());
    for (int* p : ponteiros_pesos_reais) {
        pesos_atuais.push_back(static_cast<double>(*p));
    }
}

void SPSA::aplicar_pesos_na_engine() {
    for (size_t i = 0; i < ponteiros_pesos_reais.size(); ++i) {
        // Arredonda o double para o int mais próximo
        *ponteiros_pesos_reais[i] = static_cast<int>(std::round(pesos_atuais[i]));
    }
}

double SPSA::sigmoide(int score) const {
    // Fórmula: 1 / (1 + e^(-K * score))
    return 1.0 / (1.0 + std::exp(-K_SIGMOID * static_cast<double>(score)));
}

// =========================================================
// CARREGAMENTO DO DATASET
// =========================================================

bool SPSA::carregar_dataset(const std::string& caminho) {
    std::ifstream arquivo(caminho);
    if (!arquivo.is_open()) {
        std::cerr << "ERRO: Nao foi possivel abrir o arquivo: " << caminho << std::endl;
        return false;
    }

    dataset.clear();
    std::string linha;
    int linhas_lidas = 0;

    std::cout << "Carregando dataset (Parser Universal), aguarde..." << std::endl;

    while (std::getline(arquivo, linha)) {
        if (linha.empty()) continue;

        PosicaoTuning pos;
        double resultado = -1.0;
        std::string fen_part = linha;

        // ---------------------------------------------------------
        // CASO 1: Formato com "v=" (ex: ... kq - 0 1; v=123)
        // ---------------------------------------------------------
        size_t pos_v = linha.find("v=");
        if (pos_v != std::string::npos) {
            try {
                // Lê o valor inteiro depois de v=
                int score_cp = std::stoi(linha.substr(pos_v + 2));
                // Converte cp para probabilidade (0.0 a 1.0)
                resultado = sigmoide(score_cp);
                // Remove a parte do v= para pegar só a FEN
                fen_part = linha.substr(0, pos_v);
                // Remove ponto e vírgula se tiver
                size_t pvirg = fen_part.find(';');
                if (pvirg != std::string::npos) fen_part = fen_part.substr(0, pvirg);
            }
            catch (...) {
                continue;
            }
        }
        // ---------------------------------------------------------
        // CASO 2: Formato com resultado no final (ex: ... 0 1 0.45)
        // ---------------------------------------------------------
        else {
            // Tenta pegar o último "token" da linha
            std::stringstream ss(linha);
            std::string segmento;
            std::vector<std::string> partes;
            while (ss >> segmento) partes.push_back(segmento);

            if (!partes.empty()) {
                std::string ultimo = partes.back();

                // Tenta converter o último pedaço para double
                try {
                    // Verifica se é um dos padrões de texto
                    if (ultimo == "1-0") resultado = 1.0;
                    else if (ultimo == "0-1") resultado = 0.0;
                    else if (ultimo == "1/2-1/2") resultado = 0.5;
                    else {
                        // Tenta ler como número float (0.45, 1.0, 0.5)
                        resultado = std::stod(ultimo);
                    }

                    // Reconstrói a FEN sem o resultado
                    // (Remove o último token da string original)
                    size_t last_space = linha.find_last_of(" \t");
                    if (last_space != std::string::npos) {
                        fen_part = linha.substr(0, last_space);
                    }
                }
                catch (...) {
                    // Se falhar, ignora esta linha
                    continue;
                }
            }
        }

        // Validação final
        if (resultado >= 0.0 && resultado <= 1.0 && fen_part.length() > 10) {
            pos.fen = fen_part;
            pos.resultado = resultado;
            dataset.push_back(pos);
            linhas_lidas++;
        }
    }

    std::cout << "Sucesso! " << dataset.size() << " posicoes carregadas." << std::endl;
    return !dataset.empty();
}

// =========================================================
// CÁLCULO DE ERRO (MSE)
// =========================================================

double SPSA::calcular_erro_total() {
    double erro_total = 0.0;
    Tabuleiro tab;

    // Itera sobre todas as posições do dataset
    for (const auto& pos : dataset) {
        // Tenta configurar o tabuleiro. Se falhar, ignora.
        if (!tab.set_from_fen(pos.fen)) continue;
		
        // Avaliação Estática (muito rápida)
        // OBS: Avaliacao::avaliar retorna o score do ponto de vista de quem joga.
        int score_relativo = Avaliacao::avaliar(tab);

        // Precisamos converter para Score do ponto de vista das BRANCAS
        // para comparar com o resultado (1.0 = Branco Vence).
        int score_branco = (tab.get_lado_a_jogar() == Cor::Branco) ? score_relativo : -score_relativo;

        // Calcula a probabilidade de vitória prevista pela engine
        double prob_vitoria = sigmoide(score_branco);

        // Erro Quadrático: (ResultadoReal - ProbabilidadePrevista)^2
        double diferenca = pos.resultado - prob_vitoria;
        erro_total += diferenca * diferenca;
    }

    // Retorna a Média do Erro Quadrático
    return erro_total / static_cast<double>(dataset.size());
}

// =========================================================
// LOOP PRINCIPAL DE TUNING (SPSA)
// =========================================================

void SPSA::tunar(int iteracoes) {
    if (dataset.empty()) {
        std::cerr << "ERRO: Dataset vazio. Execute carregar_dataset() primeiro." << std::endl;
        return;
    }

    std::cout << "============================================" << std::endl;
    std::cout << " INICIANDO TUNING (SPSA) " << std::endl;
    std::cout << " Posicoes: " << dataset.size() << std::endl;
    std::cout << " Parametros: " << ponteiros_pesos_reais.size() << std::endl;
    std::cout << " Iteracoes: " << iteracoes << std::endl;
    std::cout << "============================================" << std::endl;

    // Erro inicial
    double erro_atual = calcular_erro_total();
    std::cout << "Erro Inicial (E0): " << std::fixed << std::setprecision(6) << erro_atual << std::endl;

    // Configuração do RNG
    std::mt19937 rng(std::random_device{}());
    std::bernoulli_distribution dist(0.5); // Gera 0 ou 1 com 50% chance

    // Loop de Otimização
    for (int k = 1; k <= iteracoes; ++k) {
        // Hiperparâmetros com decaimento (Decay)
        // A taxa de aprendizado diminui conforme k aumenta para estabilizar no final
        double ck = c / std::pow(k, 0.101);      // Magnitude da perturbação
        double ak = a / std::pow(k + 100, 0.602); // Taxa de aprendizado

        // 1. Gerar vetor de perturbação Delta (Bernoulli +/- 1)
        std::vector<double> delta(pesos_atuais.size());
        for (size_t i = 0; i < delta.size(); ++i) {
            delta[i] = dist(rng) ? 1.0 : -1.0;
        }

        // Backup dos pesos atuais (ponto central)
        std::vector<double> pesos_originais = pesos_atuais;

        // 2. Avaliar Ponto Positivo (Pesos + ck * delta)
        for (size_t i = 0; i < pesos_atuais.size(); ++i) {
            pesos_atuais[i] += ck * delta[i];
        }
        aplicar_pesos_na_engine();
        double erro_mais = calcular_erro_total();

        // 3. Avaliar Ponto Negativo (Pesos - ck * delta)
        // Como estamos em (origem + ck), subtraímos 2*ck para ir para (origem - ck)
        for (size_t i = 0; i < pesos_atuais.size(); ++i) {
            pesos_atuais[i] -= 2.0 * ck * delta[i];
        }
        aplicar_pesos_na_engine();
        double erro_menos = calcular_erro_total();

        // 4. Calcular Gradiente e Atualizar
        // Gradiente Aproximado = (ErroMais - ErroMenos) / (2 * ck)
        // NovoPeso = PesoOriginal - ak * Gradiente

        // Restaura pesos para origem para aplicar o update
        pesos_atuais = pesos_originais;

        double diferenca_erro = erro_mais - erro_menos;
        double divisor_comum = 2.0 * ck;

        for (size_t i = 0; i < pesos_atuais.size(); ++i) {
            // O componente delta[i] é +/- 1, então dividir por delta[i] é multiplicar por delta[i]
            double gradiente_i = diferenca_erro / (divisor_comum * delta[i]);

            // Passo de Descida do Gradiente
            pesos_atuais[i] -= ak * gradiente_i;
        }

        // Aplica os novos melhores pesos na engine
        aplicar_pesos_na_engine();

        // 5. Relatório e Salvamento
        if (k % 50 == 0 || k == 1 || k == iteracoes) {
            // Recalcula erro no novo ponto central (opcional, pode ser caro, mas bom para log)
            double novo_erro = calcular_erro_total();

            std::cout << "Iter: " << std::setw(4) << k
                << " | Erro: " << std::fixed << std::setprecision(7) << novo_erro
                << " | Melhora: " << (erro_atual - novo_erro)
                << " | Cavalo(MG): " << PESOS.ValCavalo.mg
                << std::endl;

            erro_atual = novo_erro;

            // Salva backup a cada 100 iterações
            if (k % 100 == 0) {
                PESOS.salvar_em_arquivo("pesos_backup.txt");
            }
        }
    }

    std::cout << "============================================" << std::endl;
    std::cout << " TUNING CONCLUIDO " << std::endl;
    std::cout << "============================================" << std::endl;

    // Salva o resultado final
    if (PESOS.salvar_em_arquivo("pesos_tunados.txt")) {
        std::cout << ">> SUCESSO: Novos pesos salvos em 'pesos_tunados.txt'" << std::endl;
        std::cout << ">> Copie este arquivo para 'pesos.txt' para usar permanentemente." << std::endl;
    }
    else {
        std::cerr << ">> ERRO CRITICO: Nao foi possivel salvar 'pesos_tunados.txt'" << std::endl;
    }
}