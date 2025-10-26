// src/main.cpp

#include <iostream>
#include <iomanip> // Para std::hex
#include "Tabuleiro.h"
#include "tipos.h"
#include "Zobrist.h"

// --- Nova Função de Depuração ---
// Imprime um bitboard no formato 8x8 para visualização.
void print_bitboard(Bitboard bb) {
    std::cout << "\n";
    for (int linha = 7; linha >= 0; --linha) {
        std::cout << " " << (linha + 1) << " |";
        for (int coluna = 0; coluna <= 7; ++coluna) {
            Casa casa = static_cast<Casa>(linha * 8 + coluna);
            Bitboard mascara = (1ULL << to_u8(casa));
            std::cout << " " << ((bb & mascara) ? '1' : '.');
        }
        std::cout << std::endl;
    }
    std::cout << "   +----------------" << std::endl;
    std::cout << "     a b c d e f g h" << std::endl << std::endl;
}

int main()
{
	Zobrist::init(); // Inicializa as tabelas de Zobrist

    const std::string fen_posicao_inicial = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    Tabuleiro tab;
    tab.set_from_fen(fen_posicao_inicial);

    std::cout << "--- Testando o Parser FEN ---" << std::endl;
    std::cout << "O lado a jogar e: " << (tab.get_lado_a_jogar() == Cor::Branco ? "Branco" : "Preto") << std::endl;
    std::cout << "Peca em e1: " << static_cast<int>(to_u8(tab.get_peca_em(Casa::E1))) << " (ReiBranco = 6)" << std::endl;
    std::cout << "Peca em d8: " << static_cast<int>(to_u8(tab.get_peca_em(Casa::D8))) << " (DamaPreta = 11)" << std::endl;

    // --- Novo Teste: Verificando o Bitboard ---
    std::cout << "\n--- Testando a Populacao dos Bitboards ---" << std::endl;
    std::cout << "Bitboard dos Peoes Brancos:";

    Bitboard peoes_brancos_bb = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
    print_bitboard(peoes_brancos_bb);

	std::cout << "Bitboard dos Peoes Pretos:";
    print_bitboard(tab.get_pecas(Cor::Preto, TipoPeca::Peao));

	std::cout << "Bitboard dos Cavalos Brancos:";
    print_bitboard(tab.get_pecas(Cor::Branco, TipoPeca::Cavalo));

	std::cout << "Bitboard dos Cavalos Pretos:";
    print_bitboard(tab.get_pecas(Cor::Preto, TipoPeca::Cavalo));

    // --- Teste Final: Verificando a Chave Zobrist ---
    std::cout << "\n--- Testando a Chave Zobrist ---" << std::endl;
    std::cout << "Chave Zobrist da posicao inicial (hex): 0x"
        << std::hex << tab.get_chave_zobrist() << std::endl;


    return 0;
}