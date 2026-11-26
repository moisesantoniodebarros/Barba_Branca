
//------------------------- Versão com AVX2 -------------------------------------------------
#pragma once
#include <cstdint>

constexpr int kInputSize = 49152;
constexpr int kHiddenSize = 1024;//Nova rede => antes era 256
constexpr int kQA = 255;
constexpr int kQB = 64;
constexpr uint32_t kMagic = 0x77332211;
constexpr int kScale = 100;//Manter 100 pra compatibilidade com o script de treino "treinar_colab_barba_branca"

#pragma pack(push, 1)
// Adicionado alignas(64) para garantir que o carregamento SIMD seja rápido e seguro
//struct alignas(64) NetworkWeights {
struct NetworkWeights {
    uint32_t magic;
    int16_t feature_weights[kInputSize][kHiddenSize];
    int16_t feature_biases[kHiddenSize];
    int16_t output_weights[2 * kHiddenSize];
    int16_t output_bias;
};
#pragma pack(pop)
//------------------------------ Fim da versão com AVX2 ------------------------------------

/* Primeira Versão da rede que funciona e joga ranking +3000, porém sem aceleração AVX2 
#pragma once
#include <cstdint>

// ARQUITETURA HALFKP (Validada)
// 64 (Rei) * 768 (Peças) = 49152
constexpr int kInputSize = 49152;
constexpr int kHiddenSize = 256;
constexpr int kQA = 255;
constexpr int kQB = 64;
constexpr uint32_t kMagic = 0x77332211;

#pragma pack(push, 1)
struct NetworkWeights {
    uint32_t magic;
    int16_t feature_weights[kInputSize][kHiddenSize];
    int16_t feature_biases[kHiddenSize];
    int16_t output_weights[2 * kHiddenSize];
    int16_t output_bias;
};
#pragma pack(pop)

*/