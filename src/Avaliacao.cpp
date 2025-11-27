// IMPORTANTE: Define NOMINMAX antes de qualquer include para evitar conflito com macros do Windows
#define NOMINMAX

#include "Avaliacao.h"
#include "AvaliacaoPeoes.h"
#include "bit_utils.h"
#include "ataques.h"
#include "ataques_precalculados.h" 
#include "Pesos.h" // <--- ESSENCIAL PARA OS NOVOS PESOS

#include <algorithm>
#include <immintrin.h> 

#ifdef _MSC_VER
#include <intrin.h>
#endif

// =========================================================
// DEFINIÇÕES LOCAIS E HELPERS
// =========================================================

constexpr Bitboard FILEIRA_2_LOC = 0x000000000000FF00ULL;
constexpr Bitboard FILEIRA_7_LOC = 0x00FF000000000000ULL;

// Máscaras de Coluna (Necessárias para avaliar Torres)
constexpr Bitboard FileMasks[8] = {
    0x0101010101010101ULL, 0x0202020202020202ULL, 0x0404040404040404ULL, 0x0808080808080808ULL,
    0x1010101010101010ULL, 0x2020202020202020ULL, 0x4040404040404040ULL, 0x8080808080808080ULL
};

inline int espelhar(int sq) {
    return sq ^ 56;
}

// =========================================================
// 1. CONSTANTES E TABELAS (TUNING)
// =========================================================

const int Avaliacao::PesosFase[6] = { 0, 1, 1, 2, 4, 0 };

const Termo Avaliacao::ValPecas[6] = {
    { 100,  110 }, // Peão
    { 320,  280 }, // Cavalo
    { 330,  300 }, // Bispo
    { 500,  550 }, // Torre
    { 900,  950 }, // Dama
    { 0,      0 }  // Rei
};

// Agora usamos PESOS em vez de ValPecas estático onde possível, 
// mas mantemos a estrutura estática para inicialização se necessário.
// A função avaliar() vai usar PESOS.

const Termo Avaliacao::PstPeao[64] = {
    {0, 0},  {0, 0},  {0, 0},  {0, 0},  {0, 0},  {0, 0},  {0, 0},  {0, 0},
    {50, 50},{50, 50},{50, 50},{50, 50},{50, 50},{50, 50},{50, 50},{50, 50},
    {10, 10},{10, 10},{20, 20},{30, 30},{30, 30},{20, 20},{10, 10},{10, 10},
    {5,  5}, {5,  5}, {10, 20},{25, 40},{25, 40},{10, 20},{5,  5}, {5,  5},
    {0,  10},{0,  10},{0,  20},{20, 40},{20, 40},{0,  20},{0,  10},{0,  10},
    {5,  10},{-5, 10},{-10,20},{0,  30},{0,  30},{-10,20},{-5, 10},{5,  10},
    {5,  10},{10, 10},{10, 10},{-20,20},{-20,20},{10, 10},{10, 10},{5,  10},
    {0,  0}, {0,  0}, {0,  0}, {0,  0}, {0,  0}, {0,  0}, {0,  0}, {0,  0}
};

const Termo Avaliacao::PstCavalo[64] = {
    {-50,-50},{-40,-40},{-30,-30},{-30,-30},{-30,-30},{-30,-30},{-40,-40},{-50,-50},
    {-40,-40},{-20,-20},{  0,  0},{  0,  0},{  0,  0},{  0,  0},{-20,-20},{-40,-40},
    {-30,-30},{  0,  0},{ 10, 10},{ 15, 15},{ 15, 15},{ 10, 10},{  0,  0},{-30,-30},
    {-30,-30},{  5,  5},{ 15, 15},{ 20, 20},{ 20, 20},{ 15, 15},{  5,  5},{-30,-30},
    {-30,-30},{  0,  0},{ 15, 15},{ 20, 20},{ 20, 20},{ 15, 15},{  0,  0},{-30,-30},
    {-30,-30},{  5,  5},{ 10, 10},{ 15, 15},{ 15, 15},{ 10, 10},{  5,  5},{-30,-30},
    {-40,-40},{-20,-20},{  0,  0},{  5,  5},{  5,  5},{  0,  0},{-20,-20},{-40,-40},
    {-50,-50},{-40,-40},{-30,-30},{-30,-30},{-30,-30},{-30,-30},{-40,-40},{-50,-50}
};

const Termo Avaliacao::PstBispo[64] = {
    {-20,-20},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-20,-20},
    {-10,-10},{  0,  0},{  0,  0},{  0,  0},{  0,  0},{  0,  0},{  0,  0},{-10,-10},
    {-10,-10},{  0,  0},{  5,  5},{ 10, 10},{ 10, 10},{  5,  5},{  0,  0},{-10,-10},
    {-10,-10},{  5,  5},{  5,  5},{ 10, 10},{ 10, 10},{  5,  5},{  5,  5},{-10,-10},
    {-10,-10},{  0,  0},{ 10, 10},{ 10, 10},{ 10, 10},{ 10, 10},{  0,  0},{-10,-10},
    {-10,-10},{ 10, 10},{ 10, 10},{ 10, 10},{ 10, 10},{ 10, 10},{ 10, 10},{-10,-10},
    {-10,-10},{  5,  5},{  0,  0},{  0,  0},{  0,  0},{  0,  0},{  5,  5},{-10,-10},
    {-20,-20},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-10,-10},{-20,-20}
};

const Termo Avaliacao::PstTorre[64] = {
    { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0},
    { 5,  5}, {10, 10}, {10, 10}, {10, 10}, {10, 10}, {10, 10}, {10, 10}, { 5,  5},
    {-5, -5}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, {-5, -5},
    {-5, -5}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, {-5, -5},
    {-5, -5}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, {-5, -5},
    {-5, -5}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, {-5, -5},
    {-5, -5}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, { 0,  0}, {-5, -5},
    { 0,  0}, { 0,  0}, { 0,  0}, { 5,  5}, { 5,  5}, { 0,  0}, { 0,  0}, { 0,  0}
};

const Termo Avaliacao::PstDama[64] = {
    {-20,-20},{-10,-10},{-10,-10},{-5, -5}, {-5, -5},{-10,-10},{-10,-10},{-20,-20},
    {-10,-10},{  0,  0},{  0,  0},{ 0,  0}, { 0,  0},{  0,  0},{  0,  0},{-10,-10},
    {-10,-10},{  0,  0},{  5,  5},{ 5,  5}, { 5,  5},{  5,  5},{  0,  0},{-10,-10},
    { -5, -5},{  0,  0},{  5,  5},{ 5,  5}, { 5,  5},{  5,  5},{  0,  0},{ -5, -5},
    {  0,  0},{  0,  0},{  5,  5},{ 5,  5}, { 5,  5},{  5,  5},{  0,  0},{  0,  0},
    {-10,-10},{  5,  5},{  5,  5},{ 5,  5}, { 5,  5},{  5,  5},{  5,  5},{-10,-10},
    {-10,-10},{  0,  0},{  5,  5},{ 0,  0}, { 0,  0},{  5,  5},{  0,  0},{-10,-10},
    {-20,-20},{-10,-10},{-10,-10},{-5, -5}, {-5, -5},{-10,-10},{-10,-10},{-20,-20}
};

const Termo Avaliacao::PstRei[64] = {
    {-30, -50}, {-40, -40}, {-40, -30}, {-50, -20}, {-50, -20}, {-40, -30}, {-40, -40}, {-30, -50},
    {-30, -30}, {-40, -20}, {-40, -10}, {-50,   0}, {-50,   0}, {-40, -10}, {-40, -20}, {-30, -30},
    {-30, -30}, {-40, -10}, {-40,  20}, {-50,  30}, {-50,  30}, {-40,  20}, {-40, -10}, {-30, -30},
    {-30, -30}, {-40, -10}, {-40,  30}, {-50,  40}, {-50,  40}, {-40,  30}, {-40, -10}, {-30, -30},
    {-20, -30}, {-30, -10}, {-30,  30}, {-40,  40}, {-40,  40}, {-30,  30}, {-30, -10}, {-20, -30},
    {-10, -30}, {-20, -10}, {-20,  20}, {-20,  30}, {-20,  30}, {-20,  20}, {-20, -10}, {-10, -30},
    { 20, -30}, { 20, -10}, {  0,   0}, {  0,  10}, {  0,  10}, {  0,   0}, { 20, -10}, { 20, -30},
    { 20, -50}, { 30, -30}, { 10, -30}, {  0, -30}, {  0, -30}, { 10, -30}, { 30, -30}, { 20, -50}
};

const Termo Avaliacao::MobilidadeCavalo[9] = {
    {-20,-30}, {-15,-20}, {-10,-10}, {-5, -5}, { 0,  0}, { 5,  5}, { 10, 10}, { 15, 15}, { 20, 20}
};
const Termo Avaliacao::MobilidadeBispo[14] = {
    {-20,-30}, {-15,-20}, {-10,-10}, {-5, -5}, { 0,  0}, { 5,  5}, { 10, 10}, { 15, 15}, { 20, 20}, {25, 25}, {30, 30}, {35, 35}, {40, 40}, {45, 45}
};
const Termo Avaliacao::MobilidadeTorre[15] = {
    {-20,-30}, {-15,-20}, {-10,-10}, {-5, -5}, { 0,  0}, { 5,  5}, { 10, 10}, { 15, 15}, { 20, 20}, {25, 25}, {30, 30}, {35, 35}, {40, 40}, {45, 45}, {50, 50}
};
const Termo Avaliacao::MobilidadeDama[28] = {
    {-20,-30}, {-15,-20}, {-10,-10}, {-5, -5}, {-5, -5}, { 0,  0}, {  0,  0}, {  5,  5}, {  5,  5},
    { 10, 10}, { 10, 10}, { 15, 15}, {15, 15}, {20, 20}, {20, 20}, { 25, 25}, { 25, 25}, { 30, 30},
    { 30, 30}, { 35, 35}, { 35, 35}, {40, 40}, {40, 40}, {45, 45}, { 45, 45}, { 50, 50}, { 50, 50}, { 50, 50}
};


// =========================================================
// 2. MOBILIDADE E SEGURANÇA
// =========================================================

Termo Avaliacao::avaliar_mobilidade(const Tabuleiro& tab, Cor cor) {
    Termo mob_score = { 0, 0 };
    Bitboard ocupadas = tab.get_ocupadas();
    Bitboard amigos = tab.get_pecas_por_cor(cor);
    Bitboard alvos = ~amigos;

    // Cavalos
    Bitboard cavalos = tab.get_pecas(cor, TipoPeca::Cavalo);
    while (cavalos) {
        Casa sq = bit_para_casa(cavalos);
        pop_lsb(cavalos);
        Bitboard atks = ataques_cavalo_bb[to_u8(sq)] & alvos;
        int count = (int)_mm_popcnt_u64(atks);

        // Aplica o fator de peso tunado (ex: PESOS.FatorMobilidadeCavalo)
        Termo val = MobilidadeCavalo[count];
        val.mg = (val.mg * PESOS.FatorMobilidadeCavalo) / 100;
        val.eg = (val.eg * PESOS.FatorMobilidadeCavalo) / 100;
        mob_score += val;
    }

    // Bispos
    Bitboard bispos = tab.get_pecas(cor, TipoPeca::Bispo);
    while (bispos) {
        Casa sq = bit_para_casa(bispos);
        pop_lsb(bispos);
        Bitboard atks = Ataques::get_ataques_bispo(sq, ocupadas) & alvos;
        int count = (int)_mm_popcnt_u64(atks);

        Termo val = MobilidadeBispo[count];
        val.mg = (val.mg * PESOS.FatorMobilidadeBispo) / 100;
        val.eg = (val.eg * PESOS.FatorMobilidadeBispo) / 100;
        mob_score += val;
    }

    // Torres
    Bitboard torres = tab.get_pecas(cor, TipoPeca::Torre);
    while (torres) {
        Casa sq = bit_para_casa(torres);
        pop_lsb(torres);
        Bitboard atks = Ataques::get_ataques_torre(sq, ocupadas) & alvos;
        int count = (int)_mm_popcnt_u64(atks);

        Termo val = MobilidadeTorre[count];
        val.mg = (val.mg * PESOS.FatorMobilidadeTorre) / 100;
        val.eg = (val.eg * PESOS.FatorMobilidadeTorre) / 100;
        mob_score += val;
    }

    // Damas
    Bitboard damas = tab.get_pecas(cor, TipoPeca::Dama);
    while (damas) {
        Casa sq = bit_para_casa(damas);
        pop_lsb(damas);
        Bitboard atks = Ataques::get_ataques_dama(sq, ocupadas) & alvos;
        int count = (int)_mm_popcnt_u64(atks);

        Termo val = MobilidadeDama[count];
        val.mg = (val.mg * PESOS.FatorMobilidadeDama) / 100;
        val.eg = (val.eg * PESOS.FatorMobilidadeDama) / 100;
        mob_score += val;
    }

    return mob_score;
}

static const int TabelaPenalidadeRei[16] = {
    0, 0, 10, 30, 70, 120, 180, 250, 350, 450, 600, 700, 800, 900, 900, 900
};

static const Termo PesoAtacante[6] = {
    {0, 0}, {2, 1}, {2, 1}, {3, 2}, {5, 3}, {0, 0}
};

Termo Avaliacao::avaliar_seguranca_rei(const Tabuleiro& tab, Cor cor) {
    Bitboard rei_bb = tab.get_pecas(cor, TipoPeca::Rei);
    if (!rei_bb) return { 0, 0 };

    Casa casa_rei = bit_para_casa(rei_bb);
    if (casa_rei == Casa::CasaNula) return { 0,0 };

    Bitboard zona_rei = ataques_rei_bb[to_u8(casa_rei)];
    if (cor == Cor::Branco) zona_rei |= (zona_rei << 8);
    else                    zona_rei |= (zona_rei >> 8);

    Termo penalidade = { 0, 0 };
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
                peso_ataque += PesoAtacante[t].mg;
                if (atk_bb & rei_bb) peso_ataque += 3;
            }
        }
    }

    if (contador_atacantes > 1) {
        int indice = (std::min)(15, contador_atacantes * peso_ataque / 4);
        penalidade.mg = TabelaPenalidadeRei[indice];
        penalidade.eg = TabelaPenalidadeRei[indice] / 10;
    }

    Bitboard peoes_amigos = tab.get_pecas(cor, TipoPeca::Peao);
    Bitboard escudo = zona_rei & peoes_amigos;
    int falhas = 3 - (int)_mm_popcnt_u64(escudo);
    penalidade.mg += falhas * 10;

    return { -penalidade.mg, -penalidade.eg };
}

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

int Avaliacao::avaliar(const Tabuleiro& tab) {
    Termo score = { 0, 0 };

    Bitboard peoes_brancos = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
    Bitboard peoes_pretos = tab.get_pecas(Cor::Preto, TipoPeca::Peao);

    // --- MATERIAL E PST ---
    for (int t = 0; t < 6; ++t) {
        TipoPeca tipo = static_cast<TipoPeca>(t);

        // -- BRANCAS --
        Bitboard bb = tab.get_pecas(Cor::Branco, tipo);
        while (bb) {
            Casa sq = bit_para_casa(bb);
            pop_lsb(bb);

            // Usa PESOS para material
            switch (tipo) {
            case TipoPeca::Peao:   score += ValPecas[0]; break; // Peao (se quiser tunar depois, adicione em PESOS)
            case TipoPeca::Cavalo: score += PESOS.ValCavalo; break;
            case TipoPeca::Bispo:  score += PESOS.ValBispo;  break;
            case TipoPeca::Torre:  score += PESOS.ValTorre;  break;
            case TipoPeca::Dama:   score += PESOS.ValDama;   break;
            default: break;
            }

            switch (tipo) {
            case TipoPeca::Peao:   score += PstPeao[to_u8(sq)]; break;

            case TipoPeca::Cavalo:
                score += PstCavalo[to_u8(sq)];
                // Posto Avançado Branco (Rank 4,5,6)
                if (to_u8(sq) >= 24 && to_u8(sq) <= 55) {
                    if (ataques_peao_bb[to_u8(Cor::Preto)][to_u8(sq)] & peoes_brancos) {
                        score += PESOS.CavaloPostoAvancado;
                    }
                }
                break;

            case TipoPeca::Bispo:  score += PstBispo[to_u8(sq)]; break;

            case TipoPeca::Torre:
                score += PstTorre[to_u8(sq)];
                // Coluna Aberta?
                {
                    int file = to_u8(sq) % 8;
                    if (!(FileMasks[file] & peoes_brancos)) {
                        if (!(FileMasks[file] & peoes_pretos)) score += PESOS.TorreColunaAberta;
                        else score += PESOS.TorreColunaSemiAberta;
                    }
                }
                break;

            case TipoPeca::Dama:   score += PstDama[to_u8(sq)]; break;
            case TipoPeca::Rei:    score += PstRei[to_u8(sq)]; break;
            default: break;
            }
        }

        // -- PRETAS --
        bb = tab.get_pecas(Cor::Preto, tipo);
        while (bb) {
            Casa sq = bit_para_casa(bb);
            pop_lsb(bb);

            switch (tipo) {
            case TipoPeca::Peao:   score = score - ValPecas[0]; break;
            case TipoPeca::Cavalo: score = score - PESOS.ValCavalo; break;
            case TipoPeca::Bispo:  score = score - PESOS.ValBispo;  break;
            case TipoPeca::Torre:  score = score - PESOS.ValTorre;  break;
            case TipoPeca::Dama:   score = score - PESOS.ValDama;   break;
            default: break;
            }

            int idx = espelhar(to_u8(sq));
            switch (tipo) {
            case TipoPeca::Peao:   score = score - PstPeao[idx]; break;

            case TipoPeca::Cavalo:
                score = score - PstCavalo[idx];
                // Posto Avançado Preto (Rank 5,4,3)
                if (to_u8(sq) >= 16 && to_u8(sq) <= 47) {
                    if (ataques_peao_bb[to_u8(Cor::Branco)][to_u8(sq)] & peoes_pretos) {
                        score = score - PESOS.CavaloPostoAvancado;
                    }
                }
                break;

            case TipoPeca::Bispo:  score = score - PstBispo[idx]; break;

            case TipoPeca::Torre:
                score = score - PstTorre[idx];
                {
                    int file = to_u8(sq) % 8;
                    if (!(FileMasks[file] & peoes_pretos)) {
                        if (!(FileMasks[file] & peoes_brancos)) score = score - PESOS.TorreColunaAberta;
                        else score = score - PESOS.TorreColunaSemiAberta;
                    }
                }
                break;

            case TipoPeca::Dama:   score = score - PstDama[idx]; break;
            case TipoPeca::Rei:    score = score - PstRei[idx]; break;
            default: break;
            }
        }
    }

    // --- PAR DE BISPOS ---
    if ((int)_mm_popcnt_u64(tab.get_pecas(Cor::Branco, TipoPeca::Bispo)) >= 2) score += PESOS.BonusParDeBispos;
    if ((int)_mm_popcnt_u64(tab.get_pecas(Cor::Preto, TipoPeca::Bispo)) >= 2)  score = score - PESOS.BonusParDeBispos;

    // 2. Mobilidade (Usando PESOS dentro da função agora)
    score += avaliar_mobilidade(tab, Cor::Branco);
    score = score - avaliar_mobilidade(tab, Cor::Preto);

    // 3. Segurança do Rei
    score += avaliar_seguranca_rei(tab, Cor::Branco);
    score = score - avaliar_seguranca_rei(tab, Cor::Preto);

    // 4. Estrutura de Peões
    Termo score_peoes = AvaliacaoPeoes::avaliar(tab);
    score += score_peoes;

    // --- PENALIDADE DE DAMA PRECOCE ---
    int fase = calcular_fase(tab);

    if (fase > 15) {
        Bitboard dama_b = tab.get_pecas(Cor::Branco, TipoPeca::Dama);
        if (dama_b && !(dama_b & (1ULL << to_u8(Casa::D1)))) {
            score.mg -= PESOS.PenalidadeDamaPrecoce; // Usa valor do SPSA
        }

        Bitboard dama_p = tab.get_pecas(Cor::Preto, TipoPeca::Dama);
        if (dama_p && !(dama_p & (1ULL << to_u8(Casa::D8)))) {
            score.mg += PESOS.PenalidadeDamaPrecoce;
        }
    }

    // 5. Interpolação
    int pontuacao_final = (score.mg * fase + score.eg * (FASE_MAXIMA - fase)) / FASE_MAXIMA;
    pontuacao_final += 10;

    return (tab.get_lado_a_jogar() == Cor::Branco) ? pontuacao_final : -pontuacao_final;
}