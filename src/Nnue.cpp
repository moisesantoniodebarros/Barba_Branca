#include "Nnue.h"
#include <fstream>
#include <iostream>
#include <cstring>
#include <cmath>
#include <cassert>
#include <vector>
#include <string>
#include <immintrin.h>

namespace NNUE {
    alignas(64) NetworkWeights g_Network {};
    NNUERuntimeConfig g_Config{};
    bool g_Loaded = false;
    std::string g_NetworkName = "unknown";

    // Mapa simétrico de 16 King Buckets com Espelhamento Horizontal (v8 / v9)
    constexpr int kKingBucketMap16[64] = {
         0,  1,  2,  3,   3,  2,  1,  0,
         4,  5,  6,  7,   7,  6,  5,  4,
         8,  8,  9,  9,   9,  9,  8,  8,
        10, 10, 11, 11,  11, 11, 10, 10,
        12, 12, 13, 13,  13, 13, 12, 12,
        12, 12, 13, 13,  13, 13, 12, 12,
        14, 14, 15, 15,  15, 15, 14, 14,
        14, 14, 15, 15,  15, 15, 14, 14
    };

    int GetOutputBuckets() {
        return g_Config.output_buckets;
    }

    int GetOutputBucket(int piece_count) {
        const int buckets = g_Config.output_buckets;
        if (buckets <= 1) return 0;
        int b = (piece_count - 2) >> g_Config.bucket_shift;
        if (b < 0) return 0;
        if (b >= buckets) return buckets - 1;
        return b;
    }

    static inline int GetKingBucketState(int perspective, int king_sq) {
        const int final_ksq = (perspective == 1) ? (king_sq ^ 56) : king_sq;
        if (!g_Config.use_hm) {
            return final_ksq;
        }
        const int hm_bit = (final_ksq & 4) ? 1 : 0;
        return (hm_bit << 5) | kKingBucketMap16[final_ksq];
    }

    bool NeedsRefresh(int perspective, int old_king_sq, int new_king_sq) {
        return GetKingBucketState(perspective, old_king_sq) != GetKingBucketState(perspective, new_king_sq);
    }

    const NNUERuntimeConfig& GetConfig() {
        return g_Config;
    }

    void SetNetworkName(const std::string& name) {
        g_NetworkName = name;
    }

    const std::string& GetNetworkName() {
        return g_NetworkName;
    }

    inline int CalculateIndex(int pt, int c, int sq, int perspective, int k_sq) {
        int final_sq = sq;
        int final_ksq = k_sq;
        if (perspective == 1) {
            final_sq ^= 56;
            final_ksq ^= 56;
        }

        int king_bucket;
        if (g_Config.use_hm) {
            if (final_ksq & 4) {
                final_sq ^= 7;
            }
            king_bucket = kKingBucketMap16[final_ksq];
        }
        else {
            king_bucket = final_ksq;
        }

        return king_bucket * 768 + c * 384 + pt * 64 + final_sq;
    }

    static bool DetectarConfig(uint32_t magic, size_t size, NNUERuntimeConfig& cfg) {
        if (magic == kMagicV6 && size == 25167366ULL) {
            cfg.magic = magic;
            cfg.input_size = kInputSize;
            cfg.king_buckets = 64;
            cfg.use_hm = false;
            cfg.hidden_size = 256;
            cfg.output_buckets = 1;
            cfg.bucket_shift = 0;
            cfg.qa = 255;
            cfg.qb = 64;
            cfg.scale = 100;
            cfg.crelu_max = 255;
            cfg.activation = NNUEActivation::CReLU;
            cfg.divisor = static_cast<int64_t>(cfg.qa) * cfg.qb;
            return true;
        }
        if (magic == kMagicV6 && size == 100669446ULL) {
            cfg.magic = magic;
            cfg.input_size = kInputSize;
            cfg.king_buckets = 64;
            cfg.use_hm = false;
            cfg.hidden_size = 1024;
            cfg.output_buckets = 1;
            cfg.bucket_shift = 0;
            cfg.qa = 255;
            cfg.qb = 64;
            cfg.scale = 100;
            cfg.crelu_max = 637;
            cfg.activation = NNUEActivation::CReLU;
            cfg.divisor = static_cast<int64_t>(cfg.qa) * cfg.qb;
            return true;
        }
        if (magic == kMagicV7_512 && size == 50340884ULL) {
            cfg.magic = magic;
            cfg.input_size = kInputSize;
            cfg.king_buckets = 64;
            cfg.use_hm = false;
            cfg.hidden_size = 512;
            cfg.output_buckets = 4;
            cfg.bucket_shift = 3;
            cfg.qa = 255;
            cfg.qb = 256;
            cfg.scale = 100;
            cfg.crelu_max = 255;
            cfg.activation = NNUEActivation::SCReLU;
            cfg.divisor = (static_cast<int64_t>(cfg.qa) * cfg.qa * cfg.qb) / 2;
            return true;
        }
        if (magic == kMagicV7_1024 && size == 100681748ULL) {
            cfg.magic = magic;
            cfg.input_size = kInputSize;
            cfg.king_buckets = 64;
            cfg.use_hm = false;
            cfg.hidden_size = 1024;
            cfg.output_buckets = 4;
            cfg.bucket_shift = 3;
            cfg.qa = 255;
            cfg.qb = 256;
            cfg.scale = 100;
            cfg.crelu_max = 255;
            cfg.activation = NNUEActivation::SCReLU;
            cfg.divisor = (static_cast<int64_t>(cfg.qa) * cfg.qa * cfg.qb) / 2;
            return true;
        }
        if (magic == kMagicV8_1536 && size == 37800996ULL) {
            cfg.magic = magic;
            cfg.input_size = kInputSizeV8;
            cfg.king_buckets = 16;
            cfg.use_hm = true;
            cfg.hidden_size = 1536;
            cfg.output_buckets = 8;
            cfg.bucket_shift = 2;
            cfg.qa = 255;
            cfg.qb = 256;
            cfg.scale = 100;
            cfg.crelu_max = 255;
            cfg.activation = NNUEActivation::SCReLU;
            cfg.divisor = (static_cast<int64_t>(cfg.qa) * cfg.qa * cfg.qb) / 2;
            return true;
        }
        if (magic == kMagicV9_1024 && size == kV9ExpectedBytes) {
            cfg.magic = magic;
            cfg.input_size = kInputSizeV8;
            cfg.king_buckets = 16;
            cfg.use_hm = true;
            cfg.hidden_size = kV9HiddenSize;
            cfg.output_buckets = 8;
            cfg.bucket_shift = 2;
            cfg.qa = 255;
            cfg.qb = 64; // quantizacao int8 de L1
            cfg.scale = 100;
            cfg.crelu_max = 255;
            cfg.activation = NNUEActivation::DeepPairwiseSCReLU;
            cfg.divisor = 1;
            return true;
        }
        return false;
    }

    bool LoadFromMemory(const void* data, size_t size) {
        if (!data || size < 16) return false;
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(data);

        uint32_t magic = 0;
        std::memcpy(&magic, ptr, sizeof(uint32_t));

        NNUERuntimeConfig cfg;
        if (!DetectarConfig(magic, size, cfg)) {
            return false;
        }

        if (cfg.hidden_size > kMaxHiddenSize || cfg.output_buckets > kMaxOutputBuckets) {
            return false;
        }
        if (static_cast<size_t>(cfg.input_size) * cfg.hidden_size > kMaxFeatureWeights) {
            return false;
        }

        size_t off = sizeof(uint32_t);
        const size_t fw_bytes = static_cast<size_t>(cfg.input_size) * cfg.hidden_size * sizeof(int16_t);
        const size_t fb_bytes = static_cast<size_t>(cfg.hidden_size) * sizeof(int16_t);

        std::memcpy(g_Network.feature_weights, ptr + off, fw_bytes);
        off += fw_bytes;

        std::memcpy(g_Network.feature_biases, ptr + off, fb_bytes);
        off += fb_bytes;

        if (magic == kMagicV9_1024) {
            auto read_blob = [&](void* dst, size_t nbytes) {
                std::memcpy(dst, ptr + off, nbytes);
                off += nbytes;
                };
            read_blob(g_Network.v9.l1_weights, sizeof(g_Network.v9.l1_weights));
            read_blob(g_Network.v9.l1_biases, sizeof(g_Network.v9.l1_biases));
            read_blob(g_Network.v9.l2_weights, sizeof(g_Network.v9.l2_weights));
            read_blob(g_Network.v9.l2_biases, sizeof(g_Network.v9.l2_biases));
            read_blob(g_Network.v9.out_weights, sizeof(g_Network.v9.out_weights));
            read_blob(g_Network.v9.skip_weights, sizeof(g_Network.v9.skip_weights));
            read_blob(g_Network.v9.out_bias, sizeof(g_Network.v9.out_bias));
        }
        else {
            const size_t ow_row_bytes = static_cast<size_t>(2 * cfg.hidden_size) * sizeof(int16_t);
            for (int b = 0; b < cfg.output_buckets; ++b) {
                std::memcpy(g_Network.output_weights[b], ptr + off, ow_row_bytes);
                off += ow_row_bytes;
            }

            std::memset(g_Network.output_bias, 0, sizeof(g_Network.output_bias));
            if (magic == kMagicV6) {
                int16_t b16 = 0;
                std::memcpy(&b16, ptr + off, sizeof(int16_t));
                off += sizeof(int16_t);
                g_Network.output_bias[0] = static_cast<int32_t>(b16);
            }
            else {
                const size_t ob_bytes = static_cast<size_t>(cfg.output_buckets) * sizeof(int32_t);
                std::memcpy(g_Network.output_bias, ptr + off, ob_bytes);
                off += ob_bytes;
            }
        }

        assert(off == size);
        g_Config = cfg;
        g_Loaded = true;
        return true;
    }

    bool Load(const std::string& path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file.is_open()) return false;

        std::streamsize sz = file.tellg();
        if (sz <= 0) return false;
        file.seekg(0, std::ios::beg);

        std::vector<uint8_t> buffer(static_cast<size_t>(sz));
        if (!file.read(reinterpret_cast<char*>(buffer.data()), sz)) {
            return false;
        }
        return LoadFromMemory(buffer.data(), buffer.size());
    }

    void RefreshAccumulator(Accumulator& acc, const DirtyPiece* pieces, int n_pieces, int perspective, int king_sq) {
        const int H = g_Config.hidden_size;
        std::memcpy(acc.values, g_Network.feature_biases, static_cast<size_t>(H) * sizeof(int16_t));

        for (int j = 0; j < n_pieces; ++j) {
            const DirtyPiece& p = pieces[j];
            if (p.pieceType == 5 && p.color == perspective) continue;
            int rel_color = (p.color == perspective) ? 0 : 1;
            int idx = CalculateIndex(p.pieceType, rel_color, p.square, perspective, king_sq);

            const int16_t* weights = &g_Network.feature_weights[static_cast<size_t>(idx) * H];

            for (int i = 0; i < H; i += 16) {
                __m256i v_acc = _mm256_load_si256((__m256i*) & acc.values[i]);
                __m256i v_w = _mm256_loadu_si256((const __m256i*) & weights[i]);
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
        const int H = g_Config.hidden_size;

        for (int j = 0; j < n_removed; ++j) {
            const DirtyPiece& p = removed[j];
            if (p.pieceType == 5 && p.color == perspective) continue;
            int rel_color = (p.color == perspective) ? 0 : 1;
            int idx = CalculateIndex(p.pieceType, rel_color, p.square, perspective, king_sq);
            const int16_t* weights = &g_Network.feature_weights[static_cast<size_t>(idx) * H];
            for (int i = 0; i < H; i += 16) {
                __m256i v_acc = _mm256_load_si256((__m256i*) & acc.values[i]);
                __m256i v_w = _mm256_loadu_si256((const __m256i*) & weights[i]);
                v_acc = _mm256_sub_epi16(v_acc, v_w);
                _mm256_store_si256((__m256i*) & acc.values[i], v_acc);
            }
        }
        for (int j = 0; j < n_added; ++j) {
            const DirtyPiece& p = added[j];
            if (p.pieceType == 5 && p.color == perspective) continue;
            int rel_color = (p.color == perspective) ? 0 : 1;
            int idx = CalculateIndex(p.pieceType, rel_color, p.square, perspective, king_sq);
            const int16_t* weights = &g_Network.feature_weights[static_cast<size_t>(idx) * H];
            for (int i = 0; i < H; i += 16) {
                __m256i v_acc = _mm256_load_si256((__m256i*) & acc.values[i]);
                __m256i v_w = _mm256_loadu_si256((const __m256i*) & weights[i]);
                v_acc = _mm256_add_epi16(v_acc, v_w);
                _mm256_store_si256((__m256i*) & acc.values[i], v_acc);
            }
        }
    }

    void UpdateAccumulatorCopy(Accumulator& dst, const Accumulator& src,
        const DirtyPiece* added, int n_added,
        const DirtyPiece* removed, int n_removed,
        int perspective, int king_sq)
    {
        const int H = g_Config.hidden_size;

        int rem_idx[4];
        int nr = 0;
        for (int j = 0; j < n_removed; ++j) {
            const DirtyPiece& p = removed[j];
            if (p.pieceType == 5 && p.color == perspective) continue;
            int rel_color = (p.color == perspective) ? 0 : 1;
            rem_idx[nr++] = CalculateIndex(p.pieceType, rel_color, p.square, perspective, king_sq);
        }

        int add_idx[4];
        int na = 0;
        for (int j = 0; j < n_added; ++j) {
            const DirtyPiece& p = added[j];
            if (p.pieceType == 5 && p.color == perspective) continue;
            int rel_color = (p.color == perspective) ? 0 : 1;
            add_idx[na++] = CalculateIndex(p.pieceType, rel_color, p.square, perspective, king_sq);
        }

        const int16_t* s = src.values;
        int16_t* d = dst.values;

        if (nr == 1 && na == 1) {
            const int16_t* r0 = &g_Network.feature_weights[static_cast<size_t>(rem_idx[0]) * H];
            const int16_t* a0 = &g_Network.feature_weights[static_cast<size_t>(add_idx[0]) * H];
            for (int i = 0; i < H; i += 64) {
                for (int k = 0; k < 64; k += 16) {
                    __m256i v = _mm256_load_si256((const __m256i*) & s[i + k]);
                    v = _mm256_sub_epi16(v, _mm256_loadu_si256((const __m256i*) & r0[i + k]));
                    v = _mm256_add_epi16(v, _mm256_loadu_si256((const __m256i*) & a0[i + k]));
                    _mm256_store_si256((__m256i*) & d[i + k], v);
                }
            }
        }
        else if (nr == 2 && na == 1) {
            const int16_t* r0 = &g_Network.feature_weights[static_cast<size_t>(rem_idx[0]) * H];
            const int16_t* r1 = &g_Network.feature_weights[static_cast<size_t>(rem_idx[1]) * H];
            const int16_t* a0 = &g_Network.feature_weights[static_cast<size_t>(add_idx[0]) * H];
            for (int i = 0; i < H; i += 64) {
                for (int k = 0; k < 64; k += 16) {
                    __m256i v = _mm256_load_si256((const __m256i*) & s[i + k]);
                    v = _mm256_sub_epi16(v, _mm256_loadu_si256((const __m256i*) & r0[i + k]));
                    v = _mm256_sub_epi16(v, _mm256_loadu_si256((const __m256i*) & r1[i + k]));
                    v = _mm256_add_epi16(v, _mm256_loadu_si256((const __m256i*) & a0[i + k]));
                    _mm256_store_si256((__m256i*) & d[i + k], v);
                }
            }
        }
        else if (nr == 2 && na == 2) {
            const int16_t* r0 = &g_Network.feature_weights[static_cast<size_t>(rem_idx[0]) * H];
            const int16_t* r1 = &g_Network.feature_weights[static_cast<size_t>(rem_idx[1]) * H];
            const int16_t* a0 = &g_Network.feature_weights[static_cast<size_t>(add_idx[0]) * H];
            const int16_t* a1 = &g_Network.feature_weights[static_cast<size_t>(add_idx[1]) * H];
            for (int i = 0; i < H; i += 64) {
                for (int k = 0; k < 64; k += 16) {
                    __m256i v = _mm256_load_si256((const __m256i*) & s[i + k]);
                    v = _mm256_sub_epi16(v, _mm256_loadu_si256((const __m256i*) & r0[i + k]));
                    v = _mm256_sub_epi16(v, _mm256_loadu_si256((const __m256i*) & r1[i + k]));
                    v = _mm256_add_epi16(v, _mm256_loadu_si256((const __m256i*) & a0[i + k]));
                    v = _mm256_add_epi16(v, _mm256_loadu_si256((const __m256i*) & a1[i + k]));
                    _mm256_store_si256((__m256i*) & d[i + k], v);
                }
            }
        }
        else if (nr == 1 && na == 0) {
            const int16_t* r0 = &g_Network.feature_weights[static_cast<size_t>(rem_idx[0]) * H];
            for (int i = 0; i < H; i += 64) {
                for (int k = 0; k < 64; k += 16) {
                    __m256i v = _mm256_load_si256((const __m256i*) & s[i + k]);
                    v = _mm256_sub_epi16(v, _mm256_loadu_si256((const __m256i*) & r0[i + k]));
                    _mm256_store_si256((__m256i*) & d[i + k], v);
                }
            }
        }
        else {
            std::memcpy(d, s, static_cast<size_t>(H) * sizeof(int16_t));
            for (int j = 0; j < nr; ++j) {
                const int16_t* r = &g_Network.feature_weights[static_cast<size_t>(rem_idx[j]) * H];
                for (int i = 0; i < H; i += 16) {
                    __m256i v = _mm256_load_si256((__m256i*) & d[i]);
                    v = _mm256_sub_epi16(v, _mm256_loadu_si256((const __m256i*) & r[i]));
                    _mm256_store_si256((__m256i*) & d[i], v);
                }
            }
            for (int j = 0; j < na; ++j) {
                const int16_t* a = &g_Network.feature_weights[static_cast<size_t>(add_idx[j]) * H];
                for (int i = 0; i < H; i += 16) {
                    __m256i v = _mm256_load_si256((__m256i*) & d[i]);
                    v = _mm256_add_epi16(v, _mm256_loadu_si256((const __m256i*) & a[i]));
                    _mm256_store_si256((__m256i*) & d[i], v);
                }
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

    inline float hsum_ps(__m256 v) {
        __m128 lo = _mm256_castps256_ps128(v);
        __m128 hi = _mm256_extractf128_ps(v, 1);
        lo = _mm_add_ps(lo, hi);
        __m128 shuf = _mm_movehdup_ps(lo);
        lo = _mm_add_ps(lo, shuf);
        shuf = _mm_movehl_ps(shuf, lo);
        lo = _mm_add_ss(lo, shuf);
        return _mm_cvtss_f32(lo);
    }

    struct NnzLookup {
        alignas(64) uint16_t indices[256][8]{};
        uint8_t count[256]{};

        constexpr NnzLookup() {
            for (int m = 0; m < 256; ++m) {
                int cnt = 0;
                for (int b = 0; b < 8; ++b) {
                    if (m & (1 << b)) {
                        indices[m][cnt++] = static_cast<uint16_t>(b);
                    }
                }
                count[m] = static_cast<uint8_t>(cnt);
            }
        }
    };
    static constexpr NnzLookup kNnz{};

    // =========================================================================
    // AVALIACAO PROFUNDA v9 (AVX2): Pairwise + NNZ Branchless -> L1 2x -> L2 -> Out
    // =========================================================================
    static int EvaluateV9AVX2(const Accumulator& stm_acc, const Accumulator& nstm_acc, int bucket) {
        alignas(64) uint8_t pw[1024];
        alignas(32) uint16_t nnz_idx[264]; // 256 + 8 folga para storeu de 128 bits
        int nnz_count = 0;

        const __m256i v_zero = _mm256_setzero_si256();
        const __m256i v_qa = _mm256_set1_epi16(255);
        const __m128i v_step = _mm_set1_epi16(8);

        auto pairwise_half = [&](const int16_t* acc, uint8_t* dst, int start_chunk) {
            __m128i v_base = _mm_set1_epi16(static_cast<int16_t>(start_chunk));
            for (int i = 0; i < kV9PairwiseHalf; i += 32) {
                __m256i a0 = _mm256_max_epi16(v_zero, _mm256_min_epi16(v_qa, _mm256_load_si256((const __m256i*) & acc[i])));
                __m256i b0 = _mm256_max_epi16(v_zero, _mm256_min_epi16(v_qa, _mm256_load_si256((const __m256i*) & acc[i + kV9PairwiseHalf])));
                __m256i p0 = _mm256_srli_epi16(_mm256_mullo_epi16(a0, b0), 9);

                __m256i a1 = _mm256_max_epi16(v_zero, _mm256_min_epi16(v_qa, _mm256_load_si256((const __m256i*) & acc[i + 16])));
                __m256i b1 = _mm256_max_epi16(v_zero, _mm256_min_epi16(v_qa, _mm256_load_si256((const __m256i*) & acc[i + 16 + kV9PairwiseHalf])));
                __m256i p1 = _mm256_srli_epi16(_mm256_mullo_epi16(a1, b1), 9);

                __m256i packed = _mm256_packus_epi16(p0, p1);
                packed = _mm256_permute4x64_epi64(packed, _MM_SHUFFLE(3, 1, 2, 0));
                _mm256_store_si256((__m256i*) & dst[i], packed);

                // Extracao branchless dos chunks 4-byte nao-zeros (todos bytes <= 127 => int32 > 0 sse != 0!)
                const uint32_t mask = static_cast<uint32_t>(
                    _mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpgt_epi32(packed, v_zero)))
                    );
                __m128i offs = _mm_load_si128((const __m128i*)kNnz.indices[mask]);
                _mm_storeu_si128((__m128i*) & nnz_idx[nnz_count], _mm_add_epi16(offs, v_base));
                nnz_count += kNnz.count[mask];
                v_base = _mm_add_epi16(v_base, v_step);
            }
            };

        pairwise_half(stm_acc.values, &pw[0], 0);
        pairwise_half(nstm_acc.values, &pw[kV9PairwiseHalf], 128);

        // L1 (1024 uint8 -> 16 int32) sem nenhum branch de zero e desenrolada 2x
        const uint32_t* pw32 = reinterpret_cast<const uint32_t*>(pw);
        const int8_t* l1_w = g_Network.v9.l1_weights[bucket];
        const __m256i v_ones = _mm256_set1_epi16(1);

        __m256i acc0a = _mm256_setzero_si256();
        __m256i acc0b = _mm256_setzero_si256();
        __m256i acc1a = _mm256_setzero_si256();
        __m256i acc1b = _mm256_setzero_si256();

        int idx = 0;
        for (; idx + 1 < nnz_count; idx += 2) {
            const int c0 = nnz_idx[idx];
            const int c1 = nnz_idx[idx + 1];

            const __m256i vin0 = _mm256_set1_epi32(static_cast<int32_t>(pw32[c0]));
            const __m256i vin1 = _mm256_set1_epi32(static_cast<int32_t>(pw32[c1]));
            const int8_t* wp0 = &l1_w[c0 * 64];
            const int8_t* wp1 = &l1_w[c1 * 64];

            __m256i m0a = _mm256_maddubs_epi16(vin0, _mm256_load_si256((const __m256i*)wp0));
            __m256i m0b = _mm256_maddubs_epi16(vin1, _mm256_load_si256((const __m256i*)wp1));
            acc0a = _mm256_add_epi32(acc0a, _mm256_madd_epi16(m0a, v_ones));
            acc0b = _mm256_add_epi32(acc0b, _mm256_madd_epi16(m0b, v_ones));

            __m256i m1a = _mm256_maddubs_epi16(vin0, _mm256_load_si256((const __m256i*)(wp0 + 32)));
            __m256i m1b = _mm256_maddubs_epi16(vin1, _mm256_load_si256((const __m256i*)(wp1 + 32)));
            acc1a = _mm256_add_epi32(acc1a, _mm256_madd_epi16(m1a, v_ones));
            acc1b = _mm256_add_epi32(acc1b, _mm256_madd_epi16(m1b, v_ones));
        }

        __m256i acc0 = _mm256_add_epi32(acc0a, acc0b);
        __m256i acc1 = _mm256_add_epi32(acc1a, acc1b);

        if (idx < nnz_count) {
            const int c0 = nnz_idx[idx];
            const __m256i vin0 = _mm256_set1_epi32(static_cast<int32_t>(pw32[c0]));
            const int8_t* wp0 = &l1_w[c0 * 64];
            acc0 = _mm256_add_epi32(acc0, _mm256_madd_epi16(_mm256_maddubs_epi16(vin0, _mm256_load_si256((const __m256i*)wp0)), v_ones));
            acc1 = _mm256_add_epi32(acc1, _mm256_madd_epi16(_mm256_maddubs_epi16(vin0, _mm256_load_si256((const __m256i*)(wp0 + 32))), v_ones));
        }

        // Converte L1 -> float32 + SCReLU [0, 1]^2
        constexpr float kL1InvScale = 512.0f / (255.0f * 255.0f * 64.0f);
        const __m256 v_scale = _mm256_set1_ps(kL1InvScale);
        const __m256 v_fzero = _mm256_setzero_ps();
        const __m256 v_fone = _mm256_set1_ps(1.0f);

        const float* l1_b = g_Network.v9.l1_biases[bucket];
        __m256 h1_0 = _mm256_add_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(acc0), v_scale), _mm256_load_ps(&l1_b[0]));
        __m256 h1_1 = _mm256_add_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(acc1), v_scale), _mm256_load_ps(&l1_b[8]));

        __m256 a1_0 = _mm256_min_ps(v_fone, _mm256_max_ps(v_fzero, h1_0));
        a1_0 = _mm256_mul_ps(a1_0, a1_0);
        __m256 a1_1 = _mm256_min_ps(v_fone, _mm256_max_ps(v_fzero, h1_1));
        a1_1 = _mm256_mul_ps(a1_1, a1_1);

        alignas(32) float a1[kV9L1Size];
        _mm256_store_ps(&a1[0], a1_0);
        _mm256_store_ps(&a1[8], a1_1);

        // L2 (16 -> 32 float32) 100% branchless
        const float* l2_b = g_Network.v9.l2_biases[bucket];
        __m256 h2_0 = _mm256_load_ps(&l2_b[0]);
        __m256 h2_1 = _mm256_load_ps(&l2_b[8]);
        __m256 h2_2 = _mm256_load_ps(&l2_b[16]);
        __m256 h2_3 = _mm256_load_ps(&l2_b[24]);

        for (int i = 0; i < kV9L1Size; ++i) {
            const __m256 va = _mm256_set1_ps(a1[i]);
            const float* w2 = g_Network.v9.l2_weights[bucket][i];
            h2_0 = _mm256_add_ps(h2_0, _mm256_mul_ps(va, _mm256_load_ps(&w2[0])));
            h2_1 = _mm256_add_ps(h2_1, _mm256_mul_ps(va, _mm256_load_ps(&w2[8])));
            h2_2 = _mm256_add_ps(h2_2, _mm256_mul_ps(va, _mm256_load_ps(&w2[16])));
            h2_3 = _mm256_add_ps(h2_3, _mm256_mul_ps(va, _mm256_load_ps(&w2[24])));
        }

        // SCReLU em L2
        h2_0 = _mm256_min_ps(v_fone, _mm256_max_ps(v_fzero, h2_0)); h2_0 = _mm256_mul_ps(h2_0, h2_0);
        h2_1 = _mm256_min_ps(v_fone, _mm256_max_ps(v_fzero, h2_1)); h2_1 = _mm256_mul_ps(h2_1, h2_1);
        h2_2 = _mm256_min_ps(v_fone, _mm256_max_ps(v_fzero, h2_2)); h2_2 = _mm256_mul_ps(h2_2, h2_2);
        h2_3 = _mm256_min_ps(v_fone, _mm256_max_ps(v_fzero, h2_3)); h2_3 = _mm256_mul_ps(h2_3, h2_3);

        // Out (32 -> 1) + Skip (16 -> 1)
        const float* ow = g_Network.v9.out_weights[bucket];
        const float* sw = g_Network.v9.skip_weights[bucket];

        __m256 s_out = _mm256_add_ps(
            _mm256_add_ps(_mm256_mul_ps(h2_0, _mm256_load_ps(&ow[0])), _mm256_mul_ps(h2_1, _mm256_load_ps(&ow[8]))),
            _mm256_add_ps(_mm256_mul_ps(h2_2, _mm256_load_ps(&ow[16])), _mm256_mul_ps(h2_3, _mm256_load_ps(&ow[24])))
        );
        __m256 s_skip = _mm256_add_ps(
            _mm256_mul_ps(a1_0, _mm256_load_ps(&sw[0])),
            _mm256_mul_ps(a1_1, _mm256_load_ps(&sw[8]))
        );

        float eval_pawns = hsum_ps(_mm256_add_ps(s_out, s_skip)) + g_Network.v9.out_bias[bucket];
        int eval_cp = static_cast<int>(std::lround(eval_pawns * static_cast<float>(g_Config.scale)));
        if (eval_cp > 30000) eval_cp = 30000;
        if (eval_cp < -30000) eval_cp = -30000;
        return eval_cp;
    }

    int Evaluate(const Accumulator& stm_acc, const Accumulator& nstm_acc, int bucket) {
        if (!g_Loaded) return 0;
        if (bucket < 0) bucket = 0;
        if (bucket >= g_Config.output_buckets) bucket = g_Config.output_buckets - 1;

        if (g_Config.activation == NNUEActivation::DeepPairwiseSCReLU) {
            return EvaluateV9AVX2(stm_acc, nstm_acc, bucket);
        }

        const int H = g_Config.hidden_size;
        const __m256i v_zero = _mm256_setzero_si256();
        int64_t total_sum = g_Network.output_bias[bucket];
        const int16_t* out_w = g_Network.output_weights[bucket];

        if (g_Config.activation == NNUEActivation::SCReLU) {
            const __m256i v_max = _mm256_set1_epi16(static_cast<int16_t>(g_Config.qa));
            auto process_screlu = [&](const int16_t* acc_values, const int16_t* weights) {
                for (int base = 0; base < H; base += 128) {
                    __m256i v_sum = _mm256_setzero_si256();
                    for (int i = base; i < base + 128; i += 16) {
                        __m256i v = _mm256_load_si256((const __m256i*) & acc_values[i]);
                        v = _mm256_max_epi16(v_zero, _mm256_min_epi16(v_max, v));
                        __m256i v2 = _mm256_srli_epi16(_mm256_mullo_epi16(v, v), 1);
                        __m256i w = _mm256_loadu_si256((const __m256i*) & weights[i]);
                        v_sum = _mm256_add_epi32(v_sum, _mm256_madd_epi16(v2, w));
                    }
                    total_sum += hsum_epi32(v_sum);
                }
                };
            process_screlu(stm_acc.values, out_w);
            process_screlu(nstm_acc.values, &out_w[H]);
        }
        else {
            const __m256i v_max = _mm256_set1_epi16(static_cast<int16_t>(g_Config.crelu_max));
            auto process_crelu = [&](const int16_t* acc_values, const int16_t* weights) {
                for (int base = 0; base < H; base += 128) {
                    __m256i v_sum = _mm256_setzero_si256();
                    for (int i = base; i < base + 128; i += 16) {
                        __m256i v = _mm256_load_si256((const __m256i*) & acc_values[i]);
                        v = _mm256_max_epi16(v_zero, _mm256_min_epi16(v_max, v));
                        __m256i w = _mm256_loadu_si256((const __m256i*) & weights[i]);
                        v_sum = _mm256_add_epi32(v_sum, _mm256_madd_epi16(v, w));
                    }
                    total_sum += hsum_epi32(v_sum);
                }
                };
            process_crelu(stm_acc.values, out_w);
            process_crelu(nstm_acc.values, &out_w[H]);
        }

        int64_t scaled_eval = (total_sum * g_Config.scale) / g_Config.divisor;
        if (scaled_eval > 30000) scaled_eval = 30000;
        if (scaled_eval < -30000) scaled_eval = -30000;
        return static_cast<int>(scaled_eval);
    }

    int EvaluateEscalarDebug(const Accumulator& stm_acc, const Accumulator& nstm_acc, int bucket, int& out_max_acc) {
        if (!g_Loaded) return 0;
        if (bucket < 0) bucket = 0;
        if (bucket >= g_Config.output_buckets) bucket = g_Config.output_buckets - 1;

        static uint32_t last_magic = 0;
        static int last_h = 0;
        if (last_magic != g_Config.magic || last_h != g_Config.hidden_size) {
            const char* act_name =
                (g_Config.activation == NNUEActivation::DeepPairwiseSCReLU) ? "DeepPairwiseSCReLU(v9)" :
                (g_Config.activation == NNUEActivation::SCReLU ? "SCReLU" : "CReLU");
            std::cout << "info string Consts (" << act_name
                << "): Magic=0x" << std::hex << g_Config.magic << std::dec
                << " KingBuckets=" << g_Config.king_buckets
                << " HM=" << (g_Config.use_hm ? "ON" : "OFF")
                << " Hidden=" << g_Config.hidden_size
                << " OutBuckets=" << g_Config.output_buckets
                << " QA=" << g_Config.qa
                << " QB=" << g_Config.qb
                << " CReLUMax=" << g_Config.crelu_max
                << " Scale=" << g_Config.scale << "\n";
            last_magic = g_Config.magic;
            last_h = g_Config.hidden_size;
        }

        int max_abs = 0;
        if (g_Config.activation == NNUEActivation::DeepPairwiseSCReLU) {
            uint8_t pw[1024];
            auto do_half = [&](const int16_t* acc, uint8_t* dst) {
                for (int i = 0; i < kV9HiddenSize; ++i) {
                    int a = acc[i] < 0 ? -acc[i] : acc[i];
                    if (a > max_abs) max_abs = a;
                }
                for (int i = 0; i < kV9PairwiseHalf; ++i) {
                    int32_t a = acc[i] < 0 ? 0 : (acc[i] > 255 ? 255 : acc[i]);
                    int32_t b = acc[i + kV9PairwiseHalf] < 0 ? 0 : (acc[i + kV9PairwiseHalf] > 255 ? 255 : acc[i + kV9PairwiseHalf]);
                    dst[i] = static_cast<uint8_t>((a * b) >> 9);
                }
                };
            do_half(stm_acc.values, &pw[0]);
            do_half(nstm_acc.values, &pw[kV9PairwiseHalf]);
            out_max_acc = max_abs;

            int32_t l1_i32[kV9L1Size] = {};
            const int8_t* l1_w = g_Network.v9.l1_weights[bucket];
            for (int c = 0; c < 256; ++c) {
                for (int j = 0; j < kV9L1Size; ++j) {
                    const int8_t* wp = &l1_w[c * 64 + j * 4];
                    l1_i32[j] += static_cast<int32_t>(pw[c * 4 + 0]) * wp[0]
                        + static_cast<int32_t>(pw[c * 4 + 1]) * wp[1]
                        + static_cast<int32_t>(pw[c * 4 + 2]) * wp[2]
                        + static_cast<int32_t>(pw[c * 4 + 3]) * wp[3];
                }
            }

            constexpr float kL1InvScale = 512.0f / (255.0f * 255.0f * 64.0f);
            float a1[kV9L1Size];
            for (int j = 0; j < kV9L1Size; ++j) {
                float h = static_cast<float>(l1_i32[j]) * kL1InvScale + g_Network.v9.l1_biases[bucket][j];
                float v = h < 0.0f ? 0.0f : (h > 1.0f ? 1.0f : h);
                a1[j] = v * v;
            }

            float a2[kV9L2Size];
            for (int k = 0; k < kV9L2Size; ++k) {
                float h = g_Network.v9.l2_biases[bucket][k];
                for (int j = 0; j < kV9L1Size; ++j) {
                    h += a1[j] * g_Network.v9.l2_weights[bucket][j][k];
                }
                float v = h < 0.0f ? 0.0f : (h > 1.0f ? 1.0f : h);
                a2[k] = v * v;
            }

            float eval_pawns = g_Network.v9.out_bias[bucket];
            for (int k = 0; k < kV9L2Size; ++k) eval_pawns += a2[k] * g_Network.v9.out_weights[bucket][k];
            for (int j = 0; j < kV9L1Size; ++j) eval_pawns += a1[j] * g_Network.v9.skip_weights[bucket][j];

            int eval_cp = static_cast<int>(std::lround(eval_pawns * static_cast<float>(g_Config.scale)));
            if (eval_cp > 30000) eval_cp = 30000;
            if (eval_cp < -30000) eval_cp = -30000;
            return eval_cp;
        }

        const int H = g_Config.hidden_size;
        const int16_t* out_w = g_Network.output_weights[bucket];
        int64_t final_sum = g_Network.output_bias[bucket];

        auto eval_half = [&](const int16_t* acc_values, const int16_t* weights) {
            if (g_Config.activation == NNUEActivation::SCReLU) {
                for (int i = 0; i < H; ++i) {
                    int a = acc_values[i];
                    int abs_a = (a < 0) ? -a : a;
                    if (abs_a > max_abs) max_abs = abs_a;
                    int32_t v = (a < 0) ? 0 : (a > g_Config.qa ? g_Config.qa : a);
                    int32_t v2 = (v * v) >> 1;
                    final_sum += static_cast<int64_t>(v2) * static_cast<int64_t>(weights[i]);
                }
            }
            else {
                for (int i = 0; i < H; ++i) {
                    int a = acc_values[i];
                    int abs_a = (a < 0) ? -a : a;
                    if (abs_a > max_abs) max_abs = abs_a;
                    int32_t v = (a < 0) ? 0 : (a > g_Config.crelu_max ? g_Config.crelu_max : a);
                    final_sum += static_cast<int64_t>(v) * static_cast<int64_t>(weights[i]);
                }
            }
            };

        eval_half(stm_acc.values, out_w);
        eval_half(nstm_acc.values, &out_w[H]);
        out_max_acc = max_abs;

        int64_t scaled_eval = (final_sum * g_Config.scale) / g_Config.divisor;
        if (scaled_eval > 30000) scaled_eval = 30000;
        if (scaled_eval < -30000) scaled_eval = -30000;
        return static_cast<int>(scaled_eval);
    }
}