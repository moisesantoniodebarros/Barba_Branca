/*
    pgn_to_epd.cpp
    GERADOR DE DATASET NNUE - Versao única (STREAMING + FILA LIMITADA)
    Compile: Release x64, C++17/C++20
    Observações:
      - --inicio / --fim são índices de JOGO (1-based)
      - Pré-scan para contar posições elegíveis (sem Stockfish)
      - Processamento por fila limitada (producer throttling)
      - Cada thread tem seu próprio Stockfish (UCI) com leitura não bloqueante
      - Barra de progresso por posições: written_total / total_positions
*/

#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

#include "chess.hpp"

#include <windows.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <queue>
#include <chrono>
#include <iomanip>
#include <filesystem>
#include <algorithm>
#include <map>

using namespace std;
namespace fs = std::filesystem;

/* ----------------- Config ----------------- */
struct Config {
    string pgn_path;
    string output_path;
    string sf_path;
    long long start_game;   // jogo inicial (1-based)
    long long end_game;     // jogo final
    int threads;
    int sf_depth;
    int sf_nodes;
    int sf_movetime;
    int opening_cut;
    int blunder_thresh;
    bool tactical_only;
    double ratio_open;
    double ratio_mid;
    double ratio_end;
};

/* ----------------- Globals ----------------- */
atomic<long long> written_total(0);        // quantas posições já gravadas no dataset
atomic<long long> global_pos_counter(0);   // contador informativo de posições (incrementado conforme lances lidos)
atomic<int> threads_alive(0);
atomic<bool> stop_all(false);

struct TargetCounts {
    long long open_curr = 0;
    long long mid_curr = 0;
    long long end_curr = 0;
    long long open_max = 0;
    long long mid_max = 0;
    long long end_max = 0;
};
TargetCounts targets;
mutex target_mutex;

mutex print_mutex;

/* ----------------- Arg parser ----------------- */
class ArgParser {
    map<string, string> args;
public:
    ArgParser(int argc, char* argv[]) {
        for (int i = 1; i < argc; ++i) {
            string key = argv[i];
            if (!key.empty() && key[0] == '-') {
                string val = "true";
                if (i + 1 < argc && argv[i + 1][0] != '-') {
                    val = argv[i + 1];
                    ++i;
                }
                args[key] = val;
            }
        }
    }
    string get_str(const string& name, const string& def) const { return args.count(name) ? args.at(name) : def; }
    long long get_long(const string& name, long long def) const { return args.count(name) ? stoll(args.at(name)) : def; }
    int get_int(const string& name, int def) const { return args.count(name) ? stoi(args.at(name)) : def; }
    bool has(const string& name) const { return args.count(name) > 0; }
};

/* ----------------- UCI Engine (Windows pipes) ----------------- */
class UCIEngine {
private:
    HANDLE hOutRd = NULL, hOutWr = NULL;
    HANDLE hInRd = NULL, hInWr = NULL;
    HANDLE hProcess = NULL;

    // Leitura "não bloqueante" com PeekNamedPipe e timeout por linha
    string read_line_timeout(int timeout_ms = 30000) {
        string buf;
        char ch;
        DWORD r = 0;
        auto start = chrono::steady_clock::now();
        while (true) {
            DWORD available = 0;
            BOOL pk = PeekNamedPipe(hOutRd, NULL, 0, NULL, &available, NULL);
            if (pk && available == 0) {
                // sem dados; checa se processo morreu
                DWORD st = WaitForSingleObject(hProcess, 0);
                if (st == WAIT_OBJECT_0) break;
                this_thread::sleep_for(chrono::milliseconds(3));
            }
            else {
                if (ReadFile(hOutRd, &ch, 1, &r, NULL) && r > 0) {
                    if (ch == '\r') continue;
                    if (ch == '\n') break;
                    buf.push_back(ch);
                }
                else {
                    DWORD st = WaitForSingleObject(hProcess, 0);
                    if (st == WAIT_OBJECT_0) break;
                    this_thread::sleep_for(chrono::milliseconds(3));
                }
            }
            auto now = chrono::steady_clock::now();
            if (chrono::duration_cast<chrono::milliseconds>(now - start).count() > timeout_ms) break;
        }
        return buf;
    }

public:
    bool init(const string& path) {
        if (!fs::exists(path)) return false;

        SECURITY_ATTRIBUTES sa{ sizeof(SECURITY_ATTRIBUTES), NULL, TRUE };
        if (!CreatePipe(&hOutRd, &hOutWr, &sa, 0)) return false;
        SetHandleInformation(hOutRd, HANDLE_FLAG_INHERIT, 0);
        if (!CreatePipe(&hInRd, &hInWr, &sa, 0)) return false;
        SetHandleInformation(hInWr, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si));
        ZeroMemory(&pi, sizeof(pi));
        si.cb = sizeof(si);
        si.hStdError = hOutWr;
        si.hStdOutput = hOutWr;
        si.hStdInput = hInRd;
        si.dwFlags |= STARTF_USESTDHANDLES;

        string cmd = "\"" + path + "\"";
        if (!CreateProcessA(NULL, (LPSTR)cmd.c_str(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            // tentativa sem CREATE_NO_WINDOW (compatibilidade)
            if (!CreateProcessA(NULL, (LPSTR)cmd.c_str(), NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
                CloseHandle(hOutWr); CloseHandle(hInRd);
                return false;
            }
        }

        hProcess = pi.hProcess;
        CloseHandle(pi.hThread);
        CloseHandle(hOutWr);
        CloseHandle(hInRd);

        // iniciar handshake UCI com timeouts
        write("uci\n");
        auto start = chrono::steady_clock::now();
        while (true) {
            string l = read_line_timeout(1000);
            if (!l.empty() && l.find("uciok") != string::npos) break;
            auto now = chrono::steady_clock::now();
            if (chrono::duration_cast<chrono::milliseconds>(now - start).count() > 5000) break;
        }
        // ajustes básicos
        write("setoption name Threads value 1\n");
        write("setoption name Hash value 16\n");
        write("isready\n");
        start = chrono::steady_clock::now();
        while (true) {
            string l = read_line_timeout(1000);
            if (!l.empty() && l.find("readyok") != string::npos) break;
            auto now = chrono::steady_clock::now();
            if (chrono::duration_cast<chrono::milliseconds>(now - start).count() > 5000) break;
        }
        return true;
    }

    void write(const string& s) {
        if (!hInWr) return;
        DWORD w = 0;
        WriteFile(hInWr, s.c_str(), (DWORD)s.length(), &w, NULL);
    }

    int get_eval(const string& fen, const Config& cfg) {
        // configura posição
        write("position fen " + fen + "\n");

        // monta comando go
        string cmd = "go";
        if (cfg.sf_nodes > 0) cmd += " nodes " + to_string(cfg.sf_nodes);
        else if (cfg.sf_depth > 0) cmd += " depth " + to_string(cfg.sf_depth);
        else cmd += " depth 10";

        write(cmd + "\n");

        int cp = -999999;
        string l;
        auto start = chrono::steady_clock::now();
        while (true) {
            l = read_line_timeout(10000);
            if (l.empty()) {
                auto now = chrono::steady_clock::now();
                if (chrono::duration_cast<chrono::milliseconds>(now - start).count() > 15000) break;
                continue;
            }
            if (l.find("bestmove") != string::npos) break;
            if (l.find("score cp") != string::npos) {
                auto pos = l.find("score cp");
                stringstream ss(l.substr(pos + 8));
                ss >> cp;
            }
            else if (l.find("score mate") != string::npos) {
                auto pos = l.find("score mate");
                stringstream ss(l.substr(pos + 10));
                int mate; ss >> mate;
                cp = (mate > 0) ? 100000 : -100000;
            }
            auto now = chrono::steady_clock::now();
            if (chrono::duration_cast<chrono::milliseconds>(now - start).count() > 30000) break;
        }
        return cp;
    }

    ~UCIEngine() {
        if (hProcess) {
            try {
                write("quit\n");
                WaitForSingleObject(hProcess, 500);
            }
            catch (...) {}
            CloseHandle(hProcess);
        }
        if (hInWr) CloseHandle(hInWr);
        if (hOutRd) CloseHandle(hOutRd);
    }
};

/* ----------------- Utilidades xadrez ----------------- */
string get_phase(const chess::Board& board) {
    int s = 0;
    s += board.pieces(chess::PieceType::PAWN).count() * 1;
    s += board.pieces(chess::PieceType::KNIGHT).count() * 3;
    s += board.pieces(chess::PieceType::BISHOP).count() * 3;
    s += board.pieces(chess::PieceType::ROOK).count() * 5;
    s += board.pieces(chess::PieceType::QUEEN).count() * 9;
    return (s <= 12) ? "endgame" : "middlegame";
}

bool is_tactical(const chess::Board& board) {
    if (board.inCheck()) return true;
    chess::Movelist moves;
    chess::movegen::legalmoves(moves, board);
    for (const auto& m : moves) {
        if (board.isCapture(m)) return true;
        if (m.typeOf() == chess::Move::PROMOTION) return true;
    }
    return false;
}

/* ----------------- Barra de progresso ----------------- */
void print_progress(long long written, long long total, long long global_idx, int threads_alive_count) {
    lock_guard<mutex> lk(print_mutex);
    double pct = (total > 0) ? (100.0 * written / total) : 100.0;
    int barWidth = 40;
    int pos = (int)((pct / 100.0) * barWidth);
    cout << "\r[";
    for (int i = 0; i < barWidth; ++i) {
        if (i < pos) cout << '=';
        else if (i == pos) cout << '>';
        else cout << ' ';
    }
    cout << "] " << fixed << setprecision(2) << pct << "% ";
    cout << "(" << written << "/" << total << ") ";
    cout << "GlobalPos:" << global_idx << " ";
    cout << "ThreadsAlive:" << threads_alive_count << "   " << flush;
}

/* ----------------- Bounded queue de jogos (streaming) ----------------- */
class GameQueue {
    queue<string> q;
    mutex m;
    condition_variable cv_not_empty;
    condition_variable cv_not_full;
    size_t max_size;
    bool closed = false;
public:
    GameQueue(size_t max_s) : max_size(max_s) {}
    // push com bloqueio se cheio
    bool push(string&& g) {
        unique_lock<mutex> lk(m);
        cv_not_full.wait(lk, [&]() { return q.size() < max_size || closed; });
        if (closed) return false;
        q.push(move(g));
        lk.unlock();
        cv_not_empty.notify_one();
        return true;
    }
    // pop retorna false se fechado e vazio
    bool pop(string& out) {
        unique_lock<mutex> lk(m);
        cv_not_empty.wait(lk, [&]() { return !q.empty() || closed; });
        if (q.empty()) return false;
        out = move(q.front());
        q.pop();
        lk.unlock();
        cv_not_full.notify_one();
        return true;
    }
    void close() {
        unique_lock<mutex> lk(m);
        closed = true;
        lk.unlock();
        cv_not_empty.notify_all();
        cv_not_full.notify_all();
    }
};

/* ----------------- Contagem de posições em um PGN (sem Stockfish) ----------------- */
long long count_positions_in_game_stream(const string& pgn, const Config& cfg) {
    long long count = 0;
    chess::Board board("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    stringstream ss(pgn);
    string token;
    while (ss >> token) {
        if (token.empty()) continue;
        if (token[0] == '[') {
            // pular header
            while (token.size() > 0 && token.back() != ']') {
                if (!(ss >> token)) break;
            }
            continue;
        }
        if (token.find('.') != string::npos) continue;
        if (token == "1-0" || token == "0-1" || token == "1/2-1/2" || token == "*") break;
        chess::Move mv = chess::uci::parseSan(board, token);
        if (mv == chess::Move::NO_MOVE) continue;
        board.makeMove(mv);
        int ply = (board.fullMoveNumber() - 1) * 2 + (board.sideToMove() == chess::Color::BLACK ? 1 : 0);
        if (ply <= cfg.opening_cut) continue;
        if (cfg.tactical_only && !is_tactical(board)) continue;
        count++;
    }
    return count;
}

/* ----------------- Worker ----------------- */
void worker_func(int id, const Config& cfg, GameQueue& queue, const string& tmp_prefix) {
    threads_alive++;
    UCIEngine eng;
    bool ok = eng.init(cfg.sf_path);
    if (!ok) {
        lock_guard<mutex> lk(print_mutex);
        cerr << "\n[Worker " << id << "] Não foi possível iniciar Stockfish: " << cfg.sf_path << "\n";
        threads_alive--;
        return;
    }

    ofstream fo(tmp_prefix + ".open", ios::app);
    ofstream fm(tmp_prefix + ".mid", ios::app);
    ofstream fe(tmp_prefix + ".end", ios::app);
    if (!fo.is_open() || !fm.is_open() || !fe.is_open()) {
        lock_guard<mutex> lk(print_mutex);
        cerr << "\n[Worker " << id << "] Erro abrindo temporários." << endl;
        threads_alive--;
        return;
    }

    string game;
    while (!stop_all) {
        bool has = queue.pop(game);
        if (!has) break; // fechado e vazio
        // processar o jogo (string pgn)
        chess::Board board("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        stringstream ss(game);
        string token;
        int prev_eval = -999999;
        bool first = true;

        while (ss >> token) {
            if (token.empty()) continue;
            if (token[0] == '[') {
                // pular header
                while (token.size() > 0 && token.back() != ']') {
                    if (!(ss >> token)) break;
                }
                continue;
            }
            if (token.find('.') != string::npos) continue;
            if (token == "1-0" || token == "0-1" || token == "1/2-1/2" || token == "*") break;

            chess::Move mv = chess::uci::parseSan(board, token);
            if (mv == chess::Move::NO_MOVE) continue;
            board.makeMove(mv);

            long long idx = ++global_pos_counter; // apenas informativo

            int ply = (board.fullMoveNumber() - 1) * 2 + (board.sideToMove() == chess::Color::BLACK ? 1 : 0);
            if (ply <= cfg.opening_cut) continue;
            if (cfg.tactical_only && !is_tactical(board)) { prev_eval = -999999; continue; }

            int eval = eng.get_eval(board.getFen(), cfg);

            bool blunder = false;
            if (!first && prev_eval != -999999) {
                int my_val = -eval;
                if ((prev_eval - my_val) > cfg.blunder_thresh) blunder = true;
            }

            if (!blunder) {
                string ph = get_phase(board);
                if (ply <= cfg.opening_cut) ph = "opening";
                string line = board.getFen() + "; eval " + to_string(eval) + ";\n";

                bool wrote = false;
                {
                    lock_guard<mutex> tlock(target_mutex);
                    if (ph == "opening" && targets.open_curr < targets.open_max) {
                        targets.open_curr++; fo << line; wrote = true;
                    }
                    else if (ph == "middlegame" && targets.mid_curr < targets.mid_max) {
                        targets.mid_curr++; fm << line; wrote = true;
                    }
                    else if (ph == "endgame" && targets.end_curr < targets.end_max) {
                        targets.end_curr++; fe << line; wrote = true;
                    }
                    else if (targets.mid_curr < targets.mid_max) {
                        // overflow para mid
                        targets.mid_curr++; fm << line; wrote = true;
                    }
                }
                if (wrote) {
                    long long w = ++written_total;
                    // flush para segurança
                    fo.flush(); fm.flush(); fe.flush();
                    // opcional: log local por thread (omiti para performance)
                    (void)w;
                }
            }
            prev_eval = eval;
            first = false;

            if (stop_all) break;
        } // fim do while de tokens
    } // fim do while queue

    fo.close(); fm.close(); fe.close();
    threads_alive--;
}

/* ----------------- Função para ler e empilhar jogos (producer streaming) ----------------- */
bool produce_games_to_queue(const Config& cfg, GameQueue& queue) {
    ifstream infile(cfg.pgn_path);
    if (!infile.is_open()) {
        cerr << "Erro ao abrir PGN (producer): " << cfg.pgn_path << endl;
        return false;
    }
    string line, buf;
    bool in_game = false;
    long long game_idx = 0;

    while (getline(infile, line)) {
        if (stop_all) break;
        if (line.empty()) continue;
        if (line[0] == '[') {
            if (in_game && !buf.empty()) {
                // fechando jogo anterior
                ++game_idx;
                if (game_idx >= cfg.start_game && game_idx <= cfg.end_game) {
                    if (!queue.push(move(buf))) {
                        infile.close();
                        return false;
                    }
                }
                buf.clear();
            }
            in_game = false;
            buf += line + "\n";
        }
        else {
            in_game = true;
            buf += line + " ";
        }
        if (game_idx > cfg.end_game) break;
    }
    if (!buf.empty()) {
        ++game_idx;
        if (game_idx >= cfg.start_game && game_idx <= cfg.end_game) {
            if (!queue.push(move(buf))) { infile.close(); return false; }
            buf.clear();
        }
    }
    infile.close();
    return true;
}

/* ----------------- Pré-scan (contar posições elegíveis) ----------------- */
long long prescan_count_positions(const Config& cfg) {
    ifstream infile(cfg.pgn_path);
    if (!infile.is_open()) {
        cerr << "Erro ao abrir PGN (prescan): " << cfg.pgn_path << endl;
        return 0;
    }
    long long total = 0;
    string line, buf;
    bool in_game = false;
    long long game_idx = 0;
    size_t printed = 0;

    while (getline(infile, line)) {
        if (line.empty()) continue;
        if (line[0] == '[') {
            if (in_game && !buf.empty()) {
                ++game_idx;
                if (game_idx >= cfg.start_game && game_idx <= cfg.end_game) {
                    total += count_positions_in_game_stream(buf, cfg);
                }
                buf.clear();
            }
            in_game = false;
            buf += line + "\n";
        }
        else {
            in_game = true;
            buf += line + " ";
        }
        if ((game_idx % 1000) == 0 && printed != game_idx) {
            printed = game_idx;
            lock_guard<mutex> lk(print_mutex);
            cout << "\rPré-scan: jogos verificados " << game_idx << "  posições contadas: " << total << "   " << flush;
        }
        if (game_idx > cfg.end_game) break;
    }
    if (!buf.empty()) {
        ++game_idx;
        if (game_idx >= cfg.start_game && game_idx <= cfg.end_game) total += count_positions_in_game_stream(buf, cfg);
        buf.clear();
    }
    infile.close();
    cout << endl;
    return total;
}

/* ----------------- MAIN ----------------- */
int main(int argc, char* argv[]) {
    ArgParser ap(argc, argv);
    Config cfg;
    cfg.pgn_path = ap.get_str("--arquivo", "");
    cfg.output_path = ap.get_str("--saida", "dataset.epd");
    cfg.sf_path = ap.get_str("--stockfish", "");
    cfg.start_game = ap.get_long("--inicio", 1);
    cfg.end_game = ap.get_long("--fim", 1);
    cfg.threads = ap.get_int("--threads", 4);
    cfg.sf_nodes = ap.get_int("--sf-nodes", 0);
    cfg.sf_depth = ap.get_int("--sf-depth", 0);
    cfg.sf_movetime = ap.get_int("--movetime", 0);
    cfg.opening_cut = ap.get_int("--abrir", 8);
    cfg.blunder_thresh = ap.get_int("--blunder-threshold", 600);
    cfg.tactical_only = ap.has("--tactical-only");

    string s = ap.get_str("--strata-targets", "0.2,0.6,0.2");
    replace(s.begin(), s.end(), ',', ' ');
    stringstream ss(s); ss >> cfg.ratio_open >> cfg.ratio_mid >> cfg.ratio_end;

    if (cfg.pgn_path.empty() || cfg.sf_path.empty()) {
        cerr << "Erro: use --arquivo e --stockfish" << endl;
        return 1;
    }
    if (cfg.start_game <= 0 || cfg.end_game < cfg.start_game) {
        cerr << "Erro: intervalo de jogos inválido (--inicio >=1 e --fim >= --inicio)" << endl;
        return 1;
    }

    cout << "=== NNUE DATASET GEN (STREAMING - UMA FICHEIRO) ===" << endl;
    cout << "Jogos: " << cfg.start_game << " -> " << cfg.end_game << "  Threads: " << cfg.threads << endl;

    // Pré-scan (contar posições elegíveis)
    cout << "Pré-scan: contando posições elegíveis (isso é só parsing, sem Stockfish)..." << endl;
    long long total_positions = prescan_count_positions(cfg);
    cout << "Total de posições elegíveis (estimado): " << total_positions << endl;
    if (total_positions <= 0) {
        cout << "Nenhuma posição encontrada com as opções fornecidas (abrir/tactical-only?). Abortando." << endl;
        return 1;
    }

    // Configura targets por strata
    targets.open_max = (long long)(total_positions * cfg.ratio_open);
    targets.mid_max = (long long)(total_positions * cfg.ratio_mid);
    targets.end_max = total_positions - targets.open_max - targets.mid_max;
    cout << "Metas (open/mid/end): " << targets.open_max << " / " << targets.mid_max << " / " << targets.end_max << endl;

    // Prepara fila limitada: max_size = threads * 4 (ajustável)
    size_t qmax = max(16, cfg.threads * 4);
    GameQueue queue(qmax);

    // Lança workers
    vector<thread> workers;
    workers.reserve(cfg.threads);
    for (int i = 0; i < cfg.threads; ++i) {
        string tmp_prefix = cfg.output_path + ".t" + to_string(i);
        workers.emplace_back(worker_func, i, cref(cfg), ref(queue), tmp_prefix);
    }

    // Producer: lê o PGN e empilha jogos (somente intervalo)
    thread producer([&]() {
        if (!produce_games_to_queue(cfg, queue)) {
            // erro ao produzir, sinaliza stop
            stop_all = true;
            queue.close();
        }
        else {
            // terminou produção normalmente
            queue.close();
        }
        });

    // Enquanto processa, atualiza barra de progresso
    while (!stop_all) {
        print_progress((long long)written_total, total_positions, (long long)global_pos_counter, (int)threads_alive);
        if (written_total >= total_positions) break;
        // se produtor terminou e fila vazia e workers mortos -> sair
        bool all_workers_done = (threads_alive.load() == 0);
        if (queue.pop(*(new string()))) { /* nada: pop com bloqueio - mas não queremos consumir */ }
        // sleep curto
        this_thread::sleep_for(chrono::milliseconds(300));
        // condição de parada se produtor já fechou e todos workers acabaram
        if (!producer.joinable()) {
            if (threads_alive.load() == 0) break;
        }
        // Note: não fazemos busy-wait agressivo
        if (stop_all) break;
    }

    // Espera producer
    if (producer.joinable()) producer.join();

    // Espera workers (join)
    for (auto& w : workers) {
        if (w.joinable()) w.join();
    }

    // Merge final: concatena temporários
    cout << endl << "Mesclando arquivos temporários..." << endl;
    ofstream fout(cfg.output_path, ios::out);
    if (!fout.is_open()) {
        cerr << "Erro ao criar arquivo de saída: " << cfg.output_path << endl;
        return 1;
    }

    for (int i = 0; i < cfg.threads; ++i) {
        string base = cfg.output_path + ".t" + to_string(i);
        vector<string> ext = { ".open", ".mid", ".end" };
        for (auto& e : ext) {
            string fname = base + e;
            if (!fs::exists(fname)) continue;
            ifstream fin(fname, ios::in);
            if (!fin.is_open()) continue;
            fout << fin.rdbuf();
            fin.close();
            try { fs::remove(fname); }
            catch (...) {}
        }
    }
    fout.close();

    cout << "Feito! Posições escritas: " << written_total << " / " << total_positions << endl;
    if (written_total < total_positions) {
        cout << "Observação: foram escritas menos posições que o estimado (quota de strata atingida ou blunders filtrados)." << endl;
    }
    return 0;
}
