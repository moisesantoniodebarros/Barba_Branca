#include "Tabuleiro.h" // Sempre inclua o header correspondente primeiro
#include "tipos.h"

// Construtor: é chamado sempre que um novo objeto Tabuleiro é criado.
// Por enquanto, ele não fará nada.
Tabuleiro::Tabuleiro() {
    // A implementação virá nos próximos passos.
}

// Implementação do método que configura o tabuleiro a partir de uma string FEN.
void Tabuleiro::set_from_fen(const std::string& fen_string) {
    // A implementação virá nos próximos passos.
    // Esta função será o nosso antigo "fen_to_tab".
}

// Implementação dos métodos de acesso (getters)
Cor Tabuleiro::get_lado_a_jogar() const {
    return lado_a_jogar;
}

Peca Tabuleiro::get_peca_em(Casa casa) const {
    // Adicionaremos uma verificação de segurança aqui depois
    return posicoes[to_u8(casa)];
}

Bitboard Tabuleiro::get_pecas(Cor cor, TipoPeca tipo_peca) const {
    return pecas_bb[to_u8(cor)][to_u8(tipo_peca)];
}