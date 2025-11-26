#include "Avaliacao.h"
#include "bit_utils.h"
#include "ataques.h"
#include "ataques_precalculados.h" 
#include <algorithm>
#include <immintrin.h> 

#ifdef _MSC_VER
#include <intrin.h>
#endif

// =========================================================
// DEFINIÇÕES LOCAIS E HELPERS
// =========================================================

// Redefinimos aqui para garantir acesso local sem conflito de namespace
constexpr Bitboard FILEIRA_2_LOC = 0x000000000000FF00ULL;
constexpr Bitboard FILEIRA_7_LOC = 0x00FF000000000000ULL;

// Helper para espelhar casa (A1 -> A8) para as Pretas
inline int espelhar(int sq) {
    return sq ^ 56;
}

// =========================================================
// 1. CONSTANTES DE AVALIAÇÃO (TUNING)
// =========================================================

// Pesos para cálculo de fase: Cavalo=1, Bispo=1, Torre=2, Dama=4
const int Avaliacao::PesosFase[6] = { 0, 1, 1, 2, 4, 0 };

// Valores Materiais { MG, EG }
// No final (EG), peões valem mais e damas um pouco menos
const Termo Avaliacao::ValPecas[6] = {
    { 100,  110 }, // Peão
    { 320,  280 }, // Cavalo
    { 330,  300 }, // Bispo
    { 500,  550 }, // Torre
    { 900,  950 }, // Dama
    { 0,      0 }  // Rei
};

// --- PIECE SQUARE TABLES (PST) ---
// Adaptadas para Termo {MG, EG}. 
// MG = Valores posicionais para abertura/meio-jogo.
// EG = Valores para finais (reis centralizados, peões avançados).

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

// PST Rei: Diferença drástica entre MG (Segurança) e EG (Atividade)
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

// =========================================================
// 2. AVALIAÇÃO DE SEGURANÇA DO REI
// =========================================================

// Penalidade baseada no número de atacantes na zona do rei
static const int TabelaPenalidadeRei[16] = {
    0, 0, 10, 30, 70, 120, 180, 250, 350, 450, 600, 700, 800, 900, 900, 900
};

// Peso do atacante: {MG, EG}
static const Termo PesoAtacante[6] = {
    {0, 0}, {2, 1}, {2, 1}, {3, 2}, {5, 3}, {0, 0}
};

Termo Avaliacao::avaliar_seguranca_rei(const Tabuleiro& tab, Cor cor) {
    Bitboard rei_bb = tab.get_pecas(cor, TipoPeca::Rei);
    if (!rei_bb) return { 0, 0 };

    Casa casa_rei = bit_para_casa(rei_bb);
    if (casa_rei == Casa::CasaNula) return { 0,0 };

    // 1. Zona do Rei (Ring): Casas vizinhas
    // Usa a tabela pré-calculada do namespace anônimo do attacks_precalculated.h
    // Como está em namespace anônimo no header, é visível aqui.
    Bitboard zona_rei = ataques_rei_bb[to_u8(casa_rei)];

    // Expande a zona ligeiramente para a frente
    if (cor == Cor::Branco) zona_rei |= (zona_rei << 8);
    else                    zona_rei |= (zona_rei >> 8);

    Termo penalidade = { 0, 0 };
    int contador_atacantes = 0;
    int peso_ataque = 0;

    Cor inimigo = (cor == Cor::Branco) ? Cor::Preto : Cor::Branco;
    Bitboard ocupadas = tab.get_ocupadas();

    // Loop tipos de peças inimigas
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

            // Se ataca a zona do rei
            if (atk_bb & zona_rei) {
                contador_atacantes++;
                peso_ataque += PesoAtacante[t].mg;

                // Penalidade extra se ataca diretamente o Rei
                if (atk_bb & rei_bb) peso_ataque += 3;
            }
        }
    }

    if (contador_atacantes > 1) {
        int indice = std::min(15, contador_atacantes * peso_ataque / 4);
        penalidade.mg = TabelaPenalidadeRei[indice];
        penalidade.eg = TabelaPenalidadeRei[indice] / 10;
    }

    // 2. Escudo de Peões (Pawn Shield)
    Bitboard peoes_amigos = tab.get_pecas(cor, TipoPeca::Peao);
    Bitboard escudo = zona_rei & peoes_amigos;

    // Usa as constantes locais para evitar erro de linkage
    Bitboard fileira_segunda = (cor == Cor::Branco) ? FILEIRA_2_LOC : FILEIRA_7_LOC;

    // Penaliza se tiver poucos peões na frente
    int falhas = 3 - (int)_mm_popcnt_u64(escudo); // Simples
    penalidade.mg += falhas * 10;

    return { -penalidade.mg, -penalidade.eg };
}

// =========================================================
// 3. FUNÇÕES PRINCIPAIS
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

    return std::min(fase, FASE_MAXIMA);
}

int Avaliacao::avaliar(const Tabuleiro& tab) {
    Termo score = { 0, 0 };

    // --- BRANCAS ---
    for (int t = 0; t < 6; ++t) {
        TipoPeca tipo = static_cast<TipoPeca>(t);
        Bitboard bb = tab.get_pecas(Cor::Branco, tipo);
        while (bb) {
            Casa sq = bit_para_casa(bb);
            pop_lsb(bb);
            score += ValPecas[t];

            // Adiciona valor da tabela correta
            switch (tipo) {
            case TipoPeca::Peao:   score += PstPeao[to_u8(sq)]; break;
            case TipoPeca::Cavalo: score += PstCavalo[to_u8(sq)]; break;
            case TipoPeca::Bispo:  score += PstBispo[to_u8(sq)]; break;
            case TipoPeca::Torre:  score += PstTorre[to_u8(sq)]; break;
            case TipoPeca::Dama:   score += PstDama[to_u8(sq)]; break;
            case TipoPeca::Rei:    score += PstRei[to_u8(sq)]; break;
            default: break;
            }
        }
    }

    // --- PRETAS ---
    for (int t = 0; t < 6; ++t) {
        TipoPeca tipo = static_cast<TipoPeca>(t);
        Bitboard bb = tab.get_pecas(Cor::Preto, tipo);
        while (bb) {
            Casa sq = bit_para_casa(bb);
            pop_lsb(bb);
            score = score - ValPecas[t];

            // Subtrai valor da tabela (com índice espelhado)
            int idx = espelhar(to_u8(sq));
            switch (tipo) {
            case TipoPeca::Peao:   score = score - PstPeao[idx]; break;
            case TipoPeca::Cavalo: score = score - PstCavalo[idx]; break;
            case TipoPeca::Bispo:  score = score - PstBispo[idx]; break;
            case TipoPeca::Torre:  score = score - PstTorre[idx]; break;
            case TipoPeca::Dama:   score = score - PstDama[idx]; break;
            case TipoPeca::Rei:    score = score - PstRei[idx]; break;
            default: break;
            }
        }
    }

    // --- SEGURANÇA DO REI ---
    score += avaliar_seguranca_rei(tab, Cor::Branco);
    score = score - avaliar_seguranca_rei(tab, Cor::Preto);

    // --- INTERPOLAÇÃO DE FASE ---
    int fase = calcular_fase(tab);

    // Fórmula de interpolação linear
    int pontuacao_final = (score.mg * fase + score.eg * (FASE_MAXIMA - fase)) / FASE_MAXIMA;

    // Bônus de Iniciativa
    pontuacao_final += 10;

    // Perspectiva do lado a jogar
    return (tab.get_lado_a_jogar() == Cor::Branco) ? pontuacao_final : -pontuacao_final;
}