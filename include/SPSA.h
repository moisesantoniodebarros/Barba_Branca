#pragma once

#include <vector>
#include <string>
#include "Tabuleiro.h"

// Estrutura para armazenar uma posição do dataset
struct PosicaoTuning {
    std::string fen;
    double resultado; // 1.0 (Vitória Branca), 0.5 (Empate), 0.0 (Vitória Preta)
};

// Classe principal do Tuner usando SPSA (Simultaneous Perturbation Stochastic Approximation)
class SPSA {
public:
    // Construtor: Inicializa ponteiros e lê pesos atuais
    SPSA();

    // Carrega um arquivo .epd ou .txt contendo FENs e resultados
    // Retorna true se carregou com sucesso
    bool carregar_dataset(const std::string& caminho);

    // Executa o loop de otimização por 'iteracoes' ciclos
    void tunar(int iteracoes);

private:
    // =========================================================
    // DADOS
    // =========================================================

    // O conjunto de dados carregado
    std::vector<PosicaoTuning> dataset;

    // Ponteiros diretos para as variáveis 'int' dentro da struct global PESOS.
    // Isso permite alterar os valores que a engine usa em tempo real.
    std::vector<int*> ponteiros_pesos_reais;

    // Cópia dos valores em 'double' para permitir passos de gradiente pequenos e precisos.
    // O SPSA atualiza estes doubles e depois arredonda para atualizar os ints da engine.
    std::vector<double> pesos_atuais;

    // =========================================================
    // HIPERPARÂMETROS DO SPSA
    // =========================================================

    // 'c': Magnitude da perturbação inicial.
    // Define o quão longe testamos (pesos +/- c) para estimar o gradiente.
    // Valor sugerido: entre 1.0 e 4.0 para xadrez.
    double c = 2.0;

    // 'a': Taxa de aprendizado inicial (Learning Rate).
    // Define o tamanho do passo que damos na direção do gradiente.
    // Se os pesos "explodirem", diminua isso. Se não mudarem, aumente.
    double a = 1500.0;

    // =========================================================
    // MÉTODOS AUXILIARES
    // =========================================================

    // Copia os valores inteiros de PESOS para o vetor 'pesos_atuais' (double)
    void ler_pesos_da_engine();

    // Arredonda 'pesos_atuais' e escreve de volta nos inteiros de PESOS
    void aplicar_pesos_na_engine();

    // Calcula o Erro Quadrático Médio (MSE) de todo o dataset
    // Compara o resultado real da partida vs a probabilidade calculada pela engine
    double calcular_erro_total();

    // Converte pontuação em centipawns para probabilidade de vitória (0.0 a 1.0)
    double sigmoide(int score) const;
};