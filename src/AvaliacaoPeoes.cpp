#include "AvaliacaoPeoes.h"
#include "bit_utils.h"
#include "Zobrist.h"
#include "Pesos.h" // <--- IMPORTANTE: Incluir para acessar PESOS
#include <cstring>

// =========================================================
// MÁSCARAS DE BITS
// =========================================================
static Bitboard MaskColuna[8];
static Bitboard MaskVizinhos[8];
static Bitboard MaskFrente[2][64];
static Bitboard MaskPassado[2][64];

// =========================================================
// INICIALIZAÇÃO E CACHE
// =========================================================

static thread_local EntradaPawnHash tabela[PAWN_HASH_SIZE];

void AvaliacaoPeoes::inicializar_mascaras() {
    for (int i = 0; i < 8; ++i) {
        MaskColuna[i] = 0x0101010101010101ULL << i;
        MaskVizinhos[i] = 0ULL;
        if (i > 0) MaskVizinhos[i] |= MaskColuna[i - 1];
        if (i < 7) MaskVizinhos[i] |= MaskColuna[i + 1];
    }

    for (int cor = 0; cor < 2; ++cor) {
        for (int sq = 0; sq < 64; ++sq) {
            int rank = sq / 8;
            Bitboard frente = 0ULL;
            for (int r = 0; r < 8; ++r) {
                if ((cor == 0 && r > rank) || (cor == 1 && r < rank)) {
                    frente |= (0xFFULL << (r * 8));
                }
            }
            MaskFrente[cor][sq] = frente & MaskColuna[sq % 8];
            MaskPassado[cor][sq] = (MaskColuna[sq % 8] | MaskVizinhos[sq % 8]) & frente;
        }
    }
}

void AvaliacaoPeoes::limpar_cache() {
    std::memset(tabela, 0, sizeof(tabela));
}

Bitboard AvaliacaoPeoes::calcular_hash_peoes(const Tabuleiro& tab) {
    Bitboard hash = 0;
    Bitboard brancos = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
    while (brancos) {
        Casa sq = bit_para_casa(brancos);
        pop_lsb(brancos);
        hash ^= Zobrist::peca_keys[to_u8(Peca::PeaoBranco)][to_u8(sq)];
    }
    Bitboard pretos = tab.get_pecas(Cor::Preto, TipoPeca::Peao);
    while (pretos) {
        Casa sq = bit_para_casa(pretos);
        pop_lsb(pretos);
        hash ^= Zobrist::peca_keys[to_u8(Peca::PeaoPreto)][to_u8(sq)];
    }
    return hash;
}

// =========================================================
// LÓGICA PRINCIPAL (Agora usando PESOS)
// =========================================================

Termo AvaliacaoPeoes::avaliar(const Tabuleiro& tab) {
    Bitboard key = calcular_hash_peoes(tab);
    int index = key & (PAWN_HASH_SIZE - 1);

    if (tabela[index].chave == key) {
        return tabela[index].pontuacao;
    }

    Bitboard peoes_brancos = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
    Bitboard peoes_pretos = tab.get_pecas(Cor::Preto, TipoPeca::Peao);

    Termo score = { 0, 0 };
    score += avaliar_lado(tab, Cor::Branco, peoes_brancos, peoes_pretos);
    Termo score_preto = avaliar_lado(tab, Cor::Preto, peoes_pretos, peoes_brancos);

    score.mg -= score_preto.mg;
    score.eg -= score_preto.eg;

    tabela[index].chave = key;
    tabela[index].pontuacao = score;

    return score;
}

Termo AvaliacaoPeoes::avaliar_lado(const Tabuleiro& tab, Cor cor, Bitboard nossos_peoes, Bitboard op_peoes) {
    Termo score = { 0, 0 };
    Bitboard b = nossos_peoes;
    int idx_cor = (cor == Cor::Branco) ? 0 : 1;

    while (b) {
        Casa sq = bit_para_casa(b);
        pop_lsb(b);

        int rank = to_u8(sq) / 8;
        int file = to_u8(sq) % 8;
        int rank_relativo = (cor == Cor::Branco) ? rank : 7 - rank;

        // --- 1. CONTROLE DO CENTRO (Usando PESOS) ---
        if (rank_relativo == 3) {
            // Centro Forte (e4/d4)
            if (file == 3 || file == 4) {
                score += PESOS.PeaoCentroForte;
            }
            // Centro Médio (c4/f4)
            else if (file == 2 || file == 5) {
                score += PESOS.PeaoCentroMedio;
            }
        }

        // --- 2. PEÃO PASSADO ---
        if ((MaskPassado[idx_cor][to_u8(sq)] & op_peoes) == 0) {
            score += PESOS.PeaoPassado[rank_relativo];
        }

        // --- 3. PEÃO ISOLADO ---
        if ((MaskVizinhos[file] & nossos_peoes) == 0) {
            score += PESOS.PeaoIsolado;
        }
        else {
            // --- 4. CONECTADO & PHALANX ---
            if (MaskVizinhos[file] & nossos_peoes) {
                score += PESOS.PeaoConectado; // <--- Variável adicionada no Pesos.h

                // Phalanx (Vizinho no mesmo rank)
                Bitboard vizinhos_mesmo_rank = MaskVizinhos[file] & (0xFFULL << (rank * 8));
                if (vizinhos_mesmo_rank & nossos_peoes) {
                    score += PESOS.PeaoPhalanx; // <--- Variável adicionada no Pesos.h
                }
            }
        }

        // --- 5. PEÃO DOBRADO ---
        if (MaskFrente[idx_cor][to_u8(sq)] & nossos_peoes) {
            score += PESOS.PeaoDobrado; // <--- Variável adicionada no Pesos.h
        }
    }

    return score;
}