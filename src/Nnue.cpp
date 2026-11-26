#include "nnue.h"
#include <fstream>
#include <iostream>
#include <cstring>
#include <immintrin.h>

namespace NNUE {
    alignas(64) NetworkWeights g_Network;
    bool g_Loaded = false;

    int CalculateIndex(int pt, int c, int sq, int perspective, int k_sq) {
        int final_sq = sq;
        int final_ksq = k_sq;
        if (perspective == 1) {
            final_sq = final_sq ^ 56;
            final_ksq = final_ksq ^ 56;
        }
        int king_offset = final_ksq * 768;
        int piece_offset = c * 384 + pt * 64 + final_sq;
        return king_offset + piece_offset;
    }

    bool Load(const std::string& path) {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) return false;
        file.read(reinterpret_cast<char*>(&g_Network), sizeof(NetworkWeights));
        if (file.gcount() != static_cast<std::streamsize>(sizeof(NetworkWeights)) ||
            g_Network.magic != kMagic) {
            return false;
        }
        g_Loaded = true;
        return true;
    }

    bool LoadFromMemory(const void* data, size_t size) {
        if (!data || size != sizeof(NetworkWeights)) return false;
        const uint32_t magic = *reinterpret_cast<const uint32_t*>(data);
        if (magic != kMagic) return false;
        std::memcpy(&g_Network, data, sizeof(NetworkWeights));
        g_Loaded = true;
        return true;
    }

    void RefreshAccumulator(Accumulator& acc, const DirtyPiece* pieces, int n_pieces, int perspective, int king_sq) {
        std::memcpy(acc.values, g_Network.feature_biases, sizeof(acc.values));
        for (int j = 0; j < n_pieces; ++j) {
            const DirtyPiece& p = pieces[j];
            if (p.pieceType == 5 && p.square == king_sq) continue;
            int rel_color = (p.color == perspective) ? 0 : 1;
            int idx = CalculateIndex(p.pieceType, rel_color, p.square, perspective, king_sq);

            const int16_t* weights = g_Network.feature_weights[idx];

            for (int i = 0; i < kHiddenSize; i += 16) {
                __m256i v_acc = _mm256_load_si256((__m256i*) & acc.values[i]);
                __m256i v_w = _mm256_loadu_si256((__m256i*) & weights[i]);
                v_acc = _mm256_add_epi16(v_acc, v_w);
                _mm256_store_si256((__m256i*) & acc.values[i], v_acc);
            }
        }
    }

    void UpdateAccumulator(Accumulator& acc,
        const DirtyPiece* added, int n_added,
        const DirtyPiece* removed, int n_removed,
        int perspective, int king_sq)
    {
        for (int j = 0; j < n_removed; ++j) {
            const DirtyPiece& p = removed[j];
            if (p.pieceType == 5 && p.square == king_sq) continue;
            int rel_color = (p.color == perspective) ? 0 : 1;
            int idx = CalculateIndex(p.pieceType, rel_color, p.square, perspective, king_sq);
            const int16_t* weights = g_Network.feature_weights[idx];
            for (int i = 0; i < kHiddenSize; i += 16) {
                __m256i v_acc = _mm256_load_si256((__m256i*) & acc.values[i]);
                __m256i v_w = _mm256_loadu_si256((__m256i*) & weights[i]);
                v_acc = _mm256_sub_epi16(v_acc, v_w);
                _mm256_store_si256((__m256i*) & acc.values[i], v_acc);
            }
        }
        for (int j = 0; j < n_added; ++j) {
            const DirtyPiece& p = added[j];
            if (p.pieceType == 5 && p.square == king_sq) continue;
            int rel_color = (p.color == perspective) ? 0 : 1;
            int idx = CalculateIndex(p.pieceType, rel_color, p.square, perspective, king_sq);
            const int16_t* weights = g_Network.feature_weights[idx];
            for (int i = 0; i < kHiddenSize; i += 16) {
                __m256i v_acc = _mm256_load_si256((__m256i*) & acc.values[i]);
                __m256i v_w = _mm256_loadu_si256((__m256i*) & weights[i]);
                v_acc = _mm256_add_epi16(v_acc, v_w);
                _mm256_store_si256((__m256i*) & acc.values[i], v_acc);
            }
        }
    }

    void RefreshAccumulator(Accumulator& acc, const std::vector<DirtyPiece>& pieces, int perspective, int king_sq) {
        RefreshAccumulator(acc, pieces.data(), static_cast<int>(pieces.size()), perspective, king_sq);
    }

    void UpdateAccumulator(Accumulator& acc, const std::vector<DirtyPiece>& added, const std::vector<DirtyPiece>& removed, int perspective, int king_sq) {
        UpdateAccumulator(acc, added.data(), static_cast<int>(added.size()), removed.data(), static_cast<int>(removed.size()), perspective, king_sq);
    }

    inline int32_t hsum_epi32(__m256i v) {
        __m128i vlow = _mm256_castsi256_si128(v);
        __m128i vhigh = _mm256_extracti128_si256(v, 1);
        vlow = _mm_add_epi32(vlow, vhigh);
        __m128i shuf = _mm_shuffle_epi32(vlow, _MM_SHUFFLE(1, 0, 3, 2));
        vlow = _mm_add_epi32(vlow, shuf);
        shuf = _mm_shuffle_epi32(vlow, _MM_SHUFFLE(0, 1, 0, 1));
        vlow = _mm_add_epi32(vlow, shuf);
        return _mm_cvtsi128_si32(vlow);
    }

    int Evaluate(const Accumulator& stm_acc, const Accumulator& nstm_acc) {
        if (!g_Loaded) return 0;

        __m256i v_sum = _mm256_setzero_si256();
        __m256i v_zero = _mm256_setzero_si256();
        __m256i v_max = _mm256_set1_epi16(637);

        auto process_layer = [&](const int16_t* acc_values, const int16_t* weights) {
            for (int i = 0; i < kHiddenSize; i += 16) {
                __m256i v = _mm256_load_si256((__m256i*) & acc_values[i]);
                v = _mm256_max_epi16(v_zero, _mm256_min_epi16(v_max, v));
                __m256i w = _mm256_loadu_si256((__m256i*) & weights[i]);
                __m256i prod = _mm256_madd_epi16(v, w);
                v_sum = _mm256_add_epi32(v_sum, prod);
            }
            };

        process_layer(stm_acc.values, g_Network.output_weights);
        process_layer(nstm_acc.values, &g_Network.output_weights[kHiddenSize]);

        int32_t final_sum = hsum_epi32(v_sum) + g_Network.output_bias;
        int64_t scaled_eval = ((int64_t)final_sum * kScale) / ((int64_t)kQA * kQB);

        if (scaled_eval > 30000) scaled_eval = 30000;
        if (scaled_eval < -30000) scaled_eval = -30000;

        return (int)scaled_eval;
    }

    int EvaluateEscalarDebug(const Accumulator& stm_acc, const Accumulator& nstm_acc, int& out_max_acc) {
        if (!g_Loaded) return 0;

        static bool printed_consts = false;
        if (!printed_consts) {
            std::cout << "info string Consts: kHiddenSize=" << kHiddenSize
                << " kQA=" << kQA
                << " kQB=" << kQB
                << " kScale=" << kScale << "\n";
            printed_consts = true;
        }

        int max_abs = 0;
        int64_t final_sum = g_Network.output_bias;

        for (int i = 0; i < kHiddenSize; ++i) {
            int a = stm_acc.values[i];
            int abs_a = (a < 0) ? -a : a;
            if (abs_a > max_abs) max_abs = abs_a;

            int64_t v = (a < 0) ? 0 : (a > 637 ? 637 : a);
            final_sum += v * static_cast<int64_t>(g_Network.output_weights[i]);
        }
        for (int i = 0; i < kHiddenSize; ++i) {
            int a = nstm_acc.values[i];
            int abs_a = (a < 0) ? -a : a;
            if (abs_a > max_abs) max_abs = abs_a;

            int64_t v = (a < 0) ? 0 : (a > 637 ? 637 : a);
            final_sum += v * static_cast<int64_t>(g_Network.output_weights[kHiddenSize + i]);
        }

        out_max_acc = max_abs;

        int64_t scaled_eval = (final_sum * kScale) / (static_cast<int64_t>(kQA) * kQB);
        if (scaled_eval > 30000) scaled_eval = 30000;
        if (scaled_eval < -30000) scaled_eval = -30000;

        return static_cast<int>(scaled_eval);
    }
}