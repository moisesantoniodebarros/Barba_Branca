#include "GeradorMovimentos.h"
#include <intrin.h> // Essencial para a função _BitScanForward64 no MSVC
#include "ataques.h"

// Usamos um namespace anônimo para "esconder" as funções auxiliares e constantes.
// Elas só serão visíveis dentro deste arquivo .cpp, evitando poluição do escopo global.
namespace {

    // ===================================================================================
    // TABELAS DE ATAQUE PRÉ-CALCULADAS
    // ===================================================================================

    /** @brief Tabela de ataques pré-calculada para o Cavalo. */
    constexpr Bitboard ataques_cavalo_bb[64] = {
        0x0000000000020400, 0x0000000000050800, 0x00000000000A1100, 0x0000000000142200,
        0x0000000000284400, 0x0000000000508800, 0x0000000000A01000, 0x0000000000402000,
        0x0000000002040004, 0x0000000005080008, 0x000000000A110011, 0x0000000014220022,
        0x0000000028440044, 0x0000000050880088, 0x00000000A0100010, 0x0000000040200020,
        0x0000000204000402, 0x0000000508000805, 0x0000000A1100110A, 0x0000001422002214,
        0x0000002844004428, 0x0000005088008850, 0x000000A0100010A0, 0x0000004020002040,
        0x0000020400040200, 0x0000050800080500, 0x00000A1100110A00, 0x0000142200221400,
        0x0000284400442800, 0x0000508800885000, 0x0000A0100010A000, 0x0000402000204000,
        0x0002040004020000, 0x0005080008050000, 0x000A1100110A0000, 0x0014220022140000,
        0x0028440044280000, 0x0050880088500000, 0x00A0100010A00000, 0x0040200020400000,
        0x0204000402000000, 0x0508000805000000, 0x0A1100110A000000, 0x1422002214000000,
        0x2844004428000000, 0x5088008850000000, 0xA0100010A0000000, 0x4020002040000000,
        0x0400040200000000, 0x0800080500000000, 0x1100110A00000000, 0x2200221400000000,
        0x4400442800000000, 0x8800885000000000, 0x100010A000000000, 0x2000204000000000,
        0x0004020000000000, 0x0008050000000000, 0x00110A0000000000, 0x0022140000000000,
        0x0044280000000000, 0x0088500000000000, 0x0010A00000000000, 0x0020400000000000
    };

    /** @brief Tabela de ataques pré-calculada para o Rei. */
    constexpr Bitboard ataques_rei_bb[64] = {
        0x0000000000000203, 0x0000000000000507, 0x0000000000000A0E, 0x000000000000141C,
        0x0000000000002838, 0x0000000000005070, 0x000000000000A0E0, 0x00000000000040C0,
        0x0000000002030200, 0x0000000005070500, 0x000000000A0E0A00, 0x00000000141C1400,
        0x0000000028382800, 0x0000000050705000, 0x00000000A0E0A000, 0x0000000040C04000,
        0x0000000203020300, 0x0000000507050700, 0x0000000A0E0A0E00, 0x000000141C141C00,
        0x0000002838283800, 0x0000005070507000, 0x000000A0E0A0E000, 0x00000040C040C000,
        0x0000020302030000, 0x0000050705070000, 0x00000A0E0A0E0000, 0x0000141C141C0000,
        0x0000283828380000, 0x0000507050700000, 0x0000A0E0A0E00000, 0x000040C040C00000,
        0x0002030203000000, 0x0005070507000000, 0x000A0E0A0E000000, 0x00141C141C000000,
        0x0028382838000000, 0x0050705070000000, 0x00A0E0A0E0000000, 0x0040C040C0000000,
        0x0203020300000000, 0x0507050700000000, 0x0A0E0A0E00000000, 0x141C141C00000000,
        0x2838283800000000, 0x5070507000000000, 0xA0E0A0E000000000, 0xC040C04000000000,
        0x0302030000000000, 0x0705070000000000, 0x0E0A0E0000000000, 0x1C141C0000000000,
        0x3828380000000000, 0x7050700000000000, 0xE0A0E00000000000, 0xC040C00000000000,
        0x0203000000000000, 0x0507000000000000, 0x0A0E000000000000, 0x141C000000000000,
        0x2838000000000000, 0x5070000000000000, 0xA0E0000000000000, 0x40C0000000000000
    };

    /** @brief Tabela de ataques de peão (capturas diagonais). */
    constexpr Bitboard ataques_peao_bb[to_u8(Cor::NUM_CORES)][64] = {
        // BRANCO
        { 0x0000000000000200,0x0000000000000500,0x0000000000000A00,0x0000000000001400,0x0000000000002800,0x0000000000005000,0x000000000000A000,0x0000000000004000, 0x0000000000020000,0x0000000000050000,0x00000000000A0000,0x0000000000140000,0x0000000000280000,0x0000000000500000,0x0000000000A00000,0x0000000000400000, 0x0000000002000000,0x0000000005000000,0x000000000A000000,0x0000000014000000,0x0000000028000000,0x0000000050000000,0x00000000A0000000,0x0000000040000000, 0x0000000200000000,0x0000000500000000,0x0000000A00000000,0x0000001400000000,0x0000002800000000,0x0000005000000000,0x000000A000000000,0x0000004000000000, 0x0000020000000000,0x0000050000000000,0x00000A0000000000,0x0000140000000000,0x0000280000000000,0x0000500000000000,0x0000A00000000000,0x0000400000000000, 0x0002000000000000,0x0005000000000000,0x000A000000000000,0x0014000000000000,0x0028000000000000,0x0050000000000000,0x00A0000000000000,0x0040000000000000, 0x0200000000000000,0x0500000000000000,0x0A00000000000000,0x1400000000000000,0x2800000000000000,0x5000000000000000,0xA000000000000000,0x4000000000000000, 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, },
        // PRETO
        { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x0000000000000002,0x0000000000000005,0x000000000000000A,0x0000000000000014,0x0000000000000028,0x0000000000000050,0x00000000000000A0,0x0000000000000040, 0x0000000000000200,0x0000000000000500,0x0000000000000A00,0x0000000000001400,0x0000000000002800,0x0000000000005000,0x000000000000A000,0x0000000000004000, 0x0000000000020000,0x0000000000050000,0x00000000000A0000,0x0000000000140000,0x0000000000280000,0x0000000000500000,0x0000000000A00000,0x0000000000400000, 0x0000000002000000,0x0000000005000000,0x000000000A000000,0x0000000014000000,0x0000000028000000,0x0000000050000000,0x00000000A0000000,0x0000000040000000, 0x0000000200000000,0x0000000500000000,0x0000000A00000000,0x0000001400000000,0x0000002800000000,0x0000005000000000,0x000000A000000000,0x0000004000000000, 0x0000020000000000,0x0000050000000000,0x00000A0000000000,0x0000140000000000,0x0000280000000000,0x0000500000000000,0x0000A00000000000,0x0000400000000000, 0x0002000000000000,0x0005000000000000,0x000A000000000000,0x0014000000000000,0x0028000000000000,0x0050000000000000,0x00A0000000000000,0x0040000000000000, }
    };

    constexpr Bitboard FILEIRA_2 = 0x000000000000FF00ULL;
    constexpr Bitboard FILEIRA_7 = 0x00FF000000000000ULL;


    // ===================================================================================
    // FUNÇÕES AUXILIARES DE BITBOARD
    // ===================================================================================

    /**
     * @brief Converte um bitboard com um único bit para a sua Casa correspondente.
     * @param[in] b O bitboard, que deve conter exatamente um bit '1'.
     * @return A Casa (0-63) correspondente ao bit.
     */
    inline Casa bit_para_casa(Bitboard b) {
        unsigned long index;
        _BitScanForward64(&index, b);
        return static_cast<Casa>(index);
    }

    /**
     * @brief Remove o bit menos significativo (LSB) de um bitboard.
     * @param[in,out] b O bitboard a ser modificado.
     */
    inline void pop_lsb(Bitboard& b) {
        b &= b - 1;
    }


    // ===================================================================================
    // GERADORES DE MOVIMENTOS POR PEÇA
    // ===================================================================================

    /**
     * @brief Adiciona movimentos de peão à lista, tratando promoções.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     * @param[in] de A casa de origem do peão.
     * @param[in] para A casa de destino do peão.
     */
    void add_movimento_peao(ListaMovimentos& lista, Casa de, Casa para) {
        const u8 linha_para = to_u8(para) / 8; // Linha 0 (rank 1) a 7 (rank 8)

        // Se o peão alcança a última fileira, gera os 4 movimentos de promoção.
        if (linha_para == 7 || linha_para == 0) {
            lista.emplace_back(de, para, MovimentoFlag::Promocao, TipoPeca::Dama);
            lista.emplace_back(de, para, MovimentoFlag::Promocao, TipoPeca::Torre);
            lista.emplace_back(de, para, MovimentoFlag::Promocao, TipoPeca::Cavalo);
            lista.emplace_back(de, para, MovimentoFlag::Promocao, TipoPeca::Bispo);
        }
        else {
            lista.emplace_back(de, para); // Movimento normal
        }
    }

    /**
     * @brief Gera todos os movimentos de peões brancos.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    inline void gerar_movimentos_peoes_brancas(const Tabuleiro& tab, ListaMovimentos& lista) {
        const Bitboard peoes = tab.get_pecas(Cor::Branco, TipoPeca::Peao);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);
        const Bitboard rivais = tab.get_pecas_por_cor(Cor::Preto);

        // 1. Avanço simples
        Bitboard avancos = (peoes << 8) & ~ocupadas;
        for (Bitboard b = avancos; b; pop_lsb(b)) {
            Casa para = bit_para_casa(b);
            Casa de = static_cast<Casa>(to_u8(para) - 8);
            add_movimento_peao(lista, de, para);
        }

        // 2. Avanço duplo (apenas da fileira 2, sem peças no caminho)
        Bitboard avancos_duplos = ((peoes & FILEIRA_2) << 16) & ~ocupadas & ~(ocupadas << 8);
        for (Bitboard b = avancos_duplos; b; pop_lsb(b)) {
            Casa para = bit_para_casa(b);
            Casa de = static_cast<Casa>(to_u8(para) - 16);
            lista.emplace_back(de, para, MovimentoFlag::AvancoDuploPeao);
        }

        // 3. Capturas
        for (Bitboard b = peoes; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);
            Bitboard ataques = ataques_peao_bb[to_u8(Cor::Branco)][to_u8(de)] & rivais;
            while (ataques) {
                Casa para = bit_para_casa(ataques);
                add_movimento_peao(lista, de, para);
                pop_lsb(ataques);
            }
        }

        // 4. Captura En Passant
        Casa casa_ep = tab.get_casa_en_passant();
        if (casa_ep != Casa::CasaNula) {
            Bitboard peoes_ep = peoes & ataques_peao_bb[to_u8(Cor::Preto)][to_u8(casa_ep)];
            for (Bitboard b = peoes_ep; b; pop_lsb(b)) {
                Casa de = bit_para_casa(b);
                lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant);
            }
        }
    }

    /**
     * @brief Gera todos os movimentos de peões pretos.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    inline void gerar_movimentos_peoes_pretas(const Tabuleiro& tab, ListaMovimentos& lista) {
        const Bitboard peoes = tab.get_pecas(Cor::Preto, TipoPeca::Peao);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);
        const Bitboard rivais = tab.get_pecas_por_cor(Cor::Branco);

        // 1. Avanço simples
        Bitboard avancos = (peoes >> 8) & ~ocupadas;
        for (Bitboard b = avancos; b; pop_lsb(b)) {
            Casa para = bit_para_casa(b);
            Casa de = static_cast<Casa>(to_u8(para) + 8);
            add_movimento_peao(lista, de, para);
        }

        // 2. Avanço duplo
        Bitboard avancos_duplos = ((peoes & FILEIRA_7) >> 16) & ~ocupadas & ~(ocupadas >> 8);
        for (Bitboard b = avancos_duplos; b; pop_lsb(b)) {
            Casa para = bit_para_casa(b);
            Casa de = static_cast<Casa>(to_u8(para) + 16);
            lista.emplace_back(de, para, MovimentoFlag::AvancoDuploPeao);
        }

        // 3. Capturas
        for (Bitboard b = peoes; b; pop_lsb(b)) {
            Casa de = bit_para_casa(b);
            Bitboard ataques = ataques_peao_bb[to_u8(Cor::Preto)][to_u8(de)] & rivais;
            while (ataques) {
                Casa para = bit_para_casa(ataques);
                add_movimento_peao(lista, de, para);
                pop_lsb(ataques);
            }
        }

        // 4. Captura En Passant
        Casa casa_ep = tab.get_casa_en_passant();
        if (casa_ep != Casa::CasaNula) {
            Bitboard peoes_ep = peoes & ataques_peao_bb[to_u8(Cor::Branco)][to_u8(casa_ep)];
            for (Bitboard b = peoes_ep; b; pop_lsb(b)) {
                Casa de = bit_para_casa(b);
                lista.emplace_back(de, casa_ep, MovimentoFlag::EnPassant);
            }
        }
    }

    /**
     * @brief Gera os movimentos de peão para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    inline void gerar_movimentos_peoes(const Tabuleiro& tab, ListaMovimentos& lista) {
        if (tab.get_lado_a_jogar() == Cor::Branco)
            gerar_movimentos_peoes_brancas(tab, lista);
        else
            gerar_movimentos_peoes_pretas(tab, lista);
    }

    /**
     * @brief Gera os movimentos de cavalo para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    inline void gerar_movimentos_cavaleiros(const Tabuleiro& tab, ListaMovimentos& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard cavaleiros = tab.get_pecas(cor, TipoPeca::Cavalo);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);

        for (Bitboard b = cavaleiros; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            Bitboard destinos = ataques_cavalo_bb[to_u8(de)] & ~pecas_amigas;
            while (destinos) {
                const Casa para = bit_para_casa(destinos);
                lista.emplace_back(de, para);
                pop_lsb(destinos);
            }
        }
    }

    /**
     * @brief Gera os movimentos de bispo para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_bispos(const Tabuleiro& tab, ListaMovimentos& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard bispos = tab.get_pecas(cor, TipoPeca::Bispo);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);

        for (Bitboard b = bispos; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            Bitboard destinos = Ataques::get_ataques_bispo(de, ocupadas) & ~pecas_amigas;
            while (destinos) {
                const Casa para = bit_para_casa(destinos);
                lista.emplace_back(de, para);
                pop_lsb(destinos);
            }
        }
    }

    /**
     * @brief Gera os movimentos de torre para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_torres(const Tabuleiro& tab, ListaMovimentos& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard torres = tab.get_pecas(cor, TipoPeca::Torre);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);

        for (Bitboard b = torres; b; pop_lsb(b)) {
            const Casa de = bit_para_casa(b);
            Bitboard destinos = Ataques::get_ataques_torre(de, ocupadas) & ~pecas_amigas;
            while (destinos) {
                const Casa para = bit_para_casa(destinos);
                lista.emplace_back(de, para);
                pop_lsb(destinos);
            }
        }
    }

    /**
     * @brief Gera os movimentos de dama para o jogador atual.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_dama(const Tabuleiro& tab, ListaMovimentos& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard damas = tab.get_pecas(cor, TipoPeca::Dama);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);

        for (Bitboard d = damas; d; pop_lsb(d)) {
            const Casa de = bit_para_casa(d);
            Bitboard destinos = Ataques::get_ataques_dama(de, ocupadas) & ~pecas_amigas;
            while (destinos) {
                const Casa para = bit_para_casa(destinos);
                lista.emplace_back(de, para);
                pop_lsb(destinos);
            }
        }
    }

    /**
     * @brief Gera os movimentos de rei para o jogador atual, incluindo o roque.
     * @note Esta função gera movimentos pseudo-legais. A legalidade do roque
     *       (não passar por casas atacadas) deve ser verificada posteriormente.
     * @param[in] tab O estado atual do tabuleiro.
     * @param[in,out] lista A lista de movimentos a ser preenchida.
     */
    void gerar_movimentos_rei(const Tabuleiro& tab, ListaMovimentos& lista) {
        const Cor cor = tab.get_lado_a_jogar();
        const Bitboard rei = tab.get_pecas(cor, TipoPeca::Rei);
        const Bitboard pecas_amigas = tab.get_pecas_por_cor(cor);
        const Bitboard ocupadas = tab.get_pecas_por_cor(Cor::Branco) | tab.get_pecas_por_cor(Cor::Preto);

        // Se não houver rei (posição inválida), não faz nada.
        if (!rei) return;

        // 1. Movimentos normais do rei (1 casa em qualquer direção)
        const Casa de = bit_para_casa(rei);
        Bitboard destinos = ataques_rei_bb[to_u8(de)] & ~pecas_amigas;
        while (destinos) {
            const Casa para = bit_para_casa(destinos);
            lista.emplace_back(de, para);
            pop_lsb(destinos);
        }

        // 2. Lógica do Roque (geração pseudo-legal)
        const DireitosRoque direitos = tab.get_direitos_roque();

        if (cor == Cor::Branco) {
            // Roque do lado do Rei (Brancas)
            if (direitos.branco_roque_curto && !(ocupadas & 0x60ULL)) {
                lista.emplace_back(Casa::E1, Casa::G1, MovimentoFlag::Roque);
            }
            // Roque do lado da Dama (Brancas)
            if (direitos.branco_roque_longo && !(ocupadas & 0xEULL)) {
                lista.emplace_back(Casa::E1, Casa::C1, MovimentoFlag::Roque);
            }
        }
        else { // Cor::Preto
            // Roque do lado do Rei (Pretas)
            if (direitos.preto_roque_curto && !(ocupadas & 0x6000000000000000ULL)) {
                lista.emplace_back(Casa::E8, Casa::G8, MovimentoFlag::Roque);
            }
            // Roque do lado da Dama (Pretas)
            if (direitos.preto_roque_longo && !(ocupadas & 0xE00000000000000ULL)) {
                lista.emplace_back(Casa::E8, Casa::C8, MovimentoFlag::Roque);
            }
        }
    }


} // Fim do namespace anônimo

// ===================================================================================
// IMPLEMENTAÇÃO DA FUNÇÃO PÚBLICA PRINCIPAL
// ===================================================================================

/**
 * @brief Gera todos os movimentos pseudo-legais para a posição atual do tabuleiro.
 *
 * @details Um movimento pseudo-legal é um movimento que segue as regras de
 * movimentação das peças, mas que pode deixar o próprio rei em xeque.
 * A verificação de legalidade final é feita na função que executa o movimento.
 *
 * @param[in] tab O estado do tabuleiro para o qual os movimentos serão gerados.
 * @param[out] lista A lista de movimentos que será preenchida com os movimentos gerados.
 *                   A lista é limpa no início desta função.
 */
void GeradorMovimentos::gerar_movimentos(const Tabuleiro& tab, ListaMovimentos& lista) {
    // Limpa a lista para garantir que ela não contenha movimentos de uma chamada anterior.
    lista.clear();

    // Chama os geradores específicos para cada tipo de peça.
    gerar_movimentos_peoes(tab, lista);
    gerar_movimentos_cavaleiros(tab, lista);
    gerar_movimentos_bispos(tab, lista);
    gerar_movimentos_torres(tab, lista);
    gerar_movimentos_dama(tab, lista);
    gerar_movimentos_rei(tab, lista);
}