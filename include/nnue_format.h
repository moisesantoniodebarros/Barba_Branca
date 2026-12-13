#pragma once
#include <cstdint>

constexpr int kInputSize = 49152;
constexpr int kHiddenSize = 1024;
constexpr int kOutputBuckets = 4;
constexpr int kQA = 255;
constexpr int kQB = 256;
constexpr uint32_t kMagic = 0x77332213;
constexpr int kScale = 100;

#pragma pack(push, 1)
struct NetworkWeights {
    uint32_t magic;
    int16_t feature_weights[kInputSize][kHiddenSize];
    int16_t feature_biases[kHiddenSize];
    int16_t output_weights[kOutputBuckets][2 * kHiddenSize];
    int32_t output_bias[kOutputBuckets];
};
#pragma pack(pop)