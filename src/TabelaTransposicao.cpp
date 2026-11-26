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

    size_t max_entradas = (tamanho_mb * 1024ULL * 1024ULL) / sizeof(EntradaTTSlot);
    if (max_entradas < 2) max_entradas = 2;

    // Maior potência de 2 menor ou igual a max_entradas (não ultrapassa os MB pedidos)
    size_t pow2 = 1;
    while ((pow2 << 1) <= max_entradas) {
        pow2 <<= 1;
    }

    if (tabela && pow2 == num_entradas) {
        tamanho_mb_atual = tamanho_mb;
        return;
    }

    num_entradas = pow2;
    tamanho_mb_atual = tamanho_mb;
    tabela = std::make_unique<EntradaTTSlot[]>(num_entradas);
    idade_global = 0;
}

void TabelaTransposicao::limpar() {
    if (!tabela) return;
    for (size_t i = 0; i < num_entradas; ++i) {
        tabela[i].key_xor_data.store(0, std::memory_order_relaxed);
        tabela[i].data.store(0, std::memory_order_relaxed);
    }
    idade_global = 0;
}

void TabelaTransposicao::nova_busca() {
    idade_global++;
}

void TabelaTransposicao::salvar(Bitboard chave, int profundidade, int pontuacao, FlagTT flag, Movimento melhor_lance, int ply) {
    (void)ply;
    if (!tabela || num_entradas == 0) return;

    const size_t indice = static_cast<size_t>(chave) & (num_entradas - 1);
    EntradaTTSlot& slot = tabela[indice];

    const uint64_t old_data = slot.data.load(std::memory_order_relaxed);
    const uint64_t old_key = slot.key_xor_data.load(std::memory_order_relaxed) ^ old_data;

    bool deve_substituir = false;
    Movimento lance_final = melhor_lance;

    if (old_data == 0 || old_key != chave) {
        deve_substituir = true;
    }
    else {
        const uint8_t old_idade = static_cast<uint8_t>((old_data >> 26) & 0xFFULL);
        const int old_prof = static_cast<int>((old_data >> 16) & 0xFFULL);

        if (old_idade != idade_global || profundidade >= old_prof) {
            deve_substituir = true;
            if (melhor_lance == Movimento()) {
                EntradaTT tmp;
                unpack_tt_data(old_data, chave, tmp);
                lance_final = tmp.melhor_lance;
            }
        }
    }

    if (deve_substituir) {
        const uint64_t new_data = pack_tt_data(pontuacao, profundidade, flag, idade_global, lance_final);
        slot.key_xor_data.store(chave ^ new_data, std::memory_order_relaxed);
        slot.data.store(new_data, std::memory_order_relaxed);
    }
}

bool TabelaTransposicao::ler(Bitboard chave, EntradaTT& out) const {
    if (!tabela || num_entradas == 0) return false;

    const size_t indice = static_cast<size_t>(chave) & (num_entradas - 1);
    const EntradaTTSlot& slot = tabela[indice];

    const uint64_t d = slot.data.load(std::memory_order_relaxed);
    const uint64_t kxd = slot.key_xor_data.load(std::memory_order_relaxed);

    if (d != 0 && (kxd ^ d) == chave) {
        unpack_tt_data(d, chave, out);
        return true;
    }
    return false;
}

int TabelaTransposicao::get_hashfull() const {
    if (!tabela || num_entradas == 0) return 0;
    int ocupados = 0;
    const size_t limite = (num_entradas < 1000) ? num_entradas : 1000;
    for (size_t i = 0; i < limite; ++i) {
        if (tabela[i].data.load(std::memory_order_relaxed) != 0) ocupados++;
    }
    return ocupados;
}