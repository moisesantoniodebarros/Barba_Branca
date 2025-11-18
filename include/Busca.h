#pragma once
#ifndef BUSCA_H
#define BUSCA_H

#include "movimento.h"
#include "tabuleiro.h"
#include "TabelaTransposicao.h" 
#include <vector>
#include <chrono>
#include <atomic>

constexpr int MAX_PROFUNDIDADE_BUSCA = 64;// Define uma profundidade máxima razoável
constexpr int INFINITO = 999999;
constexpr int MATE_SCORE = 32000;
constexpr int MATE_THRESHOLD = 31000;


/**
 * @brief Classe responsável pela busca do melhor lance no motor de xadrez.
 * Implementa o algoritmo Negamax com poda Alfa-Beta e reconstrução completa
 * da Principal Variation (PV), semelhante ao funcionamento interno do Stockfish.
 */
class Busca {
public:
    /**
     * @brief Construtor que inicializa a busca e a tabela de transposição.
     */
    Busca();

    /**
     * @brief Realiza a busca no nível raiz e retorna o melhor lance encontrado.
     *
     * @param tab            Referência para o tabuleiro atual.
     * @param profundidade   Profundidade máxima da busca.
     * @return Movimento     Melhor lance encontrado.
     */
    void procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo,std::atomic<bool>& parar);

private:
    int alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, std::vector<Movimento>& pv_out, int ply);
    int quiesce(Tabuleiro& tab, int alfa, int beta, std::vector<Movimento>& pv_out, int ply);
    
    TabelaTransposicao tt;
    Movimento killer_moves[MAX_PROFUNDIDADE_BUSCA][2];

    // Membros para controle interno
    uint64_t nos_buscados;
    std::chrono::steady_clock::time_point tempo_inicio;
    int tempo_alvo_ms;
    std::atomic<bool>* p_parar_busca;

    bool busca_infinita = false;
};

#endif // BUSCA_H









#pragma once
#ifndef BUSCA_H
#define BUSCA_H

#include "movimento.h"
#include "tabuleiro.h"
#include "TabelaTransposicao.h"

#include <vector>

constexpr int INFINITO = 999999;
constexpr int MATE_SCORE = 32000;
constexpr int MATE_THRESHOLD = 31000;

constexpr int MAX_PROFUNDIDADE_BUSCA = 64; // Define uma profundidade máxima razoável

/**
 * @brief Classe responsável pela busca do melhor lance no motor de xadrez.
 * Implementa o algoritmo Negamax com poda Alfa-Beta e reconstrução completa
 * da Principal Variation (PV), semelhante ao funcionamento interno do Stockfish.
 */
class Busca {
public:
    /**
     * @brief Construtor que inicializa a busca e a tabela de transposição.
     */
    Busca();

    /**
     * @brief Realiza a busca no nível raiz e retorna o melhor lance encontrado.
     *
     * @param tab            Referência para o tabuleiro atual.
     * @param profundidade   Profundidade máxima da busca.
     * @return Movimento     Melhor lance encontrado.
     */
    void procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms, std::atomic<bool>& parar);    

private:
    /**
     * @brief Implementação recursiva do algoritmo Negamax com poda Alfa-Beta.
     * Reconstrói a PV (Principal Variation) de forma recursiva.
     *
     * @param tab            Estado atual do tabuleiro.
     * @param profundidade   Profundidade restante de busca.
     * @param alfa           Limite inferior (alfa).
     * @param beta           Limite superior (beta).
     * @param pv_out         Vetor de movimentos que conterá a PV reconstruída.
     * @return int           Valor de avaliação do nó.
     */
    int Busca::alphabeta(Tabuleiro& tab, int profundidade, int alfa, int beta, std::vector<Movimento>& pv_out, int ply);

    

	// Tabela de transposição para armazenar resultados de busca
    TabelaTransposicao tt;

    Movimento killer_moves[MAX_PROFUNDIDADE_BUSCA][2];

    
};

#endif // BUSCA_H

