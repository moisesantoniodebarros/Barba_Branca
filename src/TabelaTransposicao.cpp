#include "TabelaTransposicao.h"
#include "Busca.h" // <<< ADICIONE ESTE INCLUDE
#include <cmath>   // <<< ADICIONE ESTE, POIS VOCÊ USA std::abs

// Garante que o tamanho da tabela seja sempre uma potência de 2 para eficiência.
TabelaTransposicao::TabelaTransposicao(size_t tamanho_mb) {
    if (tamanho_mb == 0) tamanho_mb = 1; // Mínimo de 1MB

    num_entradas = (tamanho_mb * 1024 * 1024) / sizeof(EntradaTT);

    // Arredonda para a potência de 2 mais próxima (um truque de bit comum)
    if (num_entradas < 2) num_entradas = 2;
    num_entradas--;
    num_entradas |= num_entradas >> 1;
    num_entradas |= num_entradas >> 2;
    num_entradas |= num_entradas >> 4;
    num_entradas |= num_entradas >> 8;
    num_entradas |= num_entradas >> 16;
    num_entradas |= num_entradas >> 32;
    num_entradas++;

    std::cout << "info string Aloocando Tabela de Transposicao com " << num_entradas << " entradas (" << tamanho_mb << " MB)." << std::endl;
    tabela.resize(num_entradas);
}

void TabelaTransposicao::limpar() {
    // Zera toda a tabela. std::vector::assign é uma forma eficiente de fazer isso.
    tabela.assign(num_entradas, EntradaTT{});
}

void TabelaTransposicao::salvar(Bitboard chave, int profundidade, int pontuacao, FlagTT flag, Movimento melhor_lance, int ply) {
    // Usa a chave Zobrist para encontrar o índice.
    // Como num_entradas é uma potência de 2, `chave % num_entradas` é o mesmo que `chave & (num_entradas - 1)`.
    size_t indice = chave & (num_entradas - 1);

    EntradaTT& entrada_atual = tabela[indice];

    // Se a pontuação é de mate, ajuste-a em relação à raiz da busca (ply).
    // Isso garante que um mate mais próximo da raiz seja considerado "melhor".
    if (std::abs(pontuacao) > MATE_THRESHOLD) {
        pontuacao = (pontuacao > 0) ? pontuacao + ply : pontuacao - ply;
    }

    // Estratégia de substituição: só substitui se a nova entrada for de uma busca
    // mais profunda, ou se a entrada estiver vazia/pertencer a outra posição.
    if (entrada_atual.chave_zobrist != chave || profundidade >= entrada_atual.profundidade) {
        entrada_atual.chave_zobrist = chave;
        entrada_atual.profundidade = profundidade;
        entrada_atual.pontuacao = pontuacao;
        entrada_atual.flag = flag;
        entrada_atual.melhor_lance = melhor_lance;
    }
}

const EntradaTT* TabelaTransposicao::ler(Bitboard chave) const {
    size_t indice = chave & (num_entradas - 1);
    const EntradaTT& entrada = tabela.at(indice);

    // Retorna a entrada somente se a chave corresponder (evitando colisões).
    if (entrada.chave_zobrist == chave) {
        return &entrada;
    }

    return nullptr;
}