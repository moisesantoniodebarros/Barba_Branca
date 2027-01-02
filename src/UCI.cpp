#include "UCI.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include "AvaliacaoPeoes.h"
#include "Nnue.h"
#include "SPSA.h"
#include <iostream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <vector>
#include <chrono>

// Definida em Barba_Branca.cpp (carrega recurso RCDATA embutido no .exe)
bool carregar_nnue_embutida();

void rodar_bateria_testes_nnue(const std::string& versao);

static std::string para_minusculas(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

static std::string trim_str(const std::string& s) {
    size_t inicio = s.find_first_not_of(" \t\r\n");
    if (inicio == std::string::npos) return "";
    size_t fim = s.find_last_not_of(" \t\r\n");
    return s.substr(inicio, fim - inicio + 1);
}

static bool parece_movimento(const std::string& s) {
    if (s.length() < 4 || s.length() > 5) return false;
    return (s[0] >= 'a' && s[0] <= 'h' &&
        s[1] >= '1' && s[1] <= '8' &&
        s[2] >= 'a' && s[2] <= 'h' &&
        s[3] >= '1' && s[3] <= '8');
}



static void calcular_limites_tempo(const LimitsType& limites, Cor lado, int move_overhead_ms,
    int historico_len, int& soft_ms, int& hard_ms) {
    if (limites.movetime > 0) {
        int folga = (std::min)(move_overhead_ms, limites.movetime / 2);
        int m = (std::max)(1, limites.movetime - folga);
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

    int ply_jogo = (historico_len > 0) ? (historico_len - 1) : 0;

    int movestogo;
    if (limites.movestogo > 0) {
        movestogo = limites.movestogo;
    }
    else if (inc == 0) {
        movestogo = 42;
        if (tempo < 30000) movestogo = 55;
        if (tempo < 10000) movestogo = 70;
    }
    else {
        movestogo = 28;
    }

    int reserva = (tempo > move_overhead_ms + 20) ? move_overhead_ms : (std::max)(1, tempo / 2);
    int max_disponivel = (std::max)(1, tempo - reserva);

    if (inc == 0 && tempo <= 2000) {
        soft_ms = (std::min)(15, max_disponivel);
        hard_ms = (std::min)(40, max_disponivel);
        return;
    }

    int base = (max_disponivel / movestogo) + (inc * 3 / 4);

    // Na abertura (primeiros 16 plies), gasta bem menos tempo (45% -> 100%)
    if (limites.movestogo == 0 && ply_jogo < 16) {
        int fator_abertura = 45 + (ply_jogo * 55) / 16;
        base = (std::max)(1, (base * fator_abertura) / 100);
    }

    soft_ms = std::clamp(base * 90 / 100, 1, max_disponivel);
    // Nunca arriscar 75% do relogio restante em um unico lance (max 30%)
    int hard_teto = (max_disponivel > 100) ? (std::max)(soft_ms, max_disponivel * 30 / 100) : max_disponivel;
    hard_ms = std::clamp(base * 200 / 100, soft_ms, hard_teto);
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
    std::cout.setf(std::ios::unitbuf);

    while (std::getline(std::cin, linha)) {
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
        else if (token == "setoption")  cmd_setoption(ss);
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
                if (ss >> valor_usuario) iteracoes = valor_usuario;
                tuner.tunar(iteracoes);
            }
            else {
                std::cout << "ERRO: O arquivo 'dataset.epd' nao foi encontrado na pasta do executavel." << std::endl;
            }
        }
        else if (token == "test" || token == "--test") {
            rodar_bateria_testes_nnue(NNUE::GetNetworkName());
        }
    }
}

void UCI::cmd_uci() {
    std::cout << "id name Barba_Branca v9.6 (" << NNUE::GetNetworkName() << ")" << std::endl;
    std::cout << "id author Moises Barros" << std::endl;
    std::cout << "option name Hash type spin default 64 min 1 max 4096" << std::endl;
    std::cout << "option name Threads type spin default 1 min 1 max 64" << std::endl;
    std::cout << "option name Clear Hash type button" << std::endl;
    std::cout << "option name Move Overhead type spin default 30 min 0 max 1000" << std::endl;
    std::cout << "option name Opening Variety type spin default 0 min 0 max 30" << std::endl;
    std::cout << "option name EvalFile type string default <embedded>" << std::endl;
    std::cout << "option name Contempt type spin default 0 min -50 max 100" << std::endl;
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

void UCI::cmd_setoption(std::istringstream& ss) {
    sincronizar_thread();

    std::string token, nome, valor;
    if (!(ss >> token) || para_minusculas(token) != "name") return;

    while (ss >> token) {
        if (para_minusculas(token) == "value") {
            std::getline(ss, valor);
            valor = trim_str(valor);
            break;
        }
        if (!nome.empty()) nome += " ";
        nome += token;
    }

    const std::string nome_lower = para_minusculas(trim_str(nome));

    if (nome_lower == "hash") {
        try {
            int mb = std::clamp(std::stoi(valor), 1, 4096);
            busca_engine.redimensionar_tt(static_cast<size_t>(mb));
            std::cout << "info string Hash ajustado para " << mb << " MB" << std::endl;
        }
        catch (...) {}
    }
    else if (nome_lower == "threads") {
        try {
            int threads = std::clamp(std::stoi(valor), 1, 64);
            busca_engine.set_threads(threads);
            std::cout << "info string Threads ajustado para " << threads << std::endl;
        }
        catch (...) {}
    }
    else if (nome_lower == "clear hash") {
        busca_engine.limpar_memoria();
        std::cout << "info string Hash limpa." << std::endl;
    }
    else if (nome_lower == "move overhead") {
        try {
            move_overhead_ms = std::clamp(std::stoi(valor), 0, 1000);
            std::cout << "info string Move Overhead ajustado para " << move_overhead_ms << " ms" << std::endl;
        }
        catch (...) {}
    }
    else if (nome_lower == "opening variety") {
        try {
            int var = std::clamp(std::stoi(valor), 0, 30);
            busca_engine.set_opening_variety(var);
            std::cout << "info string Opening Variety ajustado para " << var << " cp" << std::endl;
        }
        catch (...) {}
    }
    else if (nome_lower == "evalfile") {
        std::string val_lower = para_minusculas(valor);
        if (val_lower == "<embedded>" || val_lower == "embedded") {
            if (carregar_nnue_embutida()) {
                usa_nnue = true;
                tabuleiro_global.set_from_fen(tabuleiro_global.gerar_fen());
                std::cout << "info string NNUE embutida recarregada." << std::endl;
            }
            else {
                std::cout << "info string ERRO: Recurso NNUE embutido nao encontrado." << std::endl;
            }
        }
        else if (val_lower == "<manual>" || val_lower == "manual" || val_lower.empty()) {
            usa_nnue = false;
            std::cout << "info string Avaliacao manual ativada." << std::endl;
        }
        else {
            if (NNUE::Load(valor)) {
                NNUE::SetNetworkName(valor);
                usa_nnue = true;
                tabuleiro_global.set_from_fen(tabuleiro_global.gerar_fen());
                std::cout << "info string NNUE carregada via EvalFile: " << valor << std::endl;
            }
            else {
                std::cout << "info string ERRO: Falha ao carregar EvalFile: " << valor << std::endl;
            }
        }
    }
    else if (nome_lower == "contempt") {
        try {
            int c = std::clamp(std::stoi(valor), -50, 100);
            busca_engine.set_contempt(c);
            std::cout << "info string Contempt ajustado para " << c << " cp" << std::endl;
        }
        catch (...) {}
    }
}

void UCI::cmd_position(std::istringstream& ss) {
    sincronizar_thread();

    std::string token;
    if (!(ss >> token)) return;

    historico.clear();

    if (token == "startpos") {
        tabuleiro_global.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        if (!(ss >> token)) token.clear();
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

        if (!tabuleiro_global.set_from_fen(fen_completo)) {
            tabuleiro_global.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        }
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

    int hist_len = static_cast<int>(this->historico.size());
    thread_busca = std::thread([this, limites, hist_len, tab_thread = std::move(tab_copia)]() mutable {
        int soft_ms = 0;
        int hard_ms = 0;
        if (!limites.infinite && limites.depth == 0) {
            calcular_limites_tempo(limites, tab_thread.get_lado_a_jogar(), this->move_overhead_ms, hist_len, soft_ms, hard_ms);
        }

        this->busca_engine.procurar_melhor_lance(
            tab_thread,
            (limites.depth > 0 ? limites.depth : MAX_PROFUNDIDADE_BUSCA),
            soft_ms,
            this->stop_flag,
            this->historico,
            hard_ms,
            limites.nodes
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
    calcular_limites_tempo(limites, lado, move_overhead_ms, static_cast<int>(historico.size()), soft_ms, hard_ms);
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