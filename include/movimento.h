#pragma once

#ifndef MOVIMENTO_H
#define MOVIMENTO_H

#include "tipos.h"
#include <vector>
#include <string>
#include <cstdint> // Para uint8_t
#include <cassert>

/**
 * @brief Enumeração de flags para movimentos especiais, usando bitmasks.
 * @details Usar potências de 2 permite combinar flags. Por exemplo, uma captura
 *          com promoção teria a flag (Captura | Promocao).
 */
enum class MovimentoFlag : uint8_t {
    Nenhum = 0,      // 00000
    Captura = 1 << 0, // 00001
    AvancoDuploPeao = 1 << 1, // 00010
    EnPassant = 1 << 2, // 00100
    Roque = 1 << 3, // 01000
    Promocao = 1 << 4  // 10000
};

// Permite o uso de operadores bitwise (|, &) diretamente com MovimentoFlag.
inline MovimentoFlag operator|(MovimentoFlag a, MovimentoFlag b) {
    return static_cast<MovimentoFlag>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}
inline MovimentoFlag operator&(MovimentoFlag a, MovimentoFlag b) {
    return static_cast<MovimentoFlag>(static_cast<uint8_t>(a) & static_cast<uint8_t>(b));
}
inline MovimentoFlag& operator|=(MovimentoFlag& a, MovimentoFlag b) {
    a = a | b;
    return a;
}

/**
 * @struct Movimento
 * @brief Representa um único movimento de xadrez.
 * @details Esta estrutura é projetada para ser leve e conter todas as informações
 *          necessárias para executar, desfazer e identificar um movimento.
 */
struct Movimento {
    Casa de;
    Casa para;
    TipoPeca peca_promocao;
    TipoPeca peca_capturada;
    MovimentoFlag flag;

    // --- Construtores ---

    /** @brief Construtor padrão. Cria um movimento nulo. */
    Movimento() :
        de(Casa::A1), para(Casa::A1),
        peca_promocao(TipoPeca::NUM_TIPOS),
        peca_capturada(TipoPeca::NUM_TIPOS),
        flag(MovimentoFlag::Nenhum)
    {
    }

    /**
     * @brief Construtor principal para criar um movimento.
     * @param de Casa de origem.
     * @param para Casa de destino.
     * @param flag Flags especiais (padrão: Nenhum).
     * @param promocao Peça de promoção (padrão: Nenhum).
     * @param captura Peça capturada (padrão: Nenhum).
     */
    Movimento(Casa de, Casa para,
        MovimentoFlag flag = MovimentoFlag::Nenhum,
        TipoPeca promocao = TipoPeca::NUM_TIPOS,
        TipoPeca captura = TipoPeca::NUM_TIPOS)
        : de(de), para(para),
        peca_promocao(promocao),
        peca_capturada(captura),
        flag(flag)
    {
    }

    // --- Funções Membro ---

    /**
     * @brief Converte o movimento para o formato de string UCI (Universal Chess Interface).
     * @return Uma string como "e2e4", "g1f3" ou "e7e8q" para promoção à Dama.
     */
    std::string to_uci_string() const;

    /**
     * @brief Compara se dois movimentos são idênticos.
     * @return true se todos os campos essenciais forem iguais, false caso contrário.
     */
    bool operator==(const Movimento& outro) const {
        return de == outro.de && para == outro.para && peca_promocao == outro.peca_promocao;
    }

    /**
     * @brief Compara se dois movimentos são diferentes.
     * @details Utiliza a lógica do operador == negada.
     */
    bool operator!=(const Movimento& outro) const {
        return !(*this == outro);
    }
};

/**
 * @brief Define ListaMovimentos como um atalho para std::vector<Movimento>.
 * @details Usamos std::vector, a lista moderna do C++, para armazenar os movimentos.
 *          Ela cresce dinamicamente e gerencia a memória automaticamente.
 */
using ListaMovimentos = std::vector<Movimento>;

/**
 * @struct ListaMovimentosPilha
 * @brief Uma lista de movimentos de tamanho fixo para uso em loops de performance.
 * @details Evita alocação de memória no heap, usando um array na pilha. É ideal
 *          para a recursão da busca (perft, alfabeta).
 */
const int MAX_LANCES_POR_POSICAO = 256;
struct ListaMovimentosPilha {
    Movimento lances[MAX_LANCES_POR_POSICAO];
    int contador = 0;

    void clear() { contador = 0; }

    void emplace_back(Casa de, Casa para, MovimentoFlag flag = MovimentoFlag::Nenhum,
        TipoPeca promocao = TipoPeca::NUM_TIPOS, TipoPeca captura = TipoPeca::NUM_TIPOS) {
        if (contador < MAX_LANCES_POR_POSICAO) {
            lances[contador++] = Movimento(de, para, flag, promocao, captura);
        }
    }

    // --- NOVAS FUNÇÕES ADICIONADAS ---

    /**
     * @brief Retorna o número de movimentos na lista.
     * @return O número de movimentos.
     */
    int size() const {
        return contador;
    }

    /**
     * @brief Verifica se a lista está vazia.
     * @return true se a lista não contém movimentos, false caso contrário.
     */
    bool empty() const {
        return contador == 0;
    }

    const Movimento* begin() const {
        return lances;
    }

    const Movimento* end() const {
        return lances + contador;
    }

    /**
     * @brief Permite o acesso a um elemento da lista usando o operador [].
     * @param index O índice do movimento a ser acessado.
     * @return Uma referência constante ao Movimento no índice especificado.
     */
    const Movimento& operator[](int index) const {
        // Adicionamos um 'assert' para depuração, para garantir que não acessemos
        // um índice inválido. Ele não terá custo em modo Release.
        assert(index >= 0 && index < contador);
        return lances[index];
    }
};

#endif // MOVIMENTO_H