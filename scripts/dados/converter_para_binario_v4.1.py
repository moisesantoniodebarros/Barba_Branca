import argparse
import gc
import os
import shutil
import tempfile
import chess
import numpy as np
import torch
from tqdm import tqdm

PIECE_MAP = {
    chess.PAWN: 0, chess.KNIGHT: 1, chess.BISHOP: 2,
    chess.ROOK: 3, chess.QUEEN: 4, chess.KING: 5
}
PADDING_IDX = 49152
EVAL_CLAMP_PEOES = 15.0


def get_indices_into_array(fen, array_stm, array_nstm, idx):
    board = chess.Board(fen)
    w_indices, b_indices = [], []
    k_w, k_b = board.king(chess.WHITE), board.king(chess.BLACK)
    off_w, off_b = k_w * 768, (k_b ^ 56) * 768
    for sq, p in board.piece_map().items():
        pt = PIECE_MAP[p.piece_type]
        if not (p.color == chess.WHITE and p.piece_type == chess.KING):
            w_indices.append(off_w + (0 if p.color == chess.WHITE else 384) + (pt * 64) + sq)
        if not (p.color == chess.BLACK and p.piece_type == chess.KING):
            b_indices.append(off_b + (0 if p.color == chess.BLACK else 384) + (pt * 64) + (sq ^ 56))
    w = (w_indices + [PADDING_IDX] * 32)[:32]
    b = (b_indices + [PADDING_IDX] * 32)[:32]
    if board.turn == chess.WHITE:
        array_stm[idx] = w
        array_nstm[idx] = b
    else:
        array_stm[idx] = b
        array_nstm[idx] = w


def parse_eval(ops_str):
    for token in ops_str.replace(';', ' ').split():
        t = token.lstrip('-')
        if t.isdigit():
            v = int(token)
            if abs(v) < 10000:
                return v
    return None


def processar_chunk(lines, chunk_id, tmp_dir, clamp_peoes):
    n = len(lines)
    indices_stm = np.full((n, 32), PADDING_IDX, dtype=np.int32)
    indices_nstm = np.full((n, 32), PADDING_IDX, dtype=np.int32)
    targets = np.zeros(n, dtype=np.float32)

    valid_count = dm = de = df = 0
    for line in lines:
        try:
            parts = line.split(";")
            if len(parts) < 2:
                continue
            fen = parts[0].strip()
            ev = parse_eval(parts[1])
            if ev is None:
                de += 1
                continue
            if abs(ev) >= 10000:
                dm += 1
                continue
            target = max(-clamp_peoes, min(clamp_peoes, ev / 100.0))
            get_indices_into_array(fen, indices_stm, indices_nstm, valid_count)
            targets[valid_count] = float(target)
            valid_count += 1
        except Exception:
            df += 1

    t_valid = targets[:valid_count]
    np.save(os.path.join(tmp_dir, f"stm_{chunk_id}.npy"), indices_stm[:valid_count])
    np.save(os.path.join(tmp_dir, f"nstm_{chunk_id}.npy"), indices_nstm[:valid_count])
    np.save(os.path.join(tmp_dir, f"tgt_{chunk_id}.npy"), t_valid)
    return t_valid.copy(), (dm, de, df)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("input")
    parser.add_argument("output")
    parser.add_argument("--balancear-stm", action="store_true")
    parser.add_argument("--clamp", type=float, default=EVAL_CLAMP_PEOES)
    parser.add_argument("--chunk-linhas", type=int, default=500000)
    parser.add_argument("--bins", type=int, default=32, help="Buckets para shuffle em baixa RAM")
    parser.add_argument("--sem-shuffle", action="store_true", help="Desativa shuffle global (ex: para validacao)")
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    rng = np.random.default_rng(args.seed)
    if not os.path.exists(args.input):
        print("Arquivo de entrada não encontrado!")
        return

    with open(args.input, 'rb') as f:
        total_lines = sum(1 for _ in f)
    print(f"Total de linhas: {total_lines:,}")

    # Cria temp dir na mesma pasta da saída (garante espaço em /content no Colab)
    out_dir = os.path.dirname(os.path.abspath(args.output)) or "."
    tmp_dir = tempfile.mkdtemp(prefix="conv_bin_v4_", dir=out_dir)
    print(f"Pasta temporária (disco): {tmp_dir}")

    chunk_id = total_validas = dm_tot = de_tot = df_tot = 0
    chunk_targets = []
    chunk_sizes = []

    try:
        # 1. Processa EPD em chunks pequenos (~150 MB RAM)
        with open(args.input, "r", encoding='utf-8', errors='replace') as f:
            pbar = tqdm(total=total_lines, desc="1/4 Lendo EPD")
            buf = []
            for line in f:
                buf.append(line)
                if len(buf) >= args.chunk_linhas:
                    t_c, (dm, de, df) = processar_chunk(buf, chunk_id, tmp_dir, args.clamp)
                    chunk_targets.append(t_c)
                    chunk_sizes.append(len(t_c))
                    total_validas += len(t_c); dm_tot += dm; de_tot += de; df_tot += df
                    pbar.update(len(buf)); buf = []; chunk_id += 1
            if buf:
                t_c, (dm, de, df) = processar_chunk(buf, chunk_id, tmp_dir, args.clamp)
                chunk_targets.append(t_c)
                chunk_sizes.append(len(t_c))
                total_validas += len(t_c); dm_tot += dm; de_tot += de; df_tot += df
                pbar.update(len(buf)); chunk_id += 1
            pbar.close()

        print(f"Válidas: {total_validas:,} | descartadas: mate={dm_tot}, eval={de_tot}, fen={df_tot}")

        # 2. Decide balanceamento usando APENAS o vetor targets (~130 MB RAM)
        all_t_only = np.concatenate(chunk_targets)
        del chunk_targets
        gc.collect()

        if args.balancear_stm:
            pos_idx = np.where(all_t_only > 0)[0]
            neg_idx = np.where(all_t_only < 0)[0]
            zero_idx = np.where(all_t_only == 0)[0]
            n_min = min(len(pos_idx), len(neg_idx))
            if len(pos_idx) > n_min:
                pos_idx = rng.choice(pos_idx, size=n_min, replace=False)
            if len(neg_idx) > n_min:
                neg_idx = rng.choice(neg_idx, size=n_min, replace=False)
            keep_mask = np.zeros(total_validas, dtype=bool)
            keep_mask[pos_idx] = True
            keep_mask[neg_idx] = True
            keep_mask[zero_idx] = True
            n_final = int(keep_mask.sum())
            print(f"Balanceado STM: pos={n_min:,} neg={n_min:,} zeros={len(zero_idx):,} | Final={n_final:,}")
        else:
            keep_mask = np.ones(total_validas, dtype=bool)
            n_final = total_validas
        del all_t_only
        gc.collect()

        # 3. Monta memmaps em disco (RAM quase zero)
        mm_stm = np.memmap(os.path.join(tmp_dir, "all_stm.mm"), dtype=np.int32, mode="w+", shape=(n_final, 32))
        mm_nstm = np.memmap(os.path.join(tmp_dir, "all_nstm.mm"), dtype=np.int32, mode="w+", shape=(n_final, 32))
        mm_tgt = np.memmap(os.path.join(tmp_dir, "all_tgt.mm"), dtype=np.float32, mode="w+", shape=(n_final,))

        if args.sem_shuffle:
            print("2/4 Montando memmap sem shuffle...")
            cursor = pos = 0
            for cid in tqdm(range(chunk_id), desc="Concatenando"):
                sz = chunk_sizes[cid]
                cm = keep_mask[cursor:cursor+sz]; cursor += sz
                s = np.load(os.path.join(tmp_dir, f"stm_{cid}.npy"))[cm]
                n = np.load(os.path.join(tmp_dir, f"nstm_{cid}.npy"))[cm]
                t = np.load(os.path.join(tmp_dir, f"tgt_{cid}.npy"))[cm]
                k = len(t)
                mm_stm[pos:pos+k] = s; mm_nstm[pos:pos+k] = n; mm_tgt[pos:pos+k] = t
                pos += k
                for pref in ("stm", "nstm", "tgt"):
                    os.remove(os.path.join(tmp_dir, f"{pref}_{cid}.npy"))
        else:
            # Shuffle em 2 passos via N bins em disco (~400 MB RAM por bin)
            n_bins = max(4, args.bins)
            bin_assign = rng.integers(0, n_bins, size=n_final, dtype=np.int32)
            bin_counts = [0] * n_bins

            bin_handles = [
                (open(os.path.join(tmp_dir, f"b_stm_{b}.bin"), "wb"),
                 open(os.path.join(tmp_dir, f"b_nstm_{b}.bin"), "wb"),
                 open(os.path.join(tmp_dir, f"b_tgt_{b}.bin"), "wb"))
                for b in range(n_bins)
            ]

            cursor_raw = cursor_kept = 0
            for cid in tqdm(range(chunk_id), desc="2/4 Distribuindo em buckets"):
                sz = chunk_sizes[cid]
                cm = keep_mask[cursor_raw:cursor_raw+sz]; cursor_raw += sz
                k = int(cm.sum())
                s = np.load(os.path.join(tmp_dir, f"stm_{cid}.npy"))[cm]
                n = np.load(os.path.join(tmp_dir, f"nstm_{cid}.npy"))[cm]
                t = np.load(os.path.join(tmp_dir, f"tgt_{cid}.npy"))[cm]
                for pref in ("stm", "nstm", "tgt"):
                    os.remove(os.path.join(tmp_dir, f"{pref}_{cid}.npy"))

                if k == 0:
                    continue
                cbins = bin_assign[cursor_kept:cursor_kept+k]; cursor_kept += k
                for b in range(n_bins):
                    bm = (cbins == b)
                    cnt = int(bm.sum())
                    if cnt > 0:
                        bin_handles[b][0].write(s[bm].tobytes())
                        bin_handles[b][1].write(n[bm].tobytes())
                        bin_handles[b][2].write(t[bm].tobytes())
                        bin_counts[b] += cnt

            for b in range(n_bins):
                for fh in bin_handles[b]:
                    fh.close()
            del bin_assign, keep_mask
            gc.collect()

            pos = 0
            for b in tqdm(rng.permutation(n_bins), desc="3/4 Embaralhando buckets"):
                cnt = bin_counts[b]
                p_stm = os.path.join(tmp_dir, f"b_stm_{b}.bin")
                p_nstm = os.path.join(tmp_dir, f"b_nstm_{b}.bin")
                p_tgt = os.path.join(tmp_dir, f"b_tgt_{b}.bin")
                if cnt > 0:
                    bs = np.fromfile(p_stm, dtype=np.int32).reshape(cnt, 32)
                    bn = np.fromfile(p_nstm, dtype=np.int32).reshape(cnt, 32)
                    bt = np.fromfile(p_tgt, dtype=np.float32)
                    perm = rng.permutation(cnt)
                    mm_stm[pos:pos+cnt] = bs[perm]
                    mm_nstm[pos:pos+cnt] = bn[perm]
                    mm_tgt[pos:pos+cnt] = bt[perm]
                    pos += cnt
                    del bs, bn, bt, perm
                    gc.collect()
                for p in (p_stm, p_nstm, p_tgt):
                    if os.path.exists(p):
                        os.remove(p)

        mm_stm.flush(); mm_nstm.flush(); mm_tgt.flush()
        media_tgt = float(np.mean(mm_tgt))
        min_tgt = float(np.min(mm_tgt))
        max_tgt = float(np.max(mm_tgt))

        print(f"4/4 Gravando {args.output} (via memmap)...")
        torch.save({
            'stm': torch.from_numpy(mm_stm),
            'nstm': torch.from_numpy(mm_nstm),
            'targets': torch.from_numpy(mm_tgt),
        }, args.output)

        print(f"Concluído! N={n_final:,} | min/max/media={min_tgt:.2f}/{max_tgt:.2f}/{media_tgt:.3f}")

        # Libera handles antes de apagar temp dir (importante no Windows)
        del mm_stm, mm_nstm, mm_tgt
        gc.collect()
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


if __name__ == "__main__":
    main()