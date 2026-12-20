#pragma once
#include "nnue_format.h"
#include <cstddef>
#include <string>
#include <vector>

struct alignas(64) Accumulator {
    int16_t values[kMaxHiddenSize];
};

struct alignas(64) AccumulatorPair {
    Accumulator acc[2]; // [0]=Branco, [1]=Preto
};

struct DirtyPiece {
    int pieceType; // 0..5
    int color;     // 0=Branco, 1=Preto
    int square;    // 0..63
    DirtyPiece() = default;
    DirtyPiece(int p, int c, int s) : pieceType(p), color(c), square(s) {}
};

namespace NNUE {
    bool Load(const std::string& path);
    bool LoadFromMemory(const void* data, size_t size);

    int GetOutputBuckets();
    int GetOutputBucket(int piece_count);
    bool NeedsRefresh(int perspective, int old_king_sq, int new_king_sq);

    const NNUERuntimeConfig& GetConfig();
    void SetNetworkName(const std::string& name);
    const std::string& GetNetworkName();

    void RefreshAccumulator(Accumulator& acc, const DirtyPiece* pieces, int n_pieces, int perspective, int king_sq);
    void UpdateAccumulator(Accumulator& acc,
        const DirtyPiece* added, int n_added,
        const DirtyPiece* removed, int n_removed,
        int perspective,
        int king_sq);

    void UpdateAccumulatorCopy(Accumulator& dst, const Accumulator& src,
        const DirtyPiece* added, int n_added,
        const DirtyPiece* removed, int n_removed,
        int perspective,
        int king_sq);

    void RefreshAccumulator(Accumulator& acc, const std::vector<DirtyPiece>& pieces, int perspective, int king_sq);
    void UpdateAccumulator(Accumulator& acc,
        const std::vector<DirtyPiece>& added,
        const std::vector<DirtyPiece>& removed,
        int perspective,
        int king_sq);

    int Evaluate(const Accumulator& stm_acc, const Accumulator& nstm_acc, int bucket);
    int EvaluateEscalarDebug(const Accumulator& stm_acc, const Accumulator& nstm_acc, int bucket, int& out_max_acc);
}