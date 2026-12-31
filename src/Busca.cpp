#include "Busca.h"
#include "ataques_precalculados.h"
#include "Ataques.h"
#include "GeradorMovimentos.h"
#include "Avaliacao.h"
#include "bit_utils.h"

#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <chrono>
#include <sstream>
#include <thread>
#include <cassert>
#include <random>

// =========================================================
// 1. CONSTANTES E TABELAS
// =========================================================

constexpr int VALOR_MATE = 30000;
constexpr int MAX_PLY_SAFE = (MAX_PROFUNDIDADE_BUSCA < 96) ? MAX_PROFUNDIDADE_BUSCA : 96;
constexpr int MATE_IN_MAX_PLY = VALOR_MATE - MAX_PROFUNDIDADE_BUSCA;
constexpr int INFINITO_LOCAL = 32000;
constexpr int EVAL_NONE = -32001;

const int VALOR_PECA_SEE[6] = { 100, 320, 330, 500, 900, 20000 };

static int LMR_TABLE[64][64];

static void init_lmr_table() {
    static bool inicializada = false;
    if (inicializada) return;
    for (int d = 1; d < 64; ++d) {
        for (int m = 1; m < 64; ++m) {
            LMR_TABLE[d][m] = static_cast<int>(0.85 + std::log(d) * std::log(m) / 2.00);
        }
    }
    inicializada = true;
}

struct SearchWorker {
    int id = 0;
    int root_depth = 0;
    uint64_t nodes_local = 0;
    uint64_t nodes_flushed = 0;

    uint64_t qsearch_chamadas_local = 0;
    uint64_t qsearch_estouros_local = 0;

    Bitboard busca_stack[MAX_PROFUNDIDADE_BUSCA]{};
    int eval_stack[MAX_PROFUNDIDADE_BUSCA]{};
    Movimento move_stack[MAX_PROFUNDIDADE_BUSCA]{};
    int piece_stack[MAX_PROFUNDIDADE_BUSCA]{};
    int to_stack[MAX_PROFUNDIDADE_BUSCA]{};
    int double_extensions[MAX_PROFUNDIDADE_BUSCA]{};
    EstadoTabuleiro st_stack[MAX_PROFUNDIDADE_BUSCA]{};

    Movimento killer_moves[MAX_PROFUNDIDADE_BUSCA][2]{};
    Movimento counter_moves[2][64][64]{};
    int16_t history_moves[2][64][64][2][2]{};
    int16_t cont_history[12][64][12][64]{};
    int cap_history[12][64][6]{};

    Movimento pv_table[MAX_PROFUNDIDADE_BUSCA][MAX_PROFUNDIDADE_BUSCA]{};
    int pv_length[MAX_PROFUNDIDADE_BUSCA]{};

    void limpar_tudo() {
        std::memset(history_moves, 0, sizeof(history_moves));
        std::memset(cont_history, 0, sizeof(cont_history));
        std::memset(cap_history, 0, sizeof(cap_history));
        for (int c = 0; c < 2; ++c) {
            for (int de = 0; de < 64; ++de) {
                for (int para = 0; para < 64; ++para) {
                    counter_moves[c][de][para] = Movimento();
                }
            }
        }
        limpar_busca();
    }

    void limpar_busca() {
        root_depth = 0;
        nodes_local = 0;
        nodes_flushed = 0;
        qsearch_chamadas_local = 0;
        qsearch_estouros_local = 0;
        for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
            killer_moves[i][0] = killer_moves[i][1] = Movimento();
            move_stack[i] = Movimento();
            piece_stack[i] = -1;
            to_stack[i] = -1;
            eval_stack[i] = EVAL_NONE;
            double_extensions[i] = 0;
            pv_length[i] = 0;
        }
    }

    void envelhecer_historicos() {
        for (int c = 0; c < 2; ++c)
            for (int f = 0; f < 64; ++f)
                for (int t = 0; t < 64; ++t)
                    for (int oa = 0; oa < 2; ++oa)
                        for (int da = 0; da < 2; ++da)
                            history_moves[c][f][t][oa][da] =
                            static_cast<int16_t>(history_moves[c][f][t][oa][da] / 2);

        for (int p1 = 0; p1 < 12; ++p1)
            for (int t1 = 0; t1 < 64; ++t1)
                for (int p2 = 0; p2 < 12; ++p2)
                    for (int t2 = 0; t2 < 64; ++t2)
                        cont_history[p1][t1][p2][t2] = static_cast<int16_t>(cont_history[p1][t1][p2][t2] / 2);

        for (int p = 0; p < 12; ++p)
            for (int t = 0; t < 64; ++t)
                for (int cap = 0; cap < 6; ++cap)
                    cap_history[p][t][cap] /= 2;
    }
};

static inline Cor lado_oposto(Cor c) {
    return (c == Cor::Branco) ? Cor::Preto : Cor::Branco;
}

static inline int peca_id_em(const Tabuleiro& tab, Casa sq) {
    Peca p = tab.get_peca_em(sq);
    if (p == Peca::PecaNula) return 0;
    return to_u8(cor_da_peca(p)) * 6 + to_u8(tipo_da_peca(p));
}

static inline void atualizar_hist_i32(int& entry, int bonus) {
    entry += bonus - entry * std::abs(bonus) / 16384;
}

static inline void atualizar_hist_i16(int16_t& entry, int bonus) {
    int v = static_cast<int>(entry);
    v += bonus - v * std::abs(bonus) / 16384;
    entry = static_cast<int16_t>(std::clamp(v, -16384, 16384));
}

static inline bool esta_em_xeque(const Tabuleiro& tab) {
    return tab.casa_esta_atacada(
        tab.get_casa_rei(tab.get_lado_a_jogar()),
        lado_oposto(tab.get_lado_a_jogar())
    );
}

static inline Bitboard calcular_ameacas(const Tabuleiro& tab, Cor cor_atacante) {
    constexpr Bitboard FILE_A_LOC = 0x0101010101010101ULL;
    constexpr Bitboard FILE_H_LOC = 0x8080808080808080ULL;

    Bitboard ameacas = 0ULL;
    Bitboard peoes = tab.get_pecas(cor_atacante, TipoPeca::Peao);
    if (cor_atacante == Cor::Branco) {
        ameacas |= ((peoes & ~FILE_A_LOC) << 7) | ((peoes & ~FILE_H_LOC) << 9);
    }
    else {
        ameacas |= ((peoes & ~FILE_A_LOC) >> 9) | ((peoes & ~FILE_H_LOC) >> 7);
    }

    for (Bitboard b = tab.get_pecas(cor_atacante, TipoPeca::Cavalo); b; pop_lsb(b)) {
        ameacas |= ataques_cavalo_bb[to_u8(bit_para_casa(b))];
    }

    Bitboard rei = tab.get_pecas(cor_atacante, TipoPeca::Rei);
    if (rei) {
        ameacas |= ataques_rei_bb[to_u8(bit_para_casa(rei))];
    }

    Bitboard occ = tab.get_ocupadas();
    Bitboard diag = tab.get_pecas(cor_atacante, TipoPeca::Bispo) | tab.get_pecas(cor_atacante, TipoPeca::Dama);
    for (Bitboard b = diag; b; pop_lsb(b)) {
        ameacas |= Ataques::get_ataques_bispo(bit_para_casa(b), occ);
    }

    Bitboard ort = tab.get_pecas(cor_atacante, TipoPeca::Torre) | tab.get_pecas(cor_atacante, TipoPeca::Dama);
    for (Bitboard b = ort; b; pop_lsb(b)) {
        ameacas |= Ataques::get_ataques_torre(bit_para_casa(b), occ);
    }

    return ameacas;
}

static inline bool lance_da_xeque(const Tabuleiro& tab, const Movimento& m) {
    if ((m.flag & (MovimentoFlag::Roque | MovimentoFlag::Promocao)) != MovimentoFlag::Nenhum) {
        return true;
    }

    Cor us = tab.get_lado_a_jogar();
    Cor them = lado_oposto(us);
    Casa k_them = tab.get_casa_rei(them);
    Bitboard k_bb = (1ULL << to_u8(k_them));

    Bitboard occ = (tab.get_ocupadas() & ~(1ULL << to_u8(m.de))) | (1ULL << to_u8(m.para));
    Bitboard para_bb = (1ULL << to_u8(m.para));
    TipoPeca pt = tipo_da_peca(tab.get_peca_em(m.de));

    switch (pt) {
    case TipoPeca::Peao:
        if (ataques_peao_bb[to_u8(us)][to_u8(m.para)] & k_bb) return true;
        break;
    case TipoPeca::Cavalo:
        if (ataques_cavalo_bb[to_u8(m.para)] & k_bb) return true;
        break;
    case TipoPeca::Bispo:
        if (Ataques::get_ataques_bispo(k_them, occ) & para_bb) return true;
        break;
    case TipoPeca::Torre:
        if (Ataques::get_ataques_torre(k_them, occ) & para_bb) return true;
        break;
    case TipoPeca::Dama:
        if ((Ataques::get_ataques_bispo(k_them, occ) | Ataques::get_ataques_torre(k_them, occ)) & para_bb) return true;
        break;
    default:
        break;
    }

    Bitboard sem_de = ~(1ULL << to_u8(m.de));
    if (Ataques::get_ataques_bispo(k_them, occ) &
        (tab.get_pecas(us, TipoPeca::Bispo) | tab.get_pecas(us, TipoPeca::Dama)) & sem_de) {
        return true;
    }
    if (Ataques::get_ataques_torre(k_them, occ) &
        (tab.get_pecas(us, TipoPeca::Torre) | tab.get_pecas(us, TipoPeca::Dama)) & sem_de) {
        return true;
    }

    return false;
}

static bool eh_movimento_legal(const Tabuleiro& tab, const Movimento& m) {
    const u8 de_u8 = to_u8(m.de);
    const u8 para_u8 = to_u8(m.para);
    if (de_u8 >= 64 || para_u8 >= 64 || de_u8 == para_u8) return false;
    if ((static_cast<uint8_t>(m.flag) & ~0x1FU) != 0) return false;

    const Peca p_orig = tab.get_peca_em(m.de);
    if (p_orig == Peca::PecaNula) return false;

    const Cor us = tab.get_lado_a_jogar();
    if (cor_da_peca(p_orig) != us) return false;

    const Cor them = lado_oposto(us);
    const Peca p_dest = tab.get_peca_em(m.para);
    if (p_dest != Peca::PecaNula && cor_da_peca(p_dest) == us) return false;

    const TipoPeca pt = tipo_da_peca(p_orig);
    const bool is_cap = (m.flag & MovimentoFlag::Captura) != MovimentoFlag::Nenhum;
    const bool is_duplo = (m.flag & MovimentoFlag::AvancoDuploPeao) != MovimentoFlag::Nenhum;
    const bool is_ep = (m.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum;
    const bool is_roque = (m.flag & MovimentoFlag::Roque) != MovimentoFlag::Nenhum;
    const bool is_promo = (m.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum;

    const Bitboard occ = tab.get_ocupadas();
    const Bitboard para_bb = (1ULL << para_u8);

    if (is_ep) {
        if (pt != TipoPeca::Peao || !is_cap || is_duplo || is_roque || is_promo) return false;
        if (m.peca_promocao != TipoPeca::NUM_TIPOS || m.peca_capturada != TipoPeca::Peao) return false;
        if (m.para != tab.get_casa_en_passant() || m.para == Casa::CasaNula) return false;
        if (p_dest != Peca::PecaNula) return false;
        if (!(ataques_peao_bb[to_u8(us)][de_u8] & para_bb)) return false;

        Casa cap_sq = (us == Cor::Branco) ? static_cast<Casa>(para_u8 - 8) : static_cast<Casa>(para_u8 + 8);
        Peca p_cap = tab.get_peca_em(cap_sq);
        if (p_cap == Peca::PecaNula || cor_da_peca(p_cap) != them || tipo_da_peca(p_cap) != TipoPeca::Peao) {
            return false;
        }

        Bitboard occ_after = (occ ^ (1ULL << de_u8) ^ (1ULL << to_u8(cap_sq))) | para_bb;
        Casa rei_sq = tab.get_casa_rei(us);
        Bitboard atacantes = tab.get_atacantes_de(rei_sq, them, occ_after) & ~(1ULL << to_u8(cap_sq));
        return atacantes == 0ULL;
    }

    if (is_roque) {
        if (pt != TipoPeca::Rei || is_cap || is_duplo || is_promo) return false;
        if (m.peca_promocao != TipoPeca::NUM_TIPOS || m.peca_capturada != TipoPeca::NUM_TIPOS) return false;
        if (p_dest != Peca::PecaNula) return false;
        if (tab.casa_esta_atacada(m.de, them, occ)) return false;

        DireitosRoque dir = tab.get_direitos_roque();
        if (us == Cor::Branco) {
            if (m.de != Casa::E1) return false;
            if (m.para == Casa::G1) {
                if (!dir.branco_roque_curto) return false;
                if (occ & ((1ULL << to_u8(Casa::F1)) | (1ULL << to_u8(Casa::G1)))) return false;
                return !tab.casa_esta_atacada(Casa::F1, them, occ) &&
                    !tab.casa_esta_atacada(Casa::G1, them, occ);
            }
            if (m.para == Casa::C1) {
                if (!dir.branco_roque_longo) return false;
                if (occ & ((1ULL << to_u8(Casa::B1)) | (1ULL << to_u8(Casa::C1)) | (1ULL << to_u8(Casa::D1)))) return false;
                return !tab.casa_esta_atacada(Casa::D1, them, occ) &&
                    !tab.casa_esta_atacada(Casa::C1, them, occ);
            }
            return false;
        }
        else {
            if (m.de != Casa::E8) return false;
            if (m.para == Casa::G8) {
                if (!dir.preto_roque_curto) return false;
                if (occ & ((1ULL << to_u8(Casa::F8)) | (1ULL << to_u8(Casa::G8)))) return false;
                return !tab.casa_esta_atacada(Casa::F8, them, occ) &&
                    !tab.casa_esta_atacada(Casa::G8, them, occ);
            }
            if (m.para == Casa::C8) {
                if (!dir.preto_roque_longo) return false;
                if (occ & ((1ULL << to_u8(Casa::B8)) | (1ULL << to_u8(Casa::C8)) | (1ULL << to_u8(Casa::D8)))) return false;
                return !tab.casa_esta_atacada(Casa::D8, them, occ) &&
                    !tab.casa_esta_atacada(Casa::C8, them, occ);
            }
            return false;
        }
    }

    if (p_dest != Peca::PecaNula) {
        if (!is_cap || m.peca_capturada != tipo_da_peca(p_dest) || tipo_da_peca(p_dest) == TipoPeca::Rei) {
            return false;
        }
    }
    else {
        if (is_cap || m.peca_capturada != TipoPeca::NUM_TIPOS) return false;
    }

    const int rank_para = para_u8 / 8;
    const int promo_rank = (us == Cor::Branco) ? 7 : 0;

    if (is_promo) {
        if (pt != TipoPeca::Peao || is_duplo || rank_para != promo_rank) return false;
        if (m.peca_promocao != TipoPeca::Dama && m.peca_promocao != TipoPeca::Torre &&
            m.peca_promocao != TipoPeca::Bispo && m.peca_promocao != TipoPeca::Cavalo) {
            return false;
        }
    }
    else {
        if (m.peca_promocao != TipoPeca::NUM_TIPOS) return false;
        if (pt == TipoPeca::Peao && rank_para == promo_rank) return false;
    }

    if (is_duplo) {
        if (pt != TipoPeca::Peao || is_cap) return false;
        const int rank_de = de_u8 / 8;
        if (us == Cor::Branco) {
            if (rank_de != 1 || para_u8 != de_u8 + 16) return false;
            if (tab.get_peca_em(static_cast<Casa>(de_u8 + 8)) != Peca::PecaNula) return false;
        }
        else {
            if (rank_de != 6 || para_u8 != de_u8 - 16) return false;
            if (tab.get_peca_em(static_cast<Casa>(de_u8 - 8)) != Peca::PecaNula) return false;
        }
    }

    switch (pt) {
    case TipoPeca::Peao:
        if (is_cap) {
            if (!(ataques_peao_bb[to_u8(us)][de_u8] & para_bb)) return false;
        }
        else if (!is_duplo) {
            if (us == Cor::Branco) {
                if (para_u8 != de_u8 + 8) return false;
            }
            else {
                if (para_u8 != de_u8 - 8) return false;
            }
        }
        break;
    case TipoPeca::Cavalo:
        if (!(ataques_cavalo_bb[de_u8] & para_bb)) return false;
        break;
    case TipoPeca::Bispo:
        if (!(Ataques::get_ataques_bispo(m.de, occ) & para_bb)) return false;
        break;
    case TipoPeca::Torre:
        if (!(Ataques::get_ataques_torre(m.de, occ) & para_bb)) return false;
        break;
    case TipoPeca::Dama:
        if (!(Ataques::get_ataques_dama(m.de, occ) & para_bb)) return false;
        break;
    case TipoPeca::Rei:
        if (!(ataques_rei_bb[de_u8] & para_bb)) return false;
        return !tab.casa_esta_atacada(m.para, them, occ ^ (1ULL << de_u8));
    default:
        return false;
    }

    Bitboard occ_after = (occ ^ (1ULL << de_u8)) | para_bb;
    Casa rei_sq = tab.get_casa_rei(us);
    Bitboard atacantes = tab.get_atacantes_de(rei_sq, them, occ_after) & ~para_bb;
    return atacantes == 0ULL;
}

static int score_to_tt(int score, int ply) {
    if (score >= MATE_IN_MAX_PLY) return score + ply;
    if (score <= -MATE_IN_MAX_PLY) return score - ply;
    return score;
}

static int score_from_tt(int score, int ply) {
    if (score >= MATE_IN_MAX_PLY) return score - ply;
    if (score <= -MATE_IN_MAX_PLY) return score + ply;
    return score;
}

static std::string formatar_score_uci(int score) {
    std::ostringstream os;
    if (std::abs(score) > MATE_IN_MAX_PLY) {
        int lances = (VALOR_MATE - std::abs(score) + 1) / 2;
        if (score < 0) lances = -lances;
        os << "mate " << lances;
    }
    else {
        os << "cp " << score;
    }
    return os.str();
}

// =========================================================
// 2. STATIC EXCHANGE EVALUATION (SEE)
// =========================================================
namespace SEE_Local {
    inline int valor_peca(TipoPeca tp) {
        if (tp == TipoPeca::NUM_TIPOS) return 0;
        return VALOR_PECA_SEE[to_u8(tp)];
    }

    inline Casa get_menor_atacante(const Tabuleiro& tab, Cor cor, Bitboard atacantes_bb) {
        Bitboard peoes = atacantes_bb & tab.get_pecas(cor, TipoPeca::Peao);
        if (peoes) return bit_para_casa(peoes);
        Bitboard cavalos = atacantes_bb & tab.get_pecas(cor, TipoPeca::Cavalo);
        if (cavalos) return bit_para_casa(cavalos);
        Bitboard bispos = atacantes_bb & tab.get_pecas(cor, TipoPeca::Bispo);
        if (bispos) return bit_para_casa(bispos);
        Bitboard torres = atacantes_bb & tab.get_pecas(cor, TipoPeca::Torre);
        if (torres) return bit_para_casa(torres);
        Bitboard damas = atacantes_bb & tab.get_pecas(cor, TipoPeca::Dama);
        if (damas) return bit_para_casa(damas);
        Bitboard rei = atacantes_bb & tab.get_pecas(cor, TipoPeca::Rei);
        if (rei) return bit_para_casa(rei);
        return Casa::CasaNula;
    }

    inline int calcular(const Tabuleiro& tab, const Movimento& mov) {
        bool is_promo = ((mov.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum);
        if ((mov.flag & MovimentoFlag::Roque) != MovimentoFlag::Nenhum) return 0;

        int valores_troca[32] = {};
        int indice = 0;

        valores_troca[0] = valor_peca(mov.peca_capturada);
        Peca p_inicial = tab.get_peca_em(mov.de);
        int valor_atacante = valor_peca(tipo_da_peca(p_inicial));

        if (is_promo) {
            int val_promo = valor_peca(mov.peca_promocao);
            valores_troca[0] += (val_promo - valor_atacante);
            valor_atacante = val_promo;
        }

        Casa casa_alvo = mov.para;
        Bitboard ocupadas = tab.get_ocupadas();
        ocupadas &= ~(1ULL << to_u8(mov.de));
        if ((mov.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum) {
            Casa cap_sq = (tab.get_lado_a_jogar() == Cor::Branco)
                ? static_cast<Casa>(to_u8(mov.para) - 8)
                : static_cast<Casa>(to_u8(mov.para) + 8);
            ocupadas &= ~(1ULL << to_u8(cap_sq));
        }
        ocupadas |= (1ULL << to_u8(mov.para));

        Cor lado_atual = lado_oposto(tab.get_lado_a_jogar());

        while (true) {
            if (indice >= 31) break;
            Bitboard atacantes = tab.get_atacantes_de(casa_alvo, lado_atual, ocupadas) & ocupadas;
            if (!atacantes) break;
            Casa casa_from = get_menor_atacante(tab, lado_atual, atacantes);
            if (casa_from == Casa::CasaNula) break;

            ocupadas &= ~(1ULL << to_u8(casa_from));
            indice++;
            valores_troca[indice] = valor_atacante - valores_troca[indice - 1];
            valor_atacante = valor_peca(tipo_da_peca(tab.get_peca_em(casa_from)));
            lado_atual = lado_oposto(lado_atual);
        }
        while (indice > 0) {
            valores_troca[indice - 1] = -(std::max)(-valores_troca[indice - 1], valores_troca[indice]);
            indice--;
        }
        return valores_troca[0];
    }
}

// =========================================================
// 3. MOVE PICKER (TT LAZY + SEE PREGUIÇOSO + CONT_HIST + CAP_HIST)
// =========================================================

class MovePicker {
public:
    enum Stage : uint8_t {
        STAGE_TT = 0,
        STAGE_INIT_ALL,
        STAGE_PICK_ALL,
        STAGE_DONE
    };

    enum Tag : uint8_t {
        TAG_NORMAL = 0,
        TAG_CAPTURE_PENDING_SEE = 1,
        TAG_BAD_CAPTURE = 2
    };
        
    MovePicker(const Tabuleiro& tab, const Movimento& tt_mov, const Movimento& excl_mov,
        const Movimento& k1, const Movimento& k2, const Movimento& cm,
        const int16_t history[2][64][64][2][2],
        const int16_t(*ch1)[64], const int16_t(*ch2)[64],
        const int cap_hist[12][64][6])
        : tab_ref(tab), tt_move(tt_mov), excluded_move(excl_mov),
        killer1(k1), killer2(k2), counter_move(cm),
        history_ref(history), ch1_ref(ch1), ch2_ref(ch2), cap_hist_ref(cap_hist),
        ameacas_ref(0ULL), ameacas_calculadas(false),
        count(0), current_index(0), is_qsearch(false), em_xeque_q(false)
    {
        if (excluded_move.de == excluded_move.para &&
            tt_move.de != tt_move.para && eh_movimento_legal(tab_ref, tt_move)) {
#ifndef NDEBUG
            ListaMovimentosPilha dbg;
            GeradorMovimentos::gerar_movimentos(tab_ref, dbg);
            bool achou = false;
            for (int i = 0; i < dbg.contador; ++i) {
                if (dbg.lances[i] == tt_move) { achou = true; break; }
            }
            assert(achou);
#endif
            stage = STAGE_TT;
        }
        else {
            tt_move = Movimento();
            stage = STAGE_INIT_ALL;
        }
    }

    MovePicker(const Tabuleiro& tab, bool em_xeque, const Movimento& tt_mov,
        const int16_t history[2][64][64][2][2], const int cap_hist[12][64][6])
        : tab_ref(tab), tt_move(tt_mov), excluded_move(),
        history_ref(history), ch1_ref(nullptr), ch2_ref(nullptr), cap_hist_ref(cap_hist),
        ameacas_ref(0ULL), ameacas_calculadas(false),
        count(0), current_index(0), is_qsearch(true), em_xeque_q(em_xeque)
    {
        bool tt_q_ok = (tt_move.de != tt_move.para) &&
            (em_xeque || tt_move.peca_capturada != TipoPeca::NUM_TIPOS ||
                ((tt_move.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao && tt_move.peca_promocao == TipoPeca::Dama));

        if (tt_q_ok && eh_movimento_legal(tab_ref, tt_move)) {
            stage = STAGE_TT;
        }
        else {
            tt_move = Movimento();
            stage = STAGE_INIT_ALL;
        }
    }

    Movimento next(bool& out_bad_capture, int& out_see) {
        out_bad_capture = false;
        out_see = 0;

        if (stage == STAGE_TT) {
            stage = STAGE_INIT_ALL;
            return tt_move;
        }

        if (stage == STAGE_INIT_ALL) {
            inicializar_lista();
            stage = STAGE_PICK_ALL;
        }

        if (stage == STAGE_PICK_ALL) {
            while (current_index < count) {
                int best_idx = current_index;
                for (int i = current_index + 1; i < count; ++i) {
                    if (scores[i] > scores[best_idx]) best_idx = i;
                }
                if (best_idx != current_index) {
                    std::swap(lista_raw.lances[current_index], lista_raw.lances[best_idx]);
                    std::swap(scores[current_index], scores[best_idx]);
                    std::swap(tags[current_index], tags[best_idx]);
                    std::swap(see_vals[current_index], see_vals[best_idx]);
                }

                if (tags[current_index] == TAG_CAPTURE_PENDING_SEE) {
                    const Movimento& m = lista_raw.lances[current_index];
                    int vitima = get_val(m.peca_capturada);
                    int agressor = get_val(tipo_da_peca(tab_ref.get_peca_em(m.de)));

                    if (agressor > vitima) {
                        int see = SEE_Local::calcular(tab_ref, m);
                        if (see < 0) {
                            int p_id = peca_id_em(tab_ref, m.de);
                            int ch = cap_hist_ref[p_id][to_u8(m.para)][to_u8(m.peca_capturada)];
                            tags[current_index] = TAG_BAD_CAPTURE;
                            see_vals[current_index] = see;
                            scores[current_index] = -100000 + (vitima * 10 - agressor) + ch;
                            continue;
                        }
                        see_vals[current_index] = see;
                    }
                }

                if (tags[current_index] == TAG_BAD_CAPTURE) {
                    out_bad_capture = true;
                    out_see = see_vals[current_index];
                }
                return lista_raw.lances[current_index++];
            }
            stage = STAGE_DONE;
        }

        return Movimento();
    }

    inline Bitboard get_ameacas() {
        if (!ameacas_calculadas) {
            ameacas_ref = calcular_ameacas(tab_ref, lado_oposto(tab_ref.get_lado_a_jogar()));
            ameacas_calculadas = true;
        }
        return ameacas_ref;
    }

private:
    const Tabuleiro& tab_ref;
    Movimento tt_move;
    Movimento excluded_move;
    Movimento killer1;
    Movimento killer2;
    Movimento counter_move;
    const int16_t(*history_ref)[64][64][2][2] = nullptr;
    Bitboard ameacas_ref = 0ULL;
    bool ameacas_calculadas = false;
    const int16_t(*ch1_ref)[64] = nullptr;
    const int16_t(*ch2_ref)[64] = nullptr;
    const int (*cap_hist_ref)[64][6] = nullptr;

    ListaMovimentosPilha lista_raw;
    int scores[MAX_LANCES_POR_POSICAO]{};
    uint8_t tags[MAX_LANCES_POR_POSICAO]{};
    int see_vals[MAX_LANCES_POR_POSICAO]{};
    int count;
    int current_index;
    Stage stage;
    bool is_qsearch;
    bool em_xeque_q;

    int get_val(TipoPeca tp) const {
        if (tp == TipoPeca::NUM_TIPOS) return 0;
        return VALOR_PECA_SEE[to_u8(tp)];
    }

    void inicializar_lista() {
        if (!is_qsearch) {
            GeradorMovimentos::gerar_movimentos(tab_ref, lista_raw);
        }
        else {
            if (em_xeque_q) GeradorMovimentos::gerar_movimentos(tab_ref, lista_raw);
            else GeradorMovimentos::gerar_capturas(tab_ref, lista_raw);
        }

        count = lista_raw.contador;
        Cor lado = tab_ref.get_lado_a_jogar();
        const int16_t(*hist_lado)[64][2][2] = history_ref[to_u8(lado)];

        int write_idx = 0;
        if (!is_qsearch || em_xeque_q) {
            get_ameacas();
        }
        for (int i = 0; i < count; ++i) {
            const Movimento& m = lista_raw.lances[i];
            if (tt_move.de != tt_move.para && m == tt_move) {
                continue;
            }
            if (excluded_move.de != excluded_move.para && m == excluded_move) {
                continue;
            }
            if (write_idx != i) {
                lista_raw.lances[write_idx] = m;
            }
            tags[write_idx] = TAG_NORMAL;
            see_vals[write_idx] = 0;
            if (!is_qsearch) {
                scores[write_idx] = calcular_score(lista_raw.lances[write_idx], hist_lado, tags[write_idx]);
            }
            else {
                scores[write_idx] = calcular_score_quiesce(lista_raw.lances[write_idx], hist_lado);
            }
            write_idx++;
        }
        count = write_idx;
    }

    int calcular_score(const Movimento& m, const int16_t hist_lado[64][64][2][2], uint8_t& out_tag) const {
        if ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao) {
            int bonus = (m.peca_capturada != TipoPeca::NUM_TIPOS) ? get_val(m.peca_capturada) : 0;
            if (m.peca_promocao == TipoPeca::Dama) {
                return 15000000 + bonus;
            }
            if (m.peca_promocao == TipoPeca::Cavalo) {
                return 6000000 + bonus;
            }
            if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
                return 1000000 + bonus;
            }
            return -200000;
        }

        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab_ref.get_peca_em(m.de)));
            int mvv_lva = (vitima * 10) - agressor;
            int p_id = peca_id_em(tab_ref, m.de);
            int cap_h = cap_hist_ref[p_id][to_u8(m.para)][to_u8(m.peca_capturada)];
            out_tag = TAG_CAPTURE_PENDING_SEE;
            return 10000000 + (mvv_lva * 8) + cap_h;
        }

        if (killer1.de != killer1.para && m == killer1) return 8000000;
        if (killer2.de != killer2.para && m == killer2) return 7000000;
        if (counter_move.de != counter_move.para && m == counter_move) return 6500000;

        int p_id = peca_id_em(tab_ref, m.de);
        int oa = static_cast<int>((ameacas_ref >> to_u8(m.de)) & 1ULL);
        int da = static_cast<int>((ameacas_ref >> to_u8(m.para)) & 1ULL);
        int h = hist_lado[to_u8(m.de)][to_u8(m.para)][oa][da];
        if (ch1_ref) h += ch1_ref[p_id][to_u8(m.para)];
        if (ch2_ref) h += ch2_ref[p_id][to_u8(m.para)];
        return h;
    }

    int calcular_score_quiesce(const Movimento& m, const int16_t hist_lado[64][64][2][2]) const {
        if ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao && m.peca_promocao == TipoPeca::Dama) {
            int bonus = (m.peca_capturada != TipoPeca::NUM_TIPOS) ? get_val(m.peca_capturada) : 0;
            return 200000 + bonus;
        }
        if (m.peca_capturada != TipoPeca::NUM_TIPOS) {
            int vitima = get_val(m.peca_capturada);
            int agressor = get_val(tipo_da_peca(tab_ref.get_peca_em(m.de)));
            int p_id = peca_id_em(tab_ref, m.de);
            int cap_h = cap_hist_ref[p_id][to_u8(m.para)][to_u8(m.peca_capturada)];
            return 100000 + ((vitima * 10) - agressor) * 4 + (cap_h / 16);
        }
        if (em_xeque_q) {
            int oa = static_cast<int>((ameacas_ref >> to_u8(m.de)) & 1ULL);
            int da = static_cast<int>((ameacas_ref >> to_u8(m.para)) & 1ULL);
            return hist_lado[to_u8(m.de)][to_u8(m.para)][oa][da];
        }
        return 0;
    }
};

// =========================================================
// 4. MECANISMO DE BUSCA PRINCIPAL (LAZY SMP)
// =========================================================

Busca::Busca()
    : tt(64)
{
    init_lmr_table();
    set_threads(1);
    limpar_memoria();
}

Busca::~Busca() = default;

void Busca::set_threads(int n) {
    n = std::clamp(n, 1, 64);
    int atual = static_cast<int>(workers.size());
    if (n == atual) return;

    if (n < atual) {
        workers.resize(n);
    }
    else {
        for (int i = atual; i < n; ++i) {
            auto w = std::make_unique<SearchWorker>();
            w->id = i;
            w->limpar_tudo();
            workers.push_back(std::move(w));
        }
    }
}

void Busca::redimensionar_tt(size_t tamanho_mb) {
    tt.redimensionar(tamanho_mb);
}

void Busca::set_opening_variety(int cp) {
    opening_variety_cp = std::clamp(cp, 0, 30);
}

void Busca::set_contempt(int cp) {
    contempt_cp = std::clamp(cp, -50, 100);
}

int Busca::draw_value(const Tabuleiro& tab) const {
    if (contempt_atual == 0) return 0;
    return (tab.get_lado_a_jogar() == root_color) ? -contempt_atual : contempt_atual;
}

void Busca::limpar_memoria() {
    tt.limpar();
    for (auto& w : workers) {
        w->limpar_tudo();
    }
}

void Busca::executar_worker_auxiliar(int worker_id, Tabuleiro tab_local, int profundidade_max) {
    SearchWorker& w = *workers[worker_id];
    w.limpar_busca();

    int ultimo_score = 0;

    for (int depth = 1; depth <= profundidade_max; ++depth) {
        if (stop_flag->load(std::memory_order_relaxed)) break;

        if (depth >= 4 && ((depth + worker_id) % 2 == 0)) continue;
        w.root_depth = depth;

        if (depth < 6) {
            ultimo_score = alphabeta(w, tab_local, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
        }
        else {
            int delta = 25 + (worker_id % 4) * 5;
            int alpha = std::max(-INFINITO_LOCAL, ultimo_score - delta);
            int beta = std::min(INFINITO_LOCAL, ultimo_score + delta);

            while (true) {
                int score = alphabeta(w, tab_local, depth, alpha, beta, 0, false, true);
                if (stop_flag->load(std::memory_order_relaxed)) break;

                if (score <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(-INFINITO_LOCAL, alpha - delta);
                    delta += delta;
                }
                else if (score >= beta) {
                    beta = std::min(INFINITO_LOCAL, beta + delta);
                    delta += delta;
                }
                else {
                    ultimo_score = score;
                    break;
                }

                if (delta > 300) {
                    ultimo_score = alphabeta(w, tab_local, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
                    break;
                }
            }
        }
    }

    if (w.nodes_local > w.nodes_flushed) {
        total_nodes.fetch_add(w.nodes_local - w.nodes_flushed, std::memory_order_relaxed);
        w.nodes_flushed = w.nodes_local;
    }

    if (w.qsearch_chamadas_local > 0) {
        qsearch_chamadas.fetch_add(w.qsearch_chamadas_local, std::memory_order_relaxed);
    }
    if (w.qsearch_estouros_local > 0) {
        qsearch_estouros.fetch_add(w.qsearch_estouros_local, std::memory_order_relaxed);
    }
}

void Busca::procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms,
    std::atomic<bool>& parar, const std::vector<Bitboard>& historico, int tempo_hard_ms, uint64_t max_nodes) {

    if (workers.empty()) set_threads(1);

    stop_flag = &parar;
    stop_flag->store(false);
    ptr_historico = &historico;

    busca_infinita = (tempo_alvo_ms <= 0);
    tempo_soft_ms = tempo_alvo_ms;
    tempo_limite_ms = (tempo_hard_ms > tempo_alvo_ms) ? tempo_hard_ms : tempo_alvo_ms;
    tempo_inicio = std::chrono::steady_clock::now();
    total_nodes.store(0, std::memory_order_relaxed);
    tempo_ultimo_reporte = 0;

    node_limit = max_nodes;

    tt.nova_busca();
    for (auto& w : workers) {
        w->envelhecer_historicos();
    }

    SearchWorker& w0 = *workers[0];
    w0.limpar_busca();

    root_color = tab.get_lado_a_jogar();
    if (contempt_cp == 0) {
        contempt_atual = 0;
    }
    else {
        // 1. Escala por material nao-peao (em finais puros de peoes cai para 0)
        Bitboard nao_peoes =
            tab.get_pecas(Cor::Branco, TipoPeca::Cavalo) | tab.get_pecas(Cor::Preto, TipoPeca::Cavalo) |
            tab.get_pecas(Cor::Branco, TipoPeca::Bispo) | tab.get_pecas(Cor::Preto, TipoPeca::Bispo) |
            tab.get_pecas(Cor::Branco, TipoPeca::Torre) | tab.get_pecas(Cor::Preto, TipoPeca::Torre) |
            tab.get_pecas(Cor::Branco, TipoPeca::Dama) | tab.get_pecas(Cor::Preto, TipoPeca::Dama);
        int n_maiores = static_cast<int>(__popcnt64(nao_peoes));
        int phase_scale = std::min(n_maiores, 8); // 0..8

        // 2. Escala dinamica pela avaliacao atual da raiz:
        //    Igual/melhor (>= -45 cp): 100% do contempt (recusa repeticoes, joga para ganhar!)
        //    Claramente inferior (<= -105 cp): 0% (procura linhas de empate contra 2900+!)
        int root_eval = Avaliacao::avaliar(tab);
        int eval_scale = 100;
        if (contempt_cp > 0) {
            if (root_eval <= -105) eval_scale = 0;
            else if (root_eval < -45) eval_scale = ((root_eval + 105) * 100) / 60;
        }
        contempt_atual = (contempt_cp * phase_scale * eval_scale) / 800;
    }

    ListaMovimentosPilha lances_legais;
    GeradorMovimentos::gerar_movimentos(tab, lances_legais);

    // Opening Variety: ativa apenas nos primeiros 8 plies (4 lances de cada lado)
    const bool usar_variedade = (opening_variety_cp > 0) &&
        (static_cast<int>(historico.size()) <= 8) &&
        (lances_legais.contador > 1);

    std::vector<std::thread> helper_threads;
    const int num_workers = static_cast<int>(workers.size());
    if (num_workers > 1) {
        helper_threads.reserve(num_workers - 1);
        for (int i = 1; i < num_workers; ++i) {
            helper_threads.emplace_back(&Busca::executar_worker_auxiliar, this, i, tab, profundidade_max);
        }
    }

    struct RootCand {
        Movimento mov;
        int score;
    };
    std::vector<RootCand> candidatos_var;
    std::vector<RootCand> ordem_raiz;
    if (usar_variedade) {
        ordem_raiz.reserve(lances_legais.contador);
        for (int i = 0; i < lances_legais.contador; ++i) {
            ordem_raiz.push_back({ lances_legais.lances[i], 0 });
        }
    }

    Movimento best_move_root = Movimento();
    int ultimo_score_completo = 0;

    for (int depth = 1; depth <= profundidade_max; ++depth) {
        w0.root_depth = depth;
        int score = 0;
        Movimento novo_best = Movimento();

        if (usar_variedade) {
            w0.busca_stack[0] = tab.get_chave_zobrist();
            w0.eval_stack[0] = EVAL_NONE;
            w0.double_extensions[0] = 0;

            int best_d = -INFINITO_LOCAL;
            Movimento best_m_d = Movimento();
            std::vector<RootCand> cands_d;
            cands_d.reserve(ordem_raiz.size());

            for (size_t i = 0; i < ordem_raiz.size(); ++i) {
                const Movimento& m = ordem_raiz[i].mov;

                w0.move_stack[0] = m;
                w0.piece_stack[0] = peca_id_em(tab, m.de);
                w0.to_stack[0] = to_u8(m.para);
                w0.st_stack[0] = tab.fazer_movimento(m);
                tt.prefetch(tab.get_chave_zobrist());

                int sc;
                if (i == 0 || depth <= 2) {
                    sc = -alphabeta(w0, tab, depth - 1, -INFINITO_LOCAL, INFINITO_LOCAL, 1, false, true);
                }
                else {
                    int thresh = std::max(-INFINITO_LOCAL + 1, best_d - opening_variety_cp - 1);
                    sc = -alphabeta(w0, tab, depth - 1, -(thresh + 1), -thresh, 1, true, true);
                    if (sc > thresh && !stop_flag->load(std::memory_order_relaxed)) {
                        sc = -alphabeta(w0, tab, depth - 1, -INFINITO_LOCAL, -thresh, 1, false, true);
                    }
                }

                tab.desfazer_movimento(m, w0.st_stack[0]);
                if (stop_flag->load(std::memory_order_relaxed)) break;

                ordem_raiz[i].score = sc;

                if (sc > best_d) {
                    best_d = sc;
                    best_m_d = m;
                }
                if (sc >= best_d - opening_variety_cp) {
                    cands_d.push_back({ m, sc });
                }
            }

            if (stop_flag->load(std::memory_order_relaxed) || verificar_parada()) {
                break;
            }

            std::stable_sort(ordem_raiz.begin(), ordem_raiz.end(),
                [](const RootCand& a, const RootCand& b) { return a.score > b.score; });

            candidatos_var.clear();
            for (const auto& c : cands_d) {
                if (c.score >= best_d - opening_variety_cp) {
                    candidatos_var.push_back(c);
                }
            }

            score = best_d;
            novo_best = best_m_d;
            w0.pv_table[0][0] = best_m_d;
            w0.pv_length[0] = 1;
        }
        else {
            if (depth < 6) {
                score = alphabeta(w0, tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
            }
            else {
                int delta = 25;
                int alpha = std::max(-INFINITO_LOCAL, ultimo_score_completo - delta);
                int beta = std::min(INFINITO_LOCAL, ultimo_score_completo + delta);

                while (true) {
                    score = alphabeta(w0, tab, depth, alpha, beta, 0, false, true);
                    if (stop_flag->load(std::memory_order_relaxed)) break;

                    if (score <= alpha) {
                        beta = (alpha + beta) / 2;
                        alpha = std::max(-INFINITO_LOCAL, alpha - delta);
                        delta += delta;
                    }
                    else if (score >= beta) {
                        beta = std::min(INFINITO_LOCAL, beta + delta);
                        delta += delta;
                    }
                    else {
                        break;
                    }

                    if (delta > 300) {
                        score = alphabeta(w0, tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
                        break;
                    }
                }
            }

            if (stop_flag->load(std::memory_order_relaxed) || verificar_parada()) {
                break;
            }

            if (w0.pv_length[0] <= 0) {
                w0.pv_length[0] = extrair_pv_da_tt(w0, tab, depth);
            }

            if (w0.pv_length[0] > 0) {
                novo_best = w0.pv_table[0][0];
            }
            else {
                EntradaTT e;
                if (tt.ler(tab.get_chave_zobrist(), e) && e.melhor_lance.de != e.melhor_lance.para) {
                    novo_best = e.melhor_lance;
                }
            }
        }

        bool instavel = (depth >= 5) &&
            ((best_move_root.de != best_move_root.para && novo_best != best_move_root) ||
                (score + 25 < ultimo_score_completo));

        ultimo_score_completo = score;
        if (novo_best.de != novo_best.para) {
            best_move_root = novo_best;
        }

        if (w0.nodes_local > w0.nodes_flushed) {
            total_nodes.fetch_add(w0.nodes_local - w0.nodes_flushed, std::memory_order_relaxed);
            w0.nodes_flushed = w0.nodes_local;
        }

        long long tempo_gasto = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - tempo_inicio).count();
        uint64_t nos_agora = total_nodes.load(std::memory_order_relaxed);
        long long nps = (tempo_gasto > 0) ? static_cast<long long>(nos_agora * 1000ULL / static_cast<uint64_t>(tempo_gasto)) : 0;

        std::cout << "info depth " << depth
            << " score " << formatar_score_uci(ultimo_score_completo)
            << " nodes " << nos_agora
            << " nps " << nps
            << " hashfull " << tt.get_hashfull()
            << " time " << tempo_gasto
            << " pv ";
        for (int i = 0; i < w0.pv_length[0]; ++i) std::cout << w0.pv_table[0][i].to_uci_string() << " ";
        std::cout << std::endl;

        if (std::abs(ultimo_score_completo) > MATE_IN_MAX_PLY) {
            int dist = VALOR_MATE - std::abs(ultimo_score_completo);
            if (dist <= depth) break;
        }

        if (!busca_infinita && depth >= 4) {
            // Lance unico legal: responde imediatamente sem desperdiçar relogio
            if (lances_legais.contador == 1 && tempo_soft_ms < tempo_limite_ms) {
                break;
            }

            long long limite_suave;
            if (tempo_soft_ms >= tempo_limite_ms) {
                limite_suave = tempo_soft_ms;
            }
            else {
                // Se estavel e ja passou de 70% do limite suave, a proxima depth provavelmente vai estourar muito
                long long base_suave = instavel ? (tempo_soft_ms * 125LL / 100LL) : (tempo_soft_ms * 85LL / 100LL);
                limite_suave = instavel ? base_suave : (base_suave * 75LL / 100LL);
            }
            if (tempo_gasto >= limite_suave) {
                break;
            }
        }
    }

    stop_flag->store(true, std::memory_order_relaxed);
    for (auto& t : helper_threads) {
        if (t.joinable()) t.join();
    }

    if (w0.qsearch_chamadas_local > 0) {
        qsearch_chamadas.fetch_add(w0.qsearch_chamadas_local, std::memory_order_relaxed);
    }
    if (w0.qsearch_estouros_local > 0) {
        qsearch_estouros.fetch_add(w0.qsearch_estouros_local, std::memory_order_relaxed);
    }

    // Selecao ponderada do Opening Variety (se ativo e houver >= 2 candidatos equivalentes)
    if (usar_variedade && candidatos_var.size() > 1 && std::abs(ultimo_score_completo) < MATE_IN_MAX_PLY) {
        std::sort(candidatos_var.begin(), candidatos_var.end(),
            [](const RootCand& a, const RootCand& b) { return a.score > b.score; });

        const int top_sc = candidatos_var[0].score;
        std::vector<RootCand> filtrados;
        std::vector<double> pesos;
        for (const auto& c : candidatos_var) {
            int diff = top_sc - c.score;
            if (diff <= opening_variety_cp) {
                filtrados.push_back(c);
                double p = static_cast<double>((opening_variety_cp + 1) - diff);
                pesos.push_back(p * p);
            }
        }
        if (filtrados.size() > 1) {
            static thread_local std::mt19937_64 rng(std::random_device{}());
            std::discrete_distribution<size_t> dist(pesos.begin(), pesos.end());
            const RootCand& escolhido = filtrados[dist(rng)];
            best_move_root = escolhido.mov;
            std::cout << "info string Opening Variety: escolheu " << escolhido.mov.to_uci_string()
                << " (" << escolhido.score << " cp) entre " << filtrados.size()
                << " candidatos (melhor=" << top_sc << " cp)" << std::endl;
        }
    }

    bool lance_eh_legal = false;
    if (best_move_root.de != best_move_root.para) {
        for (int i = 0; i < lances_legais.contador; ++i) {
            if (best_move_root == lances_legais.lances[i]) {
                lance_eh_legal = true;
                break;
            }
        }
    }

    if (!lance_eh_legal) {
        EntradaTT e;
        if (tt.ler(tab.get_chave_zobrist(), e) && e.melhor_lance.de != e.melhor_lance.para) {
            for (int i = 0; i < lances_legais.contador; ++i) {
                if (e.melhor_lance == lances_legais.lances[i]) {
                    best_move_root = e.melhor_lance;
                    lance_eh_legal = true;
                    break;
                }
            }
        }
    }

    if (!lance_eh_legal && lances_legais.contador > 0) {
        best_move_root = lances_legais.lances[0];
    }

    node_limit = 0;

    std::cout << "bestmove " << best_move_root.to_uci_string() << std::endl;
}

int Busca::alphabeta(SearchWorker& w, Tabuleiro& tab, int profundidade, int alfa, int beta, int ply,
    bool cut_node, bool allow_null, Movimento excluded_move) {
    if (ply >= MAX_PLY_SAFE) return Avaliacao::avaliar(tab);

    if (node_limit > 0 && (w.nodes_local & 255) == 0 && w.nodes_local >= node_limit) {
        stop_flag->store(true, std::memory_order_relaxed);
        return 0;
    }

    if ((w.nodes_local & 4095) == 0) {
        if (w.nodes_local > w.nodes_flushed) {
            total_nodes.fetch_add(w.nodes_local - w.nodes_flushed, std::memory_order_relaxed);
            w.nodes_flushed = w.nodes_local;
        }
        if (w.id == 0) {
            verificar_parada();
            auto agora = std::chrono::steady_clock::now();
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(agora - tempo_inicio).count();
            if (ms > 1000 && ms - tempo_ultimo_reporte >= 1000 && ply == 0) {
                tempo_ultimo_reporte = ms;
                uint64_t nos_agora = total_nodes.load(std::memory_order_relaxed);
                long long nps_real = static_cast<long long>((nos_agora * 1000ULL) / static_cast<uint64_t>(ms + 1));
                std::cout << "info nodes " << nos_agora
                    << " nps " << nps_real
                    << " hashfull " << tt.get_hashfull()
                    << " time " << ms << std::endl;
            }
        }
    }
    if (stop_flag->load(std::memory_order_relaxed)) return 0;

    const bool in_singular = (excluded_move.de != excluded_move.para);

    w.pv_length[ply] = 0;
    if (!in_singular) {
        w.eval_stack[ply] = EVAL_NONE;
        w.double_extensions[ply] = (ply > 0) ? w.double_extensions[ply - 1] : 0;
        if (ply > 0) {
            if (is_draw(w, tab, ply)) return draw_value(tab);;
        }
    }

    Bitboard key = tab.get_chave_zobrist();
    if (!in_singular) {
        w.busca_stack[ply] = key;
    }

    bool em_xeque = esta_em_xeque(tab);
    if (!in_singular && em_xeque && ply < 2 * w.root_depth && ply < MAX_PLY_SAFE - 8) {
        profundidade++;
    }

    if (profundidade <= 0) return quiesce(w, tab, alfa, beta, ply);

    w.nodes_local++;

    bool is_pv = (beta - alfa > 1);

    EntradaTT tte_local;
    bool tt_hit = (!in_singular) && tt.ler(key, tte_local);
    Movimento tt_move = tt_hit ? tte_local.melhor_lance : Movimento();
    const bool tt_capture = (tt_move.de != tt_move.para) && (tt_move.peca_capturada != TipoPeca::NUM_TIPOS);
    if (tt_hit && !is_pv && ply > 0 && tte_local.profundidade >= profundidade) {
        int score_tt = score_from_tt(tte_local.pontuacao, ply);
        if (tte_local.flag == FlagTT::Exato) return score_tt;
        if (tte_local.flag == FlagTT::LimiteInferior && score_tt >= beta) return score_tt;
        if (tte_local.flag == FlagTT::LimiteSuperior && score_tt <= alfa) return score_tt;
    }

    // Internal Iterative Reductions (IIR)
    if (!in_singular && profundidade >= 4 && tt_move.de == tt_move.para && !em_xeque) {
        profundidade--;
    }

    int stat_eval = 0;
    int eval = 0;
    bool improving = false;

    if (!em_xeque) {
        stat_eval = Avaliacao::avaliar(tab);
        eval = stat_eval;
        if (!in_singular) w.eval_stack[ply] = stat_eval;
        if (ply >= 2 && w.eval_stack[ply - 2] != EVAL_NONE) {
            improving = (stat_eval > w.eval_stack[ply - 2]);
        }
        else if (ply >= 4 && w.eval_stack[ply - 4] != EVAL_NONE) {
            improving = (stat_eval > w.eval_stack[ply - 4]);
        }

        // Refina eval com o bound da TT (mantendo stat_eval puro para improving/futility)
        if (tt_hit) {
            int tt_sc = score_from_tt(tte_local.pontuacao, ply);
            if (std::abs(tt_sc) < MATE_IN_MAX_PLY) {
                if (tte_local.flag == FlagTT::Exato ||
                    (tte_local.flag == FlagTT::LimiteInferior && tt_sc > eval) ||
                    (tte_local.flag == FlagTT::LimiteSuperior && tt_sc < eval)) {
                    eval = tt_sc;
                }
            }
        }
    }

    if (!is_pv && !em_xeque && !in_singular && ply > 0) {
        // 1. RAZORING
        if (profundidade <= 2 && alfa < MATE_IN_MAX_PLY && alfa > -MATE_IN_MAX_PLY &&
            eval + 220 * profundidade <= alfa) {
            int r_score = quiesce(w, tab, alfa, beta, ply);
            if (stop_flag->load(std::memory_order_relaxed)) return 0;
            if (r_score <= alfa) return r_score;
        }

        // 2. REVERSE FUTILITY PRUNING
        int rfp_margin = std::max(60, 75 * profundidade - (improving ? 20 * profundidade : 0));
        if (profundidade <= 8 && beta < MATE_IN_MAX_PLY && beta > -MATE_IN_MAX_PLY &&
            eval - rfp_margin >= beta) {
            return beta;
        }

        // 3. NULL MOVE PRUNING (+ Verificacao em profundidade >= 12 contra zugzwang)
        if (allow_null && profundidade >= 3 && eval >= beta && tab.tem_pecas_nao_peao(tab.get_lado_a_jogar())) {
            int R = 3 + profundidade / 4 + std::min((eval - beta) / 200, 3);
            w.move_stack[ply] = Movimento();
            w.piece_stack[ply] = -1;
            w.to_stack[ply] = -1;
            tab.fazer_lance_nulo(w.st_stack[ply]);
            int score = -alphabeta(w, tab, profundidade - 1 - R, -beta, -beta + 1, ply + 1, !cut_node, false);
            tab.desfazer_lance_nulo(w.st_stack[ply]);

            if (stop_flag->load(std::memory_order_relaxed)) return 0;

            if (score >= beta) {
                if (score >= MATE_IN_MAX_PLY) score = beta;
                if (profundidade < 12) return score;

                int v_score = alphabeta(w, tab, profundidade - 1 - R, beta - 1, beta, ply, false, false);
                if (stop_flag->load(std::memory_order_relaxed)) return 0;
                if (v_score >= beta) return score;
            }
        }

        // 4. PROBCUT
        if (profundidade >= 5 && std::abs(beta) < MATE_IN_MAX_PLY && eval + 1100 >= beta + 180) {
            int pc_beta = beta + 180;
            if (!tt_hit || tte_local.profundidade < profundidade - 3 ||
                score_from_tt(tte_local.pontuacao, ply) >= pc_beta) {
                ListaMovimentosPilha pc_caps;
                GeradorMovimentos::gerar_capturas(tab, pc_caps);

                int pc_scores[MAX_LANCES_POR_POSICAO];
                for (int i = 0; i < pc_caps.contador; ++i) {
                    const Movimento& cmov = pc_caps.lances[i];
                    int vit = SEE_Local::valor_peca(cmov.peca_capturada);
                    int agr = SEE_Local::valor_peca(tipo_da_peca(tab.get_peca_em(cmov.de)));
                    pc_scores[i] = (vit * 10 - agr) +
                        (((cmov.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao) ? 9000 : 0);
                }

                for (int i = 0; i < pc_caps.contador; ++i) {
                    int best_i = i;
                    for (int j = i + 1; j < pc_caps.contador; ++j) {
                        if (pc_scores[j] > pc_scores[best_i]) best_i = j;
                    }
                    if (best_i != i) {
                        std::swap(pc_caps.lances[i], pc_caps.lances[best_i]);
                        std::swap(pc_scores[i], pc_scores[best_i]);
                    }

                    const Movimento& pm = pc_caps.lances[i];
                    if (SEE_Local::calcular(tab, pm) < pc_beta - eval) continue;

                    w.move_stack[ply] = pm;
                    w.piece_stack[ply] = peca_id_em(tab, pm.de);
                    w.to_stack[ply] = to_u8(pm.para);

                    w.st_stack[ply] = tab.fazer_movimento(pm);
                    tt.prefetch(tab.get_chave_zobrist());
                    int pc_score = -quiesce(w, tab, -pc_beta, -pc_beta + 1, ply + 1);
                    if (pc_score >= pc_beta && !stop_flag->load(std::memory_order_relaxed)) {
                        pc_score = -alphabeta(w, tab, profundidade - 4, -pc_beta, -pc_beta + 1, ply + 1, !cut_node, true);
                    }
                    tab.desfazer_movimento(pm, w.st_stack[ply]);

                    if (stop_flag->load(std::memory_order_relaxed)) return 0;

                    if (pc_score >= pc_beta) {
                        tt.salvar(key, profundidade - 3, score_to_tt(beta, ply), FlagTT::LimiteInferior, pm, ply);
                        return beta;
                    }
                }
            }
        }
    }

    Cor lado = tab.get_lado_a_jogar();
    Movimento prev_move = (ply > 0) ? w.move_stack[ply - 1] : Movimento();
    Movimento cm = (prev_move.de != prev_move.para)
        ? w.counter_moves[to_u8(lado_oposto(lado))][to_u8(prev_move.de)][to_u8(prev_move.para)]
        : Movimento();

    const int16_t(*ch1)[64] = (ply >= 1 && w.piece_stack[ply - 1] >= 0)
        ? w.cont_history[w.piece_stack[ply - 1]][w.to_stack[ply - 1]] : nullptr;
    const int16_t(*ch2)[64] = (ply >= 2 && w.piece_stack[ply - 2] >= 0)
        ? w.cont_history[w.piece_stack[ply - 2]][w.to_stack[ply - 2]] : nullptr;    

    MovePicker picker(tab, tt_move, excluded_move, w.killer_moves[ply][0], w.killer_moves[ply][1], cm,
        w.history_moves, ch1, ch2, w.cap_history);

    Movimento m;
    int moves_searched = 0;
    int best_score = -INFINITO_LOCAL;
    Movimento best_move = Movimento();
    FlagTT tt_flag = FlagTT::LimiteSuperior;
    bool pruned_any = false;

    Movimento quiets_searched[MAX_LANCES_POR_POSICAO];
    int quiets_pieces[MAX_LANCES_POR_POSICAO];
    int quiets_count = 0;

    Movimento captures_searched[MAX_LANCES_POR_POSICAO];
    int captures_pieces[MAX_LANCES_POR_POSICAO];
    int captures_count = 0;

    while (true) {
        bool is_bad_capture = false;
        int move_see = 0;
        m = picker.next(is_bad_capture, move_see);
        if (m.de == m.para) break;
        if (in_singular && m == excluded_move) continue;

        bool is_capture = (m.peca_capturada != TipoPeca::NUM_TIPOS);
        bool is_promotion = ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao);
        bool is_quiet = !is_capture && !is_promotion;

        int p_mov = peca_id_em(tab, m.de);
        int hist_score = 0;
        if (is_quiet) {
            Bitboard ameacas = picker.get_ameacas();
            int oa = static_cast<int>((ameacas >> to_u8(m.de)) & 1ULL);
            int da = static_cast<int>((ameacas >> to_u8(m.para)) & 1ULL);
            hist_score = w.history_moves[to_u8(lado)][to_u8(m.de)][to_u8(m.para)][oa][da];
            if (ch1) hist_score += ch1[p_mov][to_u8(m.para)];
            if (ch2) hist_score += ch2[p_mov][to_u8(m.para)];
        }

        if (!is_pv && !em_xeque && !in_singular && moves_searched > 0) {
            if (is_quiet && profundidade <= 6) {
                int lmp_threshold = improving
                    ? (4 + profundidade * profundidade)
                    : (3 + (profundidade * profundidade) / 2);
                bool podar_lmp = (moves_searched >= lmp_threshold);
                bool podar_hist = (profundidade <= 5 && hist_score < -2500 * profundidade);
                bool podar_fut = false;
                if (alfa < MATE_IN_MAX_PLY && alfa > -MATE_IN_MAX_PLY) {
                    int fut_margin = (improving ? 120 : 85) * profundidade;
                    podar_fut = (stat_eval + fut_margin <= alfa);
                }

                if (podar_lmp || podar_hist || podar_fut) {
                    if (!lance_da_xeque(tab, m)) {
                        pruned_any = true;
                        continue;
                    }
                }
                else if (profundidade <= 5 && SEE_Local::calcular(tab, m) < -65 * profundidade && !lance_da_xeque(tab, m)) {
                    pruned_any = true;
                    continue;
                }
            }
            else if (is_bad_capture && profundidade <= 4 && !is_promotion) {
                if (move_see < -65 * profundidade * profundidade && !lance_da_xeque(tab, m)) {
                    pruned_any = true;
                    continue;
                }
            }
        }

        // SINGULAR EXTENSION & MULTI-CUT no tt_move
        int extension = 0;
        if (!in_singular && ply > 0 && profundidade >= 7 && tt_hit && m == tt_move &&
            tte_local.profundidade >= profundidade - 3 &&
            tte_local.flag != FlagTT::LimiteSuperior) {
            int score_tt = score_from_tt(tte_local.pontuacao, ply);
            if (std::abs(score_tt) < MATE_IN_MAX_PLY) {
                int singular_beta = score_tt - 2 * profundidade;
                int singular_depth = (profundidade - 1) / 2;

                int se_score = alphabeta(w, tab, singular_depth, singular_beta - 1, singular_beta,
                    ply, cut_node, false, m);
                if (stop_flag->load(std::memory_order_relaxed)) return 0;

                if (se_score < singular_beta) {
                    if (ply < MAX_PLY_SAFE - 10) {
                        extension = 1;
                        if (!is_pv && se_score < singular_beta - 25 && w.double_extensions[ply] < 6) {
                            extension = 2;
                            w.double_extensions[ply]++;
                        }
                    }
                }
                else if (singular_beta >= beta) {
                    return singular_beta;
                }
                else if (score_tt >= beta) {
                    extension = -1;
                }
            }
        }

        w.move_stack[ply] = m;
        w.piece_stack[ply] = p_mov;
        w.to_stack[ply] = to_u8(m.para);

        w.st_stack[ply] = tab.fazer_movimento(m);
        tt.prefetch(tab.get_chave_zobrist());
        moves_searched++;

        if (is_quiet && quiets_count < MAX_LANCES_POR_POSICAO) {
            quiets_pieces[quiets_count] = p_mov;
            quiets_searched[quiets_count++] = m;
        }
        else if (is_capture && captures_count < MAX_LANCES_POR_POSICAO) {
            captures_pieces[captures_count] = p_mov;
            captures_searched[captures_count++] = m;
        }

        int new_depth = profundidade - 1 + extension;
        int score;

        if (moves_searched == 1) {
            score = -alphabeta(w, tab, new_depth, -beta, -alfa, ply + 1, is_pv ? false : !cut_node, true);
        }
        else {
            int reducao = 0;
            if (profundidade >= 3 && moves_searched > 2 && (is_quiet || is_bad_capture) && !em_xeque) {
                int d_idx = std::min(63, profundidade);
                int m_idx = is_quiet ? std::min(63, moves_searched) : std::min(63, std::max(1, captures_count));
                reducao = LMR_TABLE[d_idx][m_idx];

                if (!is_pv) reducao++;
                if (cut_node) reducao++;
                if (!improving) reducao++;
                if (tt_capture) reducao++;

                if (m == w.killer_moves[ply][0] || m == w.killer_moves[ply][1] || m == cm) reducao--;
                if (esta_em_xeque(tab)) reducao--;

                if (is_quiet) {
                    reducao -= hist_score / 8192;
                }

                reducao = std::clamp(reducao, 0, new_depth - 1);
                if (reducao < 0) reducao = 0;
            }

            score = -alphabeta(w, tab, new_depth - reducao, -(alfa + 1), -alfa, ply + 1, true, true);

            if (score > alfa && reducao > 0) {
                int research_depth = new_depth;
                if (score > best_score + 55 + 2 * new_depth && ply < MAX_PLY_SAFE - 10) {
                    research_depth++;
                }
                score = -alphabeta(w, tab, research_depth, -(alfa + 1), -alfa, ply + 1, !cut_node, true);
            }

            if (score > alfa && score < beta) {
                score = -alphabeta(w, tab, new_depth, -beta, -alfa, ply + 1, false, true);
            }
        }

        tab.desfazer_movimento(m, w.st_stack[ply]);
        if (stop_flag->load(std::memory_order_relaxed)) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;

            if (score > alfa) {
                alfa = score;
                tt_flag = FlagTT::Exato;

                if (is_pv) {
                    w.pv_table[ply][0] = m;
                    int lances_a_copiar = 0;
                    if (ply + 1 < MAX_PLY_SAFE) {
                        lances_a_copiar = w.pv_length[ply + 1];
                        if (lances_a_copiar >= MAX_PLY_SAFE - ply) {
                            lances_a_copiar = MAX_PLY_SAFE - ply - 1;
                        }
                        for (int j = 0; j < lances_a_copiar; ++j) {
                            w.pv_table[ply][j + 1] = w.pv_table[ply + 1][j];
                        }
                    }
                    w.pv_length[ply] = lances_a_copiar + 1;
                }

                if (score >= beta) {
                    tt_flag = FlagTT::LimiteInferior;
                    int bonus = std::min(300 * profundidade - 250, 2000);

                    if (is_quiet) {
                        Bitboard ameacas = picker.get_ameacas();
                        if (!in_singular) {
                            if (w.killer_moves[ply][0] != m) {
                                w.killer_moves[ply][1] = w.killer_moves[ply][0];
                                w.killer_moves[ply][0] = m;
                            }

                            if (prev_move.de != prev_move.para) {
                                w.counter_moves[to_u8(lado_oposto(lado))][to_u8(prev_move.de)][to_u8(prev_move.para)] = m;
                            }
                        }

                        int m_oa = static_cast<int>((ameacas >> to_u8(m.de)) & 1ULL);
                        int m_da = static_cast<int>((ameacas >> to_u8(m.para)) & 1ULL);
                        atualizar_hist_i16(w.history_moves[to_u8(lado)][to_u8(m.de)][to_u8(m.para)][m_oa][m_da], bonus);

                        if (ply >= 1 && w.piece_stack[ply - 1] >= 0) {
                            atualizar_hist_i16(w.cont_history[w.piece_stack[ply - 1]][w.to_stack[ply - 1]][p_mov][to_u8(m.para)], bonus);
                        }
                        if (ply >= 2 && w.piece_stack[ply - 2] >= 0) {
                            atualizar_hist_i16(w.cont_history[w.piece_stack[ply - 2]][w.to_stack[ply - 2]][p_mov][to_u8(m.para)], bonus);
                        }

                        int malus = -bonus;
                        for (int i = 0; i < quiets_count - 1; ++i) {
                            const Movimento& qm = quiets_searched[i];
                            int qp = quiets_pieces[i];

                            int q_oa = static_cast<int>((ameacas >> to_u8(qm.de)) & 1ULL);
                            int q_da = static_cast<int>((ameacas >> to_u8(qm.para)) & 1ULL);
                            atualizar_hist_i16(w.history_moves[to_u8(lado)][to_u8(qm.de)][to_u8(qm.para)][q_oa][q_da], malus);

                            if (ply >= 1 && w.piece_stack[ply - 1] >= 0) {
                                atualizar_hist_i16(w.cont_history[w.piece_stack[ply - 1]][w.to_stack[ply - 1]][qp][to_u8(qm.para)], malus);
                            }
                            if (ply >= 2 && w.piece_stack[ply - 2] >= 0) {
                                atualizar_hist_i16(w.cont_history[w.piece_stack[ply - 2]][w.to_stack[ply - 2]][qp][to_u8(qm.para)], malus);
                            }
                        }
                    }
                    else if (is_capture) {
                        atualizar_hist_i32(w.cap_history[p_mov][to_u8(m.para)][to_u8(m.peca_capturada)], bonus);
                        int cap_malus = -bonus;
                        for (int i = 0; i < captures_count - 1; ++i) {
                            const Movimento& cmov = captures_searched[i];
                            int cp = captures_pieces[i];
                            atualizar_hist_i32(w.cap_history[cp][to_u8(cmov.para)][to_u8(cmov.peca_capturada)], cap_malus);
                        }
                    }

                    if (!in_singular) {
                        tt.salvar(key, profundidade, score_to_tt(score, ply), FlagTT::LimiteInferior, m, ply);
                    }
                    return score;
                }
            }
        }
    }

    if (moves_searched == 0) {
        if (in_singular) return alfa;
        return em_xeque ? (-VALOR_MATE + ply) : draw_value(tab);
    }

    int out_score = (tt_flag == FlagTT::LimiteSuperior && pruned_any) ? alfa : best_score;
    if (!in_singular) {
        tt.salvar(key, profundidade, score_to_tt(out_score, ply), tt_flag, best_move, ply);
    }
    return out_score;
}

int Busca::quiesce(SearchWorker& w, Tabuleiro& tab, int alfa, int beta, int ply) {
    w.qsearch_chamadas_local++;
    if (ply >= MAX_PLY_SAFE) {
        w.qsearch_estouros_local++;
        if (esta_em_xeque(tab)) return -VALOR_MATE + ply;
        return Avaliacao::avaliar(tab);
    }

    if (node_limit > 0 && (w.nodes_local & 255) == 0 && w.nodes_local >= node_limit) {
        stop_flag->store(true, std::memory_order_relaxed);
        return 0;
    }

    if ((w.nodes_local & 2047) == 0 && w.id == 0) verificar_parada();
    if (stop_flag->load(std::memory_order_relaxed)) return 0;
    w.nodes_local++;

    bool is_pv = (beta - alfa > 1);
    Bitboard key = tab.get_chave_zobrist();

    EntradaTT tte_local;
    bool tt_hit = tt.ler(key, tte_local);
    Movimento tt_move = tt_hit ? tte_local.melhor_lance : Movimento();
    if (tt_hit && !is_pv) {
        int score_tt = score_from_tt(tte_local.pontuacao, ply);
        if (tte_local.flag == FlagTT::Exato) return score_tt;
        if (tte_local.flag == FlagTT::LimiteInferior && score_tt >= beta) return score_tt;
        if (tte_local.flag == FlagTT::LimiteSuperior && score_tt <= alfa) return score_tt;
    }

    bool em_xeque = esta_em_xeque(tab);
    int alfa_inicial = alfa;
    int stand_pat = 0;
    int best_score = -INFINITO_LOCAL;

    if (!em_xeque) {
        stand_pat = Avaliacao::avaliar(tab);
        if (stand_pat >= beta) return stand_pat;
        if (stand_pat > alfa) alfa = stand_pat;
        best_score = stand_pat;

        constexpr Bitboard RANK_7_W = 0x00FF000000000000ULL;
        constexpr Bitboard RANK_2_B = 0x000000000000FF00ULL;
        Cor us = tab.get_lado_a_jogar();
        Bitboard promo_pawns = tab.get_pecas(us, TipoPeca::Peao) & (us == Cor::Branco ? RANK_7_W : RANK_2_B);
        if (!promo_pawns && stand_pat + 1050 < alfa) return alfa;
    }

    
    MovePicker picker(tab, em_xeque, tt_move, w.history_moves, w.cap_history);
    Movimento m;
    Movimento best_move = Movimento();
    int moves_searched = 0;
    bool pruned_any = false;

    while (true) {
        bool dummy_bad = false;
        int dummy_see = 0;
        m = picker.next(dummy_bad, dummy_see);
        if (m.de == m.para) break;

        bool is_promo = ((m.flag & MovimentoFlag::Promocao) == MovimentoFlag::Promocao);
        if (!em_xeque) {
            if (!is_promo && stand_pat + SEE_Local::valor_peca(m.peca_capturada) + 250 <= alfa && !lance_da_xeque(tab, m)) {
                pruned_any = true;
                continue;
            }
            const bool precisa_see = is_promo ||
                (SEE_Local::valor_peca(tipo_da_peca(tab.get_peca_em(m.de))) > SEE_Local::valor_peca(m.peca_capturada));
            if (precisa_see && SEE_Local::calcular(tab, m) < 0) {
                pruned_any = true;
                continue;
            }
        }

        w.st_stack[ply] = tab.fazer_movimento(m);
        tt.prefetch(tab.get_chave_zobrist());
        moves_searched++;

        int score = -quiesce(w, tab, -beta, -alfa, ply + 1);
        tab.desfazer_movimento(m, w.st_stack[ply]);
        if (stop_flag->load(std::memory_order_relaxed)) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;
            if (score >= beta) {
                tt.salvar(key, 0, score_to_tt(score, ply), FlagTT::LimiteInferior, m, ply);
                return score;
            }
            if (score > alfa) {
                alfa = score;
            }
        }
    }

    if (em_xeque && moves_searched == 0) {
        return -VALOR_MATE + ply;
    }

    FlagTT q_flag = (alfa > alfa_inicial) ? FlagTT::Exato : FlagTT::LimiteSuperior;
    int out_score = (q_flag == FlagTT::LimiteSuperior && pruned_any) ? alfa : best_score;
    tt.salvar(key, 0, score_to_tt(out_score, ply), q_flag, best_move, ply);
    return out_score;
}

bool Busca::verificar_parada() {
    if (busca_infinita) return false;
    auto agora = std::chrono::steady_clock::now();
    long long decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(agora - tempo_inicio).count();
    if (decorrido >= tempo_limite_ms) {
        stop_flag->store(true, std::memory_order_relaxed);
    }
    return stop_flag->load(std::memory_order_relaxed);
}

bool Busca::is_draw(const SearchWorker& w, const Tabuleiro& tab, int ply) const {
    if (tab.get_contador_regra50() >= 100) return true;
    if (tab.tem_material_insuficiente()) return true;

    Bitboard key = tab.get_chave_zobrist();

    for (int i = ply - 2; i >= 0; i -= 2) {
        if (w.busca_stack[i] == key) return true;
    }

    if (ptr_historico && !ptr_historico->empty()) {
        int hist_size = static_cast<int>(ptr_historico->size());
        int start = std::max(0, hist_size - 1 - static_cast<int>(tab.get_contador_regra50()));
        int first = hist_size - 1 - ((ply & 1) ? 1 : 2);
        int reps_antes = 0;
        for (int i = first; i >= start; i -= 2) {
            if ((*ptr_historico)[i] == key) {
                if (++reps_antes >= 2) return true;
            }
        }
    }

    return false;
}

int Busca::extrair_pv_da_tt(SearchWorker& w, const Tabuleiro& tab, int profundidade) {
    Tabuleiro tmp = tab;
    int count = 0;
    Bitboard chaves_pv[MAX_PROFUNDIDADE_BUSCA];

    while (count < profundidade && count < MAX_PLY_SAFE) {
        Bitboard k = tmp.get_chave_zobrist();
        bool repetiu = false;
        for (int i = 0; i < count; ++i) {
            if (chaves_pv[i] == k) { repetiu = true; break; }
        }
        if (repetiu) break;

        EntradaTT e;
        if (!tt.ler(k, e) || e.melhor_lance.de == e.melhor_lance.para) break;

        ListaMovimentosPilha legais;
        GeradorMovimentos::gerar_movimentos(tmp, legais);
        bool legal = false;
        for (int i = 0; i < legais.contador; ++i) {
            if (e.melhor_lance == legais.lances[i]) { legal = true; break; }
        }
        if (!legal) break;

        chaves_pv[count] = k;
        w.pv_table[0][count] = e.melhor_lance;
        tmp.fazer_movimento(e.melhor_lance);
        count++;
    }

    return count;
}

Movimento Busca::obter_lance_tuning(Tabuleiro& tab, int profundidade_max) {
    if (workers.empty()) set_threads(1);
    std::atomic<bool> flag_dummy(false);
    this->stop_flag = &flag_dummy;
    this->busca_infinita = true;
    this->tempo_inicio = std::chrono::steady_clock::now();
    total_nodes.store(0, std::memory_order_relaxed);

    tt.nova_busca();
    SearchWorker& w0 = *workers[0];
    w0.limpar_busca();

    w0.root_depth = std::max(1, profundidade_max);

    if (profundidade_max <= 0) {
        alphabeta(w0, tab, 0, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
    }
    else {
        alphabeta(w0, tab, profundidade_max, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
    }

    Movimento melhor = Movimento();
    if (w0.pv_length[0] > 0) {
        melhor = w0.pv_table[0][0];
    }
    else {
        EntradaTT e;
        if (tt.ler(tab.get_chave_zobrist(), e) && e.melhor_lance.de != e.melhor_lance.para) {
            melhor = e.melhor_lance;
        }
    }

    if (melhor.de == melhor.para) {
        ListaMovimentosPilha l;
        GeradorMovimentos::gerar_movimentos(tab, l);
        if (l.contador > 0) melhor = l.lances[0];
    }

    this->stop_flag = nullptr;
    return melhor;
}

Movimento Busca::buscar_datagen(Tabuleiro& tab, uint64_t max_nodes,
    const std::vector<Bitboard>& historico, int& out_score, int max_depth) {
    if (workers.empty()) set_threads(1);

    std::atomic<bool> local_stop(false);
    stop_flag = &local_stop;
    ptr_historico = &historico;
    busca_infinita = true;
    tempo_soft_ms = 0;
    tempo_limite_ms = 0;
    tempo_inicio = std::chrono::steady_clock::now();
    total_nodes.store(0, std::memory_order_relaxed);

    contempt_atual = 0;

    tt.nova_busca();
    SearchWorker& w0 = *workers[0];
    w0.envelhecer_historicos();
    w0.limpar_busca();

    Movimento best_move = Movimento();
    int best_score = 0;

    for (int depth = 1; depth <= max_depth; ++depth) {
        w0.root_depth = depth;
        node_limit = (depth == 1) ? 0ULL : max_nodes;
        int sc = 0;
        if (depth < 6) {
            sc = alphabeta(w0, tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
        }
        else {
            int delta = 30;
            int alpha = std::max(-INFINITO_LOCAL, best_score - delta);
            int beta = std::min(INFINITO_LOCAL, best_score + delta);
            while (true) {
                sc = alphabeta(w0, tab, depth, alpha, beta, 0, false, true);
                if (local_stop.load(std::memory_order_relaxed)) break;

                if (sc <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(-INFINITO_LOCAL, alpha - delta);
                    delta += delta;
                }
                else if (sc >= beta) {
                    beta = std::min(INFINITO_LOCAL, beta + delta);
                    delta += delta;
                }
                else {
                    break;
                }
                if (delta > 300) {
                    sc = alphabeta(w0, tab, depth, -INFINITO_LOCAL, INFINITO_LOCAL, 0, false, true);
                    break;
                }
            }
        }

        if (local_stop.load(std::memory_order_relaxed)) break;

        best_score = sc;
        if (w0.pv_length[0] > 0) {
            best_move = w0.pv_table[0][0];
        }
        else {
            EntradaTT e;
            if (tt.ler(tab.get_chave_zobrist(), e) && e.melhor_lance.de != e.melhor_lance.para) {
                best_move = e.melhor_lance;
            }
        }

        if (std::abs(best_score) > MATE_IN_MAX_PLY) break;
        if (w0.nodes_local >= (max_nodes * 3) / 4) break;
    }

    if (best_move.de == best_move.para) {
        ListaMovimentosPilha l;
        GeradorMovimentos::gerar_movimentos(tab, l);
        if (l.contador > 0) best_move = l.lances[0];
    }

    node_limit = 0;
    stop_flag = nullptr;
    ptr_historico = nullptr;
    out_score = best_score;
    return best_move;
}