// src/UCI.cpp

#include "UCI.h"
#include "GeradorMovimentos.h"
#include "movimento.h"
#include <iostream>
#include <string>

// --- Implementação dos Métodos Privados ---

void UCI::uci_position(std::stringstream& ss) {
    std::string token;
    ss >> token;

    if (token == "startpos") {
        const std::string fen_inicial = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
        tabuleiro.set_from_fen(fen_inicial);
    }
    else if (token == "fen") {
        std::string fen;
        // O FEN pode ter até 6 partes
        for (int i = 0; i < 6 && (ss >> token); ++i) {
            fen += token + " ";
        }
        tabuleiro.set_from_fen(fen);
    }

    // Procura pela palavra "moves" para aplicar os movimentos seguintes
    while (ss >> token && token != "moves");

    // Aplica os movimentos
    while (ss >> token) {
        // TODO: Precisamos de uma função para converter a string UCI para um objeto Movimento
        // e outra para fazer o movimento no tabuleiro.
        // Movimento mov = parse_uci_move(token);
        // tabuleiro.fazer_movimento(mov);
    }
}

void UCI::uci_go(std::stringstream& ss) {
    // Por enquanto, a única funcionalidade do 'go' é encontrar um lance.
    // A lógica de busca real (minimax, etc.) será chamada aqui no futuro.

    ListaMovimentos lista;
    GeradorMovimentos::gerar_movimentos(tabuleiro, lista);

    if (lista.empty()) {
        // TODO: Lidar com mate ou afogamento
        std::cout << "bestmove 0000" << std::endl; // Sinaliza um movimento nulo
    }
    else {
        // POR ENQUANTO: Apenas retorna o primeiro movimento encontrado.
        Movimento melhor_mov = lista[0];
        std::cout << "bestmove " << melhor_mov.to_uci_string() << std::endl;
    }
}

void UCI::perft_test(int depth) {
    // TODO: Esta função requer as funções fazer_movimento e desfazer_movimento
    // para funcionar corretamente. Será implementada no futuro.
    std::cout << "Funcao Perft ainda nao implementada." << std::endl;
}

// --- Implementação do Loop Principal ---

void UCI::loop() {
    std::string linha, comando;

    while (std::getline(std::cin, linha)) {
        std::stringstream ss(linha);
        ss >> comando;

        if (comando == "uci") {
            std::cout << "id name Barba_Branca" << std::endl;
            std::cout << "id author Moises Barros" << std::endl;
            // TODO: Listar opções do motor quando tivermos
            std::cout << "uciok" << std::endl;
        }
        else if (comando == "isready") {
            std::cout << "readyok" << std::endl;
        }
        else if (comando == "ucinewgame") {
            // No futuro, aqui limparemos a tabela de transposição
            tabuleiro.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        }
        else if (comando == "position") {
            uci_position(ss);
        }
        else if (comando == "go") {
            uci_go(ss);
        }
        else if (comando == "perft") {
            int depth;
            ss >> depth;
            perft_test(depth);
        }
        else if (comando == "quit") {
            break; // Sai do loop e encerra o programa
        }
    }
}