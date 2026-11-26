#include "UCI.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include "AvaliacaoPeoes.h"
#include "SPSA.h"
#include <iostream>
#include <sstream>
#include <algorithm>
#include <vector>
#include <chrono>

// Helper: Verifica se uma string se parece com um movimento (ex: "e2e4", "a7a8q")
static bool parece_movimento(const std::string& s) {
    if (s.length() < 4 || s.length() > 5) return false;
    return (s[0] >= 'a' && s[0] <= 'h' &&
        s[1] >= '1' && s[1] <= '8' &&
        s[2] >= 'a' && s[2] <= 'h' &&
        s[3] >= '1' && s[3] <= '8');
}

// Helper: Calcula Soft Limit (entre iterações) e Hard Limit (parada emergencial)
static void calcular_limites_tempo(const LimitsType& limites, Cor lado, int& soft_ms, int& hard_ms) {
    if (limites.movetime > 0) {
        int m = (std::max)(1, limites.movetime - 15);
        soft_ms = m;
        hard_ms = m;
        return;
    }

    int tempo = (lado == Cor::Branco) ? limites.wtime : limites.btime;
    int inc = (lado == Cor::Branco) ? limites.winc : limites.binc;
    if (tempo <= 0) {
        soft_ms = 0;
        hard_ms = 0;
        return;
    }

    int movestogo = (limites.movestogo > 0) ? limites.movestogo : 25;
    int seguranca = (std::min)(40, tempo / 4);
    int max_disponivel = (std::max)(1, tempo - seguranca);

    int base = (tempo / movestogo) + (inc * 3 / 4);
    soft_ms = std::clamp(base * 60 / 100, 1, max_disponivel);
    hard_ms = std::clamp(base * 180 / 100, soft_ms, max_disponivel);
}

static uint64_t perft_recursivo(Tabuleiro& tab, int depth) {
    if (depth == 0) return 1ULL;
    ListaMovimentosPilha lista;
    GeradorMovimentos::gerar_movimentos(tab, lista);
    if (depth == 1) return static_cast<uint64_t>(lista.contador);

    uint64_t nodes = 0;
    for (int i = 0; i < lista.contador; ++i) {
        EstadoTabuleiro st = tab.fazer_movimento(lista.lances[i]);
        nodes += perft_recursivo(tab, depth - 1);
        tab.desfazer_movimento(lista.lances[i], st);
    }
    return nodes;
}

UCI::UCI() : stop_flag(false) {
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
        // Remove caracteres de retorno de carro (\r)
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
            if (tuner.carregar_dataset("dataset.epd")) {
                int iteracoes = 1200;
                int valor_usuario;
                if (ss >> valor_usuario) {
                    iteracoes = valor_usuario;
                }
                tuner.tunar(iteracoes);
            }
            else {
                std::cout << "ERRO: O arquivo 'dataset.epd' nao foi encontrado na pasta do executavel." << std::endl;
            }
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
    sincronizar_thread();

    std::string token;
    if (!(ss >> token)) return;

    historico.clear();

    if (token == "startpos") {
        tabuleiro_global.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        if (!(ss >> token)) token.clear(); // Tenta consumir "moves" se existir
    }
    else if (token == "fen") {
        std::string fen_completo;
        int partes_lidas = 0;

        while (partes_lidas < 6 && ss >> token) {
            if (token == "moves") break;
            fen_completo += token + " ";
            partes_lidas++;
        }
        if (partes_lidas == 6 && token != "moves") {
            token.clear();
        }

        tabuleiro_global.set_from_fen(fen_completo);
    }

    historico.push_back(tabuleiro_global.get_chave_zobrist());

    if (token.empty()) {
        if (!(ss >> token)) return;
    }

    bool processando_moves = (token == "moves");

    while (true) {
        if (!processando_moves) {
            if (token == "moves") {
                processando_moves = true;
            }
            else if (parece_movimento(token)) {
                processando_moves = true;
            }
        }

        if (processando_moves && token != "moves") {
            auto mov = parse_move(tabuleiro_global, token);
            if (mov.has_value()) {
                tabuleiro_global.fazer_movimento(*mov);
                historico.push_back(tabuleiro_global.get_chave_zobrist());
            }
#ifndef NDEBUG
            else {
                std::cout << "info string ERRO PARSER UCI: Lance invalido ou nao gerado -> '"
                    << token << "' | Turno no momento da falha: "
                    << (tabuleiro_global.get_lado_a_jogar() == Cor::Branco ? "BRANCAS" : "PRETAS")
                    << std::endl;
            }
#endif
        }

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
        int soft_ms = 0;
        int hard_ms = 0;
        if (!limites.infinite && limites.depth == 0) {
            calcular_limites_tempo(limites, tab_thread.get_lado_a_jogar(), soft_ms, hard_ms);
        }

        this->busca_engine.procurar_melhor_lance(
            tab_thread,
            (limites.depth > 0 ? limites.depth : MAX_PROFUNDIDADE_BUSCA),
            soft_ms,
            this->stop_flag,
            this->historico,
            hard_ms
        );
        });
}

void UCI::cmd_stop() {
    stop_flag = true;
    sincronizar_thread();
}

void UCI::cmd_perft(std::istringstream& ss) {
    int depth = 1;
    if (!(ss >> depth) || depth < 1) depth = 1;

    Tabuleiro tmp = tabuleiro_global;
    auto t0 = std::chrono::steady_clock::now();
    uint64_t total = perft_recursivo(tmp, depth);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();

    std::cout << "perft " << depth << " nodes " << total << " time " << ms << " ms" << std::endl;
}

void UCI::sincronizar_thread() {
    if (thread_busca.joinable()) {
        thread_busca.join();
    }
}

int UCI::alocar_tempo(const LimitsType& limites, Cor lado) {
    int soft_ms = 0, hard_ms = 0;
    calcular_limites_tempo(limites, lado, soft_ms, hard_ms);
    return soft_ms;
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