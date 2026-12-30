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
HIDDEN_SIZE = 1024
PAIRWISE_HALF = 512                      # 512 * 2 perspectivas = 1024 entradas em L1
L1_SIZE = 16
L2_SIZE = 32
OUTPUT_BUCKETS = 8
QA = 255
QB_L1 = 64
MAGIC_NUMBER = 0x77332215
PADDING_IDX = INPUT_SIZE
GLOBAL_PADDING_IDX = GLOBAL_SIZE
EXPECTED_NNUE_BYTES = 25318436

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
    if (argc < 3) return 1;
    std::string prefix = argv[1];
    FILE* f_stm  = std::fopen((prefix + "_stm.i16").c_str(), "wb");
    FILE* f_nstm = std::fopen((prefix + "_nstm.i16").c_str(), "wb");
    FILE* f_ev   = std::fopen((prefix + "_eval.f32").c_str(), "wb");
    FILE* f_wdl  = std::fopen((prefix + "_wdl.f32").c_str(), "wb");
    if (!f_stm || !f_nstm || !f_ev || !f_wdl) return 1;

    static constexpr size_t CHUNK = 65536;
    std::vector<SelfPlayEntry> in_buf(CHUNK);
    std::vector<int16_t> out_stm(CHUNK * 32);
    std::vector<int16_t> out_nstm(CHUNK * 32);
    std::vector<float> out_ev(CHUNK);
    std::vector<float> out_wdl(CHUNK);
    int64_t total_ok = 0;

    for (int fi = 2; fi < argc; ++fi) {
        FILE* fin = std::fopen(argv[fi], "rb");
        if (!fin) return 1;
        while (true) {
            size_t got = std::fread(in_buf.data(), sizeof(SelfPlayEntry), CHUNK, fin);
            if (got == 0) break;
            size_t valid = 0;
            for (size_t i = 0; i < got; ++i) {
                const SelfPlayEntry& e = in_buf[i];
                Pc pcs[32]; int n_pcs = 0, kw = -1, kb = -1;
                uint64_t b = e.occ;
                while (b && n_pcs < 32) {
                    int sq = __builtin_ctzll(b); b &= b - 1;
                    uint8_t byte = e.pieces[n_pcs >> 1];
                    int code = (n_pcs & 1) == 0 ? (byte & 0x0F) : (byte >> 4);
                    int c = (code >= 6) ? 1 : 0;
                    int pt = (code >= 6) ? (code - 6) : code;
                    if (pt == 5) { if (c == 0) kw = sq; else kb = sq; }
                    pcs[n_pcs++] = { pt, c, sq };
                }
                if (kw < 0 || kb < 0 || n_pcs < 2 || e.stm > 1) continue;
                int stm_c = e.stm, nstm_c = 1 - stm_c;
                int k_stm = (stm_c == 0) ? kw : kb, k_nstm = (nstm_c == 0) ? kw : kb;
                int16_t* rs = &out_stm[valid * 32];
                int16_t* rn = &out_nstm[valid * 32];
                int ns = 0, nn = 0;
                for (int p = 0; p < n_pcs; ++p) {
                    if (!(pcs[p].pt == 5 && pcs[p].c == stm_c))
                        rs[ns++] = calc_v8_idx(pcs[p].pt, pcs[p].c == stm_c ? 0 : 1, pcs[p].sq, stm_c, k_stm);
                    if (!(pcs[p].pt == 5 && pcs[p].c == nstm_c))
                        rn[nn++] = calc_v8_idx(pcs[p].pt, pcs[p].c == nstm_c ? 0 : 1, pcs[p].sq, nstm_c, k_nstm);
                }
                while (ns < 32) rs[ns++] = PADDING_V8;
                while (nn < 32) rn[nn++] = PADDING_V8;
                out_ev[valid] = static_cast<float>(e.score_cp) / 100.0f;
                out_wdl[valid] = (e.wdl > 0) ? 1.0f : ((e.wdl < 0) ? 0.0f : 0.5f);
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
    std::fclose(f_stm); std::fclose(f_nstm); std::fclose(f_ev); std::fclose(f_wdl);
    std::fprintf(stderr, "[C++ DECODER OK] %lld posicoes\n", (long long)total_ok);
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


class DeepPairwiseNetV9(nn.Module):
    def __init__(self, ft_bias_init=0.10, ft_dropout=0.0):
        super().__init__()
        self.ft_global = nn.EmbeddingBag(GLOBAL_SIZE + 1, HIDDEN_SIZE, mode="sum", padding_idx=GLOBAL_PADDING_IDX)
        self.ft = nn.EmbeddingBag(INPUT_SIZE + 1, HIDDEN_SIZE, mode="sum", padding_idx=PADDING_IDX)
        self.ft_bias = nn.Parameter(torch.full((HIDDEN_SIZE,), float(ft_bias_init)))
        self.drop = nn.Dropout(p=float(ft_dropout))

        # L1 fatorizada (1024 -> 16) por 8 Output Buckets (quantizada em int8 QB=64)
        self.l1_w_base = nn.Parameter(torch.empty(1, L1_SIZE, PAIRWISE_HALF * 2))
        self.l1_w_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, L1_SIZE, PAIRWISE_HALF * 2))
        self.l1_b_base = nn.Parameter(torch.full((1, L1_SIZE), 0.15))
        self.l1_b_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, L1_SIZE))

        # L2 fatorizada (16 -> 32) por 8 Output Buckets (float32)
        self.l2_w_base = nn.Parameter(torch.empty(1, L1_SIZE, L2_SIZE))
        self.l2_w_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, L1_SIZE, L2_SIZE))
        self.l2_b_base = nn.Parameter(torch.full((1, L2_SIZE), 0.15))
        self.l2_b_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, L2_SIZE))

        # Out (32 -> 1) + Skip (16 -> 1) fatorizados por 8 Output Buckets (float32)
        self.out_w_base = nn.Parameter(torch.empty(1, L2_SIZE))
        self.out_w_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, L2_SIZE))
        self.skip_w_base = nn.Parameter(torch.empty(1, L1_SIZE))
        self.skip_w_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS, L1_SIZE))
        self.out_b_base = nn.Parameter(torch.zeros(1))
        self.out_b_delta = nn.Parameter(torch.zeros(OUTPUT_BUCKETS))

        nn.init.zeros_(self.ft.weight)
        nn.init.normal_(self.ft_global.weight[:-1], mean=0.0, std=0.025)
        nn.init.zeros_(self.ft_global.weight[GLOBAL_PADDING_IDX])
        nn.init.normal_(self.l1_w_base, mean=0.0, std=0.06)
        nn.init.normal_(self.l2_w_base, mean=0.0, std=0.20)
        nn.init.normal_(self.out_w_base, mean=0.0, std=0.15)
        nn.init.normal_(self.skip_w_base, mean=0.0, std=0.15)

    def clamp_quantized_weights_(self):
        # Garante |l1_w_base + l1_w_delta| <= 1.98 (127/64 = 1.984) -> ZERO clipping em int8!
        with torch.no_grad():
            self.l1_w_base.clamp_(-1.50, 1.50)
            self.l1_w_delta.clamp_(-0.48, 0.48)

    def forward(self, stm, nstm):
        piece_count = (stm != PADDING_IDX).sum(dim=1) + 1
        buckets = torch.clamp((piece_count - 2) // 4, 0, OUTPUT_BUCKETS - 1)

        stm_g = torch.where(stm == PADDING_IDX, stm.new_tensor(GLOBAL_PADDING_IDX), stm % GLOBAL_SIZE)
        nstm_g = torch.where(nstm == PADDING_IDX, nstm.new_tensor(GLOBAL_PADDING_IDX), nstm % GLOBAL_SIZE)

        acc_stm = torch.clamp(self.ft(stm) + self.ft_global(stm_g) + self.ft_bias, 0.0, 1.0)
        acc_nstm = torch.clamp(self.ft(nstm) + self.ft_global(nstm_g) + self.ft_bias, 0.0, 1.0)

        # Pairwise Multiplication (1024 -> 512 por perspectiva)
        pw_stm = acc_stm[:, :PAIRWISE_HALF] * acc_stm[:, PAIRWISE_HALF:]
        pw_nstm = acc_nstm[:, :PAIRWISE_HALF] * acc_nstm[:, PAIRWISE_HALF:]
        x = self.drop(torch.cat([pw_stm, pw_nstm], dim=1))  # (B, 1024)

        # L1 (1024 -> 16) por bucket
        w1 = (self.l1_w_base + self.l1_w_delta)[buckets]    # (B, 16, 1024)
        b1 = (self.l1_b_base + self.l1_b_delta)[buckets]    # (B, 16)
        h1 = torch.bmm(w1, x.unsqueeze(2)).squeeze(2) + b1
        a1 = torch.clamp(h1, 0.0, 1.0).square()             # (B, 16)

        # L2 (16 -> 32) por bucket
        w2 = (self.l2_w_base + self.l2_w_delta)[buckets]    # (B, 16, 32)
        b2 = (self.l2_b_base + self.l2_b_delta)[buckets]    # (B, 32)
        h2 = torch.bmm(a1.unsqueeze(1), w2).squeeze(1) + b2
        a2 = torch.clamp(h2, 0.0, 1.0).square()             # (B, 32)

        # Out (32 -> 1) + Skip (16 -> 1) por bucket
        ow = (self.out_w_base + self.out_w_delta)[buckets]  # (B, 32)
        sw = (self.skip_w_base + self.skip_w_delta)[buckets]# (B, 16)
        ob = (self.out_b_base + self.out_b_delta)[buckets]  # (B,)

        out = (a2 * ow).sum(dim=1) + (a1 * sw).sum(dim=1) + ob
        return out.unsqueeze(1)


def export_nnue_v9(model, filename):
    model.eval()
    w_bucket = model.ft.weight.detach()[:INPUT_SIZE, :].cpu().numpy().reshape(KING_BUCKETS, GLOBAL_SIZE, HIDDEN_SIZE)
    w_global = model.ft_global.weight.detach()[:GLOBAL_SIZE, :].cpu().numpy().reshape(1, GLOBAL_SIZE, HIDDEN_SIZE)
    ft_weight = (w_bucket + w_global).reshape(INPUT_SIZE, HIDDEN_SIZE)

    ft_w_raw = np.round(ft_weight * QA)
    ft_w = np.clip(ft_w_raw, -32767, 32767).astype(np.int16)
    ft_b = np.clip(np.round(model.ft_bias.detach().cpu().numpy() * QA), -32767, 32767).astype(np.int16)

    # L1 weights: (8, 16, 1024) -> int8 (QB=64) -> layout transposto AVX2 (8, 256, 16, 4)
    eff_l1_w = (model.l1_w_base + model.l1_w_delta).detach().cpu().numpy()
    l1_w_raw = np.round(eff_l1_w * QB_L1)
    max_l1 = int(np.max(np.abs(l1_w_raw)))
    l1_w_i8 = np.clip(l1_w_raw, -127, 127).astype(np.int8)
    l1_w_transposed = np.ascontiguousarray(l1_w_i8.reshape(OUTPUT_BUCKETS, L1_SIZE, 256, 4).transpose(0, 2, 1, 3))

    eff_l1_b = (model.l1_b_base + model.l1_b_delta).detach().cpu().numpy().astype(np.float32)
    eff_l2_w = (model.l2_w_base + model.l2_w_delta).detach().cpu().numpy().astype(np.float32)
    eff_l2_b = (model.l2_b_base + model.l2_b_delta).detach().cpu().numpy().astype(np.float32)
    eff_out_w = (model.out_w_base + model.out_w_delta).detach().cpu().numpy().astype(np.float32)
    eff_skip_w = (model.skip_w_base + model.skip_w_delta).detach().cpu().numpy().astype(np.float32)
    eff_out_b = (model.out_b_base + model.out_b_delta).detach().cpu().numpy().astype(np.float32)

    with open(filename, "wb") as f:
        f.write(struct.pack("<I", MAGIC_NUMBER))
        f.write(ft_w.tobytes())
        f.write(ft_b.tobytes())
        f.write(l1_w_transposed.tobytes())
        f.write(eff_l1_b.tobytes())
        f.write(eff_l2_w.tobytes())
        f.write(eff_l2_b.tobytes())
        f.write(eff_out_w.tobytes())
        f.write(eff_skip_w.tobytes())
        f.write(eff_out_b.tobytes())

    sz = os.path.getsize(filename)
    assert sz == EXPECTED_NNUE_BYTES, f"Tamanho inesperado v9: {sz} != {EXPECTED_NNUE_BYTES}"
    print(f"[NNUE v9-1024-DEEP SALVA] {filename} | {sz:,} B | max|ft|={int(np.max(np.abs(ft_w_raw)))} max|l1_i8|={max_l1}", flush=True)


def backup_para_drive(src_path, drive_dir):
    if not drive_dir:
        return
    os.makedirs(drive_dir, exist_ok=True)
    dst = os.path.join(drive_dir, os.path.basename(src_path))
    if os.path.abspath(src_path) == os.path.abspath(dst):
        return
    shutil.copy2(src_path, dst)
    print(f"[BACKUP DRIVE OK] -> {dst}", flush=True)


def estimar_wdl_scale(ev, wdl):
    best_k, best_bce = 4.0, float("inf")
    with torch.no_grad():
        for k in np.linspace(0.6, 5.0, 45):
            p = torch.sigmoid(ev / float(k)).clamp(1e-6, 1.0 - 1e-6)
            bce = -(wdl * torch.log(p) + (1.0 - wdl) * torch.log(1.0 - p)).mean().item()
            if bce < best_bce:
                best_bce, best_k = bce, float(k)
    return best_k


def selfplay_loss(pred, y_eval, y_wdl, game_wdl_lambda=0.25, cp_weight=0.0, wdl_scale=4.0, loss_type="bce"):
    eval_wdl = torch.sigmoid(y_eval / wdl_scale)
    target_wdl = (1.0 - game_wdl_lambda) * eval_wdl + game_wdl_lambda * y_wdl if (y_wdl is not None and game_wdl_lambda > 0.0) else eval_wdl
    if loss_type == "bce":
        wdl_loss = F.binary_cross_entropy_with_logits(pred / wdl_scale, target_wdl)
    else:
        pred_wdl = torch.sigmoid(pred / wdl_scale)
        wdl_loss = F.mse_loss(pred_wdl, target_wdl)
    if cp_weight > 0.0:
        return (1.0 - cp_weight) * wdl_loss + cp_weight * F.smooth_l1_loss(pred, y_eval, beta=1.0)
    return wdl_loss


def decodificar_dats_para_ram(dat_paths, cache_prefix="/content/tmp_sp_v9"):
    cpp_path = "/tmp/dec_sp_v9.cpp"
    bin_path = "/tmp/dec_sp_v9"
    with open(cpp_path, "w", encoding="utf-8") as f:
        f.write(CPP_DECODER)
    subprocess.run(["g++", "-O3", "-std=c++17", cpp_path, "-o", bin_path], check=True)
    t0 = time.time()
    subprocess.run([bin_path, cache_prefix, *dat_paths], check=True)
    ev = np.fromfile(f"{cache_prefix}_eval.f32", dtype=np.float32)
    n = len(ev)
    wdl = np.fromfile(f"{cache_prefix}_wdl.f32", dtype=np.float32)
    stm = np.fromfile(f"{cache_prefix}_stm.i16", dtype=np.int16).reshape(n, 32)
    nstm = np.fromfile(f"{cache_prefix}_nstm.i16", dtype=np.int16).reshape(n, 32)
    for ext in ("_stm.i16", "_nstm.i16", "_eval.f32", "_wdl.f32"):
        p = f"{cache_prefix}{ext}"
        if os.path.exists(p): os.remove(p)
    print(f"Carregado na RAM em {time.time()-t0:.1f}s: {n:,} posicoes", flush=True)
    return torch.from_numpy(stm), torch.from_numpy(nstm), torch.from_numpy(ev), torch.from_numpy(wdl)


def carregar_csv_camadas(csv_path, n_esperado):
    metas = []
    with open(csv_path, "r", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            metas.append({"camada": row["camada"], "fase": row["fase"]})
    if len(metas) != n_esperado:
        raise ValueError(f"CSV tem {len(metas)} linhas, .bin tem {n_esperado}.")
    return metas


def avaliar_selfplay_val(model, v_stm, v_nstm, v_ev, v_wdl, device, game_wdl_lambda, cp_weight, wdl_scale=4.0, loss_type="bce", batch_size=32768):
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
            loss = selfplay_loss(out, ye, yw, game_wdl_lambda, cp_weight, wdl_scale, loss_type)
            k = e - s
            tot_loss += loss.item() * k
            tot_mae += torch.abs(out - ye).sum().item()
            tot_vies += (out - ye).sum().item()
    return tot_loss / n, (tot_mae / n) * 100.0, (tot_vies / n) * 100.0


def avaliar_validacao_bin(model, remap_lut, valid_stm, valid_nstm, valid_y, metas, device, batch_size=32768):
    model.eval()
    soma_erro = defaultdict(float); soma_vies = defaultdict(float); cnt = defaultdict(int)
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
                cam = metas[i]["camada"]; fase = metas[i]["fase"]
                e = erros[i - start].item(); v = vies[i - start].item()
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
    ap.add_argument("--dats", required=True)
    ap.add_argument("--extra-bin", type=str, default=None)
    ap.add_argument("--resume", type=str, default=None)
    ap.add_argument("--output", default="/content/barba_branca_v9.1_1024_rede1.nnue")
    ap.add_argument("--drive-backup-dir", default="/content/drive/MyDrive/AIChess")
    ap.add_argument("--epochs", type=int, default=14)
    ap.add_argument("--batch", type=int, default=32768)
    ap.add_argument("--lr", type=float, default=1.0e-3)
    ap.add_argument("--min-lr", type=float, default=1.0e-5)
    ap.add_argument("--warmup", type=int, default=400)
    ap.add_argument("--bucket-decay", type=float, default=1.5e-3)
    ap.add_argument("--global-decay", type=float, default=1.0e-4)
    ap.add_argument("--delta-decay", type=float, default=3.0e-3)
    ap.add_argument("--ft-dropout", type=float, default=0.0)
    ap.add_argument("--game-wdl-lambda", type=float, default=0.25)
    ap.add_argument("--cp-weight", type=float, default=0.0)
    ap.add_argument("--wdl-scale", type=float, default=4.0, help="Escala WDL em peoes (use 0 para auto-ajustar ao self-play)")
    ap.add_argument("--loss-type", choices=["bce", "mse"], default="bce")
    ap.add_argument("--val-size", type=int, default=300000)
    ap.add_argument("--validar", type=str, default=None)
    ap.add_argument("--validar-csv", type=str, default=None)
    ap.add_argument("--seed", type=int, default=901)
    args = ap.parse_args()

    torch.manual_seed(args.seed)
    if torch.cuda.is_available():
        torch.backends.cuda.matmul.allow_tf32 = True
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")

    dat_paths = [p.strip() for p in args.dats.split(",") if p.strip()]
    all_stm, all_nstm, all_ev, all_wdl = decodificar_dats_para_ram(dat_paths)
    n_total = len(all_ev)
    val_n = min(args.val_size, n_total // 10)
    tr_n = n_total - val_n
    tr_stm, tr_nstm, tr_ev, tr_wdl = all_stm[:tr_n], all_nstm[:tr_n], all_ev[:tr_n], all_wdl[:tr_n]
    va_stm, va_nstm, va_ev, va_wdl = all_stm[tr_n:], all_nstm[tr_n:], all_ev[tr_n:], all_wdl[tr_n:]

    k_empirico = estimar_wdl_scale(va_ev, va_wdl)
    wdl_scale = k_empirico if args.wdl_scale <= 0.0 else float(args.wdl_scale)

    print(f"=== TREINO BARBABRANCA v9 (16KB-HM -> 1024x2 -> Pairwise 512x2 -> L1(16) -> L2(32) -> 1) ===", flush=True)
    print(f"Device={device} | batch={args.batch} | epochs={args.epochs} | lr={args.lr:.1e}->{args.min_lr:.1e}", flush=True)
    print(f"Loss={args.loss_type.upper()} | wdl_scale={wdl_scale:.2f} (K_empirico_SP={k_empirico:.2f}) | "
          f"lambda={args.game_wdl_lambda:.2f} | cp_weight={args.cp_weight:.3f} | ft_dropout={args.ft_dropout:.2f}", flush=True)

    remap_lut = build_remap_lut_v7_to_v8(device) if (args.validar or args.extra_bin) else None
    ex_stm = ex_nstm = ex_y = None; ex_n = 0
    if args.extra_bin:
        edata = torch.load(args.extra_bin, map_location="cpu", weights_only=True, mmap=True)
        ex_stm, ex_nstm, ex_y = edata["stm"], edata["nstm"], edata["targets"]
        ex_n = len(ex_y)
        print(f"+ Extra mmap: {args.extra_bin} ({ex_n:,} pos) -> Total treino: {tr_n + ex_n:,} pos!", flush=True)

    valid_stm = valid_nstm = valid_y = metas_val = None
    if args.validar and args.validar_csv:
        vdata = torch.load(args.validar, map_location="cpu", weights_only=True, mmap=True)
        valid_stm, valid_nstm, valid_y = vdata["stm"], vdata["nstm"], vdata["targets"]
        metas_val = carregar_csv_camadas(args.validar_csv, len(valid_y))

    model = DeepPairwiseNetV9(ft_dropout=args.ft_dropout).to(device)
    if args.resume:
        model.load_state_dict(torch.load(args.resume, map_location="cpu", weights_only=True))
        print(f"[RESUME] {args.resume}", flush=True)

    optimizer = optim.AdamW([
        {"params": [model.ft_bias, model.l1_b_base, model.l1_b_delta, model.l2_b_base, model.l2_b_delta,
                    model.out_b_base, model.out_b_delta], "weight_decay": 0.0},
        {"params": list(model.ft_global.parameters()) + [model.l1_w_base, model.l2_w_base, model.out_w_base, model.skip_w_base],
         "weight_decay": args.global_decay},
        {"params": [model.l1_w_delta, model.l2_w_delta, model.out_w_delta, model.skip_w_delta],
         "weight_decay": args.delta_decay},
        {"params": list(model.ft.parameters()), "weight_decay": args.bucket_decay},
    ], lr=args.lr)

    batches_per_ep = math.ceil(tr_n / args.batch) + (math.ceil(ex_n / args.batch) if ex_n > 0 else 0)
    total_steps = max(1, args.epochs * (batches_per_ep + 1))
    effective_warmup = min(args.warmup, max(50, int(0.05 * total_steps)))
    print(f"Steps totais={total_steps:,} | effective_warmup={effective_warmup}", flush=True)

    def lr_lambda(step):
        if step < effective_warmup:
            return (step + 1) / max(1, effective_warmup)
        p = min(1.0, max(0.0, (step - effective_warmup) / max(1, total_steps - effective_warmup)))
        return (args.min_lr / args.lr) + (1 - args.min_lr / args.lr) * 0.5 * (1 + math.cos(math.pi * p))

    scheduler = optim.lr_scheduler.LambdaLR(optimizer, lr_lambda)

    vloss0, vmae0, vvies0 = avaliar_selfplay_val(
        model, va_stm, va_nstm, va_ev, va_wdl, device, args.game_wdl_lambda, args.cp_weight, wdl_scale, args.loss_type
    )
    print(f"[INICIAL] SP-Val: loss={vloss0:.6f} | MAE={vmae0:.2f} cp | Vies={vvies0:+.2f} cp", flush=True)
    if metas_val is not None:
        imprimir_resumo_validador(avaliar_validacao_bin(model, remap_lut, valid_stm, valid_nstm, valid_y, metas_val, device), "INICIAL")

    best_vloss = vloss0
    best_path = args.output.replace(".nnue", "_best.nnue") if args.output.endswith(".nnue") else f"{args.output}_best.nnue"
    precisa_salvar_final = True

    try:
        for ep in range(args.epochs):
            model.train()
            t0 = time.time()
            perm_sp = torch.randperm(tr_n)
            schedule = [(0, s, min(s + args.batch, tr_n)) for s in range(0, tr_n, args.batch)]
            if ex_n > 0:
                off = 0 if ep == 0 else int(torch.randint(0, min(args.batch, ex_n), (1,)).item())
                if off > 0: schedule.append((1, 0, off))
                for s in range(off, ex_n, args.batch):
                    schedule.append((1, s, min(s + args.batch, ex_n)))
            order = torch.randperm(len(schedule)).tolist()

            sum_loss = sum_mae = count = 0
            pbar = tqdm(order, desc=f"v9 Ep {ep+1}/{args.epochs}", dynamic_ncols=True, mininterval=1.0)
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
                loss = selfplay_loss(out, ye, yw, w_lam, args.cp_weight, wdl_scale, args.loss_type)
                loss.backward()
                optimizer.step()
                model.clamp_quantized_weights_()
                scheduler.step()

                with torch.no_grad():
                    sum_loss += loss.item()
                    sum_mae += torch.abs(out - ye).mean().item()
                    count += 1
                if count % 25 == 0 or count == len(order):
                    pbar.set_postfix_str(f"loss:{sum_loss/count:.5f} | MAE:{(sum_mae/count)*100:.2f}cp | LR:{optimizer.param_groups[0]['lr']:.2e}")

            vloss, vmae, vvies = avaliar_selfplay_val(
                model, va_stm, va_nstm, va_ev, va_wdl, device, args.game_wdl_lambda, args.cp_weight, wdl_scale, args.loss_type
            )
            print(f"\nv9 Ep {ep+1}/{args.epochs} ({(time.time()-t0)/60:.1f} min) | "
                  f"Treino loss={sum_loss/count:.6f} MAE={(sum_mae/count)*100:.2f}cp | "
                  f"SP-Val loss={vloss:.6f} MAE={vmae:.2f}cp Vies={vvies:+.2f}cp", flush=True)

            if metas_val is not None:
                imprimir_resumo_validador(avaliar_validacao_bin(model, remap_lut, valid_stm, valid_nstm, valid_y, metas_val, device), f"Ep {ep+1}")

            if vloss < best_vloss:
                best_vloss = vloss
                export_nnue_v9(model, best_path)
                torch.save(model.state_dict(), f"{best_path}.pt")
                backup_para_drive(best_path, args.drive_backup_dir)
                backup_para_drive(f"{best_path}.pt", args.drive_backup_dir)
                print(f"  [NOVO MELHOR v9 SP-VAL loss={best_vloss:.6f}] salvo no /content e no Drive!", flush=True)

            export_nnue_v9(model, args.output)
            torch.save(model.state_dict(), f"{args.output}.pt")
            precisa_salvar_final = False
    except KeyboardInterrupt:
        print("\n[Ctrl+C] Salvando backup no Drive...", flush=True)
        precisa_salvar_final = True
    finally:
        if precisa_salvar_final:
            export_nnue_v9(model, args.output)
            torch.save(model.state_dict(), f"{args.output}.pt")
        backup_para_drive(args.output, args.drive_backup_dir)
        backup_para_drive(f"{args.output}.pt", args.drive_backup_dir)
        gc.collect()
        if device.type == "cuda":
            torch.cuda.empty_cache()


if __name__ == "__main__":
    main()    