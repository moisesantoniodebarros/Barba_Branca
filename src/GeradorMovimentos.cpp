#include "GeradorMovimentos.h"
#include <intrin.h> // Essencial para a função _BitScanForward64 (MSVC)
#include <iostream>  // Incluído para depuração
#include "ataques.h"

// Função de depuração que você já tem no seu main.cpp.
// Vamos copiá-la para cá para usar localmente.
void print_bitboard2(Bitboard bb) {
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
    std::cout << "     a b c d e f g h" << std::endl;
}

// Usamos um namespace anônimo para "esconder" as funções auxiliares.
// Elas só serão visíveis dentro deste arquivo .cpp.
 
namespace {

// Tabela de ataques pré-calculada para o Cavalo.
// Copiada do meu bitboard.h original!
constexpr Bitboard ataques_cavalo_bb[64] = {
    0x0000000000020400, 0x0000000000050800, 0x00000000000A1100, 0x0000000000142200,
    0x0000000000284400, 0x0000000000508800, 0x0000000000A01000, 0x0000000000402000,
    0x0000000002040004, 0x0000000005080008, 0x000000000A110011, 0x0000000014220022,
    0x0000000028440044, 0x0000000050880088, 0x00000000A0100010, 0x0000000040200020,
    0x0000000204000402, 0x0000000508000805, 0x0000000A1100110A, 0x0000001422002214,
    0x0000002844004428, 0x0000005088008850, 0x000000A0100010A0, 0x0000004020002040,
    0x0000020400040200, 0x0000050800080500, 0x00000A1100110A00, 0x0000142200221400,
    0x0000284400442800, 0x0000508800885000, 0x0000A0100010A000, 0x0000402000204000,
    0x0002040004020000, 0x0005080008050000, 0x000A1100110A0000, 0x0014220022140000,
    0x0028440044280000, 0x0050880088500000, 0x00A0100010A00000, 0x0040200020400000,
    0x0204000402000000, 0x0508000805000000, 0x0A1100110A000000, 0x1422002214000000,
    0x2844004428000000, 0x5088008850000000, 0xA0100010A0000000, 0x4020002040000000,
    0x0400040200000000, 0x0800080500000000, 0x1100110A00000000, 0x2200221400000000,
    0x4400442800000000, 0x8800885000000000, 0x100010A000000000, 0x2000204000000000,
    0x0004020000000000, 0x0008050000000000, 0x00110A0000000000, 0x0022140000000000,
    0x0044280000000000, 0x0088500000000000, 0x0010A00000000000, 0x0020400000000000
};

// === Pré-cálculos globais (constantes) ===
constexpr Bitboard FILEIRA_2 = 0x000000000000FF00ULL;
constexpr Bitboard FILEIRA_7 = 0x00FF000000000000ULL;
// Tabela de ataques de peão (capturas diagonais)
// Copiada do meu bitboard.h original!
constexpr Bitboard ataques_peao_bb[to_u8(Cor::NUM_CORES)][64] = {
    { // BRANCO
        0x0000000000000200,0x0000000000000500,0x0000000000000A00,0x0000000000001400,0x0000000000002800,0x0000000000005000,0x000000000000A000,0x0000000000004000,
        0x0000000000020000,0x0000000000050000,0x00000000000A0000,0x0000000000140000,0x0000000000280000,0x0000000000500000,0x0000000000A00000,0x0000000000400000,
        0x0000000002000000,0x0000000005000000,0x000000000A000000,0x0000000014000000,0x0000000028000000,0x0000000050000000,0x00000000A0000000,0x0000000040000000,
        0x0000000200000000,0x0000000500000000,0x0000000A00000000,0x0000001400000000,0x0000002800000000,0x0000005000000000,0x000000A000000000,0x0000004000000000,
        0x0000020000000000,0x0000050000000000,0x00000A0000000000,0x0000140000000000,0x0000280000000000,0x0000500000000000,0x0000A00000000000,0x0000400000000000,
        0x0002000000000000,0x0005000000000000,0x000A000000000000,0x0014000000000000,0x0028000000000000,0x0050000000000000,0x00A0000000000000,0x0040000000000000,
        0x0200000000000000,0x0500000000000000,0x0A00000000000000,0x1400000000000000,0x2800000000000000,0x5000000000000000,0xA000000000000000,0x4000000000000000,
        0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,
    },
    { // PRETO
        0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,0x0000000000000000,
        0x0000000000000002,0x0000000000000005,0x000000000000000A,0x0000000000000014,0x0000000000000028,0x0000000000000050,0x00000000000000A0,0x0000000000000040,
        0x0000000000000200,0x0000000000000500,0x0000000000000A00,0x0000000000001400,0x0000000000002800,0x0000000000005000,0x000000000000A000,0x0000000000004000,
        0x0000000000020000,0x0000000000050000,0x00000000000A0000,0x0000000000140000,0x0000000000280000,0x0000000000500000,0x0000000000A00000,0x0000000000400000,
        0x0000000002000000,0x0000000005000000,0x000000000A000000,0x0000000014000000,0x0000000028000000,0x0000000050000000,0x00000000A0000000,0x0000000040000000,
        0x0000000200000000,0x0000000500000000,0x0000000A00000000,0x0000001400000000,0x0000002800000000,0x0000005000000000,0x000000A000000000,0x0000004000000000,
        0x0000020000000000,0x0000050000000000,0x00000A0000000000,0x0000140000000000,0x0000280000000000,0x0000500000000000,0x0000A00000000000,0x0000400000000000,
        0x0002000000000000,0x0005000000000000,0x000A000000000000,0x0014000000000000,0x0028000000000000,0x0050000000000000,0x00A0000000000000,0x0040000000000000,
    }
};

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

// Adicionamos uma função helper para criar movimentos de promoção
void add_movimento_peao(ListaMovimentos& lista, Casa de, Casa para) {
    const u8 linha_para = to_u8(para) / 8; // Linha 0 (rank 1) a 7 (rank 8)

    if (linha_para == 7 || linha_para == 0) { // Chegou na última fileira?
        lista.emplace_back(de, para, MovimentoFlag::Promocao, TipoPeca::Dama); // Dama (padrão)
        lista.emplace_back(de, para, MovimentoFlag::Promocao, TipoPeca::Torre);
        lista.emplace_back(de, para, MovimentoFlag::Promocao, TipoPeca::Cavalo);
        lista.emplace_back(de, para, MovimentoFlag::Promocao, TipoPeca::Bispo);
    }
    else {
        lista.emplace_back(de, para); // Movimento normal
    }
}





// === Geração para BRANCAS ===
inline void gerar_movimentos_peoes_brancas(const Tabuleiro& tab, ListaMovimentos& lista) {
    const Bitboard peoes = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
    const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);
    const Bitboard rivais = tab.get_pecas_por_cor(Cor::Preto);

    // Avanço simples
    Bitboard avancos = (peoes << 8) & ~ocupadas;
    for (Bitboard b = avancos; b; pop_lsb(b)) {
        Casa para = bit_para_casa(b);
        Casa de = static_cast<Casa>(to_u8(para) - 8);
        add_movimento_peao(lista, de, para);
    }

    // Avanço duplo
    Bitboard avancos_duplos = ((peoes & FILEIRA_2) << 16) & ~ocupadas & ~(ocupadas << 8);
    for (Bitboard b = avancos_duplos; b; pop_lsb(b)) {
        Casa para = bit_para_casa(b);
        Casa de = static_cast<Casa>(to_u8(para) - 16);
        lista.emplace_back(de, para);
    }

    // Capturas
    for (Bitboard b = peoes; b; pop_lsb(b)) {
        Casa de = bit_para_casa(b);
        Bitboard ataques = ataques_peao_bb[0][to_u8(de)] & rivais; // 0 = Branco
        while (ataques) {
            Casa para = bit_para_casa(ataques);
            add_movimento_peao(lista, de, para);
            pop_lsb(ataques);
        }
    }

    // En passant
    Casa casa_ep = tab.get_casa_en_passant();
    if (casa_ep != Casa::CasaNula) {
        Bitboard peoes_ep = peoes & ataques_peao_bb[1][to_u8(casa_ep)]; // 1 = Preto (rival)
        for (Bitboard b = peoes_ep; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);
            lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant);
        }
    }
}

// === Geração para PRETAS ===
inline void gerar_movimentos_peoes_pretas(const Tabuleiro& tab, ListaMovimentos& lista) {
    const Bitboard peoes = tab.get_pecas(Cor::Preto, TipoPeca::Peao);
    const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);
    const Bitboard rivais = tab.get_pecas_por_cor(Cor::Branco);

    // Avanço simples
    Bitboard avancos = (peoes >> 8) & ~ocupadas;
    for (Bitboard b = avancos; b; pop_lsb(b)) {
        Casa para = bit_para_casa(b);
        Casa de = static_cast<Casa>(to_u8(para) + 8);
        add_movimento_peao(lista, de, para);
    }

    // Avanço duplo
    Bitboard avancos_duplos = ((peoes & FILEIRA_7) >> 16) & ~ocupadas & ~(ocupadas >> 8);
    for (Bitboard b = avancos_duplos; b; pop_lsb(b)) {
        Casa para = bit_para_casa(b);
        Casa de = static_cast<Casa>(to_u8(para) + 16);
        lista.emplace_back(de, para);
    }

    // Capturas
    for (Bitboard b = peoes; b; pop_lsb(b)) {
        Casa de = bit_para_casa(b);
        Bitboard ataques = ataques_peao_bb[1][to_u8(de)] & rivais; // 1 = Preto
        while (ataques) {
            Casa para = bit_para_casa(ataques);
            add_movimento_peao(lista, de, para);
            pop_lsb(ataques);
        }
    }

    // En passant
    Casa casa_ep = tab.get_casa_en_passant();
    if (casa_ep != Casa::CasaNula) {
        Bitboard peoes_ep = peoes & ataques_peao_bb[0][to_u8(casa_ep)]; // 0 = Branco (rival)
        for (Bitboard b = peoes_ep; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);
            lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant);
        }
    }
}

// === Interface unificada ===
inline void gerar_movimentos_peoes(const Tabuleiro& tab, ListaMovimentos& lista) {
    if (tab.get_lado_a_jogar() == Cor::Branco)
        gerar_movimentos_peoes_brancas(tab, lista);
    else
        gerar_movimentos_peoes_pretas(tab, lista);
}


inline void gerar_movimentos_cavaleiros(const Tabuleiro& tab, ListaMovimentos& lista) {
    const Cor cor = tab.get_lado_a_jogar();
    const Bitboard cavaleiros = tab.get_pecas(cor, TipoPeca::Cavalo);
    const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);

    // Loop sobre cavaleiros (pop_lsb é rápido, usa tzcnt/bsf)
    for (Bitboard b = cavaleiros; b; pop_lsb(b)) {
        const Casa de = bit_para_casa(b);

        // Calcula ataques e remove casas ocupadas por amigos
        Bitboard destinos = ataques_cavalo_bb[to_u8(de)] & ~pecas_amigas;

        // Gera movimentos
        while (destinos) {
            const Casa para = bit_para_casa(destinos);
            lista.emplace_back(de, para);
            pop_lsb(destinos);
        }
    }
}

void gerar_movimentos_bispos(const Tabuleiro& tab, ListaMovimentos& lista) {
    const Cor cor = tab.get_lado_a_jogar();
    const Bitboard bispos = tab.get_pecas(cor, TipoPeca::Bispo);
    const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);

	cor == Cor::Branco ? std::cout << "Gerando movimentos para bispos brancos." << std::endl 
		: std::cout << "Gerando movimentos para bispos pretos." << std::endl;
	std::cout << "Bispos bitboard:" << std::endl;
	print_bitboard2(bispos); // Depuração

	std::cout << "Peças amigas bitboard:" << std::endl; 
	print_bitboard2(pecas_amigas); // Depuração


    for (Bitboard b = bispos; b; pop_lsb(b)) {
        const Casa de = bit_para_casa(b);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);

		std::cout << "Ocupadas bitboard:" << std::endl;
		print_bitboard2(ocupadas); // Depuração
        Bitboard destinos = Ataques::get_ataques_bispo(de, ocupadas);// &~pecas_amigas;
		std::cout << "Destinos bitboard para bispo em " << to_u8(de) << ":" << std::endl;
		print_bitboard2(destinos); // Depuração

        while (destinos) {
            const Casa para = bit_para_casa(destinos);
            lista.emplace_back(de, para);
            pop_lsb(destinos);
        }
    }
}

void gerar_movimentos_torres(const Tabuleiro& tab, ListaMovimentos& lista) {
    const Cor cor = tab.get_lado_a_jogar();
    const Bitboard torres = tab.get_pecas(cor, TipoPeca::Torre);
    const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);

    for (Bitboard b = torres; b; pop_lsb(b)) {
        const Casa de = bit_para_casa(b);
        Bitboard destinos = Ataques::get_ataques_torre(de, 0) & ~pecas_amigas; // Ocupadas = 0 por enquanto

        while (destinos) {
            const Casa para = bit_para_casa(destinos);
            lista.emplace_back(de, para);
            pop_lsb(destinos);
        }
    }
}



// ... e assim por diante para bispos, torres, damas e rei

} // fim do namespace anônimo

// Implementação da função pública
void GeradorMovimentos::gerar_movimentos(const Tabuleiro& tab, ListaMovimentos& lista) {



    // Limpa a lista para garantir que ela não contenha movimentos antigos
    lista.clear();

    // Chama os geradores para cada tipo de peça
    //gerar_movimentos_peoes(tab, lista);
    //gerar_movimentos_cavaleiros(tab, lista);
    gerar_movimentos_bispos(tab, lista);
    //gerar_movimentos_torres(tab, lista);
    // TODO: dama e rei
    // ...
}