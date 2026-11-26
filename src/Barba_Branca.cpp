// src/Barba_Branca.cpp
/*
* Ficha Técnica da Rede Barba_Branca
* Arquitetura: HalfKP (49.152 entradas → → 256 neurônios na camada oculta → → 1 saída).
* Mapeamento de Peças: P=0, N=1, B=2, R=3, Q=4, K=5.
* Estado da Busca: Alpha-Beta com AVX2, operando em D14 estável com ~1.2M NPS.
* Perspectiva: STM (Side To Move).
* kscale = 150
* 
* Considerando todos os teste e jogos reais a versão "barba_branca_Vcolab3.0.5.nnue" foi a melhor
* Deixa o motor muito agressivo e tático, quando no final fica superior procura logo a linha de mate, não empata como as outras vesões.
* Crítica: Não joga bem em partidas de 1 minutos sem acréscimo
* 
* "Vcolab3.1.6": Esta versão não encontrou a linha de mate mas ganhou fácil a partida de 1 minuto
* 
* "Vcolab3.3.1": Esta versão joga bem a abertura e muito bem o final. Encontra mate de cavalo e bispo. kscale = 90
*/

/*
* Mudei a rede a partir de Vcolab3.4
* 
* Arquitetura da Rede (Vcolab 3.4.2)
* Tipo de Camada: HalfKP (King-Piece). A rede avalia o tabuleiro através de dois acumuladores, um para cada perspectiva do Rei.
* Tamanho da Entrada (kInputSize): 49.152 índices.
* Cálculo: 64 casas do Rei × 768 combinações (2 cores × 6 tipos de peças × 64 casas).
* Camada Oculta (kHiddenSize): 1.024 neurônios.
* Esta é a grande mudança da série 3.4 (antes era 256). É o que permite ao motor entender o "salto" entre material e mate.
* Função de Ativação: CReLU (Clipped ReLU).
* Range: 0 a 637 no C++ (equivalente ao clamp de 0.0 a 2.5 no Python).
* Quantização (Bias e Pesos):
    - kQA: 255
    - kQB: 64
* Fator de Escala Final (kScale): 100.
* Isso torna a relação centipawn 1:1 (1.0 no PyTorch = 100 cp no motor).
* Camada de Saída: 2.048 pesos (2 × 1.024) + 1 bias.
* Identificação (Header): kMagic = 0x77332211.


* Reiniciei as versões de 1024 neurônios com Vcolab0.0.0
* 
* Fiz dezenas de redes até que a versão "Vcolab0.0.27" ganhou, de formar brilhante jogando de Brancas, do Dragon 4.6 em uma partida de 3 minutos sem acrescimos
* Testei também:
* - final ganho de Rei, Cavalo, Bispo e Peão contra Peão e Rei, mas não conseguiu ganhar, ficou em empate por repetição.
* - Partida de 1 minuto contra o Dragon 4.6, ficou melhor mas não conseguiu ganhar, empate por repetição.
* - Anotação da partida: e2e4 d7d5 2. e4d5 g8f6 3. g1f3 d8d5 4. b1c3 d5e6 5. f1e2 b8c6 6. d2d4 e6f5 7. e1g1 c6b4 8. a2a3 b4d5 9. c3d5 f5d5 10. c2c4 d5d6 11. f1e1 c8f5 12. f3e5 f6d7 13. c4c5 d6f6 14. c1f4 a8d8 15. b2b4 c7c6 16. d1a4 a7a6 17. a1d1 e7e6 18. e2a6 b7a6 19. d4d5 f5c2 20. a4c2 c6d5 21. c5c6 d7e5 22. f4e5 f6e7 23. c6c7 d8c8 24. d1d5 f7f6 25. c2c6 e8f7 26. d5d7 f6e5 27. e1e5 f7g6 28. e5e6 g6f7 29. e6e7 f8e7 30. c6c4 f7f6 31. c4h4 g7g5 32. h4d4 f6f7 33. d4d5 f7f6 34. d5c6 f6f7 35. c6c4 f7f6 36. c4c3 f6e6 37. c3h3 e6f6 38. h3f3 f6e6 39. f3d5 e6f6 40. d5c6 f6f7 41. c6c4 f7f6 42. c4c3 f6e6 43. c3h3 e6f6 44. h3f3 f6e6 45. f3d5 e6f6
* - Partida de 1 minuto de Pretas contra o Dragon 4.6, ganhou com lances brilhantes
* - Anotação da partida: 1. e2e4 d7d5 2. e4d5 c7c6 3. d5c6 b8c6 4. g1f3 g8f6 5. f1b5 c8d7 6. d2d4 e7e6 7. b1c3 a7a6 8. b5e2 d8c7 9. c1g5 f8b4 10. e1g1 b4e7 11. d4d5 c6b4 12. d5e6 d7e6 13. f3d4 e8c8 14. d4e6 f7e6 15. d1c1 c8b8 16. f1e1 h7h6 17. g5d2 e7d6 18. g2g3 d6c5 19. e2f3 e6e5 20. a2a3 b4c6 21. b2b4 c6d4 22. f3g2 c5a7 23. e1e5 f6g4 24. e5e1 g7g5 25. e1f1 h8f8 26. g2e4 g4f2 27. f1f2 d4c2 28. e4c2 d8d2 29. c1d2 f8f2 30. d2f2 c7c3 31. a1f1 c3c2 32. f2a7 b8a7 33. f1f3 c2d1 34. g1f2 g5g4 35. f3e3 d1d2 36. e3e2 d2d4 37. f2g2 d4d5 38. g2g1 d5f3 39. e2f2 f3a3 40. f2f4 a3c1 41. g1f2 c1d2 42. f2g1 h6h5 43. f4f6 d2b4 44. f6f4 b4c5 45. g1g2 c5d5 46. g2g1 a6a5 47. g1f2 d5d2 48. f2g1 h5h4 49. f4f1 d2d4 50. g1h1 h4h3 51. f1e1 d4d5 52. e1e4 d5d1 53. e4e1 d1e1
* Resumo: A rede Vcolab0.0.4 mostrou-se eficaz em partidas rápidas e finais táticos, mas ainda enfrenta desafios em finais técnicos complexos.
* 
* Versão Atual: Vcolab0.0.28
* Partida de 1 minuto de Pretas contra o Dragon 4.6, ganhou com lances brilhantes
* Anotação da partida: 1. e2e4 c7c5 2. g1f3 b8c6 3. b1c3 g7g6 4. d2d4 c5d4 5. f3d4 f8g7 6. c1e3 g8f6 7. d4c6 b7c6 8. e4e5 f6d5 9. c3d5 c6d5 10. d1d5 a8b8 11. e3d4 e8g8 12. a1d1 c8b7 13. d5c5 d7d6 14. c5a7 d6e5 15. d4e5 g7e5 16. d1d8 f8d8 17. c2c3 b7d5 18. a7e3 e5c7 19. b2b3 c7b6 20. e3c1 b8a8 21. c1b2 h7h5 22. f2f3 h5h4 23. c3c4 d5b7 24. b3b4 b6d4 25. b2b3 d4e5 26. c4c5 b7d5 27. b3e3 e5b2 28. b4b5 a8a2 29. e3d2 e7e5 30. f1e2 b2d4 31. d2g5 d8b8 32. g5g4 a2a1 33. e2d1 d5c4 34. g4e4 b8b5 35. e1d2 b5b2 36. e4c2 b2c2 37. d2c2 a1a2 38. c2b1 a2b2 39. b1c1 b2g2 40. d1c2 d4c5 41. h2h3 c5e3 42. c1b1 g2f2 43. h1d1 f2f3 44. d1d8 g8g7 45. c2e4 f3h3 46. d8c8 c4e6 47. c8b8 e3f4 48. b8b4 h3e3 49. b1c2 h4h3 50. c2b2 h3h2 51. e4h1 e3e2 52. b2c3 e2e1 53. h1a8 e1e3 54. c3b2 e5e4 55. a8e4 e3e4 56. b4e4 h2h1q 57. e4f4 h1h2 58. b2c3 h2f4 59. c3d3 e6b3 60. d3c3 f4c4 61. c3b2 c4b4 62. b2c1 b4c3 63. c1b1 c3c2 64. b1a1 c2a2
* Partida de 1 minuto de Brancas contra o Dragon 4.6, ganhou com lances brilhantes
* Anotação da partida: 1. b1c3 e7e5 2. g1f3 b8c6 3. e2e4 f8c5 4. f3e5 c5f2 5. e1f2 c6e5 6. d2d4 d8h4 7. g2g3 h4f6 8. c1f4 e5g4 9. d1g4 f6d4 10. f4e3 d4f6 11. g4f3 c7c6 12. e4e5 f6e5 13. a1e1 g8e7 14. f1c4 e8g8 15. c4d3 d7d6 16. e3b6 a7b6 17. e1e5 d6e5 18. f3e3 e7d5 19. c3d5 c6d5 20. e3e5 a8a2 21. e5d5 c8e6 22. d5d4 f8c8 23. h1e1 a2a8 24. d4b6 e6d5 25. b6e3 c8d8 26. h2h4 a8c8 27. e3f4 c8c6 28. e1e5 c6f6 29. e5f5 f6d6 30. g3g4 b7b6 31. f2e2 d5e6 32. f5e5 f7f6 33. e5e3 h7h6 34. g4g5 f6g5 35. h4g5 h6h5 36. e2d2 d6d4 37. e3e4 d4e4 38. f4e4 e6g4 39. g5g6 g8h8 40. e4b7 b6b5 41. b7b5 h8g8 42. b5c4 g8h8 43. c4f4 d8a8 44. b2b4 g4e6 45. b4b5 a8e8 46. b5b6 e6d5 47. f4f5 e8d8 48. f5h5 h8g8 49. h5h7 g8f8 50. h7h8 d5g8 51. b6b7 f8e7 52. h8h4 e7e8 53. h4d8 e8d8 54. b7b8q d8e7 55. b8g8 e7d7 56. g8g7 d7d6 57. g7d4 d6c7 58. d4c5 c7b7 59. d3e4 b7a6 60. c5c7 a6b5 61. e4d3 b5b4 62. c7c4 b4a3 63. c4b3
* Continua com o mesmo problema: final ganho de Rei, Cavalo, Bispo e Peão contra Peão e Rei, mas não conseguiu ganhar, ficou em empate por repetição.

* 
* "Vcolab0.0.42" é as melhor rede testada até 20/10/2026"
* Realizei dezenas de testes e jogos reais, e estas versões foram as melhores, jogando de forma equilibrada em todas as fases das partidas.
*
*
* Versão Atual: Vcolab0.0.43
* Criada a partir de Vcolab0.0.42, treinada com dataset349653_10_65_25_5M_stm e dataset704314_10_65_25_5M_stm
* A partir desta rede testei um match de 100 partidas contra o Rufian ==> V=22, D=74, E=4
* 
* 
* Versão Atual: Vcolab0.0.5.2.1
* Criada a partir de Vcolab0.0.43, treinada com dataset349653_10_65_25_5M_stm, dataset704314_10_65_25_5M_stm, 
* dataset1104346_10_65_25_5M_stm e dataset_mestre_25.5M. Lr 0,00008, batch 16384 e épocas 2 
* Match de 100 partidas contra o Rufian ==> V=27, D=55, E=18
* 
* 
* 
* 
* 
* Versão Atual: "Vcolab2.1.10"
* Melhor rede testada em 31/10/2026, com desempenho superior em partidas rápidas e finais táticos.
* 
* 
* //"fase2_finais"=>1382;//"do_zero_v23"=>1414;//"Vcolab0.0.5.2.1"=>1482;//"Vcolab0.0.43"=>1611;//"Vcolab0.0.42"=>1652; É a melhor rede testada em 20/10/2026"
        ////"v6_fac";É a melhor rede testada em 23/11/2026


  ----------------------------------------------------------------------------------------  
                    Linha do Tempo de Desenvolvimento — BarbaBranca
  ----------------------------------------------------------------------------------------
Fase 0 — Primeiras Redes & Transição para 1024 Neurônios (histórico em Barba_Branca.cpp)
•	Série Vcolab3.x (HalfKP 49.152 → 256 → 1):
o	3.0.5: muito tática e agressiva, boa em finais procurando mate, mas fraca em partidas de 1 min sem acréscimo.
o	3.1.6 e 3.3.1 (kScale = 90): melhora em aberturas e finais técnicos (encontrava mate de Bispo e Cavalo).
•	Série Vcolab3.4.x → Vcolab0.0.x (HalfKP 49.152 → 1024 CReLU, kQA = 255, kQB = 64, kScale = 100):
o	0.0.27 / 0.0.28: vitórias táticas sobre o Dragon 4.6, mas ainda empatando finais ganhos por repetição.
o	0.0.42 (20/10/2026) → 0.0.43 (22–74–4 vs Ruffian 1.0.5) → 0.0.5.2.1 (27–55–18 vs Ruffian 1.0.5) → 2.1.10 (31/10/2026).
________________________________________
Fase 1 — Auditoria de Integridade & Correção do Pipeline de Dados/Treino (Resumo Chat 1)
•	Bateria de Testes de Integridade no C++:
o	Teste 1 (Espelhamento): DIFF = 0 cp nas 8 posições — indexação STM/NSTM e sq ^ 56 validadas.
o	Teste 2A (AVX2 vs Escalar int64_t): DIFF = 0 cp, MaxAbsAcc seguro (~2069–6610, zero overflow).
o	Teste 2B (Python FLOAT vs C++ AVX2): descoberto bug no export_nnue() antigo (.astype(np.int16) truncava sem np.round(), gerando perda de 16%–24% nos scores).
o	Teste 3 (Incremental vs Refresh em Debug): passou em Kiwipete (depth 5), mas revelou alerta em uma FEN que começava em xeque: lance ilegal (d5c6) executado seguido de captura do rei (h2g1q).
•	Reconstrução do Dataset e Treino (barba_branca_v6_fac.nnue):
o	Diagnosticado o overfitting dos 50,3M parâmetros sem compartilhamento entre casas do rei (+1N > +1R) e o bug de converter_para_binario_v2.py que apagava 100% das posições eval == 0 e cortava sem shuffle global.
o	juntar_finais_seguro.py: unificou dataset_unificado.epd + amostra de dataset_Finais_6.5M.epd → dataset_completo.epd (33.344.260 posições).
o	converter_para_binario_v4.py: preservou 1.717.302 zeros, balanceou e fez shuffle global em disco (memmap) → /content/dataset_completo_v4.bin (29.260.248 posições).
o	treinar_colab_barba_branca_v6.py: adicionou Feature Factorizer (ft_global 768 + ft 49.152), Loss Híbrida (0.85 * WDL_MSE + 0.15 * SmoothL1) e np.round na exportação.
o	Resultados da v6_fac: MAE no validador (501k pos) caiu de 113 cp → 98,05 cp; benchmark interno caiu de ~1400 → 913 (zero sinais invertidos).
•	Matches contra Ruffian 1.0.5 (10+0.1, 300 partidas):
o	Base antiga: ~10% (-250 a -300 Elo).
o	v6_fac (ainda com ruffian.bok ativo): 95 - 162 - 43 (38,8%, -78,9 Elo).
o	v6_fac (sem ruffian.bok, match justo): 118 - 141 - 41 (46,2%, -26,7 ± 36,7 Elo — empate técnico).
•	Gargalo medido: BarbaBranca em ~276–325 kNPS vs ~2,0–2,16 MNPS do Ruffian.
________________________________________
Fase 2 — Otimização da NNUE na Stack, Refatoração da Busca e Salto de +275 Elo (Chat 2 — input_file_0.txt)
•	Zero alocações no heap na atualização incremental (Nnue.h, nnue.cpp, Tabuleiro.cpp):
o	Adicionado DirtyPiece() = default; e sobrecargas por ponteiro (const DirtyPiece*).
o	fazer_movimento() e atualizar_acumuladores_do_zero() passaram a usar arrays fixos na stack (DirtyPiece[4] / [32]), mantendo as sobrecargas std::vector para o Teste 3 em Debug.
•	Melhorias iniciais em Busca.cpp: implementação de SEE_Local::calcular, lance_da_xeque via bitboards (sem fazer/desfazer) e extrair_pv_da_tt.
•	Salto de Elo: o BarbaBranca superou o Ruffian 1.0.5 por +275 Elo (entrando na faixa dos ~2940–2980 Elo).
•	Transição de Sparring:
o	Tentativa com Rybka 2.3.2a mp x64 (Max CPUs=1), que abria no terminal mas falhava via pipe no cutechess-cli.
o	Escolha do Spike 1.4 (~2950 CCRL, com CPUs=1, OwnBook=false, Hash=64 e filtro de warnings nm no PV) para rodar match de 100 partidas (com alternativa do Stockfish limitado em 2950+ Elo).
________________________________________
Fase 3 — Auditoria Completa da Opção A: Busca, Gerador, Tempo e UCI (Chat Atual)
•	Auditoria de 14 arquivos-fonte e validação em Python das tabelas pré-calculadas (ataques_peao_bb, ataques_cavalo_bb), tamanhos das Magic Bitboards (5248 e 102400) e algoritmo do SEE_Local.
•	7 bugs / gargalos críticos encontrados e corrigidos:
1.	UCI.cpp: removida a limpeza da TT (64 MB) e da history_moves que ocorria antes de todo lance em position startpos ...; adicionada sincronização de thread antes de alterar historico.
2.	GeradorMovimentos.cpp: corrigido o bug do En Passant em xeque que não filtrava por mask_alvo (causa exata do d5c6 → h2g1q no Teste 3); adicionadas promoções silenciosas a Dama na quiesce() e removido o loop desnecessário que zerava mascara_cravada[64] em todo nó.
3.	Busca.cpp (MovePicker + SEE_Local): integrado SEE_Local no MovePicker da busca principal (capturas boas sobem acima dos Killers; SEE < 0 caem abaixo do Histórico), corrigido SEE_Local para En Passant e promoções, e eliminada a duplicação de arrays no MovePicker.
4.	Busca.cpp (is_draw e CONTEMPT): corrigida a paridade em is_draw() para detectar repetições contra o histórico da partida em plies pares; substituído CONTEMPT = 1 fixo por 0 (evita inversão de sinal entre plies).
5.	UCI.cpp + Busca.h/.cpp (Tempo Soft/Hard): implementados Soft Limit (60% entre profundidades, com folga em instabilidade) e Hard Limit (180% respeitando margem de segurança) usando 3/4 do incremento.
6.	Busca.cpp (Stack Windows + Poda/LMR): trocado EstadoTabuleiro estados[] (266–532 KB na stack) por Tabuleiro tmp = tab; em extrair_pv_da_tt; adicionado allow_null (anti-duplo NMP), cut_node + proteção de xeques/killers na LMR, IIR, restrição de TT cutoff/cópia de PV a nós corretos e ajuste de RFP/Futility/LMP.
7.	Barba_Branca.cpp, ataques.cpp, Tabuleiro.cpp e UCI.cpp: testes de startup movidos para --test (boot instantâneo na GUI/cutechess-cli), logs do Ataques::init() padronizados com info string, campos 5/6 opcionais em set_from_fen(), e cmd_perft implementado no UCI.cpp.
•	Status atual: códigos de todos os arquivos corrigidos da Opção A já entregues (ataques.cpp, Tabuleiro.cpp, GeradorMovimentos.cpp, Busca.h, Busca.cpp, UCI.cpp e Barba_Branca.cpp), prontos para compilar, rodar os perfts de validação, medir o novo NPS e testar contra o Spike 1.4 / Stockfish!


*/

// src/Barba_Branca.cpp

#include "UCI.h"
#include "ataques.h"
#include "Zobrist.h"
#include "bit_tabl.h"
#include "bit_utils.h"
#include "Pesos.h"
#include "AvaliacaoPeoes.h"
#include "tipos.h"
#include "Nnue.h"
#include "Avaliacao.h"

#include <windows.h>
#include <clocale>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <cctype>
#include <filesystem>

namespace fs = std::filesystem;

// Descobre em qual pasta o .exe está rodando
std::string obter_diretorio_do_executavel() {
    char buffer[MAX_PATH];
    GetModuleFileNameA(NULL, buffer, MAX_PATH);
    std::string caminho_completo(buffer);

    size_t ultima_barra = caminho_completo.find_last_of("\\/");
    if (ultima_barra != std::string::npos) {
        return caminho_completo.substr(0, ultima_barra + 1);
    }
    return "";
}

// Procura "Melhores_Redes" subindo a partir da pasta do .exe (até 5 níveis)
std::string encontrar_pasta_redes(const std::string& pasta_inicial) {
    fs::path p(pasta_inicial);
    for (int i = 0; i < 5; ++i) {
        fs::path candidato = p / "Melhores_Redes";
        if (fs::exists(candidato) && fs::is_directory(candidato)) {
            return candidato.string();
        }
        if (!p.has_parent_path() || p.parent_path() == p) break;
        p = p.parent_path();
    }
    return "";
}

// Espelha qualquer FEN verticalmente e inverte cores/turno/roque/en-passant
std::string espelhar_fen(const std::string& fen) {
    std::istringstream iss(fen);
    std::string board, stm, castling, ep, halfmove = "0", fullmove = "1";
    iss >> board >> stm >> castling >> ep;
    if (iss >> halfmove) iss >> fullmove;

    std::vector<std::string> ranks;
    std::stringstream ss(board);
    std::string rank;
    while (std::getline(ss, rank, '/')) {
        ranks.push_back(rank);
    }

    std::string novo_board;
    for (int i = static_cast<int>(ranks.size()) - 1; i >= 0; --i) {
        for (char c : ranks[i]) {
            if (std::isupper(static_cast<unsigned char>(c))) {
                novo_board += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            else if (std::islower(static_cast<unsigned char>(c))) {
                novo_board += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            else {
                novo_board += c;
            }
        }
        if (i > 0) novo_board += '/';
    }

    std::string novo_stm = (stm == "w") ? "b" : "w";

    std::string novo_castling;
    if (castling == "-") {
        novo_castling = "-";
    }
    else {
        if (castling.find('k') != std::string::npos) novo_castling += 'K';
        if (castling.find('q') != std::string::npos) novo_castling += 'Q';
        if (castling.find('K') != std::string::npos) novo_castling += 'k';
        if (castling.find('Q') != std::string::npos) novo_castling += 'q';
        if (novo_castling.empty()) novo_castling = "-";
    }

    std::string novo_ep = "-";
    if (ep != "-" && ep.size() == 2) {
        novo_ep = ep;
        novo_ep[1] = static_cast<char>(('9' - ep[1]) + '0');
    }

    return novo_board + " " + novo_stm + " " + novo_castling + " " + novo_ep + " " + halfmove + " " + fullmove;
}

void testar_espelhamento_nnue() {
    struct CasoTeste {
        const char* nome;
        const char* fen;
    };

    CasoTeste casos[] = {
        {"1. Inicial (STM/NSTM)",    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"2. Meio-jogo Assimetrico", "r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQ1RK1 b kq - 5 5"},
        {"3. Kiwipete (Roques)",     "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"},
        {"4. Final Reis Assimetric", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"},
        {"5. Simetrico Pretas",      "r2q1rk1/1pp2ppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP2PPP/R2Q1RK1 w - - 0 10"},
        {"6. Final En Passant",      "3r2k1/p4ppp/1p6/3pP3/8/1P4P1/P4P1P/3R2K1 w - d6 0 25"},
        {"7. Desequilibrio Dama",    "r1b1k2r/pp1n1ppp/2p1pn2/q2p4/1b1P4/2NBPN2/PPQ2PPP/R1B1K2R w KQkq - 2 8"},
        {"8. Peao Prestes Promover", "4k3/P7/8/8/8/8/7p/4K3 w - - 0 1"}
    };

    int DifTotal = 0;
    int falhas = 0;

    std::cout << "info string === TESTE 1: ESPELHAMENTO BRANCAS vs PRETAS ===\n";

    Tabuleiro tab;
    for (const auto& c : casos) {
        std::string fen_orig = c.fen;
        std::string fen_mirr = espelhar_fen(fen_orig);

        tab.set_from_fen(fen_orig);
        int score_orig = tab.avaliar_nnue();

        tab.set_from_fen(fen_mirr);
        int score_mirr = tab.avaliar_nnue();

        int diff = std::abs(score_orig - score_mirr);
        DifTotal += diff;
        if (diff != 0) falhas++;

        std::cout << "info string " << c.nome
            << " | ORIG=" << score_orig << " cp"
            << " | MIRR=" << score_mirr << " cp"
            << " | DIFF=" << diff << " cp"
            << (diff == 0 ? " [OK]" : " [FALHA]") << "\n";
    }

    std::cout << "info string === RESUMO TESTE 1: Falhas=" << falhas
        << " | DifTotal=" << DifTotal << " cp ===\n\n";
}

void testar_escala_material_nnue() {
    struct Caso { const char* nome; const char* fen; };
    Caso casos[] = {
        {"0. Igual (Startpos)", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"1. +1 Peao (b7)",     "rnbqkbnr/p1pppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"2. +1 Cavalo (b8)",   "r1bqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"3. +1 Torre (a8)",    "1nbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQk - 0 1"},
        {"4. +1 Dama (d8)",     "rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"}
    };

    std::cout << "info string === TESTE 2 (PRELIMINAR): ESCALA MATERIAL ===\n";
    Tabuleiro tab;
    for (const auto& c : casos) {
        tab.set_from_fen(c.fen);
        int score = tab.avaliar_nnue();
        std::cout << "info string " << c.nome << " | score=" << score << " cp\n";
    }
    std::cout << "\n";
}

void testar_avx2_vs_escalar() {
    const char* fens[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "rnbqkbnr/p1pppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r1bqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "1nbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQk - 0 1",
        "rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
    };

    std::cout << "info string === TESTE 2A: AVX2 vs ESCALAR ===\n";

    Tabuleiro tab;
    for (int i = 0; i < 6; ++i) {
        tab.set_from_fen(fens[i]);
        int avx = tab.avaliar_nnue();
        int max_acc = 0;
        int esc = tab.avaliar_nnue_escalar_debug(max_acc);

        std::cout << "info string Pos " << i
            << " | AVX2=" << avx
            << " | ESC=" << esc
            << " | DIFF=" << (avx - esc)
            << " | MaxAbsAcc=" << max_acc << "\n";
    }
    std::cout << "\n";
}

void rodar_bateria_testes_nnue(const std::string& versao) {
    testar_espelhamento_nnue();
    testar_escala_material_nnue();
    testar_avx2_vs_escalar();

    Tabuleiro tab;
    tab.set_from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

    std::cout << "info string Rede: " << versao << "\n";

    int DifTotal = 0;
    int score = tab.avaliar_nnue();
    std::cout << "info string Score Inicial (Startpos): " << score << " cp => eval 13 cp / 23 cp\n";
    DifTotal += std::abs(score - 23);

    struct BenchPos { const char* fen; int alvo; };
    BenchPos bench[] = {
        {"4n1k1/1b2qp2/1p2p2p/1Q6/2P5/P5BP/1P3PP1/7K b - - 0 29", 170},
        {"8/Pb6/5k2/1PB1pp1K/8/5P1P/6n1/8 b - - 0 53", 70},
        {"8/P7/5k1K/1PB1pp2/8/5b1P/6n1/8 b - - 1 54", 188},
        {"r1bqkb1r/pp3p1p/2n2p2/3Q4/8/6P1/PP2PPBP/RN2K1NR b - - 0 9", 1},
        {"r1b1kb1r/1p3p1p/1p3p2/8/8/2N3P1/PPnKPPBP/R5NR b - - 3 13", -90},
        {"4k2r/1B3p1p/1p3p2/5b2/3r4/2N1K1P1/PP3P1P/R7 b - - 1 20", 60},
        {"7r/4kp1p/1p3p2/8/8/2N3P1/PP3P1P/3K4 b - - 2 26", 200},
        {"r3nrk1/pppqbpp1/3p3p/4P3/3Q1B2/2N5/PPP2PPP/R2R2K1 w - - 0 13", 104},
        {"2rbnrk1/pQp2pp1/4q2p/3Np3/5B2/3R4/PPP2PPP/R5K1 w - - 1 17", 107},
        {"2Q1nrk1/p4pp1/1bp1N2p/8/8/5R2/P3qPPP/5RK1 w - - 4 24", 170},
        {"4n1k1/p4pp1/1bQ4p/4q3/P7/5R2/5PPP/5RK1 w - - 1 27", 622},
        {"r1bq1rk1/pp2b1pp/1np1pp2/4N2Q/2BP4/2PR4/P4PPP/R1B3K1 w - - 0 13", 56},
        {"r1bq1r2/pp2bkpQ/1np1p3/4p3/2BP4/2P4R/P4PPP/R1B3K1 w - - 1 15", 206}
    };

    for (const auto& b : bench) {
        tab.set_from_fen(b.fen);
        score = tab.avaliar_nnue();
        DifTotal += std::abs(score - b.alvo);
        std::cout << "info string " << b.fen << " | " << score << " cp => alvo " << b.alvo << " cp\n";
    }

    std::cout << "info string Diferenca Total: " << DifTotal << "\n\n";
}

int main(int argc, char* argv[]) {
    setlocale(LC_ALL, ".UTF8");
    SetConsoleOutputCP(CP_UTF8);

    bool rodar_testes = (argc > 1 && std::string(argv[1]) == "--test");

    // Inicializa os subsistemas do motor
    Zobrist::init();
    Ataques::init();
    BitTabl::init();
    AvaliacaoPeoes::inicializar_mascaras();

    std::string pasta_base = obter_diretorio_do_executavel();
    std::string pasta_redes = encontrar_pasta_redes(pasta_base);

    if (pasta_redes.empty()) {
        std::cout << "info string AVISO: pasta Melhores_Redes nao encontrada a partir de "
            << pasta_base << ". Usando avaliacao manual." << std::endl;
        usa_nnue = false;
    }
    else {
        std::string Melhores_Redes = pasta_redes + "/1024_Neuronios/";
        std::string versao = "v6_fac";
        std::string caminho_rede = Melhores_Redes + "barba_branca_" + versao + ".nnue";

        if (NNUE::Load(caminho_rede)) {
            usa_nnue = true;
            std::cout << "info string NNUE Carregado com Sucesso: " << caminho_rede << std::endl;

            if (rodar_testes) {
                rodar_bateria_testes_nnue(versao);
            }
        }
        else {
            usa_nnue = false;
            std::cout << "info string AVISO: Falha ao carregar " << caminho_rede << ". Usando avaliacao manual." << std::endl;
        }
    }

    std::string caminho_pesos = pasta_base + "pesos.txt";
    if (PESOS.carregar_de_arquivo(caminho_pesos)) {
        std::cout << "info string Pesos TXT carregados." << std::endl;
    }

    UCI uci;
    uci.loop();
    return 0;
}