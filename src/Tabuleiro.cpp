#include "Tabuleiro.h"
#include "tipos.h"
#include "Zobrist.h"
#include <string>
#include <sstream>
#include <cctype> // Para isdigit

namespace {
    /**
     * @brief Converte um caractere ('P', 'n', 'k', etc.) para o enum Peca.
     * @param[in] c O caractere a ser convertido.
     * @return A Peca correspondente, ou Peca::PecaNula se inválido.
     */
    Peca char_para_peca(char c) {
        switch (c) {
        case 'P': return Peca::PeaoBranco;   case 'p': return Peca::PeaoPreto;
        case 'N': return Peca::CavaloBranco; case 'n': return Peca::CavaloPreto;
        case 'B': return Peca::BispoBranco;  case 'b': return Peca::BispoPreto;
        case 'R': return Peca::TorreBranco;  case 'r': return Peca::TorrePreto;
        case 'Q': return Peca::DamaBranco;   case 'q': return Peca::DamaPreto;
        case 'K': return Peca::ReiBranco;    case 'k': return Peca::ReiPreto;
        default:  return Peca::PecaNula;
        }
    }
}

// --- Implementação da Classe Tabuleiro ---

Tabuleiro::Tabuleiro() {
    limpar();
}

void Tabuleiro::limpar() {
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

    lado_a_jogar = Cor::Branco;
    permissoes_roque = 0;
    casa_en_passant = Casa::CasaNula;
    contador_regra50 = 0;
    contador_ply = 0;
    chave_zobrist = 0ULL;
}

void Tabuleiro::set_peca(Casa casa, Peca peca) {
    if (peca == Peca::PecaNula) return;

    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);
    const Bitboard mascara_casa = (1ULL << to_u8(casa));

    posicoes[to_u8(casa)] = peca;
    pecas_bb[to_u8(cor)][to_u8(tipo)] |= mascara_casa;
    pecas_por_cor_bb[to_u8(cor)] |= mascara_casa;
    todas_pecas_bb |= mascara_casa;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][to_u8(casa)];
}

void Tabuleiro::set_from_fen(const std::string& fen_string) {
    limpar();

    std::stringstream ss(fen_string);
    std::string parte;

    // --- 1. Posição das Peças ---
    ss >> parte;
    u8 linha = 7, coluna = 0;
    for (char c : parte) {
        if (c == '/') {
            linha--;
            coluna = 0;
        }
        else if (isdigit(c)) {
            coluna += (c - '0');
        }
        else {
            set_peca(static_cast<Casa>((linha * 8) + coluna), char_para_peca(c));
            coluna++;
        }
    }

    // --- 2. Lado a Jogar ---
    ss >> parte;
    lado_a_jogar = (parte == "w") ? Cor::Branco : Cor::Preto;
    if (lado_a_jogar == Cor::Preto) {
        chave_zobrist ^= Zobrist::lado_preto_key;
    }

    // --- 3. Permissões de Roque ---
    ss >> parte;
    if (parte != "-") {
        for (char c : parte) {
            switch (c) {
            case 'K': permissoes_roque |= 1; break; // Roque Curto Branco (bit 0)
            case 'Q': permissoes_roque |= 2; break; // Roque Longo Branco (bit 1)
            case 'k': permissoes_roque |= 4; break; // Roque Curto Preto (bit 2)
            case 'q': permissoes_roque |= 8; break; // Roque Longo Preto (bit 3)
            }
        }
    }
    chave_zobrist ^= Zobrist::roque_keys[permissoes_roque];

    // --- 4. Casa En Passant ---
    ss >> parte;
    if (parte != "-") {
        int col = parte[0] - 'a';
        int lin = parte[1] - '1';
        casa_en_passant = static_cast<Casa>((lin * 8) + col);
        int coluna_ep = to_u8(casa_en_passant) % 8;
        chave_zobrist ^= Zobrist::enpassant_keys[coluna_ep];
    }
    else {
        casa_en_passant = Casa::CasaNula;
    }

    // --- 5. Contador da Regra dos 50 lances ---
    ss >> parte;
    contador_regra50 = std::stoi(parte);

    // --- 6. Contador de Meio-lances (Ply) ---
    ss >> parte;
    contador_ply = std::stoi(parte);
}


// --- Implementação dos Getters ---

Cor Tabuleiro::get_lado_a_jogar() const {
    return lado_a_jogar;
}

DireitosRoque Tabuleiro::get_direitos_roque() const {
    // Converte a máscara de bits interna para a struct legível.
    return DireitosRoque(permissoes_roque);
}

Peca Tabuleiro::get_peca_em(Casa casa) const {
    return posicoes[to_u8(casa)];
}

Bitboard Tabuleiro::get_pecas(Cor cor, TipoPeca tipo_peca) const {
    return pecas_bb[to_u8(cor)][to_u8(tipo_peca)];
}

Bitboard Tabuleiro::get_pecas_por_cor(Cor cor) const {
    return pecas_por_cor_bb[to_u8(cor)];
}

Casa Tabuleiro::get_casa_en_passant() const {
    return casa_en_passant;
}

Bitboard Tabuleiro::get_chave_zobrist() const {
    return chave_zobrist;
}