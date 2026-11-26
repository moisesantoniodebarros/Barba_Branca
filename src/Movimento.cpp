#include "Movimento.h"
#include "GeradorMovimentos.h" // Necessário para gerar a lista de lances

// Tabela de conversão para transformar um enum Casa em sua representação de string.
// Isso é muito mais rápido do que calcular a string toda vez.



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

