#pragma once

#ifndef TABULEIRO_H
#define TABULEIRO_H

#include "tipos.h" // Inclui nossas definições de Cor, Peca, Casa, etc.
#include <string>

// A classe principal que representa o estado completo de um jogo de xadrez.
class Tabuleiro {
public:
    // --- Construtor e Configuração ---
    Tabuleiro(); // Construtor padrão
    void set_from_fen(const std::string& fen_string); // Configura o tabuleiro a partir de uma string FEN

    // --- Acesso ao Estado (Getters) ---
    // Métodos "const" garantem que eles não modificam o tabuleiro, apenas leem informações.
    Cor get_lado_a_jogar() const;
    Peca get_peca_em(Casa casa) const;
    Bitboard get_pecas(Cor cor, TipoPeca tipo_peca) const;

    Bitboard get_chave_zobrist() const;

    Bitboard get_pecas_por_cor(Cor cor) const;

    Casa get_casa_en_passant() const;

private:
    // --- Membros Privados (O Estado Interno do Tabuleiro) ---
    // Ninguém de fora da classe pode acessar isso diretamente.

    void limpar();
    void set_peca(Casa casa, Peca peca);
    // Posição de cada peça em um array para acesso rápido
    Peca posicoes[to_u8(Casa::CasaNula)];

    // Bitboards para cada tipo de peça e cor
    Bitboard pecas_bb[to_u8(Cor::NUM_CORES)][to_u8(TipoPeca::NUM_TIPOS)];
    Bitboard pecas_por_cor_bb[to_u8(Cor::NUM_CORES)];
    Bitboard todas_pecas_bb;

    // Informações de estado do jogo
    Cor lado_a_jogar;
    u8 permissoes_roque; // Usaremos bits para representar as 4 permissões
    Casa casa_en_passant;
    u8 contador_regra50;
    u8 contador_ply;

    // Chave de Zobrist para a posição atual
    Bitboard chave_zobrist;
};

#endif // TABULEIRO_H
