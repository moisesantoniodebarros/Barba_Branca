#include "TabelaTransposicao.h"
#include "Busca.h" // Para constantes como MATE_THRESHOLD
#include <cmath>   // Para std::abs
#include <iostream>

TabelaTransposicao::TabelaTransposicao(size_t tamanho_mb) {
    if (tamanho_mb == 0) tamanho_mb = 1;

    // Calcula número de entradas
    num_entradas = (tamanho_mb * 1024 * 1024) / sizeof(EntradaTT);

    // Arredonda para potência de 2 (Power of 2)
    if (num_entradas < 2) num_entradas = 2;
    // Algoritmo bitwise para achar a próxima potência de 2 inferior
    size_t n = num_entradas;
    n--;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    n |= n >> 32; // Para 64 bits
    n++;
    num_entradas = n; // Agora é uma potência de 2 exata

    // Ajusta o vector
    // Importante: Isso deve acontecer apenas UMA vez na inicialização do motor
    //std::cout << "info string Alocando TT com " << num_entradas << " entradas (" << tamanho_mb << " MB)." << std::endl;
    tabela.resize(num_entradas);

    // Zera a idade inicial
    idade_global = 0;
}

void TabelaTransposicao::limpar() {
    // Zera memória e reseta a idade
    tabela.assign(num_entradas, EntradaTT{});
    idade_global = 0;
}

void TabelaTransposicao::nova_busca() {
    // Incrementa a idade. O uint8_t faz wrap-around (0..255..0) automaticamente,
    // o que é o comportamento desejado.
    idade_global++;
}

void TabelaTransposicao::salvar(Bitboard chave, int profundidade, int pontuacao, FlagTT flag, Movimento melhor_lance, int ply) {
    // Como num_entradas é potência de 2, usamos bitwise AND para o índice (mais rápido que módulo)
    size_t indice = chave & (num_entradas - 1);

    EntradaTT& entrada = tabela[indice];

    /*
    // Ajuste de pontuação de mate (Mate in X da raiz -> Mate in X do nó atual)
    if (std::abs(pontuacao) > MATE_THRESHOLD) {
        pontuacao = (pontuacao > 0) ? pontuacao + ply : pontuacao - ply;
    }
    */

    // --- ESTRATÉGIA DE SUBSTITUIÇÃO COM IDADE ---
    // Substituímos a entrada se:
    // 1. A chave for diferente (colisão) OU chave vazia (0).
    // 2. A entrada armazenada for de uma busca ANTIGA (entrada.idade != idade_global).
    //    Nesse caso, a informação antiga vale menos que a informação da busca atual.
    // 3. A entrada for da MESMA idade, mas a nova profundidade for maior ou igual.

    bool deve_substituir = false;

    if (entrada.chave_zobrist == 0 || entrada.chave_zobrist != chave) {
        // Vazio ou Colisão: sempre grava (estratégia Always Replace simples para colisões)
        deve_substituir = true;
    }
    else if (entrada.idade != idade_global) {
        // A entrada existente é velha: substitui pela nova (informação fresca)
        deve_substituir = true;
    }
    else if (profundidade >= entrada.profundidade) {
        // Mesma idade (busca atual): substitui se a nova análise for mais profunda ou igual
        deve_substituir = true;
    }

    if (deve_substituir) {
        entrada.chave_zobrist = chave;
        entrada.profundidade = profundidade;
        entrada.pontuacao = pontuacao;
        entrada.flag = flag;
        entrada.idade = idade_global; // Carimba com a idade atual

        // Só atualiza o lance se ele não for nulo (às vezes salvamos apenas score)
        // No seu sistema, Movimento() cria um lance nulo (A1->A1).
        // Usamos a negação da igualdade (ou operador != se definido)
        if (!(melhor_lance == Movimento())) {
            entrada.melhor_lance = melhor_lance;
        }
    }
}

const EntradaTT* TabelaTransposicao::ler(Bitboard chave) const {
    size_t indice = chave & (num_entradas - 1);
    const EntradaTT& entrada = tabela[indice];

    // Verifica se a chave bate. 
    // Nota: Não verificamos a idade aqui. Mesmo dados antigos podem ser úteis 
    // para ordenação de lances ou cortes, desde que a chave corresponda.
    if (entrada.chave_zobrist == chave) {
        return &entrada;
    }

    return nullptr;
}


int TabelaTransposicao::get_hashfull() const {
    if (num_entradas == 0) return 0;
    int ocupados = 0;
    // Verifica as primeiras 1000 entradas para estimar o uso global
    for (size_t i = 0; i < 1000 && i < num_entradas; ++i) {
        if (tabela[i].chave_zobrist != 0) ocupados++;
    }
    return ocupados;
}