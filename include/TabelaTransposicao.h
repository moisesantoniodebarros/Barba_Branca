#pragma once
#ifndef TABELA_TRANSPOSICAO_H
#define TABELA_TRANSPOSICAO_H

#include "tipos.h"
#include "movimento.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <immintrin.h>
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

// Bucket de 4 slots = exatamente 64 bytes (1 cache line da CPU!)
constexpr int TT_BUCKET_SIZE = 4;

struct alignas(64) BucketTT {
    EntradaTTSlot slots[TT_BUCKET_SIZE];
};
static_assert(sizeof(BucketTT) == 64, "BucketTT deve ter exatamente 64 bytes");

class TabelaTransposicao {
public:
    explicit TabelaTransposicao(size_t tamanho_mb = 64);

    void redimensionar(size_t tamanho_mb);
    size_t get_tamanho_mb() const { return tamanho_mb_atual; }

    void limpar();
    void nova_busca();

    inline void prefetch(Bitboard chave) const {
        if (tabela && num_buckets > 0) {
            const size_t indice = static_cast<size_t>(chave) & (num_buckets - 1);
            _mm_prefetch(reinterpret_cast<const char*>(&tabela[indice]), _MM_HINT_T0);
        }
    }

    void salvar(Bitboard chave, int profundidade, int pontuacao, FlagTT flag, Movimento melhor_lance, int ply);
    bool ler(Bitboard chave, EntradaTT& out) const;

    int get_hashfull() const;

private:
    std::unique_ptr<BucketTT[]> tabela;
    size_t num_buckets = 0;
    size_t tamanho_mb_atual = 0;
    uint8_t idade_global = 0;
};

#endif // TABELA_TRANSPOSICAO_H