// src/Tabuleiro.cpp

#include "Tabuleiro.h"
#include "tipos.h"
#include "Zobrist.h" // Inclui as chaves Zobrist
#include <string>
#include <sstream>

// --- Funções Auxiliares (privadas ao arquivo .cpp) ---

// Converte um char ('P', 'n', 'k', etc.) para o nosso enum Peca
static Peca char_para_peca(char c) {
    switch (c) {
    case 'P': return Peca::PeaoBranco;
    case 'N': return Peca::CavaloBranco;
    case 'B': return Peca::BispoBranco;
    case 'R': return Peca::TorreBranco;
    case 'Q': return Peca::DamaBranco;
    case 'K': return Peca::ReiBranco;
    case 'p': return Peca::PeaoPreto;
    case 'n': return Peca::CavaloPreto;
    case 'b': return Peca::BispoPreto;
    case 'r': return Peca::TorrePreto;
    case 'q': return Peca::DamaPreto;
    case 'k': return Peca::ReiPreto;
    default:  return Peca::PecaNula;
    }
}

// --- Implementação da Classe Tabuleiro ---

void Tabuleiro::limpar() {
    // Zera todos os arrays e bitboards
    for (int i = 0; i < to_u8(Casa::CasaNula); ++i) {
        posicoes[i] = Peca::PecaNula;
    }

    for (int c = 0; c < to_u8(Cor::NUM_CORES); ++c) {
        for (int p = 0; p < to_u8(TipoPeca::NUM_TIPOS); ++p) {
            pecas_bb[c][p] = 0ULL;
        }
        pecas_por_cor_bb[c] = 0ULL;
    }
    todas_pecas_bb = 0ULL;

    // Zera as variáveis de estado
    lado_a_jogar = Cor::Branco;
    permissoes_roque = 0;
    casa_en_passant = Casa::CasaNula;
    contador_regra50 = 0;
    contador_ply = 0;
    chave_zobrist = 0ULL;
}

// O construtor agora simplesmente chama o método de limpeza.
Tabuleiro::Tabuleiro() {
    limpar();
}

void Tabuleiro::set_peca(Casa casa, Peca peca) {
    if (peca == Peca::PecaNula) return; // Não faz nada para peça nula

    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);
    const Bitboard mascara_casa = (1ULL << to_u8(casa));

    // 1. Atualiza o array de posições
    posicoes[to_u8(casa)] = peca;

    // 2. Atualiza os bitboards
    pecas_bb[to_u8(cor)][to_u8(tipo)] |= mascara_casa;
    pecas_por_cor_bb[to_u8(cor)] |= mascara_casa;
    todas_pecas_bb |= mascara_casa;

    // ATUALIZA A CHAVE ZOBRIST COM A PEÇA E A CASA
    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][to_u8(casa)];
}

// Esta função faz o trabalho pesado de ler a string FEN e configurar o tabuleiro.
void Tabuleiro::set_from_fen(const std::string& fen_string) {

    limpar(); // Garante que estamos começando de um estado limpo.

    std::stringstream ss(fen_string);
    std::string parte;

    // 1. Posição das Peças
    ss >> parte;
    u8 linha = 7; // Começa da linha 8 (índice 7)
    u8 coluna = 0; // Começa da coluna 'a' (índice 0)

    for (char c : parte) {
        if (c == '/') {
            linha--;
            coluna = 0;
        }
        else if (isdigit(c)) {
            coluna += (c - '0'); // Pula o número de casas vazias
        }
        else {
            Casa casa = static_cast<Casa>((linha * 8) + coluna);
            Peca peca = char_para_peca(c);

            set_peca(casa, peca);

            coluna++;
        }
    }

    // 2. Lado a Jogar
    ss >> parte;
    lado_a_jogar = (parte == "w") ? Cor::Branco : Cor::Preto;

    // 3. Permissões de Roque
    ss >> parte;
    if (parte != "-") {
        for (char c : parte) {
            switch (c) {
            case 'K': permissoes_roque |= 1; break;
            case 'Q': permissoes_roque |= 2; break;
            case 'k': permissoes_roque |= 4; break;
            case 'q': permissoes_roque |= 8; break;
            }
        }
    }

    // 4. Casa En Passant
    ss >> parte;
    if (parte != "-") {
        int col = parte[0] - 'a';
        int lin = parte[1] - '1';
        casa_en_passant = static_cast<Casa>((lin * 8) + col);
    }
    else {
        casa_en_passant = Casa::CasaNula;
    }

    // 5. Contador da Regra dos 50 lances
    ss >> parte;
    contador_regra50 = std::stoi(parte);

    // 6. Contador de Lances Totais
    ss >> parte;
    contador_ply = std::stoi(parte);

    // 1. Atualiza a chave com as permissões de roque
    chave_zobrist ^= Zobrist::roque_keys[permissoes_roque];

    // 2. Atualiza com a casa de en passant, se houver
    if (casa_en_passant != Casa::CasaNula) {
        int coluna_ep = to_u8(casa_en_passant) % 8; // A chave é baseada apenas na coluna
        chave_zobrist ^= Zobrist::enpassant_keys[coluna_ep];
    }
    // 3. Atualiza se for a vez das Pretas
    if (lado_a_jogar == Cor::Preto) {
        chave_zobrist ^= Zobrist::lado_preto_key;
    }

}

// ... implementação dos getters permanece a mesma ...
Cor Tabuleiro::get_lado_a_jogar() const {
    return lado_a_jogar;
}

Peca Tabuleiro::get_peca_em(Casa casa) const {
    return posicoes[to_u8(casa)];
}

Bitboard Tabuleiro::get_pecas(Cor cor, TipoPeca tipo_peca) const {
    return pecas_bb[to_u8(cor)][to_u8(tipo_peca)];
}

Bitboard Tabuleiro::get_chave_zobrist() const {
    return chave_zobrist;
}

Bitboard Tabuleiro::get_pecas_por_cor(Cor cor) const {
    return pecas_por_cor_bb[to_u8(cor)];
}

Casa Tabuleiro::get_casa_en_passant() const {
    return casa_en_passant;
}