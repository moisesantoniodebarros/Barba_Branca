#include "Tabuleiro.h"
#include "tipos.h"
#include "Zobrist.h"
#include "ataques.h"
#include "ataques_precalculados.h"
#include "bit_utils.h"

#include <cstdlib> // Para std::exit
#include <string>
#include <sstream>
#include <cctype> // Para isdigit
#include <cstring>

#include <iostream>

#include <iomanip>  // Para std::setw

#ifdef _MSC_VER
#include <intrin.h>
#endif

#include <algorithm>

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

namespace {
 // Converta seus tipos para int simples que a NNUE espera
// NNUE espera: 0=Peão, 1=Cavalo, 2=Bispo, 3=Torre, 4=Dama, 5=Rei
    static int tipo_nnue(TipoPeca tp) {
        // Mapeamento FORÇADO para bater com o treino Python (chess.PAWN=0, etc)
        switch (tp) {
        case TipoPeca::Peao:   return 0; // Python: chess.PAWN
        case TipoPeca::Cavalo: return 1; // Python: chess.KNIGHT
        case TipoPeca::Bispo:  return 2; // Python: chess.BISHOP
        case TipoPeca::Torre:  return 3; // Python: chess.ROOK
        case TipoPeca::Dama:   return 4; // Python: chess.QUEEN
        case TipoPeca::Rei:    return 5; // Python: chess.KING (embora não usado no HalfKP padrão, mantemos consistência)
        default: return 0; // Fallback de segurança
        }
    }

    // cor_nnue continua igual, assumindo que Cor::Branco=0 e Cor::Preto=1
    static int cor_nnue(Cor c) {
        return (c == Cor::Branco) ? 0 : 1;
    }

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

void Tabuleiro::atualizar_acumuladores_do_zero() {
    DirtyPiece todas_pecas[32];
    int n_pecas = 0;

    for (int i = 0; i < 64; ++i) {
        Peca p = posicoes[i];
        if (p != Peca::PecaNula && n_pecas < 32) {
            todas_pecas[n_pecas++] = DirtyPiece(
                tipo_nnue(tipo_da_peca(p)),
                cor_nnue(cor_da_peca(p)),
                i
            );
        }
    }

    int k_sq_white = to_u8(get_casa_rei(Cor::Branco));
    int k_sq_black = to_u8(get_casa_rei(Cor::Preto));

    NNUE::RefreshAccumulator(acc_atual(0), todas_pecas, n_pecas, 0, k_sq_white);
    NNUE::RefreshAccumulator(acc_atual(1), todas_pecas, n_pecas, 1, k_sq_black);
}

void Tabuleiro::atualizar_acumulador_perspectiva(int perspective) {
    DirtyPiece todas_pecas[32];
    int n_pecas = 0;

    for (int i = 0; i < 64; ++i) {
        Peca p = posicoes[i];
        if (p != Peca::PecaNula && n_pecas < 32) {
            todas_pecas[n_pecas++] = DirtyPiece(
                tipo_nnue(tipo_da_peca(p)),
                cor_nnue(cor_da_peca(p)),
                i
            );
        }
    }

    int k_sq = to_u8(get_casa_rei(perspective == 0 ? Cor::Branco : Cor::Preto));
    NNUE::RefreshAccumulator(acc_atual(perspective), todas_pecas, n_pecas, perspective, k_sq);
}

/**
 * @brief Coloca uma peça em uma casa, atualizando todas as estruturas de dados.
 */
/*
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
*/

/**
 * @brief Remove uma peça de uma casa, atualizando todas as estruturas de dados.
 */
/*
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
*/
/**
 * @brief Move uma peça de uma casa para outra. Mais eficiente que remover e depois colocar.
 */
/*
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
/*
/**
 * @brief Verifica se uma determinada casa está sendo atacada pela cor especificada.
 * @param casa A casa a ser verificada.
 * @param cor_atacante A cor das peças que podem estar atacando.
 * @return true se a casa estiver sob ataque, false caso contrário.
 */

/*
void Tabuleiro::colocar_peca(Casa casa, Peca peca) {
    const u8 idx_casa = to_u8(casa);
    const Bitboard mascara_casa = (1ULL << idx_casa);

    // Se já houver algo por engano, remove primeiro
    if (posicoes[idx_casa] != Peca::PecaNula) {
        remover_peca(casa);
    }

    posicoes[idx_casa] = peca;
    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);

    pecas_bb[to_u8(cor)][to_u8(tipo)] |= mascara_casa;
    pecas_por_cor_bb[to_u8(cor)] |= mascara_casa;
    todas_pecas_bb |= mascara_casa;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_casa];
}

void Tabuleiro::remover_peca(Casa casa) {
    const u8 idx_casa = to_u8(casa);
    const Peca peca = posicoes[idx_casa];
    if (peca == Peca::PecaNula) return;

    const Bitboard mascara_casa = ~(1ULL << idx_casa);
    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);

    posicoes[idx_casa] = Peca::PecaNula;

    // Uso seguro de AND com NOT (limpa o bit com certeza absoluta)
    pecas_bb[to_u8(cor)][to_u8(tipo)] &= mascara_casa;
    pecas_por_cor_bb[to_u8(cor)] &= mascara_casa;
    todas_pecas_bb &= mascara_casa;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_casa];
}

void Tabuleiro::mover_peca(Casa de, Casa para) {
    const u8 idx_de = to_u8(de);
    const u8 idx_para = to_u8(para);
    const Peca peca = posicoes[idx_de];

    // IMPORTANTE: O destino JÁ DEVE estar vazio porque a captura foi tratada antes!
    // Se houver uma peça em 'para', limpamos ela antes de mover.
    // 
    // Substitua o 'if (posicoes[idx_para] != Peca::PecaNula) { remover_peca(para); }' por:
#ifndef NDEBUG
    if (posicoes[idx_para] != Peca::PecaNula) {
        std::cout << "\n--- ERRO NO GERADOR DE LANCES ---\n";
        std::cout << "Tentando mover de " << (int)idx_de << " para " << (int)idx_para << " sem flag de captura!\n";
        std::cout << "Peca destino nao estava vazia: " << (int)posicoes[idx_para] << "\n";
        std::cout << "FEN: " << gerar_fen() << "\n";
        exit(1);
    }
#endif

    posicoes[idx_de] = Peca::PecaNula;
    posicoes[idx_para] = peca;

    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);

    const Bitboard mask_de = (1ULL << idx_de);
    const Bitboard mask_para = (1ULL << idx_para);

    // Atualização limpa sem risco de sujeira de XOR
    pecas_bb[to_u8(cor)][to_u8(tipo)] &= ~mask_de;
    pecas_bb[to_u8(cor)][to_u8(tipo)] |= mask_para;

    pecas_por_cor_bb[to_u8(cor)] &= ~mask_de;
    pecas_por_cor_bb[to_u8(cor)] |= mask_para;

    todas_pecas_bb &= ~mask_de;
    todas_pecas_bb |= mask_para;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_de];
    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_para];
}
*/

/**
 * @brief Coloca uma peça em uma casa e atualiza as estruturas de dados.
 */
void Tabuleiro::colocar_peca(Casa casa, Peca peca) {
    const u8 idx_casa = to_u8(casa);
    const Bitboard mascara_casa = (1ULL << idx_casa);

#ifndef NDEBUG
    // Em modo Debug, avisa se tentar colocar uma peça sobre outra sem remover antes
    if (posicoes[idx_casa] != Peca::PecaNula) {
        std::cout << "\n[AVISO - colocar_peca] Casa " << (int)idx_casa
            << " ja continha peça " << (int)posicoes[idx_casa] << ". Removendo antes.\n";
        remover_peca(casa);
    }
#endif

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

    const Bitboard mascara_inversa = ~(1ULL << idx_casa);
    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);

    posicoes[idx_casa] = Peca::PecaNula;

    // AND com NOT limpa o bit específico com segurança absoluta
    pecas_bb[to_u8(cor)][to_u8(tipo)] &= mascara_inversa;
    pecas_por_cor_bb[to_u8(cor)] &= mascara_inversa;
    todas_pecas_bb &= mascara_inversa;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_casa];
}

/**
 * @brief Move uma peça de uma casa para outra.
 * Utiliza mascara XOR para máxima velocidade em Release e validação estrita em Debug.
 */
void Tabuleiro::mover_peca(Casa de, Casa para) {
    const u8 idx_de = to_u8(de);
    const u8 idx_para = to_u8(para);

#ifndef NDEBUG
    // Validação estrita: O destino DEVE ter sido limpo por remover_peca se foi uma captura
    if (posicoes[idx_para] != Peca::PecaNula) {
        std::cout << "\n--- ERRO NO MOVER_PECA: Destino ocupado sem remocao previa! ---\n";
        std::cout << "Tentando mover de " << (int)idx_de << " para " << (int)idx_para << "\n";
        std::cout << "Peca destino nao estava vazia: " << (int)posicoes[idx_para] << "\n";
        std::cout << "FEN: " << gerar_fen() << "\n";
        std::exit(1);
    }
    if (posicoes[idx_de] == Peca::PecaNula) {
        std::cout << "\n--- ERRO NO MOVER_PECA: Tentando mover casa de origem VAZIA! ---\n";
        std::cout << "Origem: " << (int)idx_de << "\n";
        std::exit(1);
    }
#endif

    const Peca peca = posicoes[idx_de];

    posicoes[idx_de] = Peca::PecaNula;
    posicoes[idx_para] = peca;

    const Cor cor = cor_da_peca(peca);
    const TipoPeca tipo = tipo_da_peca(peca);

    // MÁSCARA XOR COMBINADA: 1 instrução para mover o bit de 'de' para 'para'
    const Bitboard mascara_movimento = (1ULL << idx_de) | (1ULL << idx_para);

    pecas_bb[to_u8(cor)][to_u8(tipo)] ^= mascara_movimento;
    pecas_por_cor_bb[to_u8(cor)] ^= mascara_movimento;
    todas_pecas_bb ^= mascara_movimento;

    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_de];
    chave_zobrist ^= Zobrist::peca_keys[to_u8(peca)][idx_para];
}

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

// =========================================================
// IMPLEMENTAÇÃO DE FAZER MOVIMENTO (COM NNUE)
// =========================================================

EstadoTabuleiro Tabuleiro::fazer_movimento(const Movimento& mov) {
    // --- ARMADILHA DE SANIDADE DE LANCE ---
#ifndef NDEBUG
    Peca peca_origem = posicoes[to_u8(mov.de)];
    if (peca_origem == Peca::PecaNula) {
        std::cout << "\n[ERRO DE BUSCA/TT] Tentando mover de casa VAZIA! Casa origem: " << (int)to_u8(mov.de) << "\n";
        std::cout << "Lance: " << mov.to_uci_string() << " | FEN: " << gerar_fen() << "\n";
        std::exit(1);
    }
    if (cor_da_peca(peca_origem) != lado_a_jogar) {
        std::cout << "\n[ERRO DE BUSCA/TT] Tentando mover peça do ADVERSÁRIO!\n";
        std::cout << "Lado a jogar: " << (int)lado_a_jogar << " | Peca origem: " << (int)peca_origem << "\n";
        std::cout << "Lance: " << mov.to_uci_string() << " | FEN: " << gerar_fen() << "\n";
        std::exit(1);
    }
#endif
    // --------------------------------------

    // 1. Salva o estado atual (INCLUINDO ACUMULADORES)
    const EstadoTabuleiro estado_antigo = {
        chave_zobrist,
        casa_en_passant,
        permissoes_roque,
        contador_regra50        
    };

    // Atualiza contadores básicos
    contador_ply++;
    contador_regra50++;

    // ---------------------------------------------------------
    // PREPARAÇÃO NNUE NA STACK (zero alocação no heap)
    // ---------------------------------------------------------
    DirtyPiece added[4];
    int n_added = 0;
    DirtyPiece removed[4];
    int n_removed = 0;

    // A. Peça que se move (sai da origem)
    Peca peca_movida = posicoes[to_u8(mov.de)];
    int c_us = cor_nnue(cor_da_peca(peca_movida));
    int pt_mov = tipo_nnue(tipo_da_peca(peca_movida));

    removed[n_removed++] = DirtyPiece(pt_mov, c_us, to_u8(mov.de));

    // B. Peça que chega (entra no destino)
    int pt_add = pt_mov;
    if ((mov.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum) {
        pt_add = tipo_nnue(mov.peca_promocao);
    }
    added[n_added++] = DirtyPiece(pt_add, c_us, to_u8(mov.para));

    // C. Capturas
    if ((mov.flag & MovimentoFlag::Captura) != MovimentoFlag::Nenhum) {
        Casa casa_captura = mov.para;

        if ((mov.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum) {
            casa_captura = (lado_a_jogar == Cor::Branco)
                ? static_cast<Casa>(to_u8(mov.para) - 8)
                : static_cast<Casa>(to_u8(mov.para) + 8);
        }

        Peca peca_capturada_real = posicoes[to_u8(casa_captura)];
        int c_them = cor_nnue(cor_da_peca(peca_capturada_real));
        int pt_cap = tipo_nnue(tipo_da_peca(peca_capturada_real));

        removed[n_removed++] = DirtyPiece(pt_cap, c_them, to_u8(casa_captura));
    }

    // D. Roque (Move a Torre)
    if ((mov.flag & MovimentoFlag::Roque) != MovimentoFlag::Nenhum) {
        Casa torre_de = Casa::CasaNula, torre_para = Casa::CasaNula;

        switch (mov.para) {
        case Casa::G1: torre_de = Casa::H1; torre_para = Casa::F1; break;
        case Casa::C1: torre_de = Casa::A1; torre_para = Casa::D1; break;
        case Casa::G8: torre_de = Casa::H8; torre_para = Casa::F8; break;
        case Casa::C8: torre_de = Casa::A8; torre_para = Casa::D8; break;
        default: break;
        }

        if (torre_de != Casa::CasaNula) {
            int pt_torre = tipo_nnue(TipoPeca::Torre);
            removed[n_removed++] = DirtyPiece(pt_torre, c_us, to_u8(torre_de));
            added[n_added++] = DirtyPiece(pt_torre, c_us, to_u8(torre_para));
        }
    }

    // ---------------------------------------------------------
    // LÓGICA PADRÃO DO TABULEIRO
    // ---------------------------------------------------------

    if (casa_en_passant != Casa::CasaNula) {
        chave_zobrist ^= Zobrist::enpassant_keys[to_u8(casa_en_passant) % 8];
    }

    if ((mov.flag & MovimentoFlag::Captura) != MovimentoFlag::Nenhum) {
        Casa casa_captura = mov.para;
        if ((mov.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum) {
            casa_captura = (lado_a_jogar == Cor::Branco)
                ? static_cast<Casa>(to_u8(mov.para) - 8)
                : static_cast<Casa>(to_u8(mov.para) + 8);
        }
        remover_peca(casa_captura);
        contador_regra50 = 0;
    }

    if (tipo_da_peca(peca_movida) == TipoPeca::Peao) contador_regra50 = 0;
    mover_peca(mov.de, mov.para);

    if ((mov.flag & MovimentoFlag::AvancoDuploPeao) != MovimentoFlag::Nenhum) {
        casa_en_passant = (lado_a_jogar == Cor::Branco)
            ? static_cast<Casa>(to_u8(mov.de) + 8)
            : static_cast<Casa>(to_u8(mov.de) - 8);
        chave_zobrist ^= Zobrist::enpassant_keys[to_u8(casa_en_passant) % 8];
    }
    else {
        casa_en_passant = Casa::CasaNula;
    }

    if ((mov.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum) {
        remover_peca(mov.para);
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

    chave_zobrist ^= Zobrist::roque_keys[permissoes_roque];
    permissoes_roque &= G_permissoes_roque_mask[to_u8(mov.de)];
    permissoes_roque &= G_permissoes_roque_mask[to_u8(mov.para)];
    chave_zobrist ^= Zobrist::roque_keys[permissoes_roque];

    lado_a_jogar = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
    chave_zobrist ^= Zobrist::lado_preto_key;

    // ---------------------------------------------------------
        // ATUALIZAÇÃO NNUE (Pilha Circular + Update Fundido AVX2)
        // ---------------------------------------------------------
    const int prev_ply = acc_ply;
    acc_ply = (acc_ply + 1) & ACC_STACK_MASK;

    if (pt_mov == 5) { // Rei se moveu
        const int king_persp = c_us;
        const int other_persp = 1 - c_us;
        const int old_k = to_u8(mov.de);
        const int new_k = to_u8(mov.para);
        const int k_other = to_u8(get_casa_rei(other_persp == 0 ? Cor::Branco : Cor::Preto));

        if (NNUE::NeedsRefresh(king_persp, old_k, new_k)) {
            atualizar_acumulador_perspectiva(king_persp);
        }
        else {
            NNUE::UpdateAccumulatorCopy(
                acc_stack[acc_ply].acc[king_persp],
                acc_stack[prev_ply].acc[king_persp],
                added, n_added, removed, n_removed, king_persp, new_k);
        }
        NNUE::UpdateAccumulatorCopy(
            acc_stack[acc_ply].acc[other_persp],
            acc_stack[prev_ply].acc[other_persp],
            added, n_added, removed, n_removed, other_persp, k_other);
    }
    else {
        const int k_sq_white = to_u8(get_casa_rei(Cor::Branco));
        const int k_sq_black = to_u8(get_casa_rei(Cor::Preto));

        NNUE::UpdateAccumulatorCopy(
            acc_stack[acc_ply].acc[0], acc_stack[prev_ply].acc[0],
            added, n_added, removed, n_removed, 0, k_sq_white);
        NNUE::UpdateAccumulatorCopy(
            acc_stack[acc_ply].acc[1], acc_stack[prev_ply].acc[1],
            added, n_added, removed, n_removed, 1, k_sq_black);
    }

#ifndef NDEBUG
    validar_tabuleiro("fazer_movimento", &mov);

    // === TESTE 3: INCREMENTAL vs REFRESH DO ZERO ===
    {
        std::vector<DirtyPiece> todas_pecas_dbg;
        for (int i = 0; i < 64; ++i) {
            Peca p = posicoes[i];
            if (p != Peca::PecaNula) {
                todas_pecas_dbg.emplace_back(
                    tipo_nnue(tipo_da_peca(p)),
                    cor_nnue(cor_da_peca(p)),
                    i
                );
            }
        }
        int k_w = to_u8(get_casa_rei(Cor::Branco));
        int k_b = to_u8(get_casa_rei(Cor::Preto));

        Accumulator ref0, ref1;
        NNUE::RefreshAccumulator(ref0, todas_pecas_dbg, 0, k_w);
        NNUE::RefreshAccumulator(ref1, todas_pecas_dbg, 1, k_b);

        const int n_elems = NNUE::GetConfig().hidden_size;
        for (int i = 0; i < n_elems; ++i) {
            if (acc_atual(0).values[i] != ref0.values[i] ||
                acc_atual(1).values[i] != ref1.values[i]) {
                std::cout << "\n[ERRO TESTE 3 - DESSINCRONIA NNUE]\n"
                    << "Lance: " << mov.to_uci_string()
                    << " | i=" << i
                    << " | inc0=" << acc_atual(0).values[i] << " ref0=" << ref0.values[i]
                    << " | inc1=" << acc_atual(1).values[i] << " ref1=" << ref1.values[i]
                    << "\nFEN apos lance: " << gerar_fen() << "\n";
                std::exit(1);
            }
        }
    }
#endif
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
// =========================================================
// IMPLEMENTAÇÃO DE DESFAZER MOVIMENTO (COM NNUE)
// =========================================================

void Tabuleiro::desfazer_movimento(const Movimento& mov, const EstadoTabuleiro& estado_antigo) {    
    // 1. Restaura acumuladores NNUE em O(1) (zero cópia!)
    acc_ply = (acc_ply - 1) & ACC_STACK_MASK;

    // 2. Restaura estado do tabuleiro (lado, roque, ep, contadores)
    lado_a_jogar = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
    permissoes_roque = estado_antigo.permissoes_roque;
    casa_en_passant = estado_antigo.casa_en_passant;
    contador_regra50 = estado_antigo.contador_regra50;
    contador_ply--;

    // 3. Desfaz o movimento da peça principal
    Peca peca_que_moveu = posicoes[to_u8(mov.para)];
    mover_peca(mov.para, mov.de);

    // 4. Lida com lances especiais
    if ((mov.flag & MovimentoFlag::Promocao) != MovimentoFlag::Nenhum) {
        remover_peca(mov.de); // Tira a Dama/Cavalo promovido
        Peca peao = (lado_a_jogar == Cor::Branco) ? Peca::PeaoBranco : Peca::PeaoPreto;
        colocar_peca(mov.de, peao); // Volta o Peão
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

    // 5. Restaura peça capturada
    if ((mov.flag & MovimentoFlag::Captura) != MovimentoFlag::Nenhum) {
        Casa casa_captura = mov.para;
        if ((mov.flag & MovimentoFlag::EnPassant) != MovimentoFlag::Nenhum) {
            casa_captura = (lado_a_jogar == Cor::Branco)
                ? static_cast<Casa>(to_u8(mov.para) - 8)
                : static_cast<Casa>(to_u8(mov.para) + 8);
        }

        Cor cor_rival = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
        Peca peca_capturada_reconstruida = (cor_rival == Cor::Branco)
            ? static_cast<Peca>(to_u8(Peca::PeaoBranco) + to_u8(mov.peca_capturada))
            : static_cast<Peca>(to_u8(Peca::PeaoPreto) + to_u8(mov.peca_capturada));

        colocar_peca(casa_captura, peca_capturada_reconstruida);
    }

    // 6. Restaura chave Zobrist
    chave_zobrist = estado_antigo.chave_zobrist;

#ifndef NDEBUG
    validar_tabuleiro("desfazer_movimento", &mov);
#endif
}

// =========================================================
// IMPLEMENTAÇÃO DE LANCE NULO E OUTROS HELPERS
// =========================================================


void Tabuleiro::fazer_lance_nulo(EstadoTabuleiro& st) {
    // 1. Salva estado
    st.chave_zobrist = chave_zobrist;
    st.casa_en_passant = casa_en_passant;
    st.permissoes_roque = permissoes_roque;
    st.contador_regra50 = contador_regra50;

    // 2. Lógica do Lance Nulo
    // Se tinha En Passant disponível, ele some (pois perdemos a oportunidade)
    if (casa_en_passant != Casa::CasaNula) {
        chave_zobrist ^= Zobrist::enpassant_keys[to_u8(casa_en_passant) % 8];
        casa_en_passant = Casa::CasaNula;
    }

    // Troca o lado
    lado_a_jogar = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
    chave_zobrist ^= Zobrist::lado_preto_key;

    // Regra de 50 lances não reseta (pois não houve captura nem movimento de peão),
    // mas para fins de busca, apenas incrementamos o ply é suficiente.
    // (Nota: em implementações estritas, incrementa regra50, mas em NMP geralmente ignoramos)
}

void Tabuleiro::desfazer_lance_nulo(const EstadoTabuleiro& st) {
    // Restaura tudo
    lado_a_jogar = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
    casa_en_passant = st.casa_en_passant;
    permissoes_roque = st.permissoes_roque;
    contador_regra50 = st.contador_regra50;
    chave_zobrist = st.chave_zobrist;
}

bool Tabuleiro::tem_pecas_nao_peao(Cor cor) const {
    // Verifica se existe qualquer bit setado nos bitboards de peças maiores
    if (pecas_bb[to_u8(cor)][to_u8(TipoPeca::Cavalo)]) return true;
    if (pecas_bb[to_u8(cor)][to_u8(TipoPeca::Bispo)])  return true;
    if (pecas_bb[to_u8(cor)][to_u8(TipoPeca::Torre)])  return true;
    if (pecas_bb[to_u8(cor)][to_u8(TipoPeca::Dama)])   return true;
    return false;
}


Tabuleiro::Tabuleiro()
    : acc_stack(std::make_unique<AccumulatorPair[]>(ACC_STACK_SIZE)), acc_ply(0)
{
    limpar();
}

void Tabuleiro::copiar_campos_basicos(const Tabuleiro& other) {
    std::memcpy(posicoes, other.posicoes, sizeof(posicoes));
    std::memcpy(pecas_bb, other.pecas_bb, sizeof(pecas_bb));
    std::memcpy(pecas_por_cor_bb, other.pecas_por_cor_bb, sizeof(pecas_por_cor_bb));
    todas_pecas_bb = other.todas_pecas_bb;
    lado_a_jogar = other.lado_a_jogar;
    permissoes_roque = other.permissoes_roque;
    casa_en_passant = other.casa_en_passant;
    contador_regra50 = other.contador_regra50;
    contador_ply = other.contador_ply;
    chave_zobrist = other.chave_zobrist;
}

Tabuleiro::Tabuleiro(const Tabuleiro& other)
    : acc_stack(std::make_unique<AccumulatorPair[]>(ACC_STACK_SIZE)), acc_ply(0)
{
    copiar_campos_basicos(other);
    if (other.acc_stack) {
        acc_stack[0] = other.acc_stack[other.acc_ply];
    }
}

Tabuleiro& Tabuleiro::operator=(const Tabuleiro& other) {
    if (this == &other) return *this;
    copiar_campos_basicos(other);
    if (!acc_stack) {
        acc_stack = std::make_unique<AccumulatorPair[]>(ACC_STACK_SIZE);
    }
    acc_ply = 0;
    if (other.acc_stack) {
        acc_stack[0] = other.acc_stack[other.acc_ply];
    }
    return *this;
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

    acc_ply = 0;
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

bool Tabuleiro::set_from_fen(const std::string& fen_string, bool silencioso) {
    try {
        limpar();

        std::stringstream ss(fen_string);
        std::string parte;

        // --- 1. Posição das Peças ---
        if (!(ss >> parte)) return false; // Verifica se conseguiu ler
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
        if (!(ss >> parte)) return false;
        lado_a_jogar = (parte == "w") ? Cor::Branco : Cor::Preto;
        if (lado_a_jogar == Cor::Preto) {
            chave_zobrist ^= Zobrist::lado_preto_key;
        }

        // --- 3. Permissões de Roque ---
        if (!(ss >> parte)) return false;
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
        chave_zobrist ^= Zobrist::roque_keys[permissoes_roque];

        // --- 4. Casa En Passant ---
        if (!(ss >> parte)) return false;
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

        // --- 5. Regra 50 (opcional em FENs de 4 campos) ---
        if (ss >> parte) {
            contador_regra50 = static_cast<u8>(std::stoi(parte));
        }
        else {
            contador_regra50 = 0;
        }

        // --- 6. Ply (opcional) ---
        if (ss >> parte) {
            contador_ply = static_cast<u8>(std::stoi(parte));
        }
        else {
            contador_ply = 1;
        }  

        // --- Validação de segurança da FEN ---
        u64 reis_b = _mm_popcnt_u64(pecas_bb[to_u8(Cor::Branco)][to_u8(TipoPeca::Rei)]);
        u64 reis_p = _mm_popcnt_u64(pecas_bb[to_u8(Cor::Preto)][to_u8(TipoPeca::Rei)]);
        if (reis_b != 1 || reis_p != 1) {
            std::cout << "info string ERRO FEN: quantidade invalida de reis (B="
                << reis_b << ", P=" << reis_p << ").\n";
            limpar();
            return false;
        }

        // Lado que NÃO joga não pode começar com o rei capturável
        Cor nao_joga = (lado_a_jogar == Cor::Branco) ? Cor::Preto : Cor::Branco;
        if (!silencioso && casa_esta_atacada(get_casa_rei(nao_joga), lado_a_jogar)) {
            std::cout << "info string AVISO FEN ILEGAL: o rei do lado que nao joga ja esta em xeque!\n";
        }

        // Peões não podem existir na fileira 1 ou 8
        Bitboard peoes = pecas_bb[to_u8(Cor::Branco)][to_u8(TipoPeca::Peao)] |
            pecas_bb[to_u8(Cor::Preto)][to_u8(TipoPeca::Peao)];
        if (peoes & 0xFF000000000000FFULL) {
            std::cout << "info string AVISO FEN ILEGAL: peao na fileira 1 ou 8!\n";
        }

        atualizar_acumuladores_do_zero();

        return true; // Sucesso!
    }
    catch (...) {
        return false; // Falha (provavelmente std::stoi falhou ou string malformada)
    }
}

// Helper para converter Enum Peca -> Char FEN
char Tabuleiro::peca_para_char(Peca p) const {
    switch (p) {
    case Peca::PeaoBranco:   return 'P';
    case Peca::CavaloBranco: return 'N';
    case Peca::BispoBranco:  return 'B';
    case Peca::TorreBranco:  return 'R';
    case Peca::DamaBranco:   return 'Q';
    case Peca::ReiBranco:    return 'K';

    case Peca::PeaoPreto:    return 'p';
    case Peca::CavaloPreto:  return 'n';
    case Peca::BispoPreto:   return 'b';
    case Peca::TorrePreto:   return 'r';
    case Peca::DamaPreto:    return 'q';
    case Peca::ReiPreto:     return 'k';

    default: return '?'; // Erro ou Vazio

    }
}

std::string Tabuleiro::gerar_fen() const {
    std::stringstream ss;

    // --- 1. Posição das Peças (Rank 8 até 1) ---
    for (int rank = 7; rank >= 0; --rank) {
        int vazias = 0;
        for (int file = 0; file < 8; ++file) {
            Casa sq = static_cast<Casa>(rank * 8 + file);
            Peca p = get_peca_em(sq); // Ou get_peca(sq)

            // Ajuste aqui se sua constante para vazio for diferente (ex: Peca::Vazia)
            if (p == Peca::PecaNula) {
                vazias++;
            }
            else {
                if (vazias > 0) {
                    ss << vazias;
                    vazias = 0;
                }
                ss << peca_para_char(p);
            }
        }
        if (vazias > 0) ss << vazias;
        if (rank > 0) ss << '/';
    }

    // --- 2. Lado a Jogar ---
    ss << (lado_a_jogar == Cor::Branco ? " w " : " b ");

    // --- 3. Roque ---
    std::string roque = "";
    if (permissoes_roque & 1) roque += 'K';
    if (permissoes_roque & 2) roque += 'Q';
    if (permissoes_roque & 4) roque += 'k';
    if (permissoes_roque & 8) roque += 'q';
    if (roque.empty()) roque = "-";
    ss << roque << " ";

    // --- 4. En Passant ---
    if (casa_en_passant != Casa::CasaNula) {
        int f = to_u8(casa_en_passant) % 8;
        int r = to_u8(casa_en_passant) / 8;
        ss << char('a' + f) << char('1' + r);
    }
    else {
        ss << "-";
    }

    // --- 5. Regra 50 e 6. Fullmove ---
    // Fullmove é aproximadamente ply / 2 + 1
    ss << " " << contador_regra50 << " " << (contador_ply / 2 + 1);

    return ss.str();
}

// =========================================================
// IMPLEMENTAÇÃO DA AVALIAÇÃO NNUE
// =========================================================

int Tabuleiro::avaliar_nnue() const {
    const int piece_count = static_cast<int>(__popcnt64(todas_pecas_bb));
    const int bucket = NNUE::GetOutputBucket(piece_count);

    if (lado_a_jogar == Cor::Branco) {
        return NNUE::Evaluate(acc_atual(0), acc_atual(1), bucket);
    }
    else {
        return NNUE::Evaluate(acc_atual(1), acc_atual(0), bucket);
    }
}

int Tabuleiro::avaliar_nnue_escalar_debug(int& out_max_acc) const {
    const int piece_count = static_cast<int>(__popcnt64(todas_pecas_bb));
    const int bucket = NNUE::GetOutputBucket(piece_count);

    if (lado_a_jogar == Cor::Branco) {
        return NNUE::EvaluateEscalarDebug(acc_atual(0), acc_atual(1), bucket, out_max_acc);
    }
    else {
        return NNUE::EvaluateEscalarDebug(acc_atual(1), acc_atual(0), bucket, out_max_acc);
    }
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

bool Tabuleiro::tem_material_insuficiente() const {
    // 1. Se houver peões, torres ou damas, o jogo continua.
    if (pecas_bb[to_u8(Cor::Branco)][to_u8(TipoPeca::Peao)] ||
        pecas_bb[to_u8(Cor::Preto)][to_u8(TipoPeca::Peao)]) return false;

    if (pecas_bb[to_u8(Cor::Branco)][to_u8(TipoPeca::Torre)] ||
        pecas_bb[to_u8(Cor::Preto)][to_u8(TipoPeca::Torre)]) return false;

    if (pecas_bb[to_u8(Cor::Branco)][to_u8(TipoPeca::Dama)] ||
        pecas_bb[to_u8(Cor::Preto)][to_u8(TipoPeca::Dama)]) return false;

    // 2. Contagem de peças menores usando popcount (que você já usa no motor)
    u64 cavalos_b = _mm_popcnt_u64(pecas_bb[to_u8(Cor::Branco)][to_u8(TipoPeca::Cavalo)]);
    u64 cavalos_p = _mm_popcnt_u64(pecas_bb[to_u8(Cor::Preto)][to_u8(TipoPeca::Cavalo)]);
    u64 bispos_b = _mm_popcnt_u64(pecas_bb[to_u8(Cor::Branco)][to_u8(TipoPeca::Bispo)]);
    u64 bispos_p = _mm_popcnt_u64(pecas_bb[to_u8(Cor::Preto)][to_u8(TipoPeca::Bispo)]);

    u64 total_menores = cavalos_b + cavalos_p + bispos_b + bispos_p;

    // Rei vs Rei
    if (total_menores == 0) return true;

    // Rei e Bispo vs Rei OU Rei e Cavalo vs Rei
    if (total_menores == 1) return true;

    // Rei e 2 Cavalos vs Rei (Empate técnico/Busca)
    if (total_menores == 2 && (cavalos_b == 2 || cavalos_p == 2)) return true;

    // Rei e Bispo vs Rei e Bispo (Bispos de mesma cor de casa)
    if (total_menores == 2 && bispos_b == 1 && bispos_p == 1) {
        // Usando sua função bit_para_casa para pegar a casa do bispo
        Casa casa_b = bit_para_casa(pecas_bb[to_u8(Cor::Branco)][to_u8(TipoPeca::Bispo)]);
        Casa casa_p = bit_para_casa(pecas_bb[to_u8(Cor::Preto)][to_u8(TipoPeca::Bispo)]);

        // Máscara de casas escuras/claras (alternadas)
        // 0x55AA55AA55AA55AA representa um padrão de tabuleiro
        bool b_eh_casa_clara = (0x55AA55AA55AA55AAULL >> to_u8(casa_b)) & 1;
        bool p_eh_casa_clara = (0x55AA55AA55AA55AAULL >> to_u8(casa_p)) & 1;

        if (b_eh_casa_clara == p_eh_casa_clara) return true;
    }

    return false;
}
#ifndef NDEBUG
void Tabuleiro::validar_tabuleiro(const std::string& contexto, const Movimento* mov) const {
    Bitboard acumulador_todas = 0ULL;
    Bitboard acumulador_cores[2] = { 0ULL, 0ULL };

    for (int sq = 0; sq < 64; ++sq) {
        Bitboard mascara_casa = (1ULL << sq);
        Peca p = posicoes[sq];

        if (p == Peca::PecaNula) {
            // Se a casa está vazia no array, NENHUM bitboard pode ter bit nessa casa
            if (todas_pecas_bb & mascara_casa) {
                std::cout << "\n[ERRO FATAL] Casa " << sq << " esta vazia em posicoes[], mas setada em todas_pecas_bb!\n";
                std::cout << "Contexto: " << contexto << "\n";
                if (mov) std::cout << "Lance: " << mov->to_uci_string() << "\n";
                std::exit(1);
            }
            for (int c = 0; c < 2; ++c) {
                for (int t = 0; t < 6; ++t) {
                    if (pecas_bb[c][t] & mascara_casa) {
                        std::cout << "\n[ERRO FATAL] Peca fantasma (cor " << c << ", tipo " << t
                            << ") encontrada na casa vazia " << sq << "!\n";
                        std::cout << "Contexto: " << contexto << "\n";
                        if (mov) std::cout << "Lance: " << mov->to_uci_string() << "\n";
                        std::exit(1);
                    }
                }
            }
        }
        else {
            // Casa ocupada: valida correspondência exata
            Cor c = cor_da_peca(p);
            TipoPeca t = tipo_da_peca(p);
            u8 c_idx = to_u8(c);
            u8 t_idx = to_u8(t);

            acumulador_todas |= mascara_casa;
            acumulador_cores[c_idx] |= mascara_casa;

            // Garante que APENAS o bitboard correto possui o bit ligado
            for (int cor_i = 0; cor_i < 2; ++cor_i) {
                for (int tipo_i = 0; tipo_i < 6; ++tipo_i) {
                    bool bit_presente = (pecas_bb[cor_i][tipo_i] & mascara_casa) != 0;
                    bool bit_esperado = (cor_i == c_idx && tipo_i == t_idx);

                    if (bit_presente != bit_esperado) {
                        std::cout << "\n[ERRO FATAL] Dessincronia de Bitboard na casa " << sq << "!\n";
                        std::cout << "Peca no array: " << (int)p << " (Cor " << (int)c << ", Tipo " << (int)t << ")\n";
                        std::cout << "Bitboard testado: Cor " << cor_i << ", Tipo " << tipo_i
                            << " -> Esperado: " << bit_esperado << ", Encontrado: " << bit_presente << "\n";
                        std::cout << "Contexto: " << contexto << "\n";
                        if (mov) std::cout << "Lance: " << mov->to_uci_string() << "\n";
                        std::exit(1);
                    }
                }
            }
        }
    }

    if (acumulador_todas != todas_pecas_bb ||
        acumulador_cores[0] != pecas_por_cor_bb[0] ||
        acumulador_cores[1] != pecas_por_cor_bb[1]) {
        std::cout << "\n[ERRO FATAL] Bitboards agregados (todas_pecas ou pecas_por_cor) desalinhados!\n";
        std::cout << "Contexto: " << contexto << "\n";
        std::exit(1);
    }
}
#endif  