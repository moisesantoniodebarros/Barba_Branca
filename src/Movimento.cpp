#include "Movimento.h"
#include "GeradorMovimentos.h" // Necessário para gerar a lista de lances

// Tabela de conversão para transformar um enum Casa em sua representação de string.
// Isso é muito mais rápido do que calcular a string toda vez.
static const char* casa_para_str[64] = {
    "a1", "b1", "c1", "d1", "e1", "f1", "g1", "h1",
    "a2", "b2", "c2", "d2", "e2", "f2", "g2", "h2",
    "a3", "b3", "c3", "d3", "e3", "f3", "g3", "h3",
    "a4", "b4", "c4", "d4", "e4", "f4", "g4", "h4",
    "a5", "b5", "c5", "d5", "e5", "f5", "g5", "h5",
    "a6", "b6", "c6", "d6", "e6", "f6", "g6", "h6",
    "a7", "b7", "c7", "d7", "e7", "f7", "g7", "h7",
    "a8", "b8", "c8", "d8", "e8", "f8", "g8", "h8"
};

/**
 * @brief Implementação da conversão do movimento para string UCI.
 */
std::string Movimento::to_uci_string() const {
    // Começa com a string base "de"-"para"
    std::string uci = std::string(casa_para_str[to_u8(de)]) + std::string(casa_para_str[to_u8(para)]);

    // Se for uma promoção, adiciona a letra da peça de promoção em minúscula
    if ((flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum) {
        switch (peca_promocao) {
        case TipoPeca::Dama:   uci += 'q'; break;
        case TipoPeca::Torre:  uci += 'r'; break;
        case TipoPeca::Bispo:  uci += 'b'; break;
        case TipoPeca::Cavalo: uci += 'n'; break;
        default: break; // Não deve acontecer
        }
    }

    return uci;
}

