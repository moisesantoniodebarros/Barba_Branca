#include "Nnue.h"
#include <fstream>
#include <iostream>
#include <cstring>
#include <cassert>
#include <vector>
#include <string>
#include <immintrin.h>

namespace NNUE {
    alignas(64) NetworkWeights g_Network {};
    NNUERuntimeConfig g_Config{};
    bool g_Loaded = false;
    std::string g_NetworkName = "unknown";

    // Mapa simétrico de 16 King Buckets com Espelhamento Horizontal (v8)
    // Fileiras 1-2: 1 bucket por casa espelhada; 3-4: 2x1; 5-8: 2x2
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
            return final_ksq; // v6 / v7: cada casa do rei é um bucket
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
        const size_t ow_row_bytes = static_cast<size_t>(2 * cfg.hidden_size) * sizeof(int16_t);

        std::memcpy(g_Network.feature_weights, ptr + off, fw_bytes);
        off += fw_bytes;

        std::memcpy(g_Network.feature_biases, ptr + off, fb_bytes);
        off += fb_bytes;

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
            // Caso mais comum (~75%): lance quieto ou promoção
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
            // Captura normal ou en passant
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
            // Roque (perspectiva do adversário)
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
            // Captura de rei permanecendo no mesmo King Bucket e mesmo lado HM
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

    int Evaluate(const Accumulator& stm_acc, const Accumulator& nstm_acc, int bucket) {
        if (!g_Loaded) return 0;
        if (bucket < 0) bucket = 0;
        if (bucket >= g_Config.output_buckets) bucket = g_Config.output_buckets - 1;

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
            std::cout << "info string Consts ("
                << (g_Config.activation == NNUEActivation::SCReLU ? "SCReLU" : "CReLU")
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

        const int H = g_Config.hidden_size;
        const int16_t* out_w = g_Network.output_weights[bucket];
        int max_abs = 0;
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