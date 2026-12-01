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
Fase 3 — Auditoria Completa da Opção A: Busca, Gerador, Tempo e UCI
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

/*
* ----------------------------------------------------------------------------------------
*                       Comandos pra jogar no Lisschess
* ----------------------------------------------------------------------------------------
* 
*   cd C:\Projetos\lichess-bot
    .\.venv\Scripts\Activate.ps1
    python lichess-bot.py -v
* 
* 
*/