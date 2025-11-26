#include "Tabuleiro.h"
#include "tipos.h"
#include "Zobrist.h"
#include "ataques.h"
#include "ataques_precalculados.h"
#include "bit_utils.h"


#include <string>
#include <sstream>
#include <cctype> // Para isdigit

#include <iostream>

#include <iomanip>  // Para std::setw


// Imprime um bitboard no formato 8x8 para visualização.
void print2_bitboard(Bitboard bb) {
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

// =========================================================
// IMPLEMENTAÇÃO DOS HELPERS PRIVADOS (colocar/remover/mover)
// =========================================================

/**
 * @brief Coloca uma peça em uma casa, atualizando todas as estruturas de dados.
 */
void Tabuleiro::colocar_peca(Casa casa, Peca peca) {
    const u8 idx_casa = to_u8(casa);
    const Bitboard mascara_casa = (1ULL << idx_casa);

    posicoes[idx_casa] = peca;

    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);

    pecas_bb[to_u8(cor)][to_u8(tipo)] |= mascara_casa;
    pecas_por_cor_bb[to_u8(cor)] |= mascara_casa;
    todas_pecas_bb |= mascara_casa;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_casa];
}

/**
 * @brief Remove uma peça de uma casa, atualizando todas as estruturas de dados.
 */
void Tabuleiro::remover_peca(Casa casa) {
    const u8 idx_casa = to_u8(casa);
    const Peca peca = posicoes[idx_casa];
    if (peca == Peca::PecaNula) return;

    const Bitboard mascara_casa = ~(1ULL << idx_casa);

    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);

    posicoes[idx_casa] = Peca::PecaNula;

    pecas_bb[to_u8(cor)][to_u8(tipo)] &= mascara_casa;
    pecas_por_cor_bb[to_u8(cor)] &= mascara_casa;
    todas_pecas_bb &= mascara_casa;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_casa];
}

/**
 * @brief Move uma peça de uma casa para outra. Mais eficiente que remover e depois colocar.
 */
void Tabuleiro::mover_peca(Casa de, Casa para) {
    const u8 idx_de = to_u8(de);
    const u8 idx_para = to_u8(para);
    const Peca peca = posicoes[idx_de];
    const Bitboard mascara_movimento = (1ULL << idx_de) | (1ULL << idx_para);

    posicoes[idx_de] = Peca::PecaNula;
    posicoes[idx_para] = peca;

    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);

    pecas_bb[to_u8(cor)][to_u8(tipo)] ^= mascara_movimento;
    pecas_por_cor_bb[to_u8(cor)] ^= mascara_movimento;
    todas_pecas_bb ^= mascara_movimento;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_de];
    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_para];
}

/**
 * @brief Verifica se uma determinada casa está sendo atacada pela cor especificada.
 * @param casa A casa a ser verificada.
 * @param cor_atacante A cor das peças que podem estar atacando.
 * @return true se a casa estiver sob ataque, false caso contrário.
 */
 // Função de conveniência
bool Tabuleiro::casa_esta_atacada(Casa casa, Cor cor_atacante) const {
    return casa_esta_atacada(casa, cor_atacante, get_ocupadas());
}

// Função MESTRE com ocupação customizada (lógica corrigida)
bool Tabuleiro::casa_esta_atacada(Casa casa, Cor cor_atacante, Bitboard ocupadas) const {
    // Se a casa for inválida (ex: CasaNula ou >= 64), retornamos falso imediatamente.
    // Isso impede que o motor tente acessar tabelas de ataque fora da memória.
    if (to_u8(casa) >= 64) {
        return false;
    }
    
    // A cor do defensor é o oposto da cor do atacante.
    Cor cor_defensora = (cor_atacante == Cor::Branco) ? Cor::Preto : Cor::Branco;

    // Ataques de Peão (CORREÇÃO APLICADA: usa a cor do defensor para indexar)
    if (ataques_peao_bb[to_u8(cor_defensora)][to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Peao)) {
        return true;
    }

    // Ataques de Cavalo e Rei (independentes de ocupação)
    if (ataques_cavalo_bb[to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Cavalo)) return true;
    if (ataques_rei_bb[to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Rei)) return true;

    // Ataques Deslizantes (usam a ocupação fornecida)
    if (Ataques::get_ataques_bispo(casa, ocupadas) & (get_pecas(cor_atacante, TipoPeca::Bispo) | get_pecas(cor_atacante, TipoPeca::Dama))) {
        return true;
    }
    if (Ataques::get_ataques_torre(casa, ocupadas) & (get_pecas(cor_atacante, TipoPeca::Torre) | get_pecas(cor_atacante, TipoPeca::Dama))) {
        return true;
    }

    return false;
}

/**
 * @brief (NOVA FUNÇÃO) Obtém um bitboard com todas as peças que atacam uma determinada casa.
 * @param casa A casa alvo da verificação.
 * @param cor_atacante A cor do lado que pode estar atacando.
 * @return Um bitboard com a posição de todas as peças de `cor_atacante` que atacam a `casa`.
 */
/*
Bitboard Tabuleiro::get_atacantes_de(Casa casa, Cor cor_atacante) const {
    Bitboard atacantes = 0ULL;
    const Bitboard ocupadas = get_ocupadas();
    const Cor cor_defensora = (cor_atacante == Cor::Branco) ? Cor::Preto : Cor::Branco;

    // Ataques de Peão (inverso do que a gente pensa: de qual casa um peão ataca para chegar aqui?)
    atacantes |= ataques_peao_bb[to_u8(cor_defensora)][to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Peao);

    // Ataques de Cavalo e Rei
    atacantes |= ataques_cavalo_bb[to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Cavalo);
    atacantes |= ataques_rei_bb[to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Rei);

    // Ataques Deslizantes (usando a classe Ataques e combinando os tipos de peça corretos)
    atacantes |= Ataques::get_ataques_bispo(casa, ocupadas) & (get_pecas(cor_atacante, TipoPeca::Bispo) | get_pecas(cor_atacante, TipoPeca::Dama));
    atacantes |= Ataques::get_ataques_torre(casa, ocupadas) & (get_pecas(cor_atacante, TipoPeca::Torre) | get_pecas(cor_atacante, TipoPeca::Dama));

    return atacantes;
}
*/
/**
 * @brief (Implementação da SOBRECARGA) Obtém atacantes para uma ocupação customizada.
 */
Bitboard Tabuleiro::get_atacantes_de(Casa casa, Cor cor_atacante, Bitboard ocupadas) const {
    if (to_u8(casa) >= 64) return 0ULL;

    Bitboard atacantes = 0ULL;
    const Cor cor_defensora = (cor_atacante == Cor::Branco) ? Cor::Preto : Cor::Branco;

    // Ataques de Peão
    atacantes |= ataques_peao_bb[to_u8(cor_defensora)][to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Peao);

    // Ataques de Cavalo e Rei (não dependem da ocupação)
    atacantes |= ataques_cavalo_bb[to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Cavalo);
    atacantes |= ataques_rei_bb[to_u8(casa)] & get_pecas(cor_atacante, TipoPeca::Rei);

    // Ataques Deslizantes (USAM A OCUPAÇÃO FORNECIDA)
    atacantes |= Ataques::get_ataques_bispo(casa, ocupadas) & (get_pecas(cor_atacante, TipoPeca::Bispo) | get_pecas(cor_atacante, TipoPeca::Dama));
    atacantes |= Ataques::get_ataques_torre(casa, ocupadas) & (get_pecas(cor_atacante, TipoPeca::Torre) | get_pecas(cor_atacante, TipoPeca::Dama));

    return atacantes;
}

// Sua implementação original de get_atacantes_de agora pode chamar a nova para evitar duplicação de código.
Bitboard Tabuleiro::get_atacantes_de(Casa casa, Cor cor_atacante) const {
    return get_atacantes_de(casa, cor_atacante, get_ocupadas());
}

// =========================================================
// IMPLEMENTAÇÃO DE FAZER/DESFAZER MOVIMENTO
// =========================================================

EstadoTabuleiro Tabuleiro::fazer_movimento(const Movimento& mov) {

    // 1. Salva o estado atual
    const EstadoTabuleiro estado_antigo = {
        chave_zobrist,
        casa_en_passant,
        permissoes_roque,
        contador_regra50
    };

    contador_ply++;
    contador_regra50++;

    // -- INÍCIO DA CORREÇÃO LÓGICA --

    // 2. Sempre remove a chave do en passant anterior. A nova será definida apenas se necessário.
    if (casa_en_passant != Casa::CasaNula) {
        chave_zobrist ^= Zobrist::enpassant_keys[to_u8(casa_en_passant) % 8];
    }

    // 3. Trata capturas
    if ((mov.flag & MovimentoFlag::Captura) != MovimentoFlag::Nenhum) {
        Casa casa_captura = mov.para;
        if ((mov.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum) {
            // Para En Passant, a peça capturada está "atrás" da casa de destino.
            casa_captura = (lado_a_jogar == Cor::Branco)
                ? static_cast<Casa>(to_u8(mov.para) - 8)
                : static_cast<Casa>(to_u8(mov.para) + 8);
        }
        remover_peca(casa_captura);
        contador_regra50 = 0; // Reseta por captura.
    }

    // 4. Move a peça principal
    const Peca peca_movida = posicoes[to_u8(mov.de)];
    if (tipo_da_peca(peca_movida) == TipoPeca::Peao) contador_regra50 = 0;
    mover_peca(mov.de, mov.para);

    // 5. Lida com lances especiais
    if ((mov.flag & MovimentoFlag::AvancoDuploPeao) != MovimentoFlag::Nenhum) {
        casa_en_passant = (lado_a_jogar == Cor::Branco) ? static_cast<Casa>(to_u8(mov.de) + 8) : static_cast<Casa>(to_u8(mov.de) - 8);
        chave_zobrist ^= Zobrist::enpassant_keys[to_u8(casa_en_passant) % 8];
    }
    else {
        casa_en_passant = Casa::CasaNula; // Garante que foi zerada se não for avanço duplo
    }

    if ((mov.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum) {
        remover_peca(mov.para); // Remove o peão que chegou.
        // Reconstrói a peça promovida com a cor correta.
        Peca peca_promovida = (lado_a_jogar == Cor::Branco)
            ? static_cast<Peca>(to_u8(Peca::PeaoBranco) + to_u8(mov.peca_promocao))
            : static_cast<Peca>(to_u8(Peca::PeaoPreto) + to_u8(mov.peca_promocao));
        colocar_peca(mov.para, peca_promovida);
    }
    else if ((mov.flag & MovimentoFlag::Roque) != MovimentoFlag::Nenhum) {
        switch (mov.para) {
        case Casa::G1: mover_peca(Casa::H1, Casa::F1); break;
        case Casa::C1: mover_peca(Casa::A1, Casa::D1); break;
        case Casa::G8: mover_peca(Casa::H8, Casa::F8); break;
        case Casa::C8: mover_peca(Casa::A8, Casa::D8); break;
        default: break;
        }
    }

    // 6. Atualiza permissões de roque
    chave_zobrist ^= Zobrist::roque_keys[permissoes_roque];
    permissoes_roque &= G_permissoes_roque_mask[to_u8(mov.de)];
    permissoes_roque &= G_permissoes_roque_mask[to_u8(mov.para)];
    chave_zobrist ^= Zobrist::roque_keys[permissoes_roque];

    // 7. Muda o lado a jogar
    lado_a_jogar = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
    chave_zobrist ^= Zobrist::lado_preto_key;

    return estado_antigo;
}

/*
EstadoTabuleiro Tabuleiro::fazer_movimento(const Movimento& mov) {

    // 1. Salva o estado atual para poder ser desfeito.
    // Usamos inicialização de agregado padrão do C++, que depende da ordem.
    // Usamos um inicializador agregado para garantir que todos os campos sejam preenchidos.    
    
    const EstadoTabuleiro estado_antigo = {
        chave_zobrist,
        casa_en_passant,
        permissoes_roque,
        contador_regra50
    };

    // Atualiza contadores de lance.
    contador_ply++;
    contador_regra50++;

    // Remove a chave Zobrist da permissão de roque atual (será recalculada).
    chave_zobrist ^= Zobrist::roque_keys[permissoes_roque];

    // Remove a chave Zobrist do en passant antigo (se houver).
    if (casa_en_passant != Casa::CasaNula) {
        chave_zobrist ^= Zobrist::enpassant_keys[to_u8(casa_en_passant) % 8];
        casa_en_passant = Casa::CasaNula; // Zera por padrão.
    }

    // 2. Trata capturas.
    if ((mov.flag & MovimentoFlag::Captura) != MovimentoFlag::Nenhum) {
        Casa casa_captura = mov.para;
        if ((mov.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum) {
            // Para En Passant, a peça capturada está "atrás" da casa de destino.
            casa_captura = (lado_a_jogar == Cor::Branco)
                ? static_cast<Casa>(to_u8(mov.para) - 8)
                : static_cast<Casa>(to_u8(mov.para) + 8);
        }
        remover_peca(casa_captura);
        contador_regra50 = 0; // Reseta por captura.
    }

    // 3. Move a peça principal.
    const Peca peca_movida = posicoes[to_u8(mov.de)];
    mover_peca(mov.de, mov.para);

    if (tipo_da_peca(peca_movida) == TipoPeca::Peao) {
        contador_regra50 = 0; // Reseta por movimento de peão.
    }

    // 4. Lida com lances especiais (Promoção, Roque, Avanço Duplo).
    if ((mov.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum) {
        remover_peca(mov.para); // Remove o peão que chegou.
        // Reconstrói a peça promovida com a cor correta.
        Peca peca_promovida = (lado_a_jogar == Cor::Branco)
            ? static_cast<Peca>(to_u8(Peca::PeaoBranco) + to_u8(mov.peca_promocao))
            : static_cast<Peca>(to_u8(Peca::PeaoPreto) + to_u8(mov.peca_promocao));
        colocar_peca(mov.para, peca_promovida);
    }
    else if ((mov.flag & MovimentoFlag::Roque) != MovimentoFlag::Nenhum) {
        switch (mov.para) {
        case Casa::G1: mover_peca(Casa::H1, Casa::F1); break;
        case Casa::C1: mover_peca(Casa::A1, Casa::D1); break;
        case Casa::G8: mover_peca(Casa::H8, Casa::F8); break;
        case Casa::C8: mover_peca(Casa::A8, Casa::D8); break;
        default: break;
        }
    }
    else if ((mov.flag & MovimentoFlag::AvancoDuploPeao) != MovimentoFlag::Nenhum) {
        casa_en_passant = (lado_a_jogar == Cor::Branco)
            ? static_cast<Casa>(to_u8(mov.de) + 8)
            : static_cast<Casa>(to_u8(mov.de) - 8);
        chave_zobrist ^= Zobrist::enpassant_keys[to_u8(casa_en_passant) % 8];
    }

    // 5. Atualiza o resto do estado do tabuleiro.
    permissoes_roque &= G_permissoes_roque_mask[to_u8(mov.de)];
    permissoes_roque &= G_permissoes_roque_mask[to_u8(mov.para)];
    chave_zobrist ^= Zobrist::roque_keys[permissoes_roque]; // Adiciona a chave nova.

    lado_a_jogar = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
    chave_zobrist ^= Zobrist::lado_preto_key;

    return estado_antigo;
}
*/
void Tabuleiro::desfazer_movimento(const Movimento& mov, const EstadoTabuleiro& estado_antigo) {
    // A ordem de desfazer é o inverso de fazer.

    // 1. Restaura estado do tabuleiro (lado, roque, ep, contadores).
    lado_a_jogar = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco; // Volta para o lado que jogou.
    permissoes_roque = estado_antigo.permissoes_roque;
    casa_en_passant = estado_antigo.casa_en_passant;
    contador_regra50 = estado_antigo.contador_regra50;
    contador_ply--;

    // 2. Desfaz o movimento da peça principal.
    Peca peca_que_moveu = posicoes[to_u8(mov.para)]; // Pega a peça antes de movê-la de volta.
    mover_peca(mov.para, mov.de);

    // 3. Lida com lances especiais.
    if ((mov.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum) {
        remover_peca(mov.de); // Remove a peça promovida.
        Peca peao = (lado_a_jogar == Cor::Branco) ? Peca::PeaoBranco : Peca::PeaoPreto;
        colocar_peca(mov.de, peao); // Coloca o peão de volta.
    }
    else if ((mov.flag & MovimentoFlag::Roque) != MovimentoFlag::Nenhum) {
        switch (mov.para) {
        case Casa::G1: mover_peca(Casa::F1, Casa::H1); break;
        case Casa::C1: mover_peca(Casa::D1, Casa::A1); break;
        case Casa::G8: mover_peca(Casa::F8, Casa::H8); break;
        case Casa::C8: mover_peca(Casa::D8, Casa::A8); break;
        default: break;
        }
    }

    // 4. Coloca a peça capturada de volta no tabuleiro.
    // Usamos TipoPeca::NUM_TIPOS como 'Nenhum'.
    if ((mov.flag & MovimentoFlag::Captura) != MovimentoFlag::Nenhum) {
        Casa casa_captura = mov.para;
        // Se foi En Passant, a casa de captura é diferente.
        if ((mov.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum) {
            casa_captura = (lado_a_jogar == Cor::Branco)
                ? static_cast<Casa>(to_u8(mov.para) - 8)
                : static_cast<Casa>(to_u8(mov.para) + 8);
        }

        // Reconstrói a peça capturada com a cor correta (a cor do oponente).
        Cor cor_rival = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
        Peca peca_capturada_reconstruida = (cor_rival == Cor::Branco)
            ? static_cast<Peca>(to_u8(Peca::PeaoBranco) + to_u8(mov.peca_capturada))
            : static_cast<Peca>(to_u8(Peca::PeaoPreto) + to_u8(mov.peca_capturada));

        colocar_peca(casa_captura, peca_capturada_reconstruida);
    }

    // 5. Restaura a chave Zobrist. Esta é a maneira mais simples e rápida de desfazer todas as atualizações de chave.
    chave_zobrist = estado_antigo.chave_zobrist;
}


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

/**
 * @brief Implementação de get_ocupadas. Retorna o bitboard de todas as peças.
 */
Bitboard Tabuleiro::get_ocupadas() const {
    return todas_pecas_bb;
}

Casa Tabuleiro::get_casa_rei(Cor cor) const {
    // Retorna a casa do primeiro (e único) bit no bitboard do rei.
    return bit_para_casa(get_pecas(cor, TipoPeca::Rei));
}

