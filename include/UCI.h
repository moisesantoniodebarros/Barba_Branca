#pragma once
#ifndef UCI_H
#define UCI_H

#include "tabuleiro.h"
#include <sstream>
#include <thread>   // Para rodar a busca em um thread separado
#include <atomic>   // Para comunicação segura entre threads

class UCI {
public:
    UCI();
    
    /** @brief Loop principal que ouve e processa os comandos da GUI. */
    void loop();

private:
   
    void uci_position(std::stringstream& ss);
    void uci_go(std::stringstream& ss);
    uint64_t perft_recursivo(int depth);    
	void perft_test_dividido(int depth);
    Movimento parse_uci_move(const Tabuleiro& tab, const std::string& uci_move_str);

    /** @brief A instância principal do tabuleiro. */
    Tabuleiro tabuleiro;

    // --- (NOVOS MEMBROS PARA CONTROLE DE TEMPO E THREADING) ---
    
    /** @brief Thread onde a busca será executada. */
    std::thread thread_busca;
    
    /** @brief Flag atômica para sinalizar que a busca deve parar. */
    std::atomic<bool> parar_busca;
};

#endif // UCI_H