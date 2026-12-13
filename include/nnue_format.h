#pragma once
#include <cstdint>

constexpr int kInputSize = 49152;
constexpr int kMaxHiddenSize = 1024;
constexpr int kMaxOutputBuckets = 4;

constexpr uint32_t kMagicV6 = 0x77332211;
constexpr uint32_t kMagicV7_512 = 0x77332212;
constexpr uint32_t kMagicV7_1024 = 0x77332213;

enum class NNUEActivation : uint8_t {
    CReLU = 0,
    SCReLU = 1
};

struct NNUERuntimeConfig {
    uint32_t magic = kMagicV7_1024;
    int hidden_size = 1024;
    int output_buckets = 4;
    int qa = 255;
    int qb = 256;
    int scale = 100;
    int crelu_max = 637;
    NNUEActivation activation = NNUEActivation::SCReLU;
    int64_t divisor = (255LL * 255 * 256) / 2;
};

struct NetworkWeights {
    int16_t feature_weights[kInputSize * kMaxHiddenSize];
    int16_t feature_biases[kMaxHiddenSize];
    int16_t output_weights[kMaxOutputBuckets][2 * kMaxHiddenSize];
    int32_t output_bias[kMaxOutputBuckets];
};