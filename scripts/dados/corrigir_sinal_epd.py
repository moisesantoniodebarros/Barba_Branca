import sys
from tqdm import tqdm

def consertar_epd(arquivo_entrada, arquivo_saida):
    print(f"Lendo: {arquivo_entrada}")
    print(f"Gerando: {arquivo_saida}")
    
    total_linhas = 10000000 # Estimativa para a barra de progresso
    
    with open(arquivo_entrada, "r", encoding="utf-8") as f_in, \
         open(arquivo_saida, "w", encoding="utf-8") as f_out:
        
        for linha in tqdm(f_in, total=total_linhas, desc="Corrigindo sinais"):
            if not linha.strip():
                continue
            
            try:
                # O formato é: <FEN> ; eval <score> ;
                partes = linha.split(";")
                fen = partes[0].strip()
                eval_part = partes[1].strip() # Ex: "eval 719"
                
                # Descobre de quem é a vez pela FEN (segundo campo)
                # FEN exemplo: rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1
                campos_fen = fen.split()
                vez_de_quem = campos_fen[1] # 'w' ou 'b'
                
                # Extrai o score numérico
                score_str = eval_part.split()[1]
                score = int(score_str)
                
                # LÓGICA DE CORREÇÃO:
                # Se a vez é das PRETAS ('b'), o Stockfish disse +719 (white side).
                # Para o modo STM, isso deve ser -719 (ruim para quem joga).
                if vez_de_quem == 'b':
                    score = -score
                
                # Escreve a linha corrigida
                f_out.write(f"{fen} ; eval {score} ;\n")
                
            except Exception as e:
                continue

if __name__ == "__main__":
    # Ajuste os nomes dos arquivos aqui
    entrada = "dataset_skip177231_distil_5M_stm_errado.epd"
    saida = "dataset_skip177231_distil_5M_stm.epd"
    consertar_epd(entrada, saida)