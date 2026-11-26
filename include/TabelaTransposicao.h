#pragma once
#ifndef TABELA_TRANSPOSICAO_H
#define TABELA_TRANSPOSICAO_H

#include "tipos.h"
#include "movimento.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

enum class FlagTT : u8 {
    Nenhum = 0,
    Exato = 1,
    LimiteInferior = 2,
    LimiteSuperior = 3
};

struct EntradaTT {
    Bitboard chave_zobrist = 0;
    int profundidade = 0;
    int pontuacao = 0;
    FlagTT flag = FlagTT::Nenhum;
    Movimento melhor_lance;
    uint8_t idade = 0;
};

// Slot compacto de 16 bytes para acesso atômico Lockless XOR entre threads
struct alignas(16) EntradaTTSlot {
    std::atomic<uint64_t> key_xor_data{ 0 };
    std::atomic<uint64_t> data{ 0 };
};

class TabelaTransposicao {
public:
    explicit TabelaTransposicao(size_t tamanho_mb = 64);

    void redimensionar(size_t tamanho_mb);
    size_t get_tamanho_mb() const { return tamanho_mb_atual; }

    void limpar();
    void nova_busca();

    void salvar(Bitboard chave, int profundidade, int pontuacao, FlagTT flag, Movimento melhor_lance, int ply);
    bool ler(Bitboard chave, EntradaTT& out) const;

    int get_hashfull() const;

private:
    std::unique_ptr<EntradaTTSlot[]> tabela;
    size_t num_entradas = 0;
    size_t tamanho_mb_atual = 0;
    uint8_t idade_global = 0;
};

#endif // TABELA_TRANSPOSICAO_H