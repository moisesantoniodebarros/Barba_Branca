#pragma once
#include <cstddef>
#include <cstdint>

constexpr int kInputSize = 49152;          // v6 / v7 (64 King Buckets sem HM)
constexpr int kInputSizeV8 = 12288;        // v8 / v9 (16 King Buckets com HM: 16 * 768)
constexpr int kMaxHiddenSize = 1536;
constexpr int kMaxOutputBuckets = 8;

// Parametros da Geracao 6 (v9 - Deep Pairwise + L1 + L2 + Skip)
constexpr int kV9HiddenSize = 1024;
constexpr int kV9PairwiseHalf = 512;       // 512 por perspectiva -> 1024 entradas em L1
constexpr int kV9L1Size = 16;
constexpr int kV9L2Size = 32;
constexpr size_t kV9ExpectedBytes = 25318436ULL;

// max(49152 * 1024, 12288 * 1536) = 50.331.648 int16 (~100,66 MB)
constexpr size_t kMaxFeatureWeights = static_cast<size_t>(kInputSize) * 1024ULL;
static_assert(kMaxFeatureWeights >= static_cast<size_t>(kInputSizeV8) * kMaxHiddenSize,
    "kMaxFeatureWeights insuficiente para v8!");

constexpr uint32_t kMagicV6 = 0x77332211;
constexpr uint32_t kMagicV7_512 = 0x77332212;
constexpr uint32_t kMagicV7_1024 = 0x77332213;
constexpr uint32_t kMagicV8_1536 = 0x77332214;
constexpr uint32_t kMagicV9_1024 = 0x77332215;

enum class NNUEActivation : uint8_t {
    CReLU = 0,
    SCReLU = 1,
    DeepPairwiseSCReLU = 2
};

struct NNUERuntimeConfig {
    uint32_t magic = kMagicV8_1536;
    int input_size = kInputSizeV8;
    int king_buckets = 16;
    bool use_hm = true;
    int hidden_size = 1536;
    int output_buckets = 8;
    int bucket_shift = 2; // 4 buckets -> >> 3 (/8); 8 buckets -> >> 2 (/4)
    int qa = 255;
    int qb = 256;
    int scale = 100;
    int crelu_max = 255;
    NNUEActivation activation = NNUEActivation::SCReLU;
    int64_t divisor = (255LL * 255 * 256) / 2;
};

struct alignas(64) V9DeepHead {
    // Layout transposto para AVX2 esparso: [bucket][256 chunks][16 neuronios][4 bytes]
    alignas(64) int8_t l1_weights[kMaxOutputBuckets][256 * kV9L1Size * 4];
    alignas(32) float  l1_biases[kMaxOutputBuckets][kV9L1Size];
    alignas(32) float  l2_weights[kMaxOutputBuckets][kV9L1Size][kV9L2Size];
    alignas(32) float  l2_biases[kMaxOutputBuckets][kV9L2Size];
    alignas(32) float  out_weights[kMaxOutputBuckets][kV9L2Size];
    alignas(32) float  skip_weights[kMaxOutputBuckets][kV9L1Size];
    float              out_bias[kMaxOutputBuckets];
};

struct NetworkWeights {
    int16_t feature_weights[kMaxFeatureWeights];
    int16_t feature_biases[kMaxHiddenSize];
    int16_t output_weights[kMaxOutputBuckets][2 * kMaxHiddenSize];
    int32_t output_bias[kMaxOutputBuckets];
    V9DeepHead v9;
};