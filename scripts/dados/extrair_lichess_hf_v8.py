import argparse
import os
import random
import subprocess
import sys
import time
import numpy as np
import pyarrow as pa
import pyarrow.compute as pc
import pyarrow.csv as pa_csv
import pyarrow.parquet as pq
import torch
from huggingface_hub import HfApi, hf_hub_download

SCRIPT_VERSION = "v3 (COM MATES + SEM FILTRO CAPTURAS + CP_SCALE)"

CPP_CODE = r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <string>
#include <iostream>

static constexpr int PADDING_IDX = 49152;

struct PhaseWriter {
    int64_t target_w = 0;
    int64_t target_b = 0;
    int64_t max_mates = 0;
    int64_t count_w = 0;
    int64_t count_b = 0;
    int64_t count_mates = 0;
    double sum_cp = 0.0;
    FILE* f_stm = nullptr;
    FILE* f_nstm = nullptr;
    FILE* f_y = nullptr;

    bool full() const { return count_w >= target_w && count_b >= target_b; }
    int64_t total() const { return count_w + count_b; }
    int64_t target() const { return target_w + target_b; }

    void open(const std::string& prefix, int64_t target_total, double max_mate_ratio) {
        target_w = target_total / 2;
        target_b = target_total - target_w;
        max_mates = static_cast<int64_t>(target_total * max_mate_ratio);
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
    int pt;
    int c;
    int sq;
};

static inline int calc_idx(int pt, int rel_c, int sq, int persp, int ksq) {
    int fsq = (persp == 1) ? (sq ^ 56) : sq;
    int fksq = (persp == 1) ? (ksq ^ 56) : ksq;
    return fksq * 768 + rel_c * 384 + pt * 64 + fsq;
}

static inline void trim_quotes(const char*& b, const char*& e) {
    if (b < e && *b == '"') b++;
    if (b < e && *(e - 1) == '"') e--;
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "Uso: %s <out_dir> <n_fin> <n_mj> <n_ab>\n", argv[0]);
        return 1;
    }

    std::string out_dir = argv[1];
    int64_t n_fin = std::atoll(argv[2]);
    int64_t n_mj  = std::atoll(argv[3]);
    int64_t n_ab  = std::atoll(argv[4]);

    PhaseWriter pw[3];
    pw[0].open(out_dir + "/tmp_v3_finais", n_fin, 0.20);    // até 20% mates em finais
    pw[1].open(out_dir + "/tmp_v3_meio_jogo", n_mj, 0.05);  // até 5% mates em meio-jogo
    pw[2].open(out_dir + "/tmp_v3_abertura", n_ab, 0.02);   // até 2% mates em abertura

    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::string line;
    line.reserve(256);
    std::string prev_fen;
    prev_fen.reserve(128);

    int64_t linhas_lidas = 0;
    int32_t stm_row[32];
    int32_t nstm_row[32];

    while (std::getline(std::cin, line)) {
        if (pw[0].full() && pw[1].full() && pw[2].full()) break;
        linhas_lidas++;

        // TSV sem nulos: fen \t final_cp_white \t is_mate(0|1)
        const char* s = line.c_str();
        const char* end = s + line.size();
        while (end > s && (*(end - 1) == '\r' || *(end - 1) == '\n')) end--;

        const char* t1 = static_cast<const char*>(std::memchr(s, '\t', static_cast<size_t>(end - s)));
        if (!t1) continue;
        const char* t2 = static_cast<const char*>(std::memchr(t1 + 1, '\t', static_cast<size_t>(end - (t1 + 1))));
        if (!t2) continue;

        const char* fen_b = s;
        const char* fen_e = t1;
        trim_quotes(fen_b, fen_e);
        size_t fen_len = static_cast<size_t>(fen_e - fen_b);
        if (fen_len < 15) continue;

        if (fen_len == prev_fen.size() && std::memcmp(fen_b, prev_fen.data(), fen_len) == 0) continue;
        prev_fen.assign(fen_b, fen_len);

        int cp_white = std::atoi(t1 + 1);
        int is_mate  = std::atoi(t2 + 1);

        Piece pieces[32];
        int n_pieces = 0;
        int kw = -1, kb = -1;
        int rank = 7, file = 0;
        const char* q = fen_b;
        bool ok_fen = true;

        while (q < fen_e && *q != ' ') {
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
                pieces[n_pieces++] = {pt, c, sq};
                file++;
            }
        }
        if (!ok_fen || kw < 0 || kb < 0 || n_pieces < 3 || n_pieces > 32) continue;

        int phase = (n_pieces <= 13) ? 0 : (n_pieces <= 25 ? 1 : 2);
        if (pw[phase].full()) continue;
        if (is_mate && pw[phase].count_mates >= pw[phase].max_mates) continue;

        if (q >= fen_e || *q != ' ') continue;
        q++;
        if (q >= fen_e) continue;
        int stm_color = (*q == 'w') ? 0 : ((*q == 'b') ? 1 : -1);
        if (stm_color < 0) continue;

        if (stm_color == 0 && pw[phase].count_w >= pw[phase].target_w) continue;
        if (stm_color == 1 && pw[phase].count_b >= pw[phase].target_b) continue;

        int cp_stm = (stm_color == 0) ? cp_white : -cp_white;
        float y = static_cast<float>(cp_stm) / 100.0f;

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
        if (is_mate) pw[phase].count_mates++;
        pw[phase].sum_cp += cp_stm;

        if ((linhas_lidas & 0x7FFFF) == 0) {
            std::fprintf(stderr,
                "\r[v3] Lidas: %.2fM | FIN: %lld/%lld (mates=%lld) | MJ: %lld/%lld (mates=%lld) | AB: %lld/%lld   ",
                linhas_lidas / 1e6,
                (long long)pw[0].total(), (long long)pw[0].target(), (long long)pw[0].count_mates,
                (long long)pw[1].total(), (long long)pw[1].target(), (long long)pw[1].count_mates,
                (long long)pw[2].total(), (long long)pw[2].target());
            std::fflush(stderr);
        }
    }

    std::fprintf(stderr, "\n[C++ v3 CONCLUIDO] Linhas filtradas lidas: %lld\n", (long long)linhas_lidas);
    const char* nomes[3] = {"FINAIS", "MEIO_JOGO", "ABERTURA"};
    for (int i = 0; i < 3; ++i) {
        if (pw[i].target() > 0) {
            double avg = pw[i].total() > 0 ? pw[i].sum_cp / pw[i].total() : 0.0;
            std::fprintf(stderr, "  %-10s: %lld pos (B=%lld, P=%lld, mates=%lld) | Media STM = %+.2f cp\n",
                nomes[i], (long long)pw[i].total(), (long long)pw[i].count_w, (long long)pw[i].count_b,
                (long long)pw[i].count_mates, avg);
        }
        pw[i].close();
    }
    return 0;
}
'''


def empacotar_bin(prefix, out_bin, seed=42, exigir_mates=False):
    stm_p = f"{prefix}_stm.i32"
    nstm_p = f"{prefix}_nstm.i32"
    y_p = f"{prefix}_y.f32"
    if not os.path.exists(y_p):
        return None

    y = np.fromfile(y_p, dtype=np.float32)
    n = len(y)
    if n == 0:
        return None
    stm = np.fromfile(stm_p, dtype=np.int32).reshape(n, 32)
    nstm = np.fromfile(nstm_p, dtype=np.int32).reshape(n, 32)

    print(f"[EMPACOTANDO v3] {out_bin} ({n:,} pos) -> embaralhando...", flush=True)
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

    y_cp = y * 100.0
    n_high = int((np.abs(y_cp) > 950.0).sum())
    n_zero = int((y_cp == 0.0).sum())
    sz_gb = os.path.getsize(out_bin) / (1024 ** 3)
    print(f"[SALVO v3] {out_bin} | {sz_gb:.2f} GiB | min/max={float(y_cp.min()):+.0f}/{float(y_cp.max()):+.0f} | "
          f"|y|>950 (mates): {n_high:,} | y==0: {n_zero:,} | mean={float(y_cp.mean()):+.2f} cp | std={float(y_cp.std()):.1f} cp",
          flush=True)

    if exigir_mates and n_high == 0:
        raise RuntimeError(f"ERRO: {out_bin} saiu com 0 mates (|y|>950 == 0)!")

    for p in (stm_p, nstm_p, y_p):
        if os.path.exists(p):
            os.remove(p)
    return out_bin


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out-dir", default="/content")
    ap.add_argument("--finais", type=int, default=10_000_000)
    ap.add_argument("--meio-jogo", type=int, default=20_000_000)
    ap.add_argument("--abertura", type=int, default=10_000_000)
    ap.add_argument("--min-depth", type=int, default=20)
    ap.add_argument("--cp-scale", type=float, default=0.78)
    ap.add_argument("--seed", type=int, default=99)
    args = ap.parse_args()

    print("=" * 72, flush=True)
    print(f"  EXTRATOR LICHESS HF — {SCRIPT_VERSION}", flush=True)
    print(f"  Saída prevista:", flush=True)
    print(f"    -> {args.out_dir}/dataset_lichess_v3_finais.bin ({args.finais:,})", flush=True)
    print(f"    -> {args.out_dir}/dataset_lichess_v3_meio_jogo.bin ({args.meio_jogo:,})", flush=True)
    print(f"    -> {args.out_dir}/dataset_lichess_v3_abertura.bin ({args.abertura:,})", flush=True)
    print("=" * 72, flush=True)

    os.makedirs(args.out_dir, exist_ok=True)
    shard_dir = "/tmp/hf_lichess_shards"
    os.makedirs(shard_dir, exist_ok=True)

    cpp_path = "/tmp/extrair_lichess_hf_v3.cpp"
    bin_path = "/tmp/extrair_lichess_hf_v3"
    with open(cpp_path, "w", encoding="utf-8") as f:
        f.write(CPP_CODE)

    print("Compilando extrator C++ v3 (-O3)...", flush=True)
    subprocess.run(["g++", "-O3", "-std=c++17", cpp_path, "-o", bin_path], check=True)

    api = HfApi()
    repo_id = "Lichess/chess-position-evaluations"
    files = [f for f in api.list_repo_files(repo_id=repo_id, repo_type="dataset") if f.endswith(".parquet")]
    random.Random(args.seed).shuffle(files)
    print(f"Encontrados {len(files)} shards Parquet (min_depth={args.min_depth}, cp_scale={args.cp_scale}).", flush=True)

    t0 = time.time()
    p_ext = subprocess.Popen(
        [bin_path, args.out_dir, str(args.finais), str(args.meio_jogo), str(args.abertura)],
        stdin=subprocess.PIPE
    )

    write_opts = pa_csv.WriteOptions(include_header=False, delimiter="\t")
    concluido_cedo = False
    fez_check_lote1 = False

    s0 = pa.scalar(0, pa.int32())
    s2 = pa.scalar(2, pa.int32())
    s5 = pa.scalar(5, pa.int32())
    s100 = pa.scalar(100, pa.int32())
    s1200 = pa.scalar(1200, pa.int32())
    s99999 = pa.scalar(99999, pa.int32())
    s_scale = pa.scalar(float(args.cp_scale), pa.float32())

    try:
        for idx_s, fname in enumerate(files):
            if p_ext.poll() is not None:
                concluido_cedo = True
                break

            local_path = hf_hub_download(
                repo_id=repo_id, filename=fname, repo_type="dataset", local_dir=shard_dir
            )
            try:
                pf = pq.ParquetFile(local_path)
                for batch in pf.iter_batches(batch_size=262144, columns=["fen", "depth", "cp", "mate"]):
                    if p_ext.poll() is not None:
                        concluido_cedo = True
                        break

                    cp_raw = pc.cast(batch["cp"], pa.int32())
                    mt_raw = pc.cast(batch["mate"], pa.int32())

                    # Elimina TODOS os nulos antes de qualquer operação booleana
                    mt_val = pc.coalesce(mt_raw, s0)
                    has_mate = pc.not_equal(mt_val, s0)
                    cp_valid = pc.is_valid(cp_raw)
                    cp_val = pc.coalesce(cp_raw, s99999)
                    has_cp = pc.and_(
                        pc.invert(has_mate),
                        pc.and_(cp_valid, pc.less_equal(pc.abs(cp_val), s1200))
                    )
                    depth_ok = pc.coalesce(pc.greater_equal(batch["depth"], args.min_depth), pa.scalar(False))
                    mask = pc.and_(depth_ok, pc.or_(has_mate, has_cp))

                    sub = batch.filter(mask)
                    if sub.num_rows == 0:
                        continue

                    sub_cp_val = pc.coalesce(pc.cast(sub["cp"], pa.int32()), s0)
                    sub_mt_val = pc.coalesce(pc.cast(sub["mate"], pa.int32()), s0)
                    sub_is_mate = pc.not_equal(sub_mt_val, s0)

                    plies = pc.min_element_wise(pc.multiply(pc.abs(sub_mt_val), s2), s100)
                    mate_mag = pc.subtract(s1200, pc.multiply(plies, s5))
                    mate_val = pc.if_else(pc.greater(sub_mt_val, s0), mate_mag, pc.negate(mate_mag))

                    cp_scaled = pc.cast(pc.round(pc.multiply(pc.cast(sub_cp_val, pa.float32()), s_scale)), pa.int32())
                    final_cp = pc.if_else(sub_is_mate, mate_val, cp_scaled)
                    is_mate_i8 = pc.cast(sub_is_mate, pa.int8())

                    if not fez_check_lote1:
                        fez_check_lote1 = True
                        n_m_lote = int(pc.sum(pc.cast(sub_is_mate, pa.int64())).as_py() or 0)
                        print(f"[CHECK SHARD 1 / LOTE 1] aprovadas={sub.num_rows:,} | mates_reais={n_m_lote:,} | "
                              f"min_cp={pc.min(final_cp).as_py()} max_cp={pc.max(final_cp).as_py()}", flush=True)

                    out_tbl = pa.RecordBatch.from_arrays(
                        [sub["fen"], final_cp, is_mate_i8],
                        names=["fen", "cp", "is_mate"]
                    )
                    try:
                        pa_csv.write_csv(out_tbl, p_ext.stdin, write_options=write_opts)
                    except BrokenPipeError:
                        concluido_cedo = True
                        break
            finally:
                if os.path.exists(local_path):
                    os.remove(local_path)

            if concluido_cedo:
                break
            print(f"\n[Shard {idx_s+1}/{len(files)} processado | {(time.time()-t0):.0f}s]", flush=True)
    finally:
        try:
            p_ext.stdin.close()
        except Exception:
            pass

    rc = p_ext.wait()
    if rc != 0:
        print(f"ERRO no extrator C++ (rc={rc})", file=sys.stderr)
        sys.exit(rc)

    print(f"\nExtração v3 concluída em {(time.time()-t0)/60:.1f} min! Empacotando .bin...", flush=True)
    salvos = []
    if args.finais > 0:
        p = empacotar_bin(f"{args.out_dir}/tmp_v3_finais", f"{args.out_dir}/dataset_lichess_v3_finais.bin", seed=101, exigir_mates=True)
        if p: salvos.append(p)
    if args.meio_jogo > 0:
        p = empacotar_bin(f"{args.out_dir}/tmp_v3_meio_jogo", f"{args.out_dir}/dataset_lichess_v3_meio_jogo.bin", seed=202, exigir_mates=True)
        if p: salvos.append(p)
    if args.abertura > 0:
        p = empacotar_bin(f"{args.out_dir}/tmp_v3_abertura", f"{args.out_dir}/dataset_lichess_v3_abertura.bin", seed=303, exigir_mates=False)
        if p: salvos.append(p)

    print("\n" + "=" * 72)
    print(f"  TUDO PRONTO ({SCRIPT_VERSION}) em {(time.time()-t0)/60:.1f} min!")
    for s in salvos:
        print(f"  ARQUIVO SALVO: {s}")
    print("=" * 72, flush=True)


if __name__ == "__main__":
    main()