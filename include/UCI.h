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
#include <optional> // C++17

/**
 * @brief Estrutura que define os limites e parâmetros para a busca atual.
 * @details Armazena informações recebidas do comando 'go' (tempo, incremento, profundidade, etc.).
 */
struct LimitsType {
    int wtime = 0;      ///< Tempo restante para as Brancas (ms)
    int btime = 0;      ///< Tempo restante para as Pretas (ms)
    int winc = 0;       ///< Incremento para as Brancas (ms)
    int binc = 0;       ///< Incremento para as Pretas (ms)
    int movestogo = 0;  ///< Lances restantes até o controle de tempo
    int depth = 0;      ///< Profundidade fixa solicitada
    int nodes = 0;      ///< Limite de nós (ainda não implementado na busca, mas bom ter)
    int movetime = 0;   ///< Tempo fixo por lance (ms)
    bool infinite = false; ///< Se true, busca até receber comando 'stop'

    LimitsType() { reset(); }

    void reset() {
        wtime = btime = winc = binc = movestogo = depth = nodes = movetime = 0;
        infinite = false;
    }
};

/**
 * @class UCI
 * @brief Gerencia a comunicação entre a Interface Gráfica (GUI) e o Motor de Xadrez via protocolo UCI.
 *
 * @details Esta classe é responsável por ler a entrada padrão (cin), processar comandos UCI,
 * gerenciar o estado global do tabuleiro para a interface e despachar threads de busca.
 */
class UCI {
public:
    /**
     * @brief Construtor padrão. Inicializa o estado do UCI.
     */
    UCI();

    /**
     * @brief Destrutor. Garante que threads sejam finalizadas corretamente.
     */
    ~UCI();

    /**
     * @brief O loop principal do programa.
     * @details Bloqueia a execução esperando comandos da GUI (stdin).
     */
    void loop();

private:
    // --- Comandos UCI ---

    /** @brief Responde ao comando 'uci'. Identifica o motor. */
    void cmd_uci();

    /** @brief Responde ao comando 'isready'. Sincroniza o motor. */
    void cmd_isready();

    /** @brief Responde ao comando 'ucinewgame'. Limpa TT e reseta histórico. */
    void cmd_ucinewgame();

    /**
     * @brief Processa o comando 'position'. Configura o tabuleiro interno.
     * @param is Stream de entrada contendo os argumentos (fen, moves...).
     */
    void cmd_position(std::istringstream& is);

    /**
     * @brief Processa o comando 'go'. Prepara limites e inicia a thread de busca.
     * @param is Stream de entrada contendo os parâmetros (wtime, depth, etc.).
     */
    void cmd_go(std::istringstream& is);

    /** @brief Para a busca atual se houver uma em andamento. */
    void cmd_stop();

    /** @brief Executa testes de performance (Perft). */
    void cmd_perft(std::istringstream& is);

    // --- Utilitários Internos ---

    /**
     * @brief Converte uma string UCI (ex: "e2e4") em um objeto Movimento.
     * @param tab O contexto do tabuleiro para validar o lance.
     * @param uci_str A string do movimento.
     * @return O Movimento se válido, ou std::nullopt se inválido.
     */
    std::optional<Movimento> parse_move(const Tabuleiro& tab, const std::string& uci_str);

    /**
     * @brief Gerenciador de Tempo.
     * @param limites Os limites recebidos do comando 'go'.
     * @param lado Cor que vai jogar.
     * @return Tempo alocado em milissegundos.
     */
    int alocar_tempo(const LimitsType& limites, Cor lado);

    /** @brief Garante que a thread de busca termine antes de iniciar outra. */
    void sincronizar_thread();

    // --- Membros de Dados ---

    Tabuleiro tabuleiro_global;     ///< Estado "Master" do tabuleiro mantido pela GUI.
    Busca busca_engine;             ///< Instância do motor de busca.
    std::vector<Bitboard> historico;///< Histórico de chaves Zobrist para detecção de repetição.

    // --- Concorrência ---

    std::thread thread_busca;       ///< Thread dedicada para o cálculo.
    std::atomic<bool> stop_flag;    ///< Sinalizador atômico para interromper a busca.
};

#endif // UCI_H