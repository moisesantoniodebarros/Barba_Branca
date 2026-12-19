#pragma once

#ifndef TABULEIRO_H
#define TABULEIRO_H

#include "tipos.h"
#include "movimento.h" // Inclui a definição de Movimento
#include "nnue.h"

#include <string>
#include <vector>

/**
 * @struct EstadoTabuleiro
 * @brief Armazena o estado do tabuleiro que é modificado por um lance.
 * @details Usado para desfazer um movimento de forma rápida e precisa, restaurando
 *          o tabuleiro para o estado exato em que estava antes do lance.
 */
struct EstadoTabuleiro {
    Bitboard chave_zobrist;
    Casa casa_en_passant;
    u8 permissoes_roque;
    u8 contador_regra50;
    // A peça capturada já está no objeto Movimento, então não precisamos duplicá-la aqui.

    Accumulator acumuladores_salvos[2];
};


/**
 * @class Tabuleiro
 * @brief Representa o estado completo de um jogo de xadrez.
 * @details Esta classe encapsula todas as informações da posição, incluindo
 *          a localização das peças, lado a jogar, direitos de roque e outras
 *          informações de estado, usando bitboards para uma representação eficiente.
 */
class Tabuleiro {
public:
    // --- Construtor e Configuração ---

    /** @brief Construtor padrão que inicializa um tabuleiro limpo. */
    Tabuleiro();

    /**
     * @brief Configura o tabuleiro a partir de uma string FEN (Forsyth-Edwards Notation).
     * @param[in] fen_string A string FEN que descreve a posição.
     */
    bool set_from_fen(const std::string& fen_string);

    // GERA A STRING FEN DA POSIÇÃO ATUAL
    std::string gerar_fen() const;

    // --- Acesso ao Estado (Getters) ---

    /** @brief Retorna a cor do jogador que tem a vez de jogar. */
    Cor get_lado_a_jogar() const;

    /** @brief Retorna os direitos de roque atuais para ambos os jogadores. */
    DireitosRoque get_direitos_roque() const;

    /**
     * @brief Retorna a peça que está em uma determinada casa.
     * @return Retorna `Peca::PecaNula` se a casa estiver vazia.
     */
    Peca get_peca_em(Casa casa) const;

    /** @brief Retorna o bitboard para um tipo de peça e cor específicos. */
    Bitboard get_pecas(Cor cor, TipoPeca tipo_peca) const;

    /** @brief Retorna o bitboard de todas as peças de uma determinada cor. */
    Bitboard get_pecas_por_cor(Cor cor) const;

    /**
     * @brief Retorna a casa alvo para uma captura en passant.
     * @return Retorna `Casa::CasaNula` se não houver possibilidade de en passant.
     */
    Casa get_casa_en_passant() const;

    /** @brief Retorna a chave de Zobrist para a posição atual. */
    Bitboard get_chave_zobrist() const;

    /** @brief Retorna um bitboard com todas as peças no tabuleiro (brancas e pretas). */
    Bitboard get_ocupadas() const;

    /** @brief Retorna a casa onde o rei de uma determinada cor está. */
    Casa get_casa_rei(Cor cor) const;

    /** @brief Retorna o contador de meio-lances para a regra dos 50 lances. */
    u8 get_contador_regra50() const { return contador_regra50; }

    /**
     * @brief Executa um movimento no tabuleiro.
     * @details Atualiza todas as estruturas de dados internas (bitboards, array de posições,
     *          chave Zobrist, etc.) para refletir o novo estado após o lance.
     * @param mov O movimento a ser executado.
     * @return Um objeto EstadoTabuleiro contendo as informações necessárias para desfazer o lance.
     */
    EstadoTabuleiro fazer_movimento(const Movimento& mov);

    /**
     * @brief Desfaz um movimento no tabuleiro.
     * @details Restaura o tabuleiro para o estado em que estava antes do lance,
     *          usando as informações do movimento e do estado salvo.
     * @param mov O mesmo movimento que foi feito.
     * @param estado_antigo O objeto EstadoTabuleiro retornado por fazer_movimento.
     */
    void desfazer_movimento(const Movimento& mov, const EstadoTabuleiro& estado_antigo);

    /**
     * @brief Verifica se uma determinada casa está sendo atacada pela cor especificada.
     * @param casa A casa a ser verificada.
     * @param cor_atacante A cor das peças que podem estar atacando.
     * @return true se a casa estiver sob ataque, false caso contrário.
     */ 

     /**
      * @brief (SOBRECARGA) Verifica se uma casa está sendo atacada na posição ATUAL.
      * @details Esta é uma função de conveniência que chama a versão principal
      *          com a ocupação atual do tabuleiro.
      */
    bool casa_esta_atacada(Casa casa, Cor cor_atacante) const;

    /**
     * @brief (FUNÇÃO MESTRE) Verifica se uma casa está atacada, dada uma OCUPAÇÃO específica.
     * @details Essencial para simular movimentos, como os do rei, para detectar
     *          xeques descobertos sem fazer/desfazer um movimento completo.
     * @param casa A casa a ser verificada.
     * @param cor_atacante A cor das peças que podem estar atacando.
     * @param ocupadas O bitboard de ocupação a ser usado para calcular ataques de peças deslizantes.
     * @return true se a casa estiver sob ataque, false caso contrário.
     */
    bool casa_esta_atacada(Casa casa, Cor cor_atacante, Bitboard ocupadas) const;

    /** @brief Obtém um bitboard com todas as peças que atacam uma determinada casa.
     * @param casa A casa a ser verificada.
     * @param cor_atacante A cor das peças que podem estar atacando.
     * @return Um bitboard contendo a posição de todas as peças de `cor_atacante` que atacam `casa`.
     */
    Bitboard get_atacantes_de(Casa casa, Cor cor_atacante) const;

    /**
     * @brief (SOBRECARGA) Obtém um bitboard com todas as peças que atacam uma determinada casa, dada uma OCUPAÇÃO específica.
     * @details Essencial para funções como SEE, que simulam capturas sem fazer/desfazer movimentos.
     * @param casa A casa a ser verificada.
     * @param cor_atacante A cor das peças que podem estar atacando.
     * @param ocupadas O bitboard de ocupação a ser usado para calcular ataques de peças deslizantes.
     * @return Um bitboard contendo a posição de todas as peças de `cor_atacante` que atacam `casa`.
     */
    Bitboard get_atacantes_de(Casa casa, Cor cor_atacante, Bitboard ocupadas) const;

    /**
     * @brief Executa um "Lance Nulo" (Passa a vez).
     * @details Usado na heurística de Null Move Pruning. Muda o lado, zera EP, atualiza hash.
     */
    void fazer_lance_nulo(EstadoTabuleiro& st);

    /**
     * @brief Desfaz o Lance Nulo.
     */
    void desfazer_lance_nulo(const EstadoTabuleiro& st);

    /**
     * @brief Verifica se o lado possui peças maiores (Cavalo, Bispo, Torre, Dama).
     * @details Vital para evitar Null Move em finais de peões (Zugzwang).
     */
    bool tem_pecas_nao_peao(Cor cor) const;

    int avaliar_nnue() const;

    int avaliar_nnue_escalar_debug(int& out_max_acc) const;

    bool tem_material_insuficiente() const;

#ifndef NDEBUG
    void validar_tabuleiro(const std::string& contexto, const Movimento* mov = nullptr) const;
#endif

private:
    // --- Membros Privados (Estado Interno do Tabuleiro) ---

    /** @brief Reseta o tabuleiro para um estado vazio. */
    void limpar();

    void colocar_peca(Casa casa, Peca peca);
    void remover_peca(Casa casa);
    void mover_peca(Casa de, Casa para);

    /** @brief Coloca uma peça em uma casa e atualiza todas as estruturas de dados. */
    void set_peca(Casa casa, Peca peca);

    // Posição de cada peça em um array para acesso rápido por casa.
    Peca posicoes[to_u8(Casa::CasaNula)];

    // Bitboards para representação eficiente das peças.
    Bitboard pecas_bb[to_u8(Cor::NUM_CORES)][to_u8(TipoPeca::NUM_TIPOS)];
    Bitboard pecas_por_cor_bb[to_u8(Cor::NUM_CORES)];
    Bitboard todas_pecas_bb;

    // Informações de estado do jogo.
    Cor lado_a_jogar;
    u8 permissoes_roque; // Máscara de bits: K=1, Q=2, k=4, q=8
    Casa casa_en_passant;
    u8 contador_regra50;
    u8 contador_ply;

    // Chave de Zobrist para a posição atual.
    Bitboard chave_zobrist;

    char peca_para_char(Peca p) const;

    // Acumuladores Atuais (Cache da Rede) ---
    Accumulator acumuladores[2]; // [0]=Branco, [1]=Preto

    // Helper para converter tipos do seu motor para o formato da rede
    void atualizar_acumuladores_do_zero();

    void atualizar_acumulador_perspectiva(int perspective);

};

#endif // TABULEIRO_H