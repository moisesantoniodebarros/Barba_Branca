// src/Barba_Branca.cpp

#include "UCI.h"
#include "ataques.h"
#include "Zobrist.h"
#include "bit_tabl.h"

#include <windows.h>
#include <clocale>
#include <iostream>

// Imprime um bitboard no formato 8x8 para visualização.
void print3_bitboard(Bitboard bb) {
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

static const char* casa3_para_str[64] = {
    "a1", "b1", "c1", "d1", "e1", "f1", "g1", "h1",
    "a2", "b2", "c2", "d2", "e2", "f2", "g2", "h2",
    "a3", "b3", "c3", "d3", "e3", "f3", "g3", "h3",
    "a4", "b4", "c4", "d4", "e4", "f4", "g4", "h4",
    "a5", "b5", "c5", "d5", "e5", "f5", "g5", "h5",
    "a6", "b6", "c6", "d6", "e6", "f6", "g6", "h6",
    "a7", "b7", "c7", "d7", "e7", "f7", "g7", "h7",
    "a8", "b8", "c8", "d8", "e8", "f8", "g8", "h8"
};

int main() {
    // --- Configuração Inicial do Programa ---
    setlocale(LC_ALL, ".UTF8");
    SetConsoleOutputCP(CP_UTF8);

    // Inicializa os subsistemas do motor
    Zobrist::init();
    Ataques::init();
    BitTabl::init();

    // --- Inicia o Motor ---
    UCI uci;
    uci.loop();
    return 0;
}

/*
for (Casa de = Casa::A1; de <= Casa::H8; de = static_cast<Casa>(static_cast<int>(de) + 1)) {
    //std::cout << casa3_para_str[static_cast<int>(casa)] << std::endl;
    for (Casa para = Casa::A1; para <= Casa::H8; para = static_cast<Casa>(static_cast<int>(para) + 1)) {
        Bitboard linha_entre = BitTabl::get_linha_entre(de, para);
        if (de == Casa::C1 && para == Casa::B2) {
            std::cout << "Linha entre " << casa3_para_str[static_cast<int>(de)] << " e " << casa3_para_str[static_cast<int>(para)] << ":" << std::endl;
            print3_bitboard(linha_entre);
        }
        if (de == Casa::C1 && para == Casa::A3) {
            std::cout << "Linha entre " << casa3_para_str[static_cast<int>(de)] << " e " << casa3_para_str[static_cast<int>(para)] << ":" << std::endl;
            print3_bitboard(linha_entre);
        }

        if (de == Casa::D4 && para == Casa::E5) {
            std::cout << "Linha entre " << casa3_para_str[static_cast<int>(de)] << " e " << casa3_para_str[static_cast<int>(para)] << ":" << std::endl;
            print3_bitboard(linha_entre);
        }

        if (de == Casa::D4 && para == Casa::F6) {
            std::cout << "Linha entre " << casa3_para_str[static_cast<int>(de)] << " e " << casa3_para_str[static_cast<int>(para)] << ":" << std::endl;
            print3_bitboard(linha_entre);
        }

        if (de == Casa::D4 && para == Casa::C4) {
            std::cout << "Linha entre " << casa3_para_str[static_cast<int>(de)] << " e " << casa3_para_str[static_cast<int>(para)] << ":" << std::endl;
            print3_bitboard(linha_entre);
        }

        if (de == Casa::D4 && para == Casa::A4) {
            std::cout << "Linha entre " << casa3_para_str[static_cast<int>(de)] << " e " << casa3_para_str[static_cast<int>(para)] << ":" << std::endl;
            print3_bitboard(linha_entre);
        }

        if (de == Casa::C1 && para == Casa::C2) {
            std::cout << "Linha entre " << casa3_para_str[static_cast<int>(de)] << " e " << casa3_para_str[static_cast<int>(para)] << ":" << std::endl;
            print3_bitboard(linha_entre);
        }

        if (de == Casa::C1 && para == Casa::C3) {
            std::cout << "Linha entre " << casa3_para_str[static_cast<int>(de)] << " e " << casa3_para_str[static_cast<int>(para)] << ":" << std::endl;
            print3_bitboard(linha_entre);
        }
    }

}
*/

/*
#include "UCI.h"
#include "ataques.h"
#include "Zobrist.h"
#include <windows.h>
#include <clocale>
#include <iostream>

int main() {
    setlocale(LC_ALL, ".UTF8");
    SetConsoleOutputCP(CP_UTF8);

    // Inicializa os subsistemas
    Zobrist::init();
    Ataques::init();

    // --- INÍCIO DO CÓDIGO DE TESTE AUTOMÁTICO ---

    std::cout << "Iniciando teste de performance automatico..." << std::endl;

    UCI uci_instance; // Cria uma instância da classe

    // Simula o comando "position startpos"
    std::stringstream position_ss("startpos");
    uci_instance.uci_position(position_ss); // Chama o método diretamente

    // Simula o comando "go perft 5"
    std::stringstream go_ss("perft 5");
    uci_instance.uci_go(go_ss); // Chama o método go, que por sua vez chamará perft_test

    std::cout << "Teste concluido." << std::endl;

    // --- FIM DO CÓDIGO DE TESTE ---

    return 0;
}
*/







//Comentei todo o código para que se precisar de alguma função de depuração, já esteja tudo aqui.   
/*
// src/main.cpp

#include <iostream>
#include <iomanip> // Para std::hex
#include "Tabuleiro.h"
#include "tipos.h"
#include "Zobrist.h"
#include "GeradorMovimentos.h"
#include <clocale> // Para setlocale
#include <windows.h> // Para SetConsoleOutputCP
#include <intrin.h> // Para _BitScanForward64
#include "ataques.h"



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

// Pega o índice do bit menos significativo (LSB - Least Significant Bit)
inline Casa bit_para_casa(Bitboard b) {
    unsigned long index;
    _BitScanForward64(&index, b);
    return static_cast<Casa>(index);
}

// Remove o bit menos significativo de um bitboard
inline void pop_lsb(Bitboard& b) {
    b &= b - 1;
}

int main()
{    
	Zobrist::init(); // Inicializa as tabelas de Zobrist

    const std::string fen_posicao_inicial = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    //const std::string fen_posicao_inicial = "r3k2r/ppp2ppp/2n5/5pP1/3p4/4PN2/PPPP1P1P/R3K2R w KQkq g6 0 1";
    //const std::string fen_posicao_inicial = "r3k2r/ppp2ppp/2n5/3p1b2/4P3/8/PPPP1PPP/R3K2R b KQkq e3 0 1";
    //const std::string fen_posicao_inicial = "r3k2r/ppp2ppp/2n5/5b2/3pP3/8/PPPP1PPP/R3K2R b KQkq d3 0 1";
    //const std::string fen_posicao_inicial = "3rk2r/ppp1Bppp/2n5/8/3pP3/2P5/PP1P1PPP/R3K2R w KQkq e3 0 1";
	//const std::string fen_posicao_inicial = "2k5/8/8/3R4/8/8/8/3K4 w - - 0 1";
    //const std::string fen_posicao_inicial = "3rk2r/ppp1Bppp/2n5/8/3pP3/2Pb4/PP1P1PPP/R3K2R b KQkq e3 0 1";
    //const std::string fen_posicao_inicial = "3rk2r/ppp1Bppp/2n5/8/3p4/2Pb4/PP1P1PPP/R3K2R b KQkq e3 0 1";
    //const std::string fen_posicao_inicial = "3rk2r/ppp1Bppp/2n3p1/8/3p4/2Pb4/PP1P1PPP/R3K2R b KQkq e3 0 1";
    //const std::string fen_posicao_inicial = "3rk2r/ppp1Bppp/2n5/8/3pP3/2Pb4/PP1P1BPP/R3K2R b KQkq e3 0 1";
    //const std::string fen_posicao_inicial = "3rk2r/ppp1Bppp/2n5/8/3pP3/2Pb4/PP1P2PP/R3K2R w KQkq e3 0 1";
    //const std::string fen_posicao_inicial = "3rk2r/ppp2ppp/2n5/8/3pP3/2Pb4/PP1P1BPP/R3K2R w KQkq e3 0 1";
    //const std::string fen_posicao_inicial = "b2rk2r/pppbBppp/2n5/8/3pP3/2Pb4/PP1P1PPP/R3K1BR b KQkq e3 0 1";

	//std::cin;// Pausa para ver a saída no Windows
    //Ataques::generate_all_magics();
	//Ataques::print_magics_formatted();
    
	Ataques::init();

    //Ataques::debug_masks_and_magics();

    
	//print_bitboard(Ataques::mask_bishop_attacks(0));
	//print_bitboard(Ataques::bishop_attacks_on_the_fly(0, 0));

    //print_bitboard(Ataques::mask_bishop_attacks(28));
	//print_bitboard(Ataques::bishop_attacks_on_the_fly(28, 0));
    
    
    //Ataques::testar_bishop_attacks();

    //Ataques::debug_check_first_squares();

	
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

    // 1. Ativa a formatação hexadecimal
    std::cout << std::hex;
    std::cout << "\n--- Testando a Chave Zobrist ---" << std::endl;
    std::cout << "Chave Zobrist da posicao inicial (hex): 0x"
        << tab.get_chave_zobrist() << std::endl;

    // 2. RETORNA PARA A FORMATAÇÃO DECIMAL para o resto do programa
    std::cout << std::dec;
	
    // --- Teste do Gerador de Movimentos ---
    std::cout << "\n--- Testando o Gerador de Movimentos ---" << std::endl;

    ListaMovimentos lista;
    using namespace GeradorMovimentos;
    gerar_movimentos(tab, lista);

    std::cout << "Numero de movimentos encontrados (Torre): " << lista.size() << std::endl;
    //std::cout << "Valor esperado: 20" << std::endl;

    */

    /*
    std::cout << "Numero 16 => " << int(bit_para_casa(16)) << std::endl;
    std::cout << "Numero 24 => " << int(bit_para_casa(24)) << std::endl;
	Bitboard N = 24;
	std::cout << "Valor inicial: " << N << std::endl;
    pop_lsb(N);
    std::cout << "pop_lsb do numero 24 => " << N << std::endl;
    */
/*
    return 0;
}
*/