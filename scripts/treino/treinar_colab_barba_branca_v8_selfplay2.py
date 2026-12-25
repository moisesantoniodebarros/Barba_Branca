import argparse
import csv
import gc
import math
import os
import shutil
import struct
import subprocess
import time
from collections import defaultdict

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F
import torch.optim as optim
from tqdm.auto import tqdm

RAW_INPUT_SIZE = 49152
RAW_PADDING_IDX = 49152

KING_BUCKETS = 16
GLOBAL_SIZE = 768
INPUT_SIZE = KING_BUCKETS * GLOBAL_SIZE  # 12288
HIDDEN_SIZE = 1536
OUTPUT_BUCKETS = 8
QA = 255
QB = 256
MAGIC_NUMBER = 0x77332214
PADDING_IDX = INPUT_SIZE                 # 12288
GLOBAL_PADDING_IDX = GLOBAL_SIZE         # 768
EXPECTED_NNUE_BYTES = 37800996

KING_BUCKET_MAP_16 = [
     0,  1,  2,  3,   3,  2,  1,  0,
     4,  5,  6,  7,   7,  6,  5,  4,
     8,  8,  9,  9,   9,  9,  8,  8,
    10, 10, 11, 11,  11, 11, 10, 10,
    12, 12, 13, 13,  13, 13, 12, 12,
    12, 12, 13, 13,  13, 13, 12, 12,
    14, 14, 15, 15,  15, 15, 14, 14,
    14, 14, 15, 15,  15, 15, 14, 14,
]

CPP_DECODER = r'''
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>

static constexpr int PADDING_V8 = 12288;

static constexpr int kKingBucketMap16[64] = {
     0,  1,  2,  3,   3,  2,  1,  0,
     4,  5,  6,  7,   7,  6,  5,  4,
     8,  8,  9,  9,   9,  9,  8,  8,
    10, 10, 11, 11,  11, 11, 10, 10,
    12, 12, 13, 13,  13, 13, 12, 12,
    12, 12, 13, 13,  13, 13, 12, 12,
    14, 14, 15, 15,  15, 15, 14, 14,
    14, 14, 15, 15,  15, 15, 14, 14
};

#pragma pack(push, 1)
struct SelfPlayEntry {
    uint64_t occ;
    uint8_t  pieces[16];
    int16_t  score_cp;
    uint8_t  stm;
    int8_t   wdl;
    uint8_t  piece_count;
    uint8_t  reserved[3];
};
#pragma pack(pop)
static_assert(sizeof(SelfPlayEntry) == 32, "SelfPlayEntry deve ter 32 bytes");

struct Pc { int pt, c, sq; };

static inline int16_t calc_v8_idx(int pt, int rel_c, int sq, int persp, int ksq) {
    int fsq = (persp == 1) ? (sq ^ 56) : sq;
    int fksq = (persp == 1) ? (ksq ^ 56) : ksq;
    if (fksq & 4) fsq ^= 7;
    return static_cast<int16_t>(kKingBucketMap16[fksq] * 768 + rel_c * 384 + pt * 64 + fsq);
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "Uso: %s <out_prefix> <in1.dat> [in2.dat ...]\n", argv[0]);
        return 1;
    }
    std::string prefix = argv[1];
    FILE* f_stm  = std::fopen((prefix + "_stm.i16").c_str(), "wb");
    FILE* f_nstm = std::fopen((prefix + "_nstm.i16").c_str(), "wb");
    FILE* f_ev   = std::fopen((prefix + "_eval.f32").c_str(), "wb");
    FILE* f_wdl  = std::fopen((prefix + "_wdl.f32").c_str(), "wb");
    if (!f_stm || !f_nstm || !f_ev || !f_wdl) {
        std::fprintf(stderr, "ERRO ao abrir arquivos de saida!\n");
        return 1;
    }

    static constexpr size_t CHUNK = 65536;
    std::vector<SelfPlayEntry> in_buf(CHUNK);
    std::vector<int16_t> out_stm(CHUNK * 32);
    std::vector<int16_t> out_nstm(CHUNK * 32);
    std::vector<float> out_ev(CHUNK);
    std::vector<float> out_wdl(CHUNK);

    int64_t total_ok = 0;
    double sum_cp = 0.0;
    int64_t cnt_w = 0, cnt_d = 0, cnt_l = 0;

    for (int fi = 2; fi < argc; ++fi) {
        FILE* fin = std::fopen(argv[fi], "rb");
        if (!fin) {
            std::fprintf(stderr, "ERRO ao abrir %s\n", argv[fi]);
            return 1;
        }
        while (true) {
            size_t got = std::fread(in_buf.data(), sizeof(SelfPlayEntry), CHUNK, fin);
            if (got == 0) break;

            size_t valid = 0;
            for (size_t i = 0; i < got; ++i) {
                const SelfPlayEntry& e = in_buf[i];
                Pc pcs[32];
                int n_pcs = 0;
                int kw = -1, kb = -1;
                uint64_t b = e.occ;
                while (b && n_pcs < 32) {
                    int sq = __builtin_ctzll(b);
                    b &= b - 1;
                    uint8_t byte = e.pieces[n_pcs >> 1];
                    int code = (n_pcs & 1) == 0 ? (byte & 0x0F) : (byte >> 4);
                    int c = (code >= 6) ? 1 : 0;
                    int pt = (code >= 6) ? (code - 6) : code;
                    if (pt == 5) { if (c == 0) kw = sq; else kb = sq; }
                    pcs[n_pcs++] = { pt, c, sq };
                }
                if (kw < 0 || kb < 0 || n_pcs < 2 || e.stm > 1) continue;

                int stm_c = e.stm;
                int nstm_c = 1 - stm_c;
                int k_stm = (stm_c == 0) ? kw : kb;
                int k_nstm = (nstm_c == 0) ? kw : kb;

                int16_t* rs = &out_stm[valid * 32];
                int16_t* rn = &out_nstm[valid * 32];
                int ns = 0, nn = 0;
                for (int p = 0; p < n_pcs; ++p) {
                    if (!(pcs[p].pt == 5 && pcs[p].c == stm_c)) {
                        rs[ns++] = calc_v8_idx(pcs[p].pt, pcs[p].c == stm_c ? 0 : 1, pcs[p].sq, stm_c, k_stm);
                    }
                    if (!(pcs[p].pt == 5 && pcs[p].c == nstm_c)) {
                        rn[nn++] = calc_v8_idx(pcs[p].pt, pcs[p].c == nstm_c ? 0 : 1, pcs[p].sq, nstm_c, k_nstm);
                    }
                }
                while (ns < 32) rs[ns++] = PADDING_V8;
                while (nn < 32) rn[nn++] = PADDING_V8;

                out_ev[valid] = static_cast<float>(e.score_cp) / 100.0f;
                out_wdl[valid] = (e.wdl > 0) ? 1.0f : ((e.wdl < 0) ? 0.0f : 0.5f);
                sum_cp += e.score_cp;
                if (e.wdl > 0) cnt_w++; else if (e.wdl < 0) cnt_l++; else cnt_d++;
                valid++;
            }

            if (valid > 0) {
                std::fwrite(out_stm.data(),  sizeof(int16_t), valid * 32, f_stm);
                std::fwrite(out_nstm.data(), sizeof(int16_t), valid * 32, f_nstm);
                std::fwrite(out_ev.data(),   sizeof(float),   valid,      f_ev);
                std::fwrite(out_wdl.data(),  sizeof(float),   valid,      f_wdl);
                total_ok += static_cast<int64_t>(valid);
            }
        }
        std::fclose(fin);
    }

    std::fclose(f_stm);
    std::fclose(f_nstm);
    std::fclose(f_ev);
    std::fclose(f_wdl);

    std::fprintf(stderr,
        "[C++ DECODER OK] %lld posicoes decodificadas | Media STM = %+.2f cp | WDL (+1:%lld / 0:%lld / -1:%lld)\n",
        (long long)total_ok, total_ok ? (sum_cp / total_ok) : 0.0,
        (long long)cnt_w, (long long)cnt_d, (long long)cnt_l);
    return 0;
}
'''


def build_remap_lut_v7_to_v8(device):
    lut = np.empty(RAW_INPUT_SIZE + 1, dtype=np.int64)
    for idx in range(RAW_INPUT_SIZE):
        final_ksq = idx // 768
        rem = idx % 768
        c = rem // 384
        rem2 = rem % 384
        pt = rem2 // 64
        final_sq = rem2 % 64
        if final_ksq & 4:
            final_sq ^= 7
        lut[idx] = KING_BUCKET_MAP_16[final_ksq] * 768 + c * 384 + pt * 64 + final_sq
    lut[RAW_PADDING_IDX] = PADDING_IDX
    return torch.from_numpy(lut).to(device)


class FastNetFactorizedV8(nn.Module):
    def __init__(self, ft_bias_init=0.05, ft_dropout=0.05):
        super().__init__()
        self.ft_global = nn.EmbeddingBag(GLOBAL_SIZE + 1, HIDDEN_SIZE, mode="sum", padding_idx=GLOBAL_PADDING_IDX)
        self.ft = nn.EmbeddingBag(INPUT_SIZE + 1, HIDDEN_SIZE, mode="sum", padding_idx=PADDING_IDX)
        self.ft_bias = nn.Parameter(torch.full((HIDDEN_SIZE,), float(ft_bias_init)))
        self.drop = nn.Dropout(p=float(ft_dropout))

        self.out_base = nn.Parameter(torch.empty(1, HIDDEN_SIZE * 2))
        self.out_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, HIDDEN_SIZE * 2))
        self.out_bias_base = nn.Parameter(torch.zeros(1))
        self.out_bias_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS))

        nn.init.zeros_(self.ft.weight)
        nn.init.normal_(self.ft_global.weight[:-1], mean=0.0, std=0.02)
        nn.init.zeros_(self.ft_global.weight[GLOBAL_PADDING_IDX])
        nn.init.normal_(self.out_base, mean=0.0, std=0.02)

    def forward(self, stm, nstm):
        piece_count = (stm != PADDING_IDX).sum(dim=1) + 1
        buckets = torch.clamp((piece_count - 2) // 4, 0, OUTPUT_BUCKETS - 1)

        stm_g = torch.where(stm == PADDING_IDX, stm.new_tensor(GLOBAL_PADDING_IDX), stm % GLOBAL_SIZE)
        nstm_g = torch.where(nstm == PADDING_IDX, nstm.new_tensor(GLOBAL_PADDING_IDX), nstm % GLOBAL_SIZE)

        t_stm = self.drop(torch.clamp(self.ft(stm) + self.ft_global(stm_g) + self.ft_bias, 0.0, 1.0).square())
        t_nstm = self.drop(torch.clamp(self.ft(nstm) + self.ft_global(nstm_g) + self.ft_bias, 0.0, 1.0).square())
        x = torch.cat([t_stm, t_nstm], dim=1)

        w = self.out_base + self.out_delta[buckets]
        b = self.out_bias_base + self.out_bias_delta[buckets]
        return (x * w).sum(dim=1, keepdim=True) + b.unsqueeze(1)


def export_nnue(model, filename):
    model.eval()
    w_bucket = model.ft.weight.detach()[:INPUT_SIZE, :].cpu().numpy().reshape(KING_BUCKETS, GLOBAL_SIZE, HIDDEN_SIZE)
    w_global = model.ft_global.weight.detach()[:GLOBAL_SIZE, :].cpu().numpy().reshape(1, GLOBAL_SIZE, HIDDEN_SIZE)
    ft_weight = (w_bucket + w_global).reshape(INPUT_SIZE, HIDDEN_SIZE)

    eff_w2 = (model.out_base + model.out_delta).detach().cpu().numpy()
    eff_b2 = (model.out_bias_base + model.out_bias_delta).detach().cpu().numpy()

    w1_raw = np.round(ft_weight * QA)
    w2_raw = np.round(eff_w2 * QB)
    max_w1 = int(np.max(np.abs(w1_raw)))
    max_w2 = int(np.max(np.abs(w2_raw)))

    w1 = np.clip(w1_raw, -32767, 32767).astype(np.int16)
    b1 = np.clip(np.round(model.ft_bias.detach().cpu().numpy() * QA), -32767, 32767).astype(np.int16)
    w2 = np.clip(w2_raw, -32767, 32767).astype(np.int16)

    b2_scale = (QA * QA / 2.0) * QB
    b2 = np.clip(np.round(eff_b2 * b2_scale), -2147483647, 2147483647).astype(np.int32)

    with open(filename, "wb") as f:
        f.write(struct.pack("<I", MAGIC_NUMBER))
        f.write(w1.tobytes())
        f.write(b1.tobytes())
        f.write(w2.tobytes())
        f.write(b2.tobytes())

    sz = os.path.getsize(filename)
    assert sz == EXPECTED_NNUE_BYTES, f"Tamanho inesperado: {sz} != {EXPECTED_NNUE_BYTES}"
    print(f"[NNUE v8-1536 SALVA] {filename} | {sz:,} B | max|w1|={max_w1} max|w2|={max_w2}", flush=True)


def backup_para_drive(src_path, drive_dir):
    if not drive_dir:
        return
    os.makedirs(drive_dir, exist_ok=True)
    dst = os.path.join(drive_dir, os.path.basename(src_path))
    if os.path.abspath(src_path) == os.path.abspath(dst):
        return
    shutil.copy2(src_path, dst)
    print(f"[BACKUP DRIVE OK] -> {dst}", flush=True)


def selfplay_loss(pred, y_eval, y_wdl, game_wdl_lambda=0.25, cp_weight=0.15):
    pred_wdl = torch.sigmoid(pred / 4.0)
    eval_wdl = torch.sigmoid(y_eval / 4.0)
    if y_wdl is not None and game_wdl_lambda > 0.0:
        target_wdl = (1.0 - game_wdl_lambda) * eval_wdl + game_wdl_lambda * y_wdl
    else:
        target_wdl = eval_wdl
    loss_wdl = F.mse_loss(pred_wdl, target_wdl)
    loss_cp = F.smooth_l1_loss(pred, y_eval, beta=1.0)
    return (1.0 - cp_weight) * loss_wdl + cp_weight * loss_cp


def decodificar_dats_para_ram(dat_paths, cache_prefix="/content/tmp_sp_dec"):
    cpp_path = "/tmp/dec_sp_v8.cpp"
    bin_path = "/tmp/dec_sp_v8"
    with open(cpp_path, "w", encoding="utf-8") as f:
        f.write(CPP_DECODER)
    subprocess.run(["g++", "-O3", "-std=c++17", cpp_path, "-o", bin_path], check=True)

    t0 = time.time()
    print(f"Decodificando {len(dat_paths)} arquivo(s) .dat em C++ (-O3)...", flush=True)
    subprocess.run([bin_path, cache_prefix, *dat_paths], check=True)

    ev = np.fromfile(f"{cache_prefix}_eval.f32", dtype=np.float32)
    n = len(ev)
    wdl = np.fromfile(f"{cache_prefix}_wdl.f32", dtype=np.float32)
    stm = np.fromfile(f"{cache_prefix}_stm.i16", dtype=np.int16).reshape(n, 32)
    nstm = np.fromfile(f"{cache_prefix}_nstm.i16", dtype=np.int16).reshape(n, 32)

    for ext in ("_stm.i16", "_nstm.i16", "_eval.f32", "_wdl.f32"):
        p = f"{cache_prefix}{ext}"
        if os.path.exists(p):
            os.remove(p)

    print(f"Carregado na RAM em {time.time()-t0:.1f}s: {n:,} posicoes (~{(stm.nbytes+nstm.nbytes+ev.nbytes+wdl.nbytes)/1e9:.2f} GB)", flush=True)
    return torch.from_numpy(stm), torch.from_numpy(nstm), torch.from_numpy(ev), torch.from_numpy(wdl)


def carregar_csv_camadas(csv_path, n_esperado):
    metas = []
    with open(csv_path, "r", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            metas.append({"camada": row["camada"], "fase": row["fase"]})
    if len(metas) != n_esperado:
        raise ValueError(f"CSV tem {len(metas)} linhas, .bin tem {n_esperado}.")
    return metas


def avaliar_selfplay_val(model, v_stm, v_nstm, v_ev, v_wdl, device, game_wdl_lambda, cp_weight, batch_size=32768):
    model.eval()
    tot_loss = tot_mae = tot_vies = 0.0
    n = len(v_ev)
    with torch.no_grad():
        for s in range(0, n, batch_size):
            e = min(s + batch_size, n)
            stm = v_stm[s:e].to(device, non_blocking=True).long()
            nstm = v_nstm[s:e].to(device, non_blocking=True).long()
            ye = v_ev[s:e].to(device, non_blocking=True).reshape(-1, 1)
            yw = v_wdl[s:e].to(device, non_blocking=True).reshape(-1, 1)
            out = model(stm, nstm)
            loss = selfplay_loss(out, ye, yw, game_wdl_lambda, cp_weight)
            k = e - s
            tot_loss += loss.item() * k
            tot_mae += torch.abs(out - ye).sum().item()
            tot_vies += (out - ye).sum().item()
    return tot_loss / n, (tot_mae / n) * 100.0, (tot_vies / n) * 100.0


def avaliar_validacao_bin(model, remap_lut, valid_stm, valid_nstm, valid_y, metas, device, batch_size=32768):
    model.eval()
    soma_erro = defaultdict(float)
    soma_vies = defaultdict(float)
    cnt = defaultdict(int)
    total = len(valid_y)
    with torch.no_grad():
        for start in range(0, total, batch_size):
            end = min(start + batch_size, total)
            stm = remap_lut[valid_stm[start:end].to(device, non_blocking=True).long()]
            nstm = remap_lut[valid_nstm[start:end].to(device, non_blocking=True).long()]
            y = valid_y[start:end].to(device, non_blocking=True).float().reshape(-1, 1)
            out = model(stm, nstm)
            erros = torch.abs(out - y).squeeze(1).cpu()
            vies = (out - y).squeeze(1).cpu()
            for i in range(start, end):
                cam = metas[i]["camada"]
                fase = metas[i]["fase"]
                e = erros[i - start].item()
                v = vies[i - start].item()
                soma_erro[cam] += e; soma_vies[cam] += v; cnt[cam] += 1
                soma_erro[f"_fase_{fase}"] += e; soma_vies[f"_fase_{fase}"] += v; cnt[f"_fase_{fase}"] += 1
                soma_erro["_global"] += e; soma_vies["_global"] += v; cnt["_global"] += 1
                if cam != "mate":
                    soma_erro["_sem_mate"] += e; soma_vies["_sem_mate"] += v; cnt["_sem_mate"] += 1
    return {f"mae_{k}": soma_erro[k] / cnt[k] for k in cnt} | {f"vies_{k}": soma_vies[k] / cnt[k] for k in cnt} | {f"n_{k}": cnt[k] for k in cnt}


def imprimir_resumo_validador(res, titulo):
    print(f"  [{titulo} — validador_novo.bin] "
          f"AB={res['mae__fase_abertura']*100:.2f} (v={res['vies__fase_abertura']*100:+.1f}) | "
          f"MJ={res['mae__fase_meio_jogo']*100:.2f} (v={res['vies__fase_meio_jogo']*100:+.1f}) | "
          f"FIN={res['mae__fase_final']*100:.2f} (v={res['vies__fase_final']*100:+.1f}) | "
          f"SEM_MATE={res['mae__sem_mate']*100:.2f} (v={res['vies__sem_mate']*100:+.1f}) | "
          f"GLOBAL={res['mae__global']*100:.2f}", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dats", required=True, help="Arquivos .dat separados por virgula")
    ap.add_argument("--extra-bin", type=str, default=None, help="Opcional: .bin formato 49152 (ex: v5_stm_bal) para misturar via mmap")
    ap.add_argument("--resume", type=str, default=None, help="Checkpoint .pt base (opcional; sem --resume treina do zero)")
    ap.add_argument("--output", default="/content/barba_branca_v8.6_1536_rede3.nnue")
    ap.add_argument("--drive-backup-dir", default="/content/drive/MyDrive/AIChess")
    ap.add_argument("--epochs", type=int, default=20)
    ap.add_argument("--batch", type=int, default=32768)
    ap.add_argument("--lr", type=float, default=8.0e-4)
    ap.add_argument("--min-lr", type=float, default=2.0e-5)
    ap.add_argument("--warmup", type=int, default=400)
    ap.add_argument("--bucket-decay", type=float, default=1.5e-3)
    ap.add_argument("--global-decay", type=float, default=1.0e-4)
    ap.add_argument("--delta-decay", type=float, default=3.0e-3)
    ap.add_argument("--ft-dropout", type=float, default=0.05)
    ap.add_argument("--game-wdl-lambda", type=float, default=0.25)
    ap.add_argument("--cp-weight", type=float, default=0.15)
    ap.add_argument("--val-size", type=int, default=300000)
    ap.add_argument("--validar", type=str, default=None)
    ap.add_argument("--validar-csv", type=str, default=None)
    ap.add_argument("--seed", type=int, default=42)
    args = ap.parse_args()

    torch.manual_seed(args.seed)
    if torch.cuda.is_available():
        torch.backends.cuda.matmul.allow_tf32 = True
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device} | batch={args.batch} | epochs={args.epochs} | lr={args.lr:.1e}->{args.min_lr:.1e} | "
          f"dropout={args.ft_dropout} | wdl_lambda={args.game_wdl_lambda} | cp_weight={args.cp_weight}", flush=True)

    dat_paths = [p.strip() for p in args.dats.split(",") if p.strip()]
    all_stm, all_nstm, all_ev, all_wdl = decodificar_dats_para_ram(dat_paths)
    n_total = len(all_ev)

    val_n = min(args.val_size, n_total // 10)
    tr_n = n_total - val_n
    tr_stm, tr_nstm, tr_ev, tr_wdl = all_stm[:tr_n], all_nstm[:tr_n], all_ev[:tr_n], all_wdl[:tr_n]
    va_stm, va_nstm, va_ev, va_wdl = all_stm[tr_n:], all_nstm[tr_n:], all_ev[tr_n:], all_wdl[tr_n:]
    print(f"Split Self-Play: Treino = {tr_n:,} pos | Validacao Interna = {val_n:,} pos", flush=True)

    remap_lut = build_remap_lut_v7_to_v8(device) if (args.validar or args.extra_bin) else None

    ex_stm = ex_nstm = ex_y = None
    ex_n = 0
    if args.extra_bin:
        edata = torch.load(args.extra_bin, map_location="cpu", weights_only=True, mmap=True)
        ex_stm, ex_nstm, ex_y = edata["stm"], edata["nstm"], edata["targets"]
        ex_n = len(ex_y)
        print(f"+ Dataset extra (mmap): {args.extra_bin} ({ex_n:,} pos) -> Total treino: {tr_n + ex_n:,} pos!", flush=True)

    valid_stm = valid_nstm = valid_y = metas_val = None
    if args.validar and args.validar_csv:
        vdata = torch.load(args.validar, map_location="cpu", weights_only=True, mmap=True)
        valid_stm, valid_nstm, valid_y = vdata["stm"], vdata["nstm"], vdata["targets"]
        metas_val = carregar_csv_camadas(args.validar_csv, len(valid_y))

    model = FastNetFactorizedV8(ft_dropout=args.ft_dropout).to(device)
    if args.resume:
        model.load_state_dict(torch.load(args.resume, map_location="cpu", weights_only=True))
        print(f"[RESUME] Base carregada: {args.resume}", flush=True)

    optimizer = optim.AdamW([
        {"params": [model.ft_bias, model.out_bias_base, model.out_bias_delta], "weight_decay": 0.0},
        {"params": list(model.ft_global.parameters()) + [model.out_base], "weight_decay": args.global_decay},
        {"params": [model.out_delta], "weight_decay": args.delta_decay},
        {"params": list(model.ft.parameters()), "weight_decay": args.bucket_decay},
    ], lr=args.lr)

    batches_sp = math.ceil(tr_n / args.batch)
    batches_ex = math.ceil(ex_n / args.batch) if ex_n > 0 else 0
    batches_per_ep = batches_sp + batches_ex
    total_steps = max(1, args.epochs * (batches_per_ep + 1))

    def lr_lambda(step):
        if step < args.warmup:
            return (step + 1) / max(1, args.warmup)
        p = min(1.0, max(0.0, (step - args.warmup) / max(1, total_steps - args.warmup)))
        return (args.min_lr / args.lr) + (1 - args.min_lr / args.lr) * 0.5 * (1 + math.cos(math.pi * p))

    scheduler = optim.lr_scheduler.LambdaLR(optimizer, lr_lambda)

    vloss0, vmae0, vvies0 = avaliar_selfplay_val(model, va_stm, va_nstm, va_ev, va_wdl, device, args.game_wdl_lambda, args.cp_weight)
    print(f"[INICIAL] Self-Play Val: loss={vloss0:.6f} | MAE={vmae0:.2f} cp | Vies={vvies0:+.2f} cp", flush=True)
    if metas_val is not None:
        res0 = avaliar_validacao_bin(model, remap_lut, valid_stm, valid_nstm, valid_y, metas_val, device)
        imprimir_resumo_validador(res0, "INICIAL")

    best_vloss = vloss0
    best_path = args.output.replace(".nnue", "_best.nnue") if args.output.endswith(".nnue") else f"{args.output}_best.nnue"
    precisa_salvar_final = True

    try:
        for ep in range(args.epochs):
            model.train()
            t0 = time.time()
            perm_sp = torch.randperm(tr_n)

            # Monta lista unificada de batches (0 = Self-Play RAM, 1 = Extra .bin mmap)
            schedule = [(0, s, min(s + args.batch, tr_n)) for s in range(0, tr_n, args.batch)]
            if ex_n > 0:
                off = 0 if ep == 0 else int(torch.randint(0, min(args.batch, ex_n), (1,)).item())
                if off > 0:
                    schedule.append((1, 0, off))
                for s in range(off, ex_n, args.batch):
                    schedule.append((1, s, min(s + args.batch, ex_n)))
            order = torch.randperm(len(schedule)).tolist()

            sum_loss = sum_mae = count = 0
            pbar = tqdm(order, desc=f"Epoca {ep+1}/{args.epochs}", dynamic_ncols=True, mininterval=1.0)
            for b_i in pbar:
                src_type, s, e = schedule[b_i]
                if src_type == 0:
                    idx = perm_sp[s:e]
                    stm = tr_stm[idx].to(device, non_blocking=True).long()
                    nstm = tr_nstm[idx].to(device, non_blocking=True).long()
                    ye = tr_ev[idx].to(device, non_blocking=True).reshape(-1, 1)
                    yw = tr_wdl[idx].to(device, non_blocking=True).reshape(-1, 1)
                    w_lam = args.game_wdl_lambda
                else:
                    stm = remap_lut[ex_stm[s:e].to(device, non_blocking=True).long()]
                    nstm = remap_lut[ex_nstm[s:e].to(device, non_blocking=True).long()]
                    ye = ex_y[s:e].to(device, non_blocking=True).float().reshape(-1, 1)
                    yw = None
                    w_lam = 0.0

                optimizer.zero_grad(set_to_none=True)
                out = model(stm, nstm)
                loss = selfplay_loss(out, ye, yw, w_lam, args.cp_weight)
                loss.backward()
                optimizer.step()
                scheduler.step()

                with torch.no_grad():
                    sum_loss += loss.item()
                    sum_mae += torch.abs(out - ye).mean().item()
                    count += 1
                if count % 25 == 0 or count == len(order):
                    pbar.set_postfix_str(f"loss:{sum_loss/count:.5f} | MAE:{(sum_mae/count)*100:.2f}cp | LR:{optimizer.param_groups[0]['lr']:.2e}")

            vloss, vmae, vvies = avaliar_selfplay_val(model, va_stm, va_nstm, va_ev, va_wdl, device, args.game_wdl_lambda, args.cp_weight)
            print(f"\nEpoca {ep+1}/{args.epochs} ({(time.time()-t0)/60:.1f} min) | "
                  f"Treino loss={sum_loss/count:.6f} MAE={(sum_mae/count)*100:.2f}cp | "
                  f"SP-Val loss={vloss:.6f} MAE={vmae:.2f}cp Vies={vvies:+.2f}cp", flush=True)

            if metas_val is not None:
                res = avaliar_validacao_bin(model, remap_lut, valid_stm, valid_nstm, valid_y, metas_val, device)
                imprimir_resumo_validador(res, f"Epoca {ep+1}")

            if vloss < best_vloss:
                best_vloss = vloss
                export_nnue(model, best_path)
                torch.save(model.state_dict(), f"{best_path}.pt")
                backup_para_drive(best_path, args.drive_backup_dir)
                backup_para_drive(f"{best_path}.pt", args.drive_backup_dir)
                print(f"  [NOVO MELHOR SP-VAL loss={best_vloss:.6f}] salvo no /content e no Drive!", flush=True)

            export_nnue(model, args.output)
            torch.save(model.state_dict(), f"{args.output}.pt")
            precisa_salvar_final = False
    except KeyboardInterrupt:
        print("\n[Ctrl+C] Fazendo backup no Drive antes de sair...", flush=True)
        precisa_salvar_final = True
    finally:
        if precisa_salvar_final:
            export_nnue(model, args.output)
            torch.save(model.state_dict(), f"{args.output}.pt")
        backup_para_drive(args.output, args.drive_backup_dir)
        backup_para_drive(f"{args.output}.pt", args.drive_backup_dir)
        gc.collect()
        if device.type == "cuda":
            torch.cuda.empty_cache()


if __name__ == "__main__":
    main()