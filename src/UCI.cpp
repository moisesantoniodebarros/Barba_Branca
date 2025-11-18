// src/UCI.cpp

#include "UCI.h"
#include "GeradorMovimentos.h"
//#include "movimento.h"
//#include "Tipos.h"
#include "Avaliacao.h"
#include "Busca.h" // Incluído aqui ou no UCI.h

#include <chrono>
#include <iostream>
#include <string>
#include <sstream>


//Funções para testes
std::string nome_da_peca(TipoPeca p) {
    switch (p) {
    case TipoPeca::Peao:   return "Peao";
    case TipoPeca::Cavalo: return "Cavalo";
    case TipoPeca::Bispo:  return "Bispo";
    case TipoPeca::Torre:  return "Torre";
    case TipoPeca::Dama:   return "Dama";
    case TipoPeca::Rei:    return "Rei";
    default:               return "Nenhuma";
    }
}

// Imprime um bitboard no formato 8x8 para visualização.
void print_bitboard(Bitboard bb) {
    std::cout << "\n";
    for (int linha = 7; linha >= 0; --linha) {
        std::cout << " " << (linha + 1) << " |";
        for (int coluna = 0; coluna <= 7; ++coluna) {
            Casa casa = static_cast<Casa>(linha * 8 + coluna);
            Bitboard mascara = (1ULL << to_u8(casa));
            std::cout << " " << ((bb & mascara) ? '1' : '.');
        }
        std::cout << std::endl;
    }
    std::cout << "   +----------------" << std::endl;
    std::cout << "     a b c d e f g h" << std::endl << std::endl;
}
//===============================================================

// --- Estrutura para Controle de Tempo ---
struct ControleTempo {
    int wtime = 0, btime = 0; // Tempo restante para cada jogador (em ms)
    int winc = 0, binc = 0;   // Incremento por lance (em ms)
    int movestogo = 0;      // Lances até o próximo controle de tempo
    bool infinite = false;    // Modo de análise infinito
    int depth = MAX_PROFUNDIDADE_BUSCA; // Define um padrão máximo

    // Calcula o tempo que o motor deve gastar neste lance
    int calcular_tempo_alvo(Cor lado_a_jogar) const {
        if (infinite) return 999999999; // Um tempo "infinito" muito longo

        int tempo_disponivel = (lado_a_jogar == Cor::Branco) ? wtime : btime;
        int incremento = (lado_a_jogar == Cor::Branco) ? winc : binc;

        // Estratégia de tempo simples e muito eficaz: usar 1/25 do tempo restante
        // mais um pouco menos que o incremento (para acumular tempo).
        return (tempo_disponivel / 25) + (incremento * 3 / 4);
    }
};

// =========================================================
// Funções de parsing e perft (sem alteração)
// =========================================================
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

        // Se a palavra "moves" foi consumida, voltamos ao loop principal para procurá-la
        if (token != "moves") return;
    }

    // Procura pela palavra "moves" (pode já ter sido encontrada no caso 'fen')
    if (token != "moves") {
        while (ss >> token && token != "moves");
    }

    // Aplica os movimentos
    while (ss >> token) {
        // Usa a nova função para encontrar o movimento correspondente
        Movimento mov = parse_uci_move(tabuleiro, token);

        // Verifica se o movimento é válido antes de aplicá-lo
        if (mov.flag != MovimentoFlag::Nenhum || mov.de != mov.para) {
            tabuleiro.fazer_movimento(mov);
        }
        else {
            // Se o movimento for inválido, para de processar para evitar erros
            std::cout << "info string Erro: movimento ilegal '" << token << "' na sequencia." << std::endl;
            break;
        }
    }
}

/*
void UCI::uci_go(std::stringstream& ss) {
    std::string token;
    //ss >> token;

    // Define uma profundidade padrão e procura por "depth" nos parâmetros
    int profundidade = 8; // Uma profundidade padrão razoável (3 lances completos)

    while (ss >> token) {

        // Verifica se o comando é 'go perft'
        if (token == "perft") {
            int depth;
            ss >> depth;
            perft_test_dividido(depth); // Chama a função de teste
            return;
        }

        // --- (INÍCIO DA NOVA LÓGICA DE BUSCA) ---

        
        // Loop para ler todos os parâmetros do comando "go" (wtime, btime, depth, etc.)
        // Atualmente só nos importamos com "depth".
        //while (ss >> token) {
        std::cout << "info string Parametro go recebido: token = " << token << std::endl;
        if (token == "depth") {
            ss >> profundidade;
            std::cout << "info string Profundidade definida para " << profundidade << std::endl;
        }
        // No futuro, podemos adicionar tratamento para wtime, btime, etc. aqui
    }
    //}
	//std::cout << "info string Iniciando busca com profundidade " << profundidade << "..." << std::endl;
    // Cria uma instância da nossa nova classe de Busca
    Busca busca_handler{};
    busca_handler.procurar_melhor_lance(tabuleiro, profundidade);
    //Movimento melhor_lance;
    /*
    //melhor_lance.de = Casa::A1;
    //melhor_lance.para = Casa::A1;
    // Chama a função principal de busca para a profundidade desejada
    Movimento melhor_lance = busca_handler.procurar_melhor_lance(tabuleiro, profundidade);

    // Envia a resposta no formato UCI padrão
    if (melhor_lance.de == melhor_lance.para) {
        // Se a busca não retornou um lance (ex: em posições de fim de jogo sem lances)
        std::cout << "bestmove 0000" << std::endl;
    }
    else {
        // Envia o melhor lance encontrado
        std::cout << "bestmove " << melhor_lance.to_uci_string() << std::endl;
    }
    

    // --- (FIM DA NOVA LÓGICA DE BUSCA) ---
}
*/
/**
 * @brief Função recursiva principal para o cálculo Perft.
 * @details Itera sobre todos os movimentos pseudo-legais, os executa, verifica a
 *          legalidade (se o rei não ficou em xeque) e chama a si mesma recursivamente.
 * @param profundidade A profundidade restante da busca.
 * @return O número de nós (posições finais) encontrados.
 */

uint64_t UCI::perft_recursivo(int depth) {
    if (depth == 0) {
        return 1;
    }

    uint64_t nodes = 0;
    ListaMovimentosPilha lista;
    GeradorMovimentos::gerar_movimentos(tabuleiro, lista);

    for (const Movimento& mov : lista) {
        // Como o gerador agora é 100% legal, não precisamos mais do filtro.
        // O caro bloco de verificação "if (!tabuleiro.casa_esta_atacada(...))" FOI REMOVIDO.

        EstadoTabuleiro estado_antigo = tabuleiro.fazer_movimento(mov);
        nodes += perft_recursivo(depth - 1);
        tabuleiro.desfazer_movimento(mov, estado_antigo);
    }

    return nodes;
}



void UCI::perft_test_dividido(int depth) {
    if (depth <= 0) return;

    auto t1 = std::chrono::high_resolution_clock::now();

    ListaMovimentosPilha lista;
    GeradorMovimentos::gerar_movimentos(tabuleiro, lista);

    uint64_t total_nodes = 0;

    std::cout << "Perft dividido para profundidade " << depth << ":\n";

    for (const Movimento& mov : lista) {
        // Assim como na função recursiva, o filtro de legalidade é removido daqui.
        // Cada movimento na lista é garantidamente legal.

        EstadoTabuleiro estado_antigo = tabuleiro.fazer_movimento(mov);

        uint64_t nodes_para_mov = (depth == 1) ? 1 : perft_recursivo(depth - 1);

        tabuleiro.desfazer_movimento(mov, estado_antigo);

        std::cout << mov.to_uci_string() << ": " << nodes_para_mov << std::endl;
        total_nodes += nodes_para_mov;
    }
    std::cout << "Total: " << total_nodes << std::endl;

    auto t2 = std::chrono::high_resolution_clock::now();
    auto duracao_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
    double duracao_s = duracao_ms / 1000.0;
    uint64_t nps = (duracao_ms > 0) ? (total_nodes * 1000 / duracao_ms) : 0;

    std::cout << "\nPerft(" << depth << ") = " << total_nodes << " nos" << std::endl;
    std::cout << "Tempo: " << duracao_s << " s" << std::endl;
    std::cout << "Nos por segundo (NPS): " << nps << std::endl;
}




/**
 * @brief Converte uma string no formato UCI para um objeto Movimento válido.
 * @details Gera todos os movimentos pseudo-legais para a posição atual e procura
 *          um que corresponda à string fornecida.
 * @param[in] tab O estado atual do tabuleiro.
 * @param[in] uci_move_str A string do movimento (ex: "e2e4", "e7e8q").
 * @return O objeto Movimento correspondente. Se o lance for ilegal ou não for
 *         encontrado, retorna um movimento nulo.
 */
Movimento UCI::parse_uci_move(const Tabuleiro& tab, const std::string& uci_move_str) {
    ListaMovimentosPilha lista;
    GeradorMovimentos::gerar_movimentos(tab, lista);

    for (const Movimento& mov : lista) {
        if (mov.to_uci_string() == uci_move_str) {
            return mov;
        }
    }

    // Retorna um movimento "nulo" se a string não corresponder a nenhum lance legal
    return Movimento();
}


// =========================================================
// Loop principal e comando 'go' (GRANDES ALTERAÇÕES)
// =========================================================

UCI::UCI() : parar_busca(false) {}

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
        else if (comando == "stop") {
            // (NOVO COMANDO) Sinaliza para a busca em andamento parar.
            parar_busca = true;
        }
        else if (comando == "quit") {
            parar_busca = true; // Garante que a thread termine antes de sair
            if (thread_busca.joinable()) {
                thread_busca.join();
            }
            break;//Sai do Loop e encerra o programa
        }
        else if (comando == "eval") {
            std::cout << "Avaliacao: " << Avaliacao::avaliar(tabuleiro) << std::endl;
        }
        else if (comando == "perft") {
            int depth;
            ss >> depth;
            //perft_test(depth);
			perft_test_dividido(depth);
        }    
        
    }
}

void UCI::uci_go(std::stringstream& ss) {
    // Garante que qualquer busca anterior tenha terminado.
    if (thread_busca.joinable()) {
        thread_busca.join();
    }

    // Parseia os parâmetros de tempo e profundidade
    ControleTempo info_tempo;
    std::string token;
    while (ss >> token) {
        if (token == "wtime") ss >> info_tempo.wtime;
        else if (token == "btime") ss >> info_tempo.btime;
        else if (token == "winc") ss >> info_tempo.winc;
        else if (token == "binc") ss >> info_tempo.binc;
        else if (token == "movestogo") ss >> info_tempo.movestogo;
        else if (token == "depth") ss >> info_tempo.depth;
        else if (token == "infinite") info_tempo.infinite = true;
    }

    parar_busca = false;

    // --- (CORREÇÃO DA LÓGICA DE THREAD) ---
    // Fazemos uma cópia do tabuleiro AGORA, antes de criar o thread.
    // Esta cópia será movida para dentro do thread, garantindo que ele tenha seu próprio tabuleiro.
    Tabuleiro tab_para_busca = tabuleiro;

    // Lança a busca em um novo thread.
    // A captura '[this, info_tempo]' está correta.
    // Nós movemos 'tab_para_busca' para dentro da lambda com 'std::move'.
    thread_busca = std::thread([this, info_tempo, tab_para_busca_movida = std::move(tab_para_busca)]() mutable {

        Busca busca_handler; // Cada busca é uma nova instância

        // A busca agora usa sua própria cópia do tabuleiro: 'tab_para_busca_movida'
        Tabuleiro& tab_local = tab_para_busca_movida;

        int tempo_alvo = info_tempo.calcular_tempo_alvo(tab_local.get_lado_a_jogar());

        // Passa o endereço da flag de parada atômica para o handler da busca
        busca_handler.procurar_melhor_lance(
            tab_local,                 // 1. O tabuleiro (cópia local)
            info_tempo.depth,          // 2. Profundidade máxima
            tempo_alvo,                // 3. Tempo alvo em ms
            this->parar_busca          // 4. A flag de parada
        );
        });
}