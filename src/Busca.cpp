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

// =========================================================
// 1. CONSTANTES E TABELAS
// =========================================================

constexpr int VALOR_MATE = 30000;
constexpr int MAX_PLY_SAFE = (MAX_PROFUNDIDADE_BUSCA < 96) ? MAX_PROFUNDIDADE_BUSCA : 96;
constexpr int MATE_IN_MAX_PLY = VALOR_MATE - MAX_PROFUNDIDADE_BUSCA;
constexpr int INFINITO_LOCAL = 32000;
constexpr int EVAL_NONE = -32001;

constexpr int CORR_SIZE = 16384;
constexpr uint64_t CORR_MASK = CORR_SIZE - 1;

const int VALOR_PECA_SEE[6] = { 100, 320, 330, 500, 900, 20000 };

static int LMR_TABLE[64][64];

static void init_lmr_table() {
    static bool inicializada = false;
    if (inicializada) return;
    for (int d = 1; d < 64; ++d) {
        for (int m = 1; m < 64; ++m) {
            LMR_TABLE[d][m] = static_cast<int>(0.75 + std::log(d) * std::log(m) / 2.25);
        }
    }
    inicializada = true;
}

struct SearchWorker {
    int id = 0;
    uint64_t nodes_local = 0;
    uint64_t nodes_flushed = 0;

    Bitboard busca_stack[MAX_PROFUNDIDADE_BUSCA]{};
    int eval_stack[MAX_PROFUNDIDADE_BUSCA]{};
    Movimento move_stack[MAX_PROFUNDIDADE_BUSCA]{};
    int piece_stack[MAX_PROFUNDIDADE_BUSCA]{};
    int to_stack[MAX_PROFUNDIDADE_BUSCA]{};
    EstadoTabuleiro st_stack[MAX_PROFUNDIDADE_BUSCA]{};

    Movimento killer_moves[MAX_PROFUNDIDADE_BUSCA][2]{};
    Movimento counter_moves[2][64][64]{};
    int history_moves[2][64][64]{};
    int16_t cont_history[12][64][12][64]{};
    int cap_history[12][64][6]{};

    int16_t pawn_corr[2][CORR_SIZE]{};
    int16_t wnp_corr[2][CORR_SIZE]{};
    int16_t bnp_corr[2][CORR_SIZE]{};

    Movimento pv_table[MAX_PROFUNDIDADE_BUSCA][MAX_PROFUNDIDADE_BUSCA]{};
    int pv_length[MAX_PROFUNDIDADE_BUSCA]{};

    void limpar_tudo() {
        std::memset(history_moves, 0, sizeof(history_moves));
        std::memset(cont_history, 0, sizeof(cont_history));
        std::memset(cap_history, 0, sizeof(cap_history));
        std::memset(pawn_corr, 0, sizeof(pawn_corr));
        std::memset(wnp_corr, 0, sizeof(wnp_corr));
        std::memset(bnp_corr, 0, sizeof(bnp_corr));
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
        nodes_local = 0;
        nodes_flushed = 0;
        for (int i = 0; i < MAX_PROFUNDIDADE_BUSCA; ++i) {
            killer_moves[i][0] = killer_moves[i][1] = Movimento();
            move_stack[i] = Movimento();
            piece_stack[i] = -1;
            to_stack[i] = -1;
            eval_stack[i] = EVAL_NONE;
            pv_length[i] = 0;
        }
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

static inline uint64_t hash_bb_rapido(uint64_t x, uint64_t y) {
    uint64_t h = x * 0x9E3779B97F4A7C15ULL ^ (y * 0xBF58476D1CE4E5B9ULL);
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27;
    return h;
}

static inline void obter_indices_corr(const Tabuleiro& tab, size_t& p_idx, size_t& w_idx, size_t& b_idx) {
    uint64_t wp = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
    uint64_t bp = tab.get_pecas(Cor::Preto, TipoPeca::Peao);
    uint64_t wnp = tab.get_pecas_por_cor(Cor::Branco) ^ wp;
    uint64_t bnp = tab.get_pecas_por_cor(Cor::Preto) ^ bp;

    p_idx = static_cast<size_t>(hash_bb_rapido(wp, bp) & CORR_MASK);
    w_idx = static_cast<size_t>(hash_bb_rapido(wnp, 0x517CC1B727220A95ULL) & CORR_MASK);
    b_idx = static_cast<size_t>(hash_bb_rapido(bnp, 0x94D049BB133111EBULL) & CORR_MASK);
}

static inline int corrigir_eval(const SearchWorker& w, const Tabuleiro& tab, int raw_eval) {
    if (std::abs(raw_eval) >= MATE_IN_MAX_PLY) return raw_eval;
    int us = to_u8(tab.get_lado_a_jogar());
    size_t p_idx, w_idx, b_idx;
    obter_indices_corr(tab, p_idx, w_idx, b_idx);

    int corr = (static_cast<int>(w.pawn_corr[us][p_idx])
        + static_cast<int>(w.wnp_corr[us][w_idx])
        + static_cast<int>(w.bnp_corr[us][b_idx])) / 256;
    corr = std::clamp(corr, -120, 120);
    return std::clamp(raw_eval + corr, -MATE_IN_MAX_PLY + 1, MATE_IN_MAX_PLY - 1);
}

static inline void atualizar_corrhist(SearchWorker& w, const Tabuleiro& tab, int depth, int err) {
    int us = to_u8(tab.get_lado_a_jogar());
    size_t p_idx, w_idx, b_idx;
    obter_indices_corr(tab, p_idx, w_idx, b_idx);

    int weight = std::min(depth * depth + 2 * depth, 128);
    int clamped_err = std::clamp(err, -128, 128);
    auto upd = [&](int16_t& entry) {
        int v = static_cast<int>(entry);
        v += (clamped_err * weight) / 8 - (v * weight) / 2048;
        entry = static_cast<int16_t>(std::clamp(v, -10240, 10240));
        };

    upd(w.pawn_corr[us][p_idx]);
    upd(w.wnp_corr[us][w_idx]);
    upd(w.bnp_corr[us][b_idx]);
}

static inline bool esta_em_xeque(const Tabuleiro& tab) {
    return tab.casa_esta_atacada(
        tab.get_casa_rei(tab.get_lado_a_jogar()),
        lado_oposto(tab.get_lado_a_jogar())
    );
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
        if (mov.peca_capturada == TipoPeca::NUM_TIPOS && !is_promo) return 0;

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
        const int history[2][64][64],
        const int16_t(*ch1)[64], const int16_t(*ch2)[64],
        const int cap_hist[12][64][6])
        : tab_ref(tab), tt_move(tt_mov), excluded_move(excl_mov),
        killer1(k1), killer2(k2), counter_move(cm),
        history_ref(history), ch1_ref(ch1), ch2_ref(ch2), cap_hist_ref(cap_hist),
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
        const int history[2][64][64], const int cap_hist[12][64][6])
        : tab_ref(tab), tt_move(tt_mov), excluded_move(),
        history_ref(history), ch1_ref(nullptr), ch2_ref(nullptr), cap_hist_ref(cap_hist),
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

private:
    const Tabuleiro& tab_ref;
    Movimento tt_move;
    Movimento excluded_move;
    Movimento killer1;
    Movimento killer2;
    Movimento counter_move;
    const int (*history_ref)[64][64];
    const int16_t(*ch1_ref)[64];
    const int16_t(*ch2_ref)[64];
    const int (*cap_hist_ref)[64][6];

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
        const int (*hist_lado)[64] = history_ref[to_u8(lado)];

        int write_idx = 0;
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

    int calcular_score(const Movimento& m, const int hist_lado[64][64], uint8_t& out_tag) const {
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
        int h = hist_lado[to_u8(m.de)][to_u8(m.para)];
        if (ch1_ref) h += ch1_ref[p_id][to_u8(m.para)];
        if (ch2_ref) h += ch2_ref[p_id][to_u8(m.para)];
        return h;
    }

    int calcular_score_quiesce(const Movimento& m, const int hist_lado[64][64]) const {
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
            return hist_lado[to_u8(m.de)][to_u8(m.para)];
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
}

void Busca::procurar_melhor_lance(Tabuleiro& tab, int profundidade_max, int tempo_alvo_ms,
    std::atomic<bool>& parar, const std::vector<Bitboard>& historico, int tempo_hard_ms) {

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

    tt.nova_busca();

    SearchWorker& w0 = *workers[0];
    w0.limpar_busca();

    std::vector<std::thread> helper_threads;
    const int num_workers = static_cast<int>(workers.size());
    if (num_workers > 1) {
        helper_threads.reserve(num_workers - 1);
        for (int i = 1; i < num_workers; ++i) {
            helper_threads.emplace_back(&Busca::executar_worker_auxiliar, this, i, tab, profundidade_max);
        }
    }

    Movimento best_move_root = Movimento();
    int ultimo_score_completo = 0;

    for (int depth = 1; depth <= profundidade_max; ++depth) {
        int score = 0;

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

        Movimento novo_best = Movimento();
        if (w0.pv_length[0] > 0) {
            novo_best = w0.pv_table[0][0];
        }
        else {
            EntradaTT e;
            if (tt.ler(tab.get_chave_zobrist(), e) && e.melhor_lance.de != e.melhor_lance.para) {
                novo_best = e.melhor_lance;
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
            long long limite_suave;
            if (tempo_soft_ms >= tempo_limite_ms) {
                limite_suave = tempo_soft_ms;
            }
            else {
                limite_suave = instavel ? (tempo_soft_ms * 125LL / 100LL) : (tempo_soft_ms * 60LL / 100LL);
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

    ListaMovimentosPilha lances_legais;
    GeradorMovimentos::gerar_movimentos(tab, lances_legais);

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

    std::cout << "bestmove " << best_move_root.to_uci_string() << std::endl;
}

int Busca::alphabeta(SearchWorker& w, Tabuleiro& tab, int profundidade, int alfa, int beta, int ply,
    bool cut_node, bool allow_null, Movimento excluded_move) {
    if (ply >= MAX_PLY_SAFE) {
        return corrigir_eval(w, tab, Avaliacao::avaliar(tab));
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
        if (ply > 0) {
            if (is_draw(w, tab, ply)) return 0;
        }
    }

    Bitboard key = tab.get_chave_zobrist();
    if (!in_singular) {
        w.busca_stack[ply] = key;
    }

    bool em_xeque = esta_em_xeque(tab);
    if (!in_singular && em_xeque && ply < MAX_PLY_SAFE - 8) profundidade++;

    if (profundidade <= 0) return quiesce(w, tab, alfa, beta, ply);

    w.nodes_local++;

    bool is_pv = (beta - alfa > 1);

    EntradaTT tte_local;
    bool tt_hit = (!in_singular) && tt.ler(key, tte_local);
    Movimento tt_move = tt_hit ? tte_local.melhor_lance : Movimento();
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
    bool improving = false;

    if (!em_xeque) {
        int raw_eval = Avaliacao::avaliar(tab);
        stat_eval = corrigir_eval(w, tab, raw_eval);
        if (!in_singular) w.eval_stack[ply] = stat_eval;
        if (ply >= 2 && w.eval_stack[ply - 2] != EVAL_NONE) {
            improving = (stat_eval > w.eval_stack[ply - 2]);
        }
        else if (ply >= 4 && w.eval_stack[ply - 4] != EVAL_NONE) {
            improving = (stat_eval > w.eval_stack[ply - 4]);
        }
    }

    if (!is_pv && !em_xeque && !in_singular && ply > 0) {
        // 1. RAZORING
        if (profundidade <= 2 && alfa < MATE_IN_MAX_PLY && alfa > -MATE_IN_MAX_PLY &&
            stat_eval + 220 * profundidade <= alfa) {
            int r_score = quiesce(w, tab, alfa, beta, ply);
            if (stop_flag->load(std::memory_order_relaxed)) return 0;
            if (r_score <= alfa) return r_score;
        }

        // 2. REVERSE FUTILITY PRUNING
        int rfp_margin = std::max(70, 85 * profundidade - (improving ? 0 : 20 * profundidade));
        if (profundidade <= 6 && beta < MATE_IN_MAX_PLY && beta > -MATE_IN_MAX_PLY &&
            stat_eval - rfp_margin >= beta) {
            return beta;
        }

        // 3. NULL MOVE PRUNING
        if (allow_null && profundidade >= 3 && stat_eval >= beta && tab.tem_pecas_nao_peao(tab.get_lado_a_jogar())) {
            int R = 3 + profundidade / 4 + std::min((stat_eval - beta) / 200, 3);
            w.move_stack[ply] = Movimento();
            w.piece_stack[ply] = -1;
            w.to_stack[ply] = -1;
            tab.fazer_lance_nulo(w.st_stack[ply]);
            int score = -alphabeta(w, tab, profundidade - 1 - R, -beta, -beta + 1, ply + 1, !cut_node, false);
            tab.desfazer_lance_nulo(w.st_stack[ply]);

            if (stop_flag->load(std::memory_order_relaxed)) return 0;

            if (score >= beta) {
                return (score >= MATE_IN_MAX_PLY) ? beta : score;
            }
        }

        // 4. PROBCUT
        if (profundidade >= 5 && std::abs(beta) < MATE_IN_MAX_PLY) {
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
                    if (SEE_Local::calcular(tab, pm) < pc_beta - stat_eval) continue;

                    w.move_stack[ply] = pm;
                    w.piece_stack[ply] = peca_id_em(tab, pm.de);
                    w.to_stack[ply] = to_u8(pm.para);

                    w.st_stack[ply] = tab.fazer_movimento(pm);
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
            hist_score = w.history_moves[to_u8(lado)][to_u8(m.de)][to_u8(m.para)];
            if (ch1) hist_score += ch1[p_mov][to_u8(m.para)];
            if (ch2) hist_score += ch2[p_mov][to_u8(m.para)];
        }

        if (!is_pv && !em_xeque && !in_singular && moves_searched > 0) {
            if (is_quiet && profundidade <= 4) {
                bool da_xeque = lance_da_xeque(tab, m);

                int lmp_threshold = improving ? (4 + 2 * profundidade * profundidade) : (3 + profundidade * profundidade);
                if (moves_searched >= lmp_threshold && !da_xeque) {
                    pruned_any = true;
                    continue;
                }

                if (profundidade <= 3 && hist_score < -2500 * profundidade && !da_xeque) {
                    pruned_any = true;
                    continue;
                }

                if (alfa < MATE_IN_MAX_PLY && alfa > -MATE_IN_MAX_PLY) {
                    int fut_margin = (improving ? 130 : 95) * profundidade;
                    if (stat_eval + fut_margin <= alfa && !da_xeque) {
                        pruned_any = true;
                        continue;
                    }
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
                    if (ply < MAX_PLY_SAFE - 10) extension = 1;
                }
                else if (singular_beta >= beta) {
                    return beta;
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
                int m_idx = std::min(63, moves_searched);
                reducao = LMR_TABLE[d_idx][m_idx];

                if (!is_pv) reducao++;
                if (cut_node) reducao++;
                if (!improving) reducao++;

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
                score = -alphabeta(w, tab, new_depth, -(alfa + 1), -alfa, ply + 1, !cut_node, true);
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
                    int bonus = std::min(profundidade * profundidade, 400);

                    if (is_quiet) {
                        if (w.killer_moves[ply][0] != m) {
                            w.killer_moves[ply][1] = w.killer_moves[ply][0];
                            w.killer_moves[ply][0] = m;
                        }

                        if (prev_move.de != prev_move.para) {
                            w.counter_moves[to_u8(lado_oposto(lado))][to_u8(prev_move.de)][to_u8(prev_move.para)] = m;
                        }

                        atualizar_hist_i32(w.history_moves[to_u8(lado)][to_u8(m.de)][to_u8(m.para)], bonus);
                        if (ply >= 1 && w.piece_stack[ply - 1] >= 0) {
                            atualizar_hist_i16(w.cont_history[w.piece_stack[ply - 1]][w.to_stack[ply - 1]][p_mov][to_u8(m.para)], bonus);
                        }
                        if (ply >= 2 && w.piece_stack[ply - 2] >= 0) {
                            atualizar_hist_i16(w.cont_history[w.piece_stack[ply - 2]][w.to_stack[ply - 2]][p_mov][to_u8(m.para)], bonus);
                        }

                        int malus = -(bonus / 2);
                        for (int i = 0; i < quiets_count - 1; ++i) {
                            const Movimento& qm = quiets_searched[i];
                            int qp = quiets_pieces[i];
                            atualizar_hist_i32(w.history_moves[to_u8(lado)][to_u8(qm.de)][to_u8(qm.para)], malus);
                            if (ply >= 1 && w.piece_stack[ply - 1] >= 0) {
                                atualizar_hist_i16(w.cont_history[w.piece_stack[ply - 1]][w.to_stack[ply - 1]][qp][to_u8(qm.para)], malus);
                            }
                            if (ply >= 2 && w.piece_stack[ply - 2] >= 0) {
                                atualizar_hist_i16(w.cont_history[w.piece_stack[ply - 2]][w.to_stack[ply - 2]][qp][to_u8(qm.para)], malus);
                            }
                        }

                        if (!in_singular && !em_xeque && std::abs(score) < MATE_IN_MAX_PLY &&
                            std::abs(stat_eval) < MATE_IN_MAX_PLY && score > stat_eval) {
                            atualizar_corrhist(w, tab, profundidade, score - stat_eval);
                        }
                    }
                    else if (is_capture) {
                        atualizar_hist_i32(w.cap_history[p_mov][to_u8(m.para)][to_u8(m.peca_capturada)], bonus);
                        int cap_malus = -(bonus / 2);
                        for (int i = 0; i < captures_count - 1; ++i) {
                            const Movimento& cmov = captures_searched[i];
                            int cp = captures_pieces[i];
                            atualizar_hist_i32(w.cap_history[cp][to_u8(cmov.para)][to_u8(cmov.peca_capturada)], cap_malus);
                        }
                    }

                    if (!in_singular) {
                        tt.salvar(key, profundidade, score_to_tt(beta, ply), FlagTT::LimiteInferior, m, ply);
                    }
                    return beta;
                }
            }
        }
    }

    if (moves_searched == 0) {
        if (in_singular) return alfa;
        return em_xeque ? (-VALOR_MATE + ply) : 0;
    }

    if (!in_singular) {
        if (!em_xeque && std::abs(best_score) < MATE_IN_MAX_PLY && std::abs(stat_eval) < MATE_IN_MAX_PLY) {
            bool best_is_quiet = (best_move.de == best_move.para) ||
                (best_move.peca_capturada == TipoPeca::NUM_TIPOS &&
                    (best_move.flag & MovimentoFlag::Promocao) == MovimentoFlag::Nenhum);

            if (best_is_quiet) {
                if (tt_flag == FlagTT::Exato || (tt_flag == FlagTT::LimiteSuperior && !pruned_any && best_score < stat_eval)) {
                    atualizar_corrhist(w, tab, profundidade, best_score - stat_eval);
                }
            }
        }

        int tt_score = (tt_flag == FlagTT::LimiteSuperior && pruned_any) ? alfa : best_score;
        tt.salvar(key, profundidade, score_to_tt(tt_score, ply), tt_flag, best_move, ply);
    }
    return alfa;
}

int Busca::quiesce(SearchWorker& w, Tabuleiro& tab, int alfa, int beta, int ply) {
    qsearch_chamadas.fetch_add(1, std::memory_order_relaxed);
    if (ply >= MAX_PLY_SAFE) {
        qsearch_estouros.fetch_add(1, std::memory_order_relaxed);
        if (esta_em_xeque(tab)) return -VALOR_MATE + ply;
        return corrigir_eval(w, tab, Avaliacao::avaliar(tab));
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
        stand_pat = corrigir_eval(w, tab, Avaliacao::avaliar(tab));
        if (stand_pat >= beta) return beta;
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
            if (SEE_Local::calcular(tab, m) < 0) {
                pruned_any = true;
                continue;
            }
        }

        w.st_stack[ply] = tab.fazer_movimento(m);
        moves_searched++;

        int score = -quiesce(w, tab, -beta, -alfa, ply + 1);
        tab.desfazer_movimento(m, w.st_stack[ply]);
        if (stop_flag->load(std::memory_order_relaxed)) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;
            if (score >= beta) {
                tt.salvar(key, 0, score_to_tt(beta, ply), FlagTT::LimiteInferior, m, ply);
                return beta;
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
    int tt_score = (q_flag == FlagTT::LimiteSuperior && pruned_any) ? alfa : best_score;
    tt.salvar(key, 0, score_to_tt(tt_score, ply), q_flag, best_move, ply);
    return alfa;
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
        for (int i = first; i >= start; i -= 2) {
            if ((*ptr_historico)[i] == key) {
                return true;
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