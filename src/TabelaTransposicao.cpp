#include "TabelaTransposicao.h"
#include <algorithm>

namespace {
    inline uint64_t pack_tt_data(int pontuacao, int profundidade, FlagTT flag, uint8_t idade, const Movimento& mov) {
        int score_clamped = std::clamp(pontuacao, -32000, 32000);
        uint64_t s_u16 = static_cast<uint16_t>(static_cast<int16_t>(score_clamped));
        uint64_t d_u8 = static_cast<uint64_t>(std::clamp(profundidade, 0, 255));
        uint64_t f_u2 = static_cast<uint64_t>(to_u8(static_cast<Peca>(flag))) & 0x3ULL;
        uint64_t a_u8 = static_cast<uint64_t>(idade);

        uint64_t de_u7 = static_cast<uint64_t>(to_u8(mov.de)) & 0x7FULL;
        uint64_t pa_u7 = static_cast<uint64_t>(to_u8(mov.para)) & 0x7FULL;
        uint64_t pr_u3 = static_cast<uint64_t>(to_u8(mov.peca_promocao)) & 0x7ULL;
        uint64_t cp_u3 = static_cast<uint64_t>(to_u8(mov.peca_capturada)) & 0x7ULL;
        uint64_t mf_u5 = static_cast<uint64_t>(static_cast<uint8_t>(mov.flag)) & 0x1FULL;

        return s_u16
            | (d_u8 << 16)
            | (f_u2 << 24)
            | (a_u8 << 26)
            | (de_u7 << 34)
            | (pa_u7 << 41)
            | (pr_u3 << 48)
            | (cp_u3 << 51)
            | (mf_u5 << 54);
    }

    inline void unpack_tt_data(uint64_t d, Bitboard chave, EntradaTT& out) {
        out.chave_zobrist = chave;
        out.pontuacao = static_cast<int>(static_cast<int16_t>(d & 0xFFFFULL));
        out.profundidade = static_cast<int>((d >> 16) & 0xFFULL);
        out.flag = static_cast<FlagTT>((d >> 24) & 0x3ULL);
        out.idade = static_cast<uint8_t>((d >> 26) & 0xFFULL);

        out.melhor_lance.de = static_cast<Casa>((d >> 34) & 0x7FULL);
        out.melhor_lance.para = static_cast<Casa>((d >> 41) & 0x7FULL);
        out.melhor_lance.peca_promocao = static_cast<TipoPeca>((d >> 48) & 0x7ULL);
        out.melhor_lance.peca_capturada = static_cast<TipoPeca>((d >> 51) & 0x7ULL);
        out.melhor_lance.flag = static_cast<MovimentoFlag>((d >> 54) & 0x1FULL);
    }
}

TabelaTransposicao::TabelaTransposicao(size_t tamanho_mb) {
    redimensionar(tamanho_mb);
}

void TabelaTransposicao::redimensionar(size_t tamanho_mb) {
    if (tamanho_mb < 1) tamanho_mb = 1;
    if (tamanho_mb > 4096) tamanho_mb = 4096;

    size_t max_buckets = (tamanho_mb * 1024ULL * 1024ULL) / sizeof(BucketTT);
    if (max_buckets < 2) max_buckets = 2;

    size_t pow2 = 1;
    while ((pow2 << 1) <= max_buckets) {
        pow2 <<= 1;
    }

    if (tabela && pow2 == num_buckets) {
        tamanho_mb_atual = tamanho_mb;
        return;
    }

    num_buckets = pow2;
    tamanho_mb_atual = tamanho_mb;
    tabela = std::make_unique<BucketTT[]>(num_buckets);
    idade_global = 0;
}

void TabelaTransposicao::limpar() {
    if (!tabela) return;
    for (size_t i = 0; i < num_buckets; ++i) {
        for (int j = 0; j < TT_BUCKET_SIZE; ++j) {
            tabela[i].slots[j].key_xor_data.store(0, std::memory_order_relaxed);
            tabela[i].slots[j].data.store(0, std::memory_order_relaxed);
        }
    }
    idade_global = 0;
}

void TabelaTransposicao::nova_busca() {
    idade_global++;
}

void TabelaTransposicao::salvar(Bitboard chave, int profundidade, int pontuacao, FlagTT flag, Movimento melhor_lance, int ply) {
    (void)ply;
    if (!tabela || num_buckets == 0) return;

    const size_t indice = static_cast<size_t>(chave) & (num_buckets - 1);
    BucketTT& bucket = tabela[indice];

    int replace_idx = 0;
    int min_score = 1000000;

    for (int i = 0; i < TT_BUCKET_SIZE; ++i) {
        EntradaTTSlot& slot = bucket.slots[i];
        const uint64_t old_data = slot.data.load(std::memory_order_relaxed);

        if (old_data == 0) {
            replace_idx = i;
            break;
        }

        const uint64_t old_key = slot.key_xor_data.load(std::memory_order_relaxed) ^ old_data;
        const uint8_t old_idade = static_cast<uint8_t>((old_data >> 26) & 0xFFULL);
        const int old_prof = static_cast<int>((old_data >> 16) & 0xFFULL);

        if (old_key == chave) {
            Movimento lance_final = melhor_lance;
            if (lance_final == Movimento()) {
                EntradaTT tmp;
                unpack_tt_data(old_data, chave, tmp);
                lance_final = tmp.melhor_lance;
            }

            if (flag == FlagTT::Exato || old_idade != idade_global || profundidade + 3 >= old_prof) {
                const uint64_t new_data = pack_tt_data(pontuacao, profundidade, flag, idade_global, lance_final);
                slot.key_xor_data.store(chave ^ new_data, std::memory_order_relaxed);
                slot.data.store(new_data, std::memory_order_relaxed);
            }
            return;
        }

        const int age_diff = static_cast<int>(static_cast<uint8_t>(idade_global - old_idade));
        const int slot_score = old_prof - 8 * age_diff;
        if (slot_score < min_score) {
            min_score = slot_score;
            replace_idx = i;
        }
    }

    EntradaTTSlot& dst = bucket.slots[replace_idx];
    const uint64_t new_data = pack_tt_data(pontuacao, profundidade, flag, idade_global, melhor_lance);
    dst.key_xor_data.store(chave ^ new_data, std::memory_order_relaxed);
    dst.data.store(new_data, std::memory_order_relaxed);
}

bool TabelaTransposicao::ler(Bitboard chave, EntradaTT& out) const {
    if (!tabela || num_buckets == 0) return false;

    const size_t indice = static_cast<size_t>(chave) & (num_buckets - 1);
    const BucketTT& bucket = tabela[indice];

    for (int i = 0; i < TT_BUCKET_SIZE; ++i) {
        const EntradaTTSlot& slot = bucket.slots[i];
        const uint64_t d = slot.data.load(std::memory_order_relaxed);
        const uint64_t kxd = slot.key_xor_data.load(std::memory_order_relaxed);
        if (d != 0 && (kxd ^ d) == chave) {
            unpack_tt_data(d, chave, out);
            return true;
        }
    }
    return false;
}

int TabelaTransposicao::get_hashfull() const {
    if (!tabela || num_buckets == 0) return 0;
    int ocupados = 0;
    const size_t limite_buckets = (num_buckets < 250) ? num_buckets : 250;
    for (size_t i = 0; i < limite_buckets; ++i) {
        for (int j = 0; j < TT_BUCKET_SIZE; ++j) {
            const uint64_t d = tabela[i].slots[j].data.load(std::memory_order_relaxed);
            if (d != 0 && static_cast<uint8_t>((d >> 26) & 0xFFULL) == idade_global) {
                ocupados++;
            }
        }
    }
    return ocupados;
}