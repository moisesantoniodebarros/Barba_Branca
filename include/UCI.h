#pragma once
#ifndef UCI_H
#define UCI_H

#include "Tabuleiro.h"
#include "Busca.h"
#include <thread>
#include <atomic>
#include <string>
#include <sstream>
#include <vector>
#include <optional>
#include <cstdint>

struct LimitsType {
    int wtime = 0;
    int btime = 0;
    int winc = 0;
    int binc = 0;
    int movestogo = 0;
    int depth = 0;    
    uint64_t nodes = 0;
    int movetime = 0;
    bool infinite = false;

    LimitsType() { reset(); }

    void reset() {
        wtime = btime = winc = binc = movestogo = depth = nodes = movetime = 0;
        infinite = false;
    }
};

class UCI {
public:
    UCI();
    ~UCI();

    void loop();

private:
    void cmd_uci();
    void cmd_isready();
    void cmd_ucinewgame();
    void cmd_setoption(std::istringstream& ss);
    void cmd_position(std::istringstream& ss);
    void cmd_go(std::istringstream& ss);
    void cmd_stop();
    void cmd_perft(std::istringstream& ss);

    std::optional<Movimento> parse_move(const Tabuleiro& tab, const std::string& uci_str);
    int alocar_tempo(const LimitsType& limites, Cor lado);
    void sincronizar_thread();

    Tabuleiro tabuleiro_global;
    Busca busca_engine;
    std::vector<Bitboard> historico;

    int move_overhead_ms = 30;

    std::thread thread_busca;
    std::atomic<bool> stop_flag;
};

#endif // UCI_H