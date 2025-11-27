#pragma once
#ifndef SPSA_H
#define SPSA_H

#include <vector>

// Forward Declaration:
// Diz ao compilador que a classe Busca existe, sem precisar incluir o arquivo pesado agora.
class Busca;

class SPSA {
public:
    /**
     * @brief Inicia o processo de auto-ajuste.
     * @param iteracoes Número de ciclos de aprendizado.
     */
    void tunar(int iteracoes);

private:
    // Parâmetros do SPSA
    double c = 2.0;
    double a = 2.0;
    double A = 100.0;
    double alpha = 0.602;
    double gamma = 0.101;

    // AQUI ESTAVA O ERRO: Agora a assinatura coincide com o .cpp
    // Recebe a referência do motor para não recriar a TT a cada jogo
    double jogar_partida(const std::vector<int>& delta, Busca& motor);

    std::vector<int*> obter_referencias_pesos();
};

#endif // SPSA_H