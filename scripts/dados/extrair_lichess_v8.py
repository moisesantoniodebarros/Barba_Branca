import argparse
import os
import shutil
import subprocess
import sys
import time
import numpy as np
import torch

CPP_CODE = r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <string>
#include <iostream>

static constexpr int PADDING_IDX = 49152;
static constexpr int MAX_EVAL_CP = 1200;

struct PhaseWriter {
    int64_t target_w = 0;
    int64_t target_b = 0;
    int64_t count_w = 0;
    int64_t count_b = 0;
    double sum_cp = 0.0;
    FILE* f_stm = nullptr;
    FILE* f_nstm = nullptr;
    FILE* f_y = nullptr;

    bool full() const { return count_w >= target_w && count_b >= target_b; }
    int64_t total() const { return count_w + count_b; }
    int64_t target() const { return target_w + target_b; }

    void open(const std::string& prefix, int64_t target_total) {
        target_w = target_total / 2;
        target_b = target_total - target_w;
        if (target_total <= 0) return;
        f_stm  = std::fopen((prefix + "_stm.i32").c_str(), "wb");
        f_nstm = std::fopen((prefix + "_nstm.i32").c_str(), "wb");
        f_y    = std::fopen((prefix + "_y.f32").c_str(), "wb");
        if (!f_stm || !f_nstm || !f_y) {
            std::fprintf(stderr, "ERRO ao abrir arquivos %s\n", prefix.c_str());
            std::exit(1);
        }
        static constexpr size_t BUFSZ = 1 << 20;
        std::setvbuf(f_stm,  nullptr, _IOFBF, BUFSZ);
        std::setvbuf(f_nstm, nullptr, _IOFBF, BUFSZ);
        std::setvbuf(f_y,    nullptr, _IOFBF, BUFSZ);
    }

    void close() {
        if (f_stm)  std::fclose(f_stm);
        if (f_nstm) std::fclose(f_nstm);
        if (f_y)    std::fclose(f_y);
        f_stm = f_nstm = f_y = nullptr;
    }
};

struct Piece {
    int pt; // 0..5 (P,N,B,R,Q,K)
    int c;  // 0=W, 1=B
    int sq; // 0..63
};

static inline bool parse_int_after(const char* s, const char* end, const char* key, int& out) {
    const size_t klen = std::strlen(key);
    const char* p = s;
    while (p < end) {
        const char* found = static_cast<const char*>(std::memchr(p, key[0], static_cast<size_t>(end - p)));
        if (!found || found + klen >= end) return false;
        if (std::memcmp(found, key, klen) == 0) {
            const char* q = found + klen;
            while (q < end && (*q == ' ' || *q == '\t')) q++;
            if (q >= end || (!(*q == '-' || (*q >= '0' && *q <= '9')))) return false;
            char* endp = nullptr;
            long v = std::strtol(q, &endp, 10);
            if (endp == q) return false;
            out = static_cast<int>(v);
            return true;
        }
        p = found + 1;
    }
    return false;
}

static bool extract_best_eval(const char* line, size_t len, int min_depth, int& out_cp, char out_move[8]) {
    const char* evals_key = "\"evals\":[";
    const char* p = std::strstr(line, evals_key);
    if (!p) return false;
    p += std::strlen(evals_key);
    const char* line_end = line + len;

    int best_depth = -1;
    int best_cp = 0;
    bool found_valid = false;
    char best_mv[8] = {0};

    while (p < line_end && *p != ']') {
        while (p < line_end && *p != '{' && *p != ']') p++;
        if (p >= line_end || *p == ']') break;

        const char* obj_start = p;
        int depth_br = 0;
        bool in_str = false;
        while (p < line_end) {
            char ch = *p++;
            if (ch == '"') in_str = !in_str;
            else if (!in_str) {
                if (ch == '{') depth_br++;
                else if (ch == '}') {
                    depth_br--;
                    if (depth_br == 0) break;
                }
            }
        }
        const char* obj_end = p;

        int d = -1;
        if (!parse_int_after(obj_start, obj_end, "\"depth\":", d) || d < min_depth) continue;
        if (d <= best_depth) continue;

        // Acha o primeiro objeto dentro de "pvs":[{...}]
        const char* pvs = std::strstr(obj_start, "\"pvs\":[");
        if (!pvs || pvs >= obj_end) continue;
        const char* pv_start = static_cast<const char*>(std::memchr(pvs, '{', static_cast<size_t>(obj_end - pvs)));
        if (!pv_start) continue;
        const char* pv_end = static_cast<const char*>(std::memchr(pv_start, '}', static_cast<size_t>(obj_end - pv_start)));
        if (!pv_end) continue;

        int cp = 0;
        if (!parse_int_after(pv_start, pv_end, "\"cp\":", cp)) continue; // ignora mates

        // Extrai primeiro lance da PV ("line":"e2e4 ...")
        char mv[8] = {0};
        const char* lkey = "\"line\":\"";
        const size_t lklen = 8;
        const char* lp = pv_start;
        while (lp < pv_end) {
            const char* f = static_cast<const char*>(std::memchr(lp, '"', static_cast<size_t>(pv_end - lp)));
            if (!f || f + lklen >= pv_end) break;
            if (std::memcmp(f, lkey, lklen) == 0) {
                const char* q = f + lklen;
                int k = 0;
                while (q < pv_end && *q != ' ' && *q != '"' && k < 6) mv[k++] = *q++;
                mv[k] = '\0';
                break;
            }
            lp = f + 1;
        }

        best_depth = d;
        best_cp = cp;
        std::memcpy(best_mv, mv, 8);
        found_valid = true;
    }

    if (!found_valid) return false;
    out_cp = best_cp;
    std::memcpy(out_move, best_mv, 8);
    return true;
}

static inline int calc_idx(int pt, int rel_c, int sq, int persp, int ksq) {
    int fsq = (persp == 1) ? (sq ^ 56) : sq;
    int fksq = (persp == 1) ? (ksq ^ 56) : ksq;
    return fksq * 768 + rel_c * 384 + pt * 64 + fsq;
}

int main(int argc, char** argv) {
    if (argc < 7) {
        std::fprintf(stderr, "Uso: %s <out_dir> <n_fin> <n_mj> <n_ab> <min_depth> <stride>\n", argv[0]);
        return 1;
    }

    std::string out_dir = argv[1];
    int64_t n_fin = std::atoll(argv[2]);
    int64_t n_mj  = std::atoll(argv[3]);
    int64_t n_ab  = std::atoll(argv[4]);
    int min_depth = std::atoi(argv[5]);
    int stride    = std::max(1, std::atoi(argv[6]));

    PhaseWriter pw[3];
    pw[0].open(out_dir + "/tmp_finais", n_fin);
    pw[1].open(out_dir + "/tmp_meio_jogo", n_mj);
    pw[2].open(out_dir + "/tmp_abertura", n_ab);

    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::string line;
    line.reserve(4096);

    int64_t linhas_lidas = 0;
    int32_t stm_row[32];
    int32_t nstm_row[32];

    while (std::getline(std::cin, line)) {
        if (pw[0].full() && pw[1].full() && pw[2].full()) break;
        linhas_lidas++;
        if (stride > 1 && (linhas_lidas % stride) != 0) continue;

        const char* fkey = "\"fen\":\"";
        const char* fp = std::strstr(line.c_str(), fkey);
        if (!fp) continue;
        fp += 7;
        const char* fend = std::strchr(fp, '"');
        if (!fend) continue;

        // Parse rápido da FEN (peças + turno)
        uint8_t occ[64] = {0}; // 0=vazio, 1=branca, 2=preta
        Piece pieces[32];
        int n_pieces = 0;
        int kw = -1, kb = -1;

        int rank = 7, file = 0;
        const char* q = fp;
        bool ok_fen = true;
        while (q < fend && *q != ' ') {
            char ch = *q++;
            if (ch == '/') {
                rank--; file = 0;
            } else if (ch >= '1' && ch <= '8') {
                file += (ch - '0');
            } else {
                if (rank < 0 || file > 7 || n_pieces >= 32) { ok_fen = false; break; }
                int sq = rank * 8 + file;
                int c = (ch >= 'a') ? 1 : 0;
                char up = (c == 1) ? static_cast<char>(ch - 32) : ch;
                int pt = -1;
                switch (up) {
                    case 'P': pt = 0; break;
                    case 'N': pt = 1; break;
                    case 'B': pt = 2; break;
                    case 'R': pt = 3; break;
                    case 'Q': pt = 4; break;
                    case 'K': pt = 5; break;
                    default: ok_fen = false; break;
                }
                if (!ok_fen) break;
                if (pt == 5) { if (c == 0) kw = sq; else kb = sq; }
                occ[sq] = static_cast<uint8_t>(c + 1);
                pieces[n_pieces++] = {pt, c, sq};
                file++;
            }
        }
        if (!ok_fen || kw < 0 || kb < 0 || n_pieces < 3 || n_pieces > 32) continue;

        // Fase (alinhada exatamente aos 8 Output Buckets da v8)
        int phase = (n_pieces <= 13) ? 0 : (n_pieces <= 25 ? 1 : 2);
        if (pw[phase].full()) continue;

        // Turno
        if (q >= fend || *q != ' ') continue;
        q++;
        if (q >= fend) continue;
        int stm_color = (*q == 'w') ? 0 : ((*q == 'b') ? 1 : -1);
        if (stm_color < 0) continue;

        if (stm_color == 0 && pw[phase].count_w >= pw[phase].target_w) continue;
        if (stm_color == 1 && pw[phase].count_b >= pw[phase].target_b) continue;

        // Eval mais profundo + filtro de posição quieta
        int cp_white = 0;
        char pv_mv[8] = {0};
        if (!extract_best_eval(line.c_str(), line.size(), min_depth, cp_white, pv_mv)) continue;
        if (std::abs(cp_white) > MAX_EVAL_CP) continue;

        // Filtra capturas e promoções no 1º lance da PV (mantém só posições quietas!)
        if (pv_mv[0] != '\0') {
            size_t mlen = std::strlen(pv_mv);
            if (mlen >= 5) continue; // promoção
            if (mlen == 4) {
                int df = pv_mv[2] - 'a';
                int dr = pv_mv[3] - '1';
                if (df >= 0 && df < 8 && dr >= 0 && dr < 8) {
                    if (occ[dr * 8 + df] != 0) continue; // captura
                }
            }
        }

        // Converte para perspectiva STM (Lichess cp é sempre da perspectiva das Brancas!)
        int cp_stm = (stm_color == 0) ? cp_white : -cp_white;
        float y = static_cast<float>(cp_stm) / 100.0f;

        // Monta features STM e NSTM exatamente no formato 49152 do BarbaBranca
        int nstm_color = 1 - stm_color;
        int k_stm  = (stm_color == 0) ? kw : kb;
        int k_nstm = (nstm_color == 0) ? kw : kb;

        int ns = 0, nn = 0;
        for (int i = 0; i < n_pieces; ++i) {
            const Piece& pc = pieces[i];
            if (!(pc.pt == 5 && pc.c == stm_color)) {
                int rel = (pc.c == stm_color) ? 0 : 1;
                stm_row[ns++] = calc_idx(pc.pt, rel, pc.sq, stm_color, k_stm);
            }
            if (!(pc.pt == 5 && pc.c == nstm_color)) {
                int rel = (pc.c == nstm_color) ? 0 : 1;
                nstm_row[nn++] = calc_idx(pc.pt, rel, pc.sq, nstm_color, k_nstm);
            }
        }
        while (ns < 32) stm_row[ns++] = PADDING_IDX;
        while (nn < 32) nstm_row[nn++] = PADDING_IDX;

        std::fwrite(stm_row,  sizeof(int32_t), 32, pw[phase].f_stm);
        std::fwrite(nstm_row, sizeof(int32_t), 32, pw[phase].f_nstm);
        std::fwrite(&y,       sizeof(float),    1, pw[phase].f_y);

        if (stm_color == 0) pw[phase].count_w++; else pw[phase].count_b++;
        pw[phase].sum_cp += cp_stm;

        if ((linhas_lidas & 0x7FFFF) == 0) {
            std::fprintf(stderr,
                "\rLidas: %.2fM | FIN: %lld/%lld | MJ: %lld/%lld | AB: %lld/%lld   ",
                linhas_lidas / 1e6,
                (long long)pw[0].total(), (long long)pw[0].target(),
                (long long)pw[1].total(), (long long)pw[1].target(),
                (long long)pw[2].total(), (long long)pw[2].target());
            std::fflush(stderr);
        }
    }

    std::fprintf(stderr, "\n[C++ CONCLUIDO] Linhas lidas: %lld\n", (long long)linhas_lidas);
    const char* nomes[3] = {"FINAIS", "MEIO_JOGO", "ABERTURA"};
    for (int i = 0; i < 3; ++i) {
        if (pw[i].target() > 0) {
            double avg = pw[i].total() > 0 ? pw[i].sum_cp / pw[i].total() : 0.0;
            std::fprintf(stderr, "  %-10s: %lld pos (B=%lld, P=%lld) | Media STM = %+.2f cp\n",
                nomes[i], (long long)pw[i].total(), (long long)pw[i].count_w, (long long)pw[i].count_b, avg);
        }
        pw[i].close();
    }
    return 0;
}
'''


def empacotar_bin(prefix, out_bin, seed=42):
    stm_p = f"{prefix}_stm.i32"
    nstm_p = f"{prefix}_nstm.i32"
    y_p = f"{prefix}_y.f32"
    if not os.path.exists(y_p):
        return

    y = np.fromfile(y_p, dtype=np.float32)
    n = len(y)
    if n == 0:
        return
    stm = np.fromfile(stm_p, dtype=np.int32).reshape(n, 32)
    nstm = np.fromfile(nstm_p, dtype=np.int32).reshape(n, 32)

    print(f"[EMPACOTANDO] {out_bin} ({n:,} pos) -> embaralhando...", flush=True)
    rng = np.random.default_rng(seed)
    perm = rng.permutation(n)
    stm = np.ascontiguousarray(stm[perm])
    nstm = np.ascontiguousarray(nstm[perm])
    y = np.ascontiguousarray(y[perm])

    torch.save({
        "stm": torch.from_numpy(stm),
        "nstm": torch.from_numpy(nstm),
        "targets": torch.from_numpy(y),
    }, out_bin)

    sz_gb = os.path.getsize(out_bin) / (1024 ** 3)
    print(f"[SALVO] {out_bin} | {sz_gb:.2f} GiB | Média STM = {float(y.mean())*100:+.2f} cp", flush=True)

    for p in (stm_p, nstm_p, y_p):
        if os.path.exists(p):
            os.remove(p)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out-dir", default="/content")
    ap.add_argument("--finais", type=int, default=10_000_000)
    ap.add_argument("--meio-jogo", type=int, default=20_000_000)
    ap.add_argument("--abertura", type=int, default=10_000_000)
    ap.add_argument("--min-depth", type=int, default=20)
    ap.add_argument("--stride", type=int, default=1, help="Pega 1 a cada N linhas (1=mais rápido, 2=mais variado)")
    ap.add_argument("--url", default="https://database.lichess.org/lichess_db_eval.jsonl.zst")
    args = ap.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)

    if shutil.which("zstd") is None:
        print("Instalando zstd...", flush=True)
        subprocess.run(["apt-get", "update", "-qq"], check=True)
        subprocess.run(["apt-get", "install", "-y", "-qq", "zstd"], check=True)

    cpp_path = "/tmp/extrair_lichess.cpp"
    bin_path = "/tmp/extrair_lichess"
    with open(cpp_path, "w", encoding="utf-8") as f:
        f.write(CPP_CODE)

    print("Compilando extrator C++ (-O3)...", flush=True)
    subprocess.run(["g++", "-O3", "-std=c++17", cpp_path, "-o", bin_path], check=True)

    t0 = time.time()
    print(f"Iniciando streaming de {args.url} (depth >= {args.min_depth})...", flush=True)

    p_curl = subprocess.Popen(["curl", "-sL", args.url], stdout=subprocess.PIPE)
    p_zstd = subprocess.Popen(["zstd", "-dc"], stdin=p_curl.stdout, stdout=subprocess.PIPE)
    p_curl.stdout.close()
    p_ext = subprocess.Popen(
        [bin_path, args.out_dir, str(args.finais), str(args.meio_jogo), str(args.abertura),
         str(args.min_depth), str(args.stride)],
        stdin=p_zstd.stdout
    )
    p_zstd.stdout.close()

    rc = p_ext.wait()
    # Encerra curl/zstd assim que todas as metas forem preenchidas
    for p in (p_zstd, p_curl):
        try:
            p.terminate()
            p.wait(timeout=2)
        except Exception:
            try:
                p.kill()
            except Exception:
                pass

    if rc != 0:
        print(f"ERRO no extrator C++ (rc={rc})", file=sys.stderr)
        sys.exit(rc)

    print(f"Streaming finalizado em {(time.time()-t0)/60:.1f} min! Empacotando .bin...", flush=True)
    if args.finais > 0:
        empacotar_bin(f"{args.out_dir}/tmp_finais", f"{args.out_dir}/dataset_lichess_finais.bin", seed=101)
    if args.meio_jogo > 0:
        empacotar_bin(f"{args.out_dir}/tmp_meio_jogo", f"{args.out_dir}/dataset_lichess_meio_jogo.bin", seed=202)
    if args.abertura > 0:
        empacotar_bin(f"{args.out_dir}/tmp_abertura", f"{args.out_dir}/dataset_lichess_abertura.bin", seed=303)

    print(f"\nTUDO PRONTO em {(time.time()-t0)/60:.1f} min!", flush=True)


if __name__ == "__main__":
    main()