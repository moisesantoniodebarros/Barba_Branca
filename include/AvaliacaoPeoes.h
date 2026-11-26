#pragma once
#include "Tabuleiro.h"
#include "Pesos.h" // Precisa conhecer 'Termo'

// Tamanho da Hash de Peões (deve ser potência de 2)
const int PAWN_HASH_SIZE = 16384;

struct EntradaPawnHash {
    Bitboard chave;
    Termo pontuacao;
};

class AvaliacaoPeoes {
public:
    // Deve ser chamado uma vez no início do programa (Main/UCI)
    static void inicializar_mascaras();

    static void limpar_cache();

    static Termo avaliar(const Tabuleiro& tab);

private:
    static EntradaPawnHash tabela[PAWN_HASH_SIZE];

    static Bitboard calcular_hash_peoes(const Tabuleiro& tab);
    static Termo avaliar_lado(const Tabuleiro& tab, Cor cor, Bitboard nossos, Bitboard inimigos);
};