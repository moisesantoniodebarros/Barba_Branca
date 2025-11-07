#pragma once

// include/UCI.h

#ifndef UCI_H
#define UCI_H

#include "Tabuleiro.h"

#include <string>
#include <sstream> // Usado para parsear os comandos

/**
 * @class UCI
 * @brief Gerencia o loop principal de comunicação do protocolo UCI.
 * @details Esta classe é o ponto de entrada do motor. Ela escuta os comandos
 *          enviados pela interface gráfica (GUI), os interpreta e aciona as
 *          ações correspondentes no motor (configurar posição, iniciar busca, etc.).
 */
class UCI {
public:
    
    // Declaração da nova função
    Movimento parse_uci_move(const Tabuleiro& tab, const std::string& uci_move_str);

    /** @brief Inicia o loop principal do motor, que escuta por comandos UCI. */
    void loop();

    /**
     * @brief Processa o comando "position".
     */
    void uci_position(std::stringstream& ss);

    /**
     * @brief Processa o comando "go".
     */
    void uci_go(std::stringstream& ss);


private:
    /**
     * @brief Processa o comando "position".
     * @details Configura o tabuleiro para uma nova posição, seja a partir da
     *          posição inicial ("startpos") ou de uma string FEN, e depois
     *          executa uma lista de movimentos.
     * @param ss Um stringstream contendo os argumentos do comando.
     */
    //void uci_position(std::stringstream& ss);

    /**
     * @brief Processa o comando "go".
     * @details Inicia a busca por o melhor movimento. Para o estado atual do
     *          motor, isso apenas encontrará um movimento legal e o retornará.
     * @param ss Um stringstream contendo os argumentos do comando (ex: "depth").
     */
    //void uci_go(std::stringstream& ss);

    /**
     * @brief Função recursiva auxiliar para o teste Perft.
     * @param profundidade A profundidade atual da busca.
     * @return O número de nós (movimentos) encontrados na profundidade especificada.
	 */ 
    uint64_t perft_recursivo(int depth);    

    /**
     * @brief Ferramenta de depuração para contar os nós de movimento (Perft).
     * @details Executa uma busca Perft a partir da posição atual para verificar a
     *          corretude do gerador de movimentos.
     * @param depth A profundidade da busca Perft.
     */
    void perft_test(int depth);

	void perft_test_dividido(int depth);

    void perft_test_comparacao(int depth);

    

    /** @brief A instância do tabuleiro que o motor usará para a partida atual. */
    Tabuleiro tabuleiro;
};

#endif // UCI_H
