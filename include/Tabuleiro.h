#pragma once

#ifndef TABULEIRO_H
#define TABULEIRO_H

#include "tipos.h"
#include "movimento.h"
#include "nnue.h"

#include <memory>
#include <string>
#include <vector>

struct EstadoTabuleiro {
    Bitboard chave_zobrist;
    Casa casa_en_passant;
    u8 permissoes_roque;
    u8 contador_regra50;
};

class Tabuleiro {
public:
    Tabuleiro();
    Tabuleiro(const Tabuleiro& other);
    Tabuleiro& operator=(const Tabuleiro& other);
    Tabuleiro(Tabuleiro&& other) noexcept = default;
    Tabuleiro& operator=(Tabuleiro&& other) noexcept = default;
    ~Tabuleiro() = default;

    bool set_from_fen(const std::string& fen_string, bool silencioso = false);
    std::string gerar_fen() const;

    Cor get_lado_a_jogar() const;
    DireitosRoque get_direitos_roque() const;
    Peca get_peca_em(Casa casa) const;
    Bitboard get_pecas(Cor cor, TipoPeca tipo_peca) const;
    Bitboard get_pecas_por_cor(Cor cor) const;
    Casa get_casa_en_passant() const;
    Bitboard get_chave_zobrist() const;
    Bitboard get_ocupadas() const;
    Casa get_casa_rei(Cor cor) const;
    u8 get_contador_regra50() const { return contador_regra50; }

    EstadoTabuleiro fazer_movimento(const Movimento& mov);
    void desfazer_movimento(const Movimento& mov, const EstadoTabuleiro& estado_antigo);

    bool casa_esta_atacada(Casa casa, Cor cor_atacante) const;
    bool casa_esta_atacada(Casa casa, Cor cor_atacante, Bitboard ocupadas) const;

    Bitboard get_atacantes_de(Casa casa, Cor cor_atacante) const;
    Bitboard get_atacantes_de(Casa casa, Cor cor_atacante, Bitboard ocupadas) const;

    void fazer_lance_nulo(EstadoTabuleiro& st);
    void desfazer_lance_nulo(const EstadoTabuleiro& st);

    bool tem_pecas_nao_peao(Cor cor) const;

    int avaliar_nnue() const;
    int avaliar_nnue_escalar_debug(int& out_max_acc) const;
    bool tem_material_insuficiente() const;

#ifndef NDEBUG
    void validar_tabuleiro(const std::string& contexto, const Movimento* mov = nullptr) const;
#endif

private:
    void limpar();
    void colocar_peca(Casa casa, Peca peca);
    void remover_peca(Casa casa);
    void mover_peca(Casa de, Casa para);
    void set_peca(Casa casa, Peca peca);
    void copiar_campos_basicos(const Tabuleiro& other);

    Peca posicoes[to_u8(Casa::CasaNula)];

    Bitboard pecas_bb[to_u8(Cor::NUM_CORES)][to_u8(TipoPeca::NUM_TIPOS)];
    Bitboard pecas_por_cor_bb[to_u8(Cor::NUM_CORES)];
    Bitboard todas_pecas_bb;

    Cor lado_a_jogar;
    u8 permissoes_roque;
    Casa casa_en_passant;
    u8 contador_regra50;
    u8 contador_ply;

    Bitboard chave_zobrist;

    char peca_para_char(Peca p) const;

    static constexpr int ACC_STACK_SIZE = 128;
    static constexpr int ACC_STACK_MASK = ACC_STACK_SIZE - 1;

    std::unique_ptr<AccumulatorPair[]> acc_stack;
    int acc_ply = 0;

    inline Accumulator& acc_atual(int persp) { return acc_stack[acc_ply].acc[persp]; }
    inline const Accumulator& acc_atual(int persp) const { return acc_stack[acc_ply].acc[persp]; }

    void atualizar_acumuladores_do_zero();
    void atualizar_acumulador_perspectiva(int perspective);
};

#endif // TABULEIRO_H