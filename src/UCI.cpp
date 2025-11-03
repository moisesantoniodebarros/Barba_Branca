// src/UCI.cpp

#include "UCI.h"
#include "GeradorMovimentos.h"
#include "movimento.h"
#include <chrono> // Para medir o tempo


#include <iostream>
#include <string>
#include <iomanip>  // Para std::setw
#include <map>   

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

/**
 * @brief Função recursiva principal para o cálculo Perft.
 * @details Itera sobre todos os movimentos pseudo-legais, os executa, verifica a
 *          legalidade (se o rei não ficou em xeque) e chama a si mesma recursivamente.
 * @param profundidade A profundidade restante da busca.
 * @return O número de nós (posições finais) encontrados.
 */

uint64_t UCI::perft_recursivo(int depth) {
    if (depth == 0) {
        return 1; // Nó folha
    }

    uint64_t nodes = 0;
    ListaMovimentos lista;
    GeradorMovimentos::gerar_movimentos(tabuleiro, lista);

    const Cor cor_a_jogar = tabuleiro.get_lado_a_jogar();
    const Cor cor_rival = (cor_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;

    for (const Movimento& mov : lista) {

        EstadoTabuleiro estado_antigo = tabuleiro.fazer_movimento(mov);

        // FILTRO DE LEGALIDADE: Verifica se o nosso rei não está em xeque APÓS o lance.
        // O rei que importa é o da cor que ACABOU de jogar.
        const Casa casa_rei = tabuleiro.get_casa_rei(cor_a_jogar);
        if (!tabuleiro.casa_esta_atacada(casa_rei, cor_rival)) {
            nodes += perft_recursivo(depth - 1);
        }

        tabuleiro.desfazer_movimento(mov, estado_antigo);
    }

    return nodes;
}

/**
 * @brief Inicia um teste Perft e imprime os resultados.
 * @param profundidade A profundidade da busca Perft a ser executada.
 */
void UCI::perft_test(int depth) {
    if (depth <= 0) return;

    std::cout << "Iniciando Perft na profundidade " << depth << "..." << std::endl;

    auto t1 = std::chrono::high_resolution_clock::now();
    uint64_t nodes = perft_recursivo(depth);
    auto t2 = std::chrono::high_resolution_clock::now();

    auto duracao_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
    double duracao_s = duracao_ms / 1000.0;
    uint64_t nps = (duracao_ms > 0) ? (nodes * 1000 / duracao_ms) : 0;

    std::cout << "Perft(" << depth << ") = " << nodes << " nos" << std::endl;
    std::cout << "Tempo: " << duracao_s << " s" << std::endl;
    std::cout << "Nos por segundo: " << nps << std::endl;
}

void UCI::perft_test_dividido(int depth) {
    if (depth <= 0) return;

    ListaMovimentos lista;
    GeradorMovimentos::gerar_movimentos(tabuleiro, lista);   

    uint64_t total_nodes = 0;
    const Cor cor_a_jogar = tabuleiro.get_lado_a_jogar();
    const Cor cor_rival = (cor_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;

    std::cout << "Perft dividido para profundidade " << depth << ":\n";

    for (const Movimento& mov : lista) {
        EstadoTabuleiro estado_antigo = tabuleiro.fazer_movimento(mov);  

        // Verificação de legalidade
        const Casa casa_rei = tabuleiro.get_casa_rei(cor_a_jogar);
        uint64_t nodes_para_mov = 0;

        if (!tabuleiro.casa_esta_atacada(casa_rei, cor_rival)) {
            if (depth == 1) {
                nodes_para_mov = 1;
            }
            else {
                nodes_para_mov = perft_recursivo(depth - 1);
            }
        }

        tabuleiro.desfazer_movimento(mov, estado_antigo);

        std::cout << mov.to_uci_string() << ": " << nodes_para_mov << std::endl;
        total_nodes += nodes_para_mov;
    }    
    std::cout << "Total: " << total_nodes << std::endl;
}

void UCI::perft_test_comparacao(int depth) {
    if (depth != 3) {
        std::cout << "Comparacao disponivel apenas para depth 3" << std::endl;
        return;
    }

    // Valores de referencia para depth 3 (posicao inicial)
    std::map<std::string, uint64_t> referencia = {
        {"a2a3", 380}, {"b2b3", 420}, {"c2c3", 420}, {"d2d3", 539},
        {"e2e3", 599}, {"f2f3", 380}, {"g2g3", 420}, {"h2h3", 380},
        {"a2a4", 420}, {"b2b4", 421}, {"c2c4", 441}, {"d2d4", 560},
        {"e2e4", 600}, {"f2f4", 401}, {"g2g4", 421}, {"h2h4", 420},
        {"b1a3", 400}, {"b1c3", 440}, {"g1f3", 440}, {"g1h3", 400}
    };

    ListaMovimentos lista;
    GeradorMovimentos::gerar_movimentos(tabuleiro, lista);

    uint64_t total_nodes = 0;
    const Cor cor_a_jogar = tabuleiro.get_lado_a_jogar();
    const Cor cor_rival = (cor_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;

    std::cout << "COMPARACAO PERFT DEPTH 3:\n";
    std::cout << "=========================\n";
    std::cout << "Movimento   Seu       Referencia Diff     Status\n";
    std::cout << "----------------------------------------\n";

    for (const Movimento& mov : lista) {
        std::string mov_str = mov.to_uci_string();
        EstadoTabuleiro estado_antigo = tabuleiro.fazer_movimento(mov);

        uint64_t nodes_para_mov = 0;
        const Casa casa_rei = tabuleiro.get_casa_rei(cor_a_jogar);
        if (!tabuleiro.casa_esta_atacada(casa_rei, cor_rival)) {
            nodes_para_mov = perft_recursivo(depth - 1);
        }

        tabuleiro.desfazer_movimento(mov, estado_antigo);

        uint64_t ref_valor = referencia[mov_str];
        int64_t diff = (int64_t)nodes_para_mov - (int64_t)ref_valor;
        std::string status = (diff == 0) ? "OK" : "ERRO";

        // Formatacao manual para evitar problemas com setw
        std::cout << mov_str;
        // Ajuste de espacamento baseado no tamanho da string
        int espacos = 10 - mov_str.length();
        for (int i = 0; i < espacos; i++) std::cout << " ";

        std::cout << nodes_para_mov;
        // Ajuste para alinhar a coluna "Seu"
        std::string str_nodes = std::to_string(nodes_para_mov);
        espacos = 10 - str_nodes.length();
        for (int i = 0; i < espacos; i++) std::cout << " ";

        std::cout << ref_valor;
        // Ajuste para alinhar a coluna "Referencia"  
        std::string str_ref = std::to_string(ref_valor);
        espacos = 10 - str_ref.length();
        for (int i = 0; i < espacos; i++) std::cout << " ";

        std::cout << diff;
        // Ajuste para alinhar a coluna "Diff"
        std::string str_diff = std::to_string(diff);
        espacos = 10 - str_diff.length();
        for (int i = 0; i < espacos; i++) std::cout << " ";

        std::cout << status << std::endl;

        total_nodes += nodes_para_mov;
    }

    std::cout << "----------------------------------------\n";
    std::cout << "Total seu: " << total_nodes << std::endl;
    std::cout << "Total referencia: 8902" << std::endl;
    std::cout << "Diferenca: " << (int64_t)total_nodes - 8902 << std::endl;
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
			perft_test_dividido(depth);
        }
        else if (comando == "perftcmp") {
            perft_test_comparacao(3);
        }        
        else if (comando == "quit") {
            break; // Sai do loop e encerra o programa
        }
    }
}