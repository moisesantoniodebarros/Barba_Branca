#pragma once

#ifndef TABULEIRO_H
#define TABULEIRO_H

#include "tipos.h"
#include <string>

/**
 * @class Tabuleiro
 * @brief Representa o estado completo de um jogo de xadrez.
 * @details Esta classe encapsula todas as informações da posição, incluindo
 *          a localização das peças, lado a jogar, direitos de roque e outras
 *          informações de estado, usando bitboards para uma representação eficiente.
 */
class Tabuleiro {
public:
    // --- Construtor e Configuração ---

    /** @brief Construtor padrão que inicializa um tabuleiro limpo. */
    Tabuleiro();

    /**
     * @brief Configura o tabuleiro a partir de uma string FEN (Forsyth-Edwards Notation).
     * @param[in] fen_string A string FEN que descreve a posição.
     */
    void set_from_fen(const std::string& fen_string);

    // --- Acesso ao Estado (Getters) ---

    /** @brief Retorna a cor do jogador que tem a vez de jogar. */
    Cor get_lado_a_jogar() const;

    /** @brief Retorna os direitos de roque atuais para ambos os jogadores. */
    DireitosRoque get_direitos_roque() const;

    /**
     * @brief Retorna a peça que está em uma determinada casa.
     * @return Retorna `Peca::PecaNula` se a casa estiver vazia.
     */
    Peca get_peca_em(Casa casa) const;

    /** @brief Retorna o bitboard para um tipo de peça e cor específicos. */
    Bitboard get_pecas(Cor cor, TipoPeca tipo_peca) const;

    /** @brief Retorna o bitboard de todas as peças de uma determinada cor. */
    Bitboard get_pecas_por_cor(Cor cor) const;

    /**
     * @brief Retorna a casa alvo para uma captura en passant.
     * @return Retorna `Casa::CasaNula` se não houver possibilidade de en passant.
     */
    Casa get_casa_en_passant() const;

    /** @brief Retorna a chave de Zobrist para a posição atual. */
    Bitboard get_chave_zobrist() const;

private:
    // --- Membros Privados (Estado Interno do Tabuleiro) ---

    /** @brief Reseta o tabuleiro para um estado vazio. */
    void limpar();

    /** @brief Coloca uma peça em uma casa e atualiza todas as estruturas de dados. */
    void set_peca(Casa casa, Peca peca);

    // Posição de cada peça em um array para acesso rápido por casa.
    Peca posicoes[to_u8(Casa::CasaNula)];

    // Bitboards para representação eficiente das peças.
    Bitboard pecas_bb[to_u8(Cor::NUM_CORES)][to_u8(TipoPeca::NUM_TIPOS)];
    Bitboard pecas_por_cor_bb[to_u8(Cor::NUM_CORES)];
    Bitboard todas_pecas_bb;

    // Informações de estado do jogo.
    Cor lado_a_jogar;
    u8 permissoes_roque; // Máscara de bits: K=1, Q=2, k=4, q=8
    Casa casa_en_passant;
    u8 contador_regra50;
    u8 contador_ply;

    // Chave de Zobrist para a posição atual.
    Bitboard chave_zobrist;
};

#endif // TABULEIRO_H