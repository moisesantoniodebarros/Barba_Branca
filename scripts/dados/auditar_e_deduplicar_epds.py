#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
auditar_e_deduplicar_epds.py (v2 - Baixo Disco + Multi-Rodadas)

Audita multiplos arquivos .epd (perspectiva STM vs Brancas, distribuicao de
fases, turnos, zeros, mates) e os unifica/deduplica em BAIXA RAM e BAIXO DISCO
usando particionamento em buckets no disco em multiplas rodadas (--rodadas).
"""

import argparse
import os
import random
import re
import shutil
import sys
import tempfile
import time
import zlib

try:
    from tqdm import tqdm
except ImportError:
    def tqdm(iterable, **kwargs):
        return iterable


PECE_VALOR = {
    'p': 1, 'n': 3, 'b': 3, 'r': 5, 'q': 9, 'k': 0,
    'P': 1, 'N': 3, 'B': 3, 'R': 5, 'Q': 9, 'K': 0,
}

RE_OP_EVAL = re.compile(r'\b(?:eval|cp|ce|score(?:\s+cp)?)\s+(-?\d+)\b', re.IGNORECASE)


def parse_fen_key_fast(line: str):
    """Extrai rapidamente (key_4f, fen_full, board_str, side, ops)."""
    line = line.strip()
    if not line or line[0] == '#':
        return None

    semi = line.find(';')
    if semi == -1:
        fields = line.split()
        if len(fields) < 5:
            return None
        board_str, side, castling, ep = fields[0], fields[1], fields[2], fields[3]
        if side not in ('w', 'b'):
            return None
        if len(fields) >= 6 and fields[4].isdigit() and fields[5].isdigit():
            hmvc, fmvn = fields[4], fields[5]
            ops = ' '.join(fields[6:])
        else:
            hmvc, fmvn = '0', '1'
            ops = ' '.join(fields[4:])
    else:
        fen_part = line[:semi].strip()
        ops = line[semi + 1:]
        fields = fen_part.split()
        if len(fields) < 4:
            return None
        board_str, side, castling, ep = fields[0], fields[1], fields[2], fields[3]
        if side not in ('w', 'b'):
            return None
        if len(fields) >= 6 and fields[4].isdigit() and fields[5].isdigit():
            hmvc, fmvn = fields[4], fields[5]
        else:
            hmvc, fmvn = '0', '1'
            if len(fields) > 4:
                ops = ' '.join(fields[4:]) + ' ; ' + ops

    key_4f = f"{board_str} {side} {castling} {ep}"
    fen_full = f"{key_4f} {hmvc} {fmvn}"
    return key_4f, fen_full, board_str, side, ops


def parse_eval_fast(ops: str):
    ops_s = ops.strip()
    if ops_s.lower().startswith('eval '):
        rest = ops_s[5:].lstrip()
        end = rest.find(' ')
        tok = rest if end == -1 else rest[:end]
        tok = tok.rstrip(';')
        try:
            return int(tok)
        except ValueError:
            pass

    m = RE_OP_EVAL.search(ops)
    if m:
        return int(m.group(1))

    for tok in ops.replace(';', ' ').split():
        try:
            return int(tok)
        except ValueError:
            continue
    return None


def parse_epd_fast(line: str):
    res = parse_fen_key_fast(line)
    if res is None:
        return None
    key_4f, fen_full, board_str, side, ops = res
    ev = parse_eval_fast(ops)
    if ev is None:
        return None
    return key_4f, fen_full, board_str, side, ev


def parse_fen_only(line: str):
    line = line.strip()
    if not line or line[0] == '#':
        return None
    semi = line.find(';')
    fen_part = line[:semi].strip() if semi != -1 else line
    fields = fen_part.split()
    if len(fields) < 4:
        return None
    board_str, side, castling, ep = fields[0], fields[1], fields[2], fields[3]
    if side not in ('w', 'b'):
        return None
    hmvc = fields[4] if len(fields) >= 6 and fields[4].isdigit() else '0'
    fmvn = fields[5] if len(fields) >= 6 and fields[5].isdigit() else '1'
    key_4f = f"{board_str} {side} {castling} {ep}"
    return key_4f, f"{key_4f} {hmvc} {fmvn}"


def material_stats(board_str: str):
    w_mat = b_mat = total_mat = n_pieces = 0
    for ch in board_str:
        v = PECE_VALOR.get(ch)
        if v is not None:
            n_pieces += 1
            total_mat += v
            if ch.isupper():
                w_mat += v
            else:
                b_mat += v
    return w_mat, b_mat, total_mat, n_pieces


def bucket_index(key_str: str, n_buckets: int) -> int:
    return zlib.crc32(key_str.encode("utf-8")) % n_buckets


def classificar_stm(stats):
    tw = stats['stm_tot_w']
    aw = stats['stm_ok_w']
    tb = stats['stm_tot_b']
    ab = stats['stm_ok_b']

    rw = (aw / tw) if tw > 0 else None
    rb = (ab / tb) if tb > 0 else None

    if tb < 20:
        return "POUCOS_DADOS", rw, rb
    if rb >= 0.75:
        return "STM_OK", rw, rb
    if rb <= 0.25 and (rw is None or rw >= 0.75):
        return "BRANCAS_INVERTIDO", rw, rb
    return "MISTO_SUSPEITO", rw, rb


def novo_stats(path):
    return {
        'path': path,
        'total_linhas': 0,
        'validas': 0,
        'invalidas': 0,
        'mates': 0,
        'finais_345_desc': 0,
        'w': 0,
        'b': 0,
        'zeros': 0,
        'sum_w': 0,
        'sum_b': 0,
        'ab': 0,
        'mj': 0,
        'fin': 0,
        'stm_ok_w': 0,
        'stm_tot_w': 0,
        'stm_ok_b': 0,
        'stm_tot_b': 0,
        'min_ev': None,
        'max_ev': None,
    }


def imprimir_auditoria(stats_list):
    print("\n" + "=" * 90)
    print("RELATORIO DE AUDITORIA POR ARQUIVO")
    print("=" * 90)
    diagnosticos = []
    for idx, st in enumerate(stats_list, 1):
        diag, rw, rb = classificar_stm(st)
        diagnosticos.append((idx - 1, st['path'], diag, rw, rb))
        n = max(1, st['validas'])
        pw = 100.0 * st['w'] / n
        pb = 100.0 * st['b'] / n
        pz = 100.0 * st['zeros'] / n
        p_ab = 100.0 * st['ab'] / n
        p_mj = 100.0 * st['mj'] / n
        p_fin = 100.0 * st['fin'] / n
        mw = (st['sum_w'] / st['w']) if st['w'] else 0.0
        mb = (st['sum_b'] / st['b']) if st['b'] else 0.0
        rw_s = f"{100*rw:.1f}% ({st['stm_ok_w']}/{st['stm_tot_w']})" if rw is not None else "N/A"
        rb_s = f"{100*rb:.1f}% ({st['stm_ok_b']}/{st['stm_tot_b']})" if rb is not None else "N/A"

        if diag == "STM_OK":
            tag = "[OK] STM CONFIRMADO"
        elif diag == "BRANCAS_INVERTIDO":
            tag = "[ERRO] PERSPECTIVA DAS BRANCAS (nao STM!)"
        elif diag == "MISTO_SUSPEITO":
            tag = "[ALERTA] MISTO / SUSPEITO (parte STM, parte Brancas!)"
        else:
            tag = "[AVISO] POUCOS DADOS COM DESEQUILIBRIO MATERIAL"

        print(f"\n[{idx}] {st['path']}")
        print(f"    Status STM : {tag}")
        print(f"    Consist. W : {rw_s} | Consist. B (decisivo): {rb_s}")
        print(f"    Linhas     : lidas={st['total_linhas']:,} | validas={st['validas']:,} | "
              f"mates_desc={st['mates']:,} | invalidas={st['invalidas']:,}"
              + (f" | fin345_desc={st['finais_345_desc']:,}" if st['finais_345_desc'] else ""))
        print(f"    Turnos     : w={st['w']:,} ({pw:.1f}%, media={mw:+.1f} cp) | "
              f"b={st['b']:,} ({pb:.1f}%, media={mb:+.1f} cp)")
        print(f"    Fases      : ab={p_ab:.1f}% | mj={p_mj:.1f}% | fin={p_fin:.1f}% | "
              f"zeros={st['zeros']:,} ({pz:.2f}%)")
        if st['min_ev'] is not None:
            print(f"    Range eval : [{st['min_ev']:+d}, {st['max_ev']:+d}] cp")

    print("\n" + "=" * 90)
    return diagnosticos


def executar_auditoria(inputs, clamp, remover_finais_345):
    stats_list = []
    for prio, path in enumerate(inputs):
        print(f"\n[{prio + 1}/{len(inputs)}] Auditando: {path}")
        st = novo_stats(path)
        stats_list.append(st)
        with open(path, "r", encoding="utf-8", errors="ignore") as f:
            for line in tqdm(f, desc=f"[{prio + 1}] {os.path.basename(path)}", unit="pos"):
                st['total_linhas'] += 1
                parsed = parse_epd_fast(line)
                if parsed is None:
                    st['invalidas'] += 1
                    continue
                _, _, board_str, side, ev = parsed
                if abs(ev) >= 10000:
                    st['mates'] += 1
                    continue
                w_mat, b_mat, total_mat, n_pecas = material_stats(board_str)
                if remover_finais_345 and n_pecas <= 7 and total_mat <= 14:
                    st['finais_345_desc'] += 1
                    continue
                ev = max(-clamp, min(clamp, ev))
                st['validas'] += 1
                if st['min_ev'] is None or ev < st['min_ev']:
                    st['min_ev'] = ev
                if st['max_ev'] is None or ev > st['max_ev']:
                    st['max_ev'] = ev
                if side == 'w':
                    st['w'] += 1
                    st['sum_w'] += ev
                else:
                    st['b'] += 1
                    st['sum_b'] += ev
                if ev == 0:
                    st['zeros'] += 1
                if total_mat > 40:
                    st['ab'] += 1
                elif total_mat > 14:
                    st['mj'] += 1
                else:
                    st['fin'] += 1
                diff_wb = w_mat - b_mat
                if abs(diff_wb) >= 3 and abs(ev) >= 50:
                    if side == 'w':
                        st['stm_tot_w'] += 1
                        if diff_wb * ev > 0:
                            st['stm_ok_w'] += 1
                    else:
                        st['stm_tot_b'] += 1
                        if (-diff_wb) * ev > 0:
                            st['stm_ok_b'] += 1
    return imprimir_auditoria(stats_list)


def main():
    ap = argparse.ArgumentParser(
        description="Audita STM e unifica/deduplica EPDs gigantes em baixa RAM e baixo disco."
    )
    ap.add_argument("--inputs", nargs="+", required=True,
                    help="EPDs em ordem de prioridade (1o = maior prioridade).")
    ap.add_argument("--output", default=None,
                    help="EPD final unificado e deduplicado (obrigatorio sem --somente-auditoria).")
    ap.add_argument("--excluir", nargs="*", default=[],
                    help="EPDs a excluir do resultado (ex.: validadores) para evitar data leakage.")
    ap.add_argument("--somente-auditoria", action="store_true",
                    help="Apenas audita todos os arquivos e nao gera arquivo de saida.")
    ap.add_argument("--pular-auditoria", action="store_true",
                    help="Pula a auditoria inicial (use quando ja rodou --somente-auditoria antes).")
    ap.add_argument("--auto-corrigir-stm", action="store_true",
                    help="Se um arquivo for detectado 100%% em perspectiva das Brancas, inverte turn=b automaticamente.")
    ap.add_argument("--inverter-arquivos", nargs="*", default=[],
                    help="Forca inversao de sinal (quando turn=b) nos caminhos listados.")
    ap.add_argument("--forcar", action="store_true",
                    help="Continua mesmo se detectar arquivo MISTO/SUSPEITO ou BRANCAS_INVERTIDO sem auto-correcao.")
    ap.add_argument("--clamp", type=int, default=1500,
                    help="Clamp de eval em centipawns (default: 1500).")
    ap.add_argument("--remover-finais-345", action="store_true",
                    help="Descarta posicoes com <= 7 pecas e material <= 14.")
    ap.add_argument("--chave-exata", action="store_true",
                    help="Deduplica por FEN completa (6 campos) em vez de posicional (4 campos).")
    ap.add_argument("--balancear-turno", action="store_true",
                    help="Balanceia w/b 50/50 na saida final via subamostragem em streaming.")
    ap.add_argument("--buckets", type=int, default=128,
                    help="Numero total de buckets em disco (default: 128).")
    ap.add_argument("--rodadas", type=int, default=6,
                    help="Divide os buckets em N rodadas para economizar disco temporario (default: 6).")
    ap.add_argument("--tmp-dir", default=None,
                    help="Pasta base para temporarios (default: mesma pasta do --output).")
    ap.add_argument("--seed", type=int, default=42)
    args = ap.parse_args()

    if not args.somente_auditoria and not args.output:
        ap.error("--output e obrigatorio quando --somente-auditoria nao esta ativo.")

    for p in args.inputs + args.excluir:
        if not os.path.exists(p):
            print(f"ERRO: Arquivo nao encontrado: {p}", file=sys.stderr)
            sys.exit(1)

    t0 = time.time()
    n_buckets = max(8, args.buckets)
    n_rodadas = max(1, min(args.rodadas, n_buckets))
    forcar_inv_set = {os.path.abspath(p) for p in args.inverter_arquivos}

    if args.somente_auditoria:
        executar_auditoria(args.inputs, args.clamp, args.remover_finais_345)
        print(f"Auditoria concluida em {time.time() - t0:.1f}s (nenhum arquivo gravado).")
        return

    flip_stm = [os.path.abspath(p) in forcar_inv_set for p in args.inputs]
    if not args.pular_auditoria:
        diagnosticos = executar_auditoria(args.inputs, args.clamp, args.remover_finais_345)
        abortar = False
        for prio, path, diag, rw, rb in diagnosticos:
            if flip_stm[prio]:
                print(f"[ACAO] Inversao forcada via --inverter-arquivos para [{prio + 1}] {path}")
                continue
            if diag == "BRANCAS_INVERTIDO":
                if args.auto_corrigir_stm:
                    flip_stm[prio] = True
                    print(f"[ACAO] Auto-corrigindo perspectiva das Brancas -> STM em [{prio + 1}] {path}")
                elif not args.forcar:
                    print(f"[ERRO] Arquivo [{prio + 1}] {path} esta em perspectiva das BRANCAS! "
                          f"Rode com --auto-corrigir-stm (ou --forcar).", file=sys.stderr)
                    abortar = True
            elif diag == "MISTO_SUSPEITO":
                if not args.forcar:
                    print(f"[ERRO] Arquivo [{prio + 1}] {path} parece MISTO! Use --forcar ou remova-o.", file=sys.stderr)
                    abortar = True
        if abortar:
            sys.exit(2)
    else:
        print("Auditoria inicial pulada (--pular-auditoria ativo).")

    out_dir = os.path.dirname(os.path.abspath(args.output)) or "."
    os.makedirs(out_dir, exist_ok=True)
    tmp_base = args.tmp_dir if args.tmp_dir else out_dir
    os.makedirs(tmp_base, exist_ok=True)
    tmp_dir = tempfile.mkdtemp(prefix="audit_dedup_", dir=tmp_base)

    mantidos_por_prio = [0] * len(args.inputs)
    dups_descartados = 0
    excluidos_match = 0
    out_w = out_b = out_zeros = 0
    out_ab = out_mj = out_fin = 0
    out_pos = out_neg = 0
    out_sum = 0
    out_min = out_max = None

    need_temp_out = args.balancear_turno
    dest_path = os.path.join(tmp_dir, "unbalanced_out.epd") if need_temp_out else args.output

    try:
        buckets_por_rodada = []
        base_sz, rem = divmod(n_buckets, n_rodadas)
        cur_b = 0
        for r in range(n_rodadas):
            sz = base_sz + (1 if r < rem else 0)
            buckets_por_rodada.append((cur_b, cur_b + sz))
            cur_b += sz

        print(f"Pasta temporaria: {tmp_dir} | {n_buckets} buckets em {n_rodadas} rodada(s)")

        with open(dest_path, "w", encoding="utf-8", buffering=4 * 1024 * 1024) as f_out:
            for r, (b_start, b_end) in enumerate(buckets_por_rodada, 1):
                print(f"\n{'=' * 90}")
                print(f"RODADA {r}/{n_rodadas} (buckets {b_start}..{b_end - 1})")
                print(f"{'=' * 90}")

                r_handles = {
                    b: open(os.path.join(tmp_dir, f"bucket_{b:03d}.tsv"), "w",
                            encoding="utf-8", buffering=1024 * 1024)
                    for b in range(b_start, b_end)
                }

                try:
                    if args.excluir:
                        for ex_path in args.excluir:
                            with open(ex_path, "r", encoding="utf-8", errors="ignore") as f:
                                for line in f:
                                    parsed = parse_fen_only(line)
                                    if parsed is None:
                                        continue
                                    key_4f, fen_full = parsed
                                    key = fen_full if args.chave_exata else key_4f
                                    b = bucket_index(key, n_buckets)
                                    if b_start <= b < b_end:
                                        r_handles[b].write(f"-1\t{fen_full}\t0\n")

                    for prio, path in enumerate(args.inputs):
                        desc = f"R{r} [{prio + 1}/{len(args.inputs)}] {os.path.basename(path)}"
                        with open(path, "r", encoding="utf-8", errors="ignore") as f:
                            for line in tqdm(f, desc=desc, unit="pos"):
                                res = parse_fen_key_fast(line)
                                if res is None:
                                    continue
                                key_4f, fen_full, board_str, side, ops = res
                                key = fen_full if args.chave_exata else key_4f
                                b = bucket_index(key, n_buckets)
                                if not (b_start <= b < b_end):
                                    continue

                                ev = parse_eval_fast(ops)
                                if ev is None or abs(ev) >= 10000:
                                    continue
                                if args.remover_finais_345:
                                    _, _, total_mat, n_pecas = material_stats(board_str)
                                    if n_pecas <= 7 and total_mat <= 14:
                                        continue
                                ev = max(-args.clamp, min(args.clamp, ev))
                                r_handles[b].write(f"{prio}\t{fen_full}\t{ev}\n")
                finally:
                    for fh in r_handles.values():
                        fh.close()

                for b in tqdm(range(b_start, b_end), desc=f"R{r} Deduplicando"):
                    b_path = os.path.join(tmp_dir, f"bucket_{b:03d}.tsv")
                    seen_b = {}

                    with open(b_path, "r", encoding="utf-8") as fb:
                        for line in fb:
                            p_s, fen_full, ev_s = line.rstrip("\n").split("\t")
                            prio = int(p_s)
                            ev = int(ev_s)

                            if prio >= 0 and flip_stm[prio]:
                                if fen_full.split()[1] == 'b':
                                    ev = -ev

                            key = fen_full if args.chave_exata else fen_full.rsplit(' ', 2)[0]
                            cur = seen_b.get(key)
                            if cur is None:
                                seen_b[key] = (prio, fen_full, ev)
                            else:
                                cur_prio = cur[0]
                                if cur_prio == -1:
                                    if prio >= 0:
                                        excluidos_match += 1
                                elif prio == -1:
                                    if cur_prio >= 0:
                                        excluidos_match += 1
                                    seen_b[key] = (-1, "", 0)
                                else:
                                    dups_descartados += 1
                                    if prio < cur_prio:
                                        seen_b[key] = (prio, fen_full, ev)

                    for prio, fen_full, ev in seen_b.values():
                        if prio < 0:
                            continue
                        f_out.write(f"{fen_full} ; eval {ev} ;\n")
                        mantidos_por_prio[prio] += 1

                        if not need_temp_out:
                            parts = fen_full.split()
                            bstr, side = parts[0], parts[1]
                            _, _, total_mat, _ = material_stats(bstr)
                            if side == 'w': out_w += 1
                            else: out_b += 1
                            if ev > 0: out_pos += 1
                            elif ev < 0: out_neg += 1
                            else: out_zeros += 1
                            if total_mat > 40: out_ab += 1
                            elif total_mat > 14: out_mj += 1
                            else: out_fin += 1
                            out_sum += ev
                            if out_min is None or ev < out_min: out_min = ev
                            if out_max is None or ev > out_max: out_max = ev

                    del seen_b
                    os.remove(b_path)

        if need_temp_out:
            w_tot = b_tot = 0
            with open(dest_path, "r", encoding="utf-8") as fi:
                for ln in fi:
                    if ln.split()[1] == 'w': w_tot += 1
                    else: b_tot += 1
            n_min = min(w_tot, b_tot)
            rng = random.Random(args.seed)
            p_w = n_min / max(1, w_tot)
            p_b = n_min / max(1, b_tot)
            print(f"\nBalanceando turnos 50/50 em streaming: w={w_tot:,} -> {n_min:,} | b={b_tot:,} -> {n_min:,}")
            with open(dest_path, "r", encoding="utf-8") as fi, \
                 open(args.output, "w", encoding="utf-8", buffering=4 * 1024 * 1024) as fo:
                for ln in tqdm(fi, total=w_tot + b_tot, desc="Balanceando w/b", unit="pos"):
                    parts = ln.split()
                    bstr, side = parts[0], parts[1]
                    if side == 'w':
                        if out_w >= n_min or (w_tot > n_min and rng.random() > p_w and (w_tot - 1) >= n_min):
                            w_tot -= 1
                            continue
                        w_tot -= 1
                        out_w += 1
                    else:
                        if out_b >= n_min or (b_tot > n_min and rng.random() > p_b and (b_tot - 1) >= n_min):
                            b_tot -= 1
                            continue
                        b_tot -= 1
                        out_b += 1
                    ev = int(ln.split(";")[1].split()[1])
                    _, _, total_mat, _ = material_stats(bstr)
                    if ev > 0: out_pos += 1
                    elif ev < 0: out_neg += 1
                    else: out_zeros += 1
                    if total_mat > 40: out_ab += 1
                    elif total_mat > 14: out_mj += 1
                    else: out_fin += 1
                    out_sum += ev
                    if out_min is None or ev < out_min: out_min = ev
                    if out_max is None or ev > out_max: out_max = ev
                    fo.write(ln)

        total_out = out_w + out_b
        print("\n" + "=" * 90)
        print("RESUMO FINAL DA UNIFICACAO E DEDUPLICACAO")
        print("=" * 90)
        print(f"Saida gravada          : {args.output}")
        print(f"Posicoes unicas finais : {total_out:,}")
        print(f"Duplicados descartados : {dups_descartados:,}")
        if args.excluir:
            print(f"Removidos (--excluir)  : {excluidos_match:,}")
        print("\nContribuicao por prioridade (--inputs):")
        for prio, path in enumerate(args.inputs):
            tag = " [corrigido Brancas->STM]" if flip_stm[prio] else ""
            print(f"  [{prio + 1}] {mantidos_por_prio[prio]:>12,} posicoes -> {path}{tag}")
        if total_out > 0:
            print(f"\nTurnos : w={out_w:,} ({100*out_w/total_out:.2f}%) | "
                  f"b={out_b:,} ({100*out_b/total_out:.2f}%)")
            print(f"Fases  : ab={100*out_ab/total_out:.1f}% ({out_ab:,}) | "
                  f"mj={100*out_mj/total_out:.1f}% ({out_mj:,}) | "
                  f"fin={100*out_fin/total_out:.1f}% ({out_fin:,})")
            print(f"Evals  : pos={out_pos:,} | neg={out_neg:,} | zeros={out_zeros:,} "
                  f"| min={out_min:+d} | max={out_max:+d} | media={out_sum/total_out:+.2f} cp")
        print(f"Tempo total: {time.time() - t0:.1f}s")

    finally:
        if tmp_dir and os.path.exists(tmp_dir):
            shutil.rmtree(tmp_dir, ignore_errors=True)


if __name__ == "__main__":
    main()