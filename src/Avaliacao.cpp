// IMPORTANTE: Define NOMINMAX antes de qualquer include para evitar conflito com macros do Windows
#define NOMINMAX

#include "Avaliacao.h"
#include "Nnue.h" // Inclui o novo sistema

#include "AvaliacaoPeoes.h"
#include "bit_utils.h"
#include "ataques.h"
#include "ataques_precalculados.h"
#include "Pesos.h"          // <--- Fundamental: Acesso à struct PESOS global
#include "Zobrist.h"
#include "bit_tabl.h"        // Para BitTabl::get_linha_entre
#include <algorithm>
#include <immintrin.h>

#ifdef _MSC_VER
#include <intrin.h>
#endif

// Variável global para controle (pode manter se quiser alternar entre NNUE e Manual)
bool usa_nnue = false;

// =========================================================
// CONSTANTES LOCAIS E HELPERS (Estruturais, não pesos)
// =========================================================

constexpr Bitboard FILEIRA_2_LOC = 0x000000000000FF00ULL;
constexpr Bitboard FILEIRA_7_LOC = 0x00FF000000000000ULL;

constexpr Bitboard FileMasksLocal[8] = {
    0x0101010101010101ULL, 0x0202020202020202ULL, 0x0404040404040404ULL, 0x0808080808080808ULL,
    0x1010101010101010ULL, 0x2020202020202020ULL, 0x4040404040404040ULL, 0x8080808080808080ULL
};

// Helper para espelhar índice para as pretas (flip vertical)
inline int espelhar_local(int sq) { return sq ^ 56; }

// CENTRO clássico (d4,e4,d5,e5)
constexpr Bitboard CENTRO_SIMPLES = (1ULL << to_u8(Casa::D4)) | (1ULL << to_u8(Casa::E4)) | (1ULL << to_u8(Casa::D5)) | (1ULL << to_u8(Casa::E5));

// Pesos de Fase para Tapering (Definem quando é abertura/final)
// Geralmente mantemos estático, pois define a estrutura da interpolação.
const int Avaliacao::PesosFase[6] = { 0, 1, 1, 2, 4, 0 };
const int Avaliacao::FASE_MAXIMA = 24;

// =========================================================
// 2. MOBILIDADE 
// =========================================================

Termo Avaliacao::avaliar_mobilidade(const Tabuleiro& tab, Cor cor) {
    Termo mob_score = { 0,0 };
    Bitboard ocupadas = tab.get_ocupadas();
    Bitboard amigos = tab.get_pecas_por_cor(cor);
    Bitboard alvos = ~amigos;

    // --- Cavalos ---
    Bitboard cavalos = tab.get_pecas(cor, TipoPeca::Cavalo);
    while (cavalos) {
        Casa sq = bit_para_casa(cavalos);
        pop_lsb(cavalos);
        Bitboard atks = ataques_cavalo_bb[to_u8(sq)] & alvos;
        int count = (int)_mm_popcnt_u64(atks);

        // Acesso dinâmico via PESOS
        Termo val = PESOS.MobilidadeCavalo[count];
        val.mg = (val.mg * PESOS.FatorMobilidadeCavalo) / 100;
        val.eg = (val.eg * PESOS.FatorMobilidadeCavalo) / 100;
        mob_score += val;
    }

    // --- Bispos ---
    Bitboard bispos = tab.get_pecas(cor, TipoPeca::Bispo);
    while (bispos) {
        Casa sq = bit_para_casa(bispos);
        pop_lsb(bispos);
        Bitboard atks = Ataques::get_ataques_bispo(sq, ocupadas) & alvos;
        int count = (int)_mm_popcnt_u64(atks);

        Termo val = PESOS.MobilidadeBispo[count];
        val.mg = (val.mg * PESOS.FatorMobilidadeBispo) / 100;
        val.eg = (val.eg * PESOS.FatorMobilidadeBispo) / 100;
        mob_score += val;
    }

    // --- Torres ---
    Bitboard torres = tab.get_pecas(cor, TipoPeca::Torre);
    while (torres) {
        Casa sq = bit_para_casa(torres);
        pop_lsb(torres);
        Bitboard atks = Ataques::get_ataques_torre(sq, ocupadas) & alvos;
        int count = (int)_mm_popcnt_u64(atks);

        Termo val = PESOS.MobilidadeTorre[count];
        val.mg = (val.mg * PESOS.FatorMobilidadeTorre) / 100;
        val.eg = (val.eg * PESOS.FatorMobilidadeTorre) / 100;
        mob_score += val;
    }

    // --- Damas ---
    Bitboard damas = tab.get_pecas(cor, TipoPeca::Dama);
    while (damas) {
        Casa sq = bit_para_casa(damas);
        pop_lsb(damas);
        Bitboard atks = Ataques::get_ataques_dama(sq, ocupadas) & alvos;
        int count = (int)_mm_popcnt_u64(atks);

        Termo val = PESOS.MobilidadeDama[count];
        val.mg = (val.mg * PESOS.FatorMobilidadeDama) / 100;
        val.eg = (val.eg * PESOS.FatorMobilidadeDama) / 100;
        mob_score += val;
    }

    return mob_score;
}

// =========================================================
// SEGURANÇA DO REI
// =========================================================

Termo Avaliacao::avaliar_seguranca_rei(const Tabuleiro& tab, Cor cor) {
    Bitboard rei_bb = tab.get_pecas(cor, TipoPeca::Rei);
    if (!rei_bb) return { 0,0 };
    Casa casa_rei = bit_para_casa(rei_bb);
    if (casa_rei == Casa::CasaNula) return { 0,0 };

    Bitboard zona_rei = ataques_rei_bb[to_u8(casa_rei)];
    if (cor == Cor::Branco) zona_rei |= (zona_rei << 8);
    else                    zona_rei |= (zona_rei >> 8);

    Termo penalidade = { 0,0 };
    int contador_atacantes = 0;
    int peso_ataque = 0;

    Cor inimigo = (cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
    Bitboard ocupadas = tab.get_ocupadas();

    for (int t = to_u8(TipoPeca::Cavalo); t <= to_u8(TipoPeca::Dama); ++t) {
        TipoPeca tipo = static_cast<TipoPeca>(t);
        Bitboard atacantes = tab.get_pecas(inimigo, tipo);

        for (Bitboard b = atacantes; b; pop_lsb(b)) {
            Casa sq = bit_para_casa(b);
            Bitboard atk_bb = 0;

            if (tipo == TipoPeca::Cavalo) atk_bb = ataques_cavalo_bb[to_u8(sq)];
            else if (tipo == TipoPeca::Bispo) atk_bb = Ataques::get_ataques_bispo(sq, ocupadas);
            else if (tipo == TipoPeca::Torre) atk_bb = Ataques::get_ataques_torre(sq, ocupadas);
            else if (tipo == TipoPeca::Dama)  atk_bb = Ataques::get_ataques_dama(sq, ocupadas);

            if (atk_bb & zona_rei) {
                contador_atacantes++;
                // Acesso dinâmico via PESOS
                peso_ataque += PESOS.PesoAtacante[t].mg;
                if (atk_bb & rei_bb) peso_ataque += 3; // Bônus fixo por check/ameaça direta
            }
        }
    }

    if (contador_atacantes > 1) {
        int indice = (std::min)(15, contador_atacantes * peso_ataque / 4);
        // Acesso dinâmico via PESOS
        penalidade.mg = PESOS.TabelaSegurancaRei[indice];
        penalidade.eg = PESOS.TabelaSegurancaRei[indice] / 10;
    }

    Bitboard peoes_amigos = tab.get_pecas(cor, TipoPeca::Peao);
    Bitboard escudo = zona_rei & peoes_amigos;
    int falhas = 3 - (int)_mm_popcnt_u64(escudo);
    penalidade.mg += falhas * 10;

    return { -penalidade.mg, -penalidade.eg };
}

// =========================================================
// 3. DESENVOLVIMENTO / ABERTURA
// =========================================================

Termo Avaliacao::avaliar_desenvolvimento_e_abertura(const Tabuleiro& tab, Cor cor, int fase) {
    Termo score = { 0,0 };

    // Heurística de abertura
    bool is_abertura = (fase > 14);

    // --- 1) Penalidade dama precoce ---
    Bitboard queens = tab.get_pecas(cor, TipoPeca::Dama);
    if (is_abertura && queens) {
        Casa qsq = bit_para_casa(queens);
        if (!((cor == Cor::Branco && qsq == Casa::D1) || (cor == Cor::Preto && qsq == Casa::D8))) {
            score.mg -= PESOS.PenalidadeDamaPrecoce;
        }
    }

    // --- 2) Penalidade por bispo não desenvolvido ---
    Bitboard bispos = tab.get_pecas(cor, TipoPeca::Bispo);
    while (bispos) {
        Casa sq = bit_para_casa(bispos);
        pop_lsb(bispos);
        if (is_abertura) {
            if ((cor == Cor::Branco && (sq == Casa::C1 || sq == Casa::F1)) ||
                (cor == Cor::Preto && (sq == Casa::C8 || sq == Casa::F8))) {
                score.mg -= PESOS.PenalidadeBispoNaoDesenvolvido;
            }
        }
    }

    // --- 3) Torres desconectadas ---
    Bitboard torres = tab.get_pecas(cor, TipoPeca::Torre);
    int num_torres = (int)_mm_popcnt_u64(torres);
    if (num_torres >= 2) {
        Bitboard tmp = torres;
        Casa t1 = Casa::CasaNula, t2 = Casa::CasaNula;
        if (tmp) { t1 = bit_para_casa(tmp); pop_lsb(tmp); }
        if (tmp) { t2 = bit_para_casa(tmp); pop_lsb(tmp); }

        if (t1 != Casa::CasaNula && t2 != Casa::CasaNula) {
            Bitboard between = BitTabl::get_linha_entre(t1, t2);
            if (between && (between & tab.get_pecas_por_cor(cor))) {
                score.mg -= PESOS.PenalidadeTorreDesconectada;
            }
        }
    }

    // --- 4) Penalidade por demora no roque ---
    Casa casa_rei = tab.get_casa_rei(cor);
    DireitosRoque dr = tab.get_direitos_roque();
    bool tem_direito_roque = ((cor == Cor::Branco && (dr.branco_roque_curto || dr.branco_roque_longo)) ||
        (cor == Cor::Preto && (dr.preto_roque_curto || dr.preto_roque_longo)));

    if (is_abertura && tem_direito_roque) {
        if ((cor == Cor::Branco && casa_rei == Casa::E1) || (cor == Cor::Preto && casa_rei == Casa::E8)) {
            score.mg -= PESOS.PenalidadeRoqueAtrasado;
        }
    }

    // --- 5) Cavalos na borda ---
    Bitboard cavalos = tab.get_pecas(cor, TipoPeca::Cavalo);
    Bitboard cavalos_na_borda = cavalos & (FileMasksLocal[0] | FileMasksLocal[7] | 0xFFULL | (0xFFULL << 56));
    int n_cavalos_borda = (int)_mm_popcnt_u64(cavalos_na_borda);
    score.mg -= n_cavalos_borda * PESOS.PenalidadeCavaloBorda;

    // --- 6) Controle de centro ---
    int atacantes_meus = 0;
    Bitboard centro = CENTRO_SIMPLES;
    for (int sq = 0; sq < 64; ++sq) {
        if ((centro >> sq) & 1ULL) {
            Bitboard atacantes = tab.get_atacantes_de(static_cast<Casa>(sq), cor, tab.get_ocupadas());
            atacantes_meus += (int)_mm_popcnt_u64(atacantes);
        }
    }
    score.mg += atacantes_meus * PESOS.BonusControleCentro;

    return score;
}

// Termos adicionais placeholder
Termo Avaliacao::avaliar_termos_adicionais(const Tabuleiro& tab, Cor cor, int fase) {
    return { 0,0 };
}

// =========================================================
// CALCULAR FASE (Para Tapered Evaluation)
// =========================================================
int Avaliacao::calcular_fase(const Tabuleiro& tab) {
    int fase = 0;
    fase += (int)_mm_popcnt_u64(tab.get_pecas(Cor::Branco, TipoPeca::Cavalo)) * PesosFase[1];
    fase += (int)_mm_popcnt_u64(tab.get_pecas(Cor::Preto, TipoPeca::Cavalo)) * PesosFase[1];
    fase += (int)_mm_popcnt_u64(tab.get_pecas(Cor::Branco, TipoPeca::Bispo)) * PesosFase[2];
    fase += (int)_mm_popcnt_u64(tab.get_pecas(Cor::Preto, TipoPeca::Bispo)) * PesosFase[2];
    fase += (int)_mm_popcnt_u64(tab.get_pecas(Cor::Branco, TipoPeca::Torre)) * PesosFase[3];
    fase += (int)_mm_popcnt_u64(tab.get_pecas(Cor::Preto, TipoPeca::Torre)) * PesosFase[3];
    fase += (int)_mm_popcnt_u64(tab.get_pecas(Cor::Branco, TipoPeca::Dama)) * PesosFase[4];
    fase += (int)_mm_popcnt_u64(tab.get_pecas(Cor::Preto, TipoPeca::Dama)) * PesosFase[4];
    return (std::min)(fase, FASE_MAXIMA);
}

// =========================================================
// FUNÇÃO AVALIAR PRINCIPAL
// =========================================================

static int ajustar_eval_nnue_finais(const Tabuleiro& tab, int eval) {
    if (eval == 0) return 0;

    // 1. Escala suave pela Regra dos 50 Lances (apenas apos 20 plies sem progresso)
    const int rule50 = static_cast<int>(tab.get_contador_regra50());
    if (rule50 > 20) {
        eval = (eval * (220 - rule50)) / 200;
    }

    // 2. Empates tecnicos quando o lado com vantagem nao tem peoes
    const Cor us = tab.get_lado_a_jogar();
    const Cor them = (us == Cor::Branco) ? Cor::Preto : Cor::Branco;
    const Cor forte = (eval > 0) ? us : them;
    const Cor fraco = (eval > 0) ? them : us;

    const Bitboard peoes_forte = tab.get_pecas(forte, TipoPeca::Peao);
    if (!peoes_forte) {
        const int damas_forte = static_cast<int>(_mm_popcnt_u64(tab.get_pecas(forte, TipoPeca::Dama)));
        const int torres_forte = static_cast<int>(_mm_popcnt_u64(tab.get_pecas(forte, TipoPeca::Torre)));
        const int bispos_forte = static_cast<int>(_mm_popcnt_u64(tab.get_pecas(forte, TipoPeca::Bispo)));
        const int cavalos_forte = static_cast<int>(_mm_popcnt_u64(tab.get_pecas(forte, TipoPeca::Cavalo)));
        const int menores_forte = bispos_forte + cavalos_forte;

        // Sem peoes, damas ou torres: 1 peca menor (KB/KN) ou 2 cavalos (KNN) nao forcam mate
        if (damas_forte == 0 && torres_forte == 0) {
            if (menores_forte <= 1 || (bispos_forte == 0 && cavalos_forte == 2)) {
                return eval / 16;
            }
        }

        // Apenas 1 Torre (sem peoes) contra peca menor ou torre (KR vs KB / KN / KR)
        if (damas_forte == 0 && torres_forte == 1 && menores_forte == 0) {
            const int def_pecas = static_cast<int>(_mm_popcnt_u64(
                tab.get_pecas(fraco, TipoPeca::Cavalo) |
                tab.get_pecas(fraco, TipoPeca::Bispo) |
                tab.get_pecas(fraco, TipoPeca::Torre) |
                tab.get_pecas(fraco, TipoPeca::Dama)
            ));
            if (def_pecas >= 1) {
                return eval / 4;
            }
        }
    }

    // 2b. Fortaleza teorica: Rei + Bispo(s) da cor errada + peao(s) de torre (a/h) vs Rei sozinho
    {
        const int pecas_fraco = static_cast<int>(_mm_popcnt_u64(tab.get_pecas_por_cor(fraco)));
        if (pecas_fraco == 1) { // Lado fraco tem apenas o Rei
            const int damas_forte = static_cast<int>(_mm_popcnt_u64(tab.get_pecas(forte, TipoPeca::Dama)));
            const int torres_forte = static_cast<int>(_mm_popcnt_u64(tab.get_pecas(forte, TipoPeca::Torre)));
            const int cavalos_forte = static_cast<int>(_mm_popcnt_u64(tab.get_pecas(forte, TipoPeca::Cavalo)));
            const Bitboard bispos_forte = tab.get_pecas(forte, TipoPeca::Bispo);

            if (damas_forte == 0 && torres_forte == 0 && cavalos_forte == 0 && bispos_forte && peoes_forte) {
                constexpr Bitboard FILE_A = 0x0101010101010101ULL;
                constexpr Bitboard FILE_H = 0x8080808080808080ULL;
                constexpr Bitboard CASAS_CLARAS = 0x55AA55AA55AA55AAULL;

                const bool so_coluna_a = (peoes_forte & ~FILE_A) == 0ULL;
                const bool so_coluna_h = (peoes_forte & ~FILE_H) == 0ULL;

                if (so_coluna_a || so_coluna_h) {
                    const int prom_sq = (forte == Cor::Branco)
                        ? (so_coluna_a ? 56 : 63)  // a8=56, h8=63
                        : (so_coluna_a ? 0 : 7);   // a1=0,  h1=7

                    const bool prom_clara = ((CASAS_CLARAS >> prom_sq) & 1ULL) != 0ULL;
                    const Bitboard mask_cor_certa = prom_clara ? CASAS_CLARAS : ~CASAS_CLARAS;

                    if ((bispos_forte & mask_cor_certa) == 0ULL) {
                        const int k_fraco_sq = to_u8(tab.get_casa_rei(fraco));
                        const int df = (k_fraco_sq & 7) - (prom_sq & 7);
                        const int dr = (k_fraco_sq >> 3) - (prom_sq >> 3);
                        const int dist_k_prom = (std::max)(df < 0 ? -df : df, dr < 0 ? -dr : dr);

                        if (dist_k_prom <= 1) {
                            return 0; // Rei defensor ja esta em {g7,g8,h7,h8} (empate absoluto)
                        }
                        return eval / 8; // Ainda a caminho do canto: reduz bastante o otimismo
                    }
                }
            }
        }
    }

    // 3. Finais puros de Bispos de Cores Opostas (1 bispo cada + peoes, diferenca <= 2 peoes)
    const Bitboard outras =
        tab.get_pecas(Cor::Branco, TipoPeca::Cavalo) | tab.get_pecas(Cor::Preto, TipoPeca::Cavalo) |
        tab.get_pecas(Cor::Branco, TipoPeca::Torre) | tab.get_pecas(Cor::Preto, TipoPeca::Torre) |
        tab.get_pecas(Cor::Branco, TipoPeca::Dama) | tab.get_pecas(Cor::Preto, TipoPeca::Dama);

    if (!outras) {
        const Bitboard bb_b = tab.get_pecas(Cor::Branco, TipoPeca::Bispo);
        const Bitboard bb_p = tab.get_pecas(Cor::Preto, TipoPeca::Bispo);
        if (_mm_popcnt_u64(bb_b) == 1 && _mm_popcnt_u64(bb_p) == 1) {
            constexpr Bitboard CASAS_CLARAS = 0x55AA55AA55AA55AAULL;
            const bool b_clara = (bb_b & CASAS_CLARAS) != 0;
            const bool p_clara = (bb_p & CASAS_CLARAS) != 0;
            if (b_clara != p_clara) {
                const int p_forte = static_cast<int>(_mm_popcnt_u64(peoes_forte));
                const int p_fraco = static_cast<int>(_mm_popcnt_u64(tab.get_pecas(fraco, TipoPeca::Peao)));
                if (p_forte - p_fraco <= 2) {
                    eval = (eval * 5) / 8;
                }
            }
        }
    }

    return eval;
}

int Avaliacao::avaliar(const Tabuleiro& tab) {    
    /*
    if (usa_nnue) {
        // 1. Obtém o score absoluto (Perspectiva das Brancas)
        int score_brancas = REDE_NEURAL.avaliar(tab);

        // 2. Ajusta para a perspectiva de quem joga (Side to Move)
        // Se for a vez das Pretas, invertemos o sinal.
        if (tab.get_lado_a_jogar() == Cor::Preto) {
            return -score_brancas;
        }

        return score_brancas;
    }
    */
    if (usa_nnue) {
        // A mágica agora acontece aqui. O Tabuleiro já tem os acumuladores atualizados.
        // A função avaliar_nnue() (que adicionamos no Tabuleiro.h) chama NNUE::Evaluate
        // usando os acumuladores internos.
        return ajustar_eval_nnue_finais(tab, tab.avaliar_nnue());
    }

	int VP = 0;
	int VB = 0;

    Termo score = { 0,0 };

    Bitboard peoes_brancos = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
    Bitboard peoes_pretos = tab.get_pecas(Cor::Preto, TipoPeca::Peao);

    // --- MATERIAL E PST ---
    for (int t = 0; t < 6; ++t) {
        TipoPeca tipo = static_cast<TipoPeca>(t);

        // --- BRANCAS ---
        Bitboard bb = tab.get_pecas(Cor::Branco, tipo);
        while (bb) {
            Casa sq = bit_para_casa(bb);
            pop_lsb(bb);

            // Acesso via PESOS para Material e PST
            switch (tipo) {
            case TipoPeca::Peao:
				VB += PESOS.ValPeao.mg;
                score += PESOS.ValPeao;
                score += PESOS.PstPeao[to_u8(sq)];
                break;
            case TipoPeca::Cavalo:
                VB += PESOS.ValCavalo.mg;
                score += PESOS.ValCavalo;
                score += PESOS.PstCavalo[to_u8(sq)];
                // Posto Avançado
                if (to_u8(sq) >= 24 && to_u8(sq) <= 55) {
                    if (ataques_peao_bb[to_u8(Cor::Preto)][to_u8(sq)] & peoes_brancos) {
                        score += PESOS.CavaloPostoAvancado;
                    }
                }
                break;
            case TipoPeca::Bispo:
                VB += PESOS.ValBispo.mg;
                score += PESOS.ValBispo;
                score += PESOS.PstBispo[to_u8(sq)];
                break;
            case TipoPeca::Torre:
				VB += PESOS.ValTorre.mg;
                score += PESOS.ValTorre;
                score += PESOS.PstTorre[to_u8(sq)];
                {
                    int file = to_u8(sq) % 8;
                    if (!(FileMasksLocal[file] & peoes_brancos)) {
                        if (!(FileMasksLocal[file] & peoes_pretos)) score += PESOS.TorreColunaAberta;
                        else score += PESOS.TorreColunaSemiAberta;
                    }
                }
                break;
            case TipoPeca::Dama:
				VB += PESOS.ValDama.mg;
                score += PESOS.ValDama;
                score += PESOS.PstDama[to_u8(sq)];
                break;
            case TipoPeca::Rei:
				VB += PESOS.ValDama.mg;
                score += PESOS.PstRei[to_u8(sq)];
                break;
            default: break;
            }
        }        

        // --- PRETAS ---
        bb = tab.get_pecas(Cor::Preto, tipo);
        while (bb) {
            Casa sq = bit_para_casa(bb);
            pop_lsb(bb);

            // Acesso via PESOS (subtraindo)
            switch (tipo) {
            case TipoPeca::Peao:  
				VP += PESOS.ValPeao.mg;
                score = score - PESOS.ValPeao; break;
            case TipoPeca::Cavalo: 
				VP += PESOS.ValCavalo.mg;
                score = score - PESOS.ValCavalo; break;
            case TipoPeca::Bispo: 
				VP += PESOS.ValBispo.mg;
                score = score - PESOS.ValBispo;  break;
            case TipoPeca::Torre: 
				VP += PESOS.ValTorre.mg;
                score = score - PESOS.ValTorre;  break;
            case TipoPeca::Dama:
				VP += PESOS.ValDama.mg;
                score = score - PESOS.ValDama;   break;
			case TipoPeca::Rei:
                VP += PESOS.ValDama.mg;
				break;
            default: break;
            }

            // PST Espelhado
            int idx = espelhar_local(to_u8(sq));
            switch (tipo) {
            case TipoPeca::Peao:   score = score - PESOS.PstPeao[idx]; break;

            case TipoPeca::Cavalo:
                score = score - PESOS.PstCavalo[idx];
                if (to_u8(sq) >= 16 && to_u8(sq) <= 47) {
                    if (ataques_peao_bb[to_u8(Cor::Branco)][to_u8(sq)] & peoes_pretos) {
                        score = score - PESOS.CavaloPostoAvancado;
                    }
                }
                break;

            case TipoPeca::Bispo:  score = score - PESOS.PstBispo[idx]; break;

            case TipoPeca::Torre:
                score = score - PESOS.PstTorre[idx];
                {
                    int file = to_u8(sq) % 8;
                    if (!(FileMasksLocal[file] & peoes_pretos)) {
                        if (!(FileMasksLocal[file] & peoes_brancos)) score = score - PESOS.TorreColunaAberta;
                        else score = score - PESOS.TorreColunaSemiAberta;
                    }
                }
                break;

            case TipoPeca::Dama:   score = score - PESOS.PstDama[idx]; break;
            case TipoPeca::Rei:    score = score - PESOS.PstRei[idx]; break;
            default: break;
            }
        }
    }

    // --- PAR DE BISPOS ---
    if ((int)_mm_popcnt_u64(tab.get_pecas(Cor::Branco, TipoPeca::Bispo)) >= 2) score += PESOS.BonusParDeBispos;
    if ((int)_mm_popcnt_u64(tab.get_pecas(Cor::Preto, TipoPeca::Bispo)) >= 2) score = score - PESOS.BonusParDeBispos;

    // --- MOBILIDADE ---
    score += avaliar_mobilidade(tab, Cor::Branco);
    score = score - avaliar_mobilidade(tab, Cor::Preto);

    // --- SEGURANÇA DO REI ---
    score += avaliar_seguranca_rei(tab, Cor::Branco);
    score = score - avaliar_seguranca_rei(tab, Cor::Preto);

    // --- ESTRUTURA DE PEÕES ---
    // (Assume que AvaliacaoPeoes::avaliar também foi atualizada ou usa lógica interna de peões)
    Termo score_peoes = AvaliacaoPeoes::avaliar(tab);
    score += score_peoes;

    // --- DESENVOLVIMENTO E ABERTURA ---
    int fase = calcular_fase(tab);
    score += avaliar_desenvolvimento_e_abertura(tab, Cor::Branco, fase);
    score = score - avaliar_desenvolvimento_e_abertura(tab, Cor::Preto, fase);

    score += avaliar_termos_adicionais(tab, Cor::Branco, fase);
    score = score - avaliar_termos_adicionais(tab, Cor::Preto, fase);

    // 5. Interpolação (Tapered Evaluation)
    // MG * fase + EG * (24 - fase)
    int pontuacao_final = (score.mg * fase + score.eg * (FASE_MAXIMA - fase)) / FASE_MAXIMA;

    // Ajuste leve de centering
    pontuacao_final += 10;
    /*
    // --- NOVO DEBUG (Coloque isso LOGO ANTES do return) ---
    static int contador_debug = 0;
    if (contador_debug++ % 2000 == 0) { // Aumentei para 2000 para poluir menos
        std::cout << "DEBUG: PesoCavalo=" << PESOS.ValCavalo.mg
            << " | ScoreCalculado=" << pontuacao_final
            << " | FEN=" << tab.gerar_fen() << std::endl;
    }
    // -----------------------------------------------------
    */   

    return (tab.get_lado_a_jogar() == Cor::Branco) ? pontuacao_final : -pontuacao_final;
}