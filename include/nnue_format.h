#pragma once
#include <cstddef>
#include <cstdint>

constexpr int kInputSize = 49152;          // v6 / v7 (64 King Buckets sem HM)
constexpr int kInputSizeV8 = 12288;        // v8 (16 King Buckets com HM: 16 * 768)
constexpr int kMaxHiddenSize = 1536;
constexpr int kMaxOutputBuckets = 8;

// max(49152 * 1024, 12288 * 1536) = 50.331.648 int16 (~100,66 MB, igual à v7!)
constexpr size_t kMaxFeatureWeights = static_cast<size_t>(kInputSize) * 1024ULL;
static_assert(kMaxFeatureWeights >= static_cast<size_t>(kInputSizeV8) * kMaxHiddenSize,
    "kMaxFeatureWeights insuficiente para v8!");

constexpr uint32_t kMagicV6 = 0x77332211;
constexpr uint32_t kMagicV7_512 = 0x77332212;
constexpr uint32_t kMagicV7_1024 = 0x77332213;
constexpr uint32_t kMagicV8_1536 = 0x77332214;

enum class NNUEActivation : uint8_t {
    CReLU = 0,
    SCReLU = 1
};

struct NNUERuntimeConfig {
    uint32_t magic = kMagicV7_1024;
    int input_size = kInputSize;
    int king_buckets = 64;
    bool use_hm = false;
    int hidden_size = 1024;
    int output_buckets = 4;
    int bucket_shift = 3; // 4 buckets -> >> 3 (/8); 8 buckets -> >> 2 (/4)
    int qa = 255;
    int qb = 256;
    int scale = 100;
    int crelu_max = 637;
    NNUEActivation activation = NNUEActivation::SCReLU;
    int64_t divisor = (255LL * 255 * 256) / 2;
};

struct NetworkWeights {
    int16_t feature_weights[kMaxFeatureWeights];
    int16_t feature_biases[kMaxHiddenSize];
    int16_t output_weights[kMaxOutputBuckets][2 * kMaxHiddenSize];
    int32_t output_bias[kMaxOutputBuckets];
};