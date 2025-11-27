#include "UCI.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include "AvaliacaoPeoes.h"
#include "SPSA.h"   
#include <iostream>
#include <sstream>
#include <algorithm>
#include <vector>

// Helper: Verifica se uma string se parece com um movimento (ex: "e2e4", "a7a8q")
bool parece_movimento(const std::string& s) {
    if (s.length() < 4 || s.length() > 5) return false;
    return (s[0] >= 'a' && s[0] <= 'h' &&
            s[1] >= '1' && s[1] <= '8' &&
            s[2] >= 'a' && s[2] <= 'h' &&
            s[3] >= '1' && s[3] <= '8');
}

UCI::UCI() : stop_flag(false) {
    // INICIALIZAÇÃO DAS MÁSCARAS DE PEÃO
    AvaliacaoPeoes::inicializar_mascaras();
    tabuleiro_global.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

UCI::~UCI() {
    cmd_stop();
    sincronizar_thread();
}

void UCI::loop() {
    std::string linha, token;
    
    // Buffer para otimizar I/O e garantir que logs apareçam instantaneamente
    std::cout.setf(std::ios::unitbuf);

    while (std::getline(std::cin, linha)) {
        // Remove caracteres de retorno de carro (\r) que podem vir de interfaces Windows/Linux misturadas
        linha.erase(std::remove(linha.begin(), linha.end(), '\r'), linha.end());

        std::istringstream ss(linha);
        token.clear();
        ss >> token;

        if (token == "quit") {
            cmd_stop();
            break;
        }
        else if (token == "uci")        cmd_uci();
        else if (token == "isready")    cmd_isready();
        else if (token == "ucinewgame") cmd_ucinewgame();
        else if (token == "position")   cmd_position(ss);
        else if (token == "go")         cmd_go(ss);
        else if (token == "stop")       cmd_stop();
        else if (token == "perft")      cmd_perft(ss);
        else if (token == "eval") {
            std::cout << "Avaliacao: " << Avaliacao::avaliar(tabuleiro_global) << std::endl;
        }
        else if (token == "tune") {
            SPSA tuner;
            tuner.tunar(10); // Roda 300 iterações
        }
    }
}

void UCI::cmd_uci() {
    std::cout << "id name Barba_Branca 2.1" << std::endl;
    std::cout << "id author Moises Barros" << std::endl;
    std::cout << "uciok" << std::endl;
}

void UCI::cmd_isready() {
    std::cout << "readyok" << std::endl;
}

void UCI::cmd_ucinewgame() {
    sincronizar_thread();
    busca_engine.limpar_memoria();
    historico.clear();
}

void UCI::cmd_position(std::istringstream& ss) {
    std::string token;
    ss >> token; // Lê "startpos" ou "fen"

    historico.clear();

    if (token == "startpos") {
        tabuleiro_global.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        ss >> token; // Tenta consumir "moves" se existir
    }
    else if (token == "fen") {
        std::string fen_completo = "";
        int partes_lidas = 0;
        
        // Lê até 6 partes da FEN (Pecas, Lado, Roque, EP, Regra50, Fullmove)
        // Se encontrar "moves" antes, para.
        while (partes_lidas < 6 && ss >> token) {
            if (token == "moves") break;
            fen_completo += token + " ";
            partes_lidas++;
        }
        
        tabuleiro_global.set_from_fen(fen_completo);
    }

    historico.push_back(tabuleiro_global.get_chave_zobrist());

    // --- PROCESSAMENTO DE MOVIMENTOS ---
    // A variável 'token' agora contém o que parou o loop acima:
    // 1. "moves" (se o comando usou a palavra chave)
    // 2. O primeiro movimento (se o comando usou movimentos implícitos após startpos)
    // 3. A última parte da FEN (se não houver movimentos e leu todas as 6 partes)
    // 4. Nada (se acabou a string)

    // Precisamos de um loop que processe o token ATUAL (se for movimento) e depois leia os próximos.
    
    // Flag para saber se já passamos pela palavra "moves" ou se devemos tratar tokens como moves direto
    bool processando_moves = (token == "moves");

    // Loop "Do-While" simulado para processar o token que já está na mão, depois ler os próximos
    while (true) {
        if (!processando_moves) {
            if (token == "moves") {
                processando_moves = true;
            } else if (parece_movimento(token)) {
                // Se parece movimento e não vimos "moves", assumimos que são movimentos implícitos
                processando_moves = true;
            }
        }

        if (processando_moves && token != "moves") {
            auto mov = parse_move(tabuleiro_global, token);
            if (mov.has_value()) {
                tabuleiro_global.fazer_movimento(*mov);
                historico.push_back(tabuleiro_global.get_chave_zobrist());
            } 
        }

        // Lê o próximo. Se acabar, sai do loop.
        if (!(ss >> token)) break;
    }
}

void UCI::cmd_go(std::istringstream& ss) {
    sincronizar_thread();

    LimitsType limites;
    std::string token;

    while (ss >> token) {
        if (token == "wtime") ss >> limites.wtime;
        else if (token == "btime") ss >> limites.btime;
        else if (token == "winc")  ss >> limites.winc;
        else if (token == "binc")  ss >> limites.binc;
        else if (token == "movestogo") ss >> limites.movestogo;
        else if (token == "depth") ss >> limites.depth;
        else if (token == "nodes") ss >> limites.nodes;
        else if (token == "movetime") ss >> limites.movetime;
        else if (token == "infinite") limites.infinite = true;
    }

    stop_flag = false;
    Tabuleiro tab_copia = tabuleiro_global;
    
    thread_busca = std::thread([this, limites, tab_thread = std::move(tab_copia)]() mutable {
        int tempo_alvo = 0;
        if (!limites.infinite && limites.depth == 0) {
             if (limites.movetime > 0) tempo_alvo = limites.movetime;
             else if (limites.wtime > 0 || limites.btime > 0) 
                 tempo_alvo = this->alocar_tempo(limites, tab_thread.get_lado_a_jogar());
        }

        this->busca_engine.procurar_melhor_lance(
            tab_thread,
            (limites.depth > 0 ? limites.depth : MAX_PROFUNDIDADE_BUSCA),
            tempo_alvo,
            this->stop_flag,
            this->historico
        );
    });
}

void UCI::cmd_stop() {
    stop_flag = true;
    sincronizar_thread();
}

void UCI::cmd_perft(std::istringstream& ss) {
    int depth = 0;
    ss >> depth;
    if (depth < 1) depth = 1;
    // Implemente a chamada ao seu perft aqui
}

void UCI::sincronizar_thread() {
    if (thread_busca.joinable()) {
        thread_busca.join();
    }
}

int UCI::alocar_tempo(const LimitsType& limites, Cor lado) {
    int tempo = (lado == Cor::Branco) ? limites.wtime : limites.btime;
    int inc   = (lado == Cor::Branco) ? limites.winc : limites.binc;
    int movestogo = (limites.movestogo > 0) ? limites.movestogo : 25;
    int tempo_alvo = (tempo / movestogo) + (inc / 2);
    if (tempo_alvo >= tempo) tempo_alvo = tempo - 50;
    if (tempo_alvo < 1) tempo_alvo = 1;
    return tempo_alvo;
}

std::optional<Movimento> UCI::parse_move(const Tabuleiro& tab, const std::string& uci_str) {
    ListaMovimentosPilha lista;
    GeradorMovimentos::gerar_movimentos(tab, lista);

    for (int i = 0; i < lista.contador; ++i) {
        if (lista.lances[i].to_uci_string() == uci_str) {
            return lista.lances[i];
        }
    }
    return std::nullopt;
}