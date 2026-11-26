import argparse
import os
from tqdm import tqdm

def main():
    parser = argparse.ArgumentParser(description="Divide um dataset EPD em N partes iguais.")
    parser.add_argument("--input", required=True, help="Arquivo de entrada (.epd)")
    parser.add_argument("--partes", type=int, required=True, help="Número de partes para dividir")
    args = parser.parse_args()

    input_file = args.input
    num_partes = args.partes

    if not os.path.exists(input_file):
        print(f"Erro: Arquivo {input_file} não encontrado.")
        return

    # 1. Contar linhas totais para a barra de progresso (opcional, mas recomendado)
    print("Contando linhas totais (isso pode demorar um pouco)...")
    total_linhas = sum(1 for _ in open(input_file, 'r', encoding='utf-8', errors='ignore'))
    print(f"Total de linhas encontradas: {total_linhas}")

    # 2. Calcular quantas linhas cada arquivo deve ter
    linhas_por_parte = (total_linhas // num_partes)
    
    # 3. Processar a divisão
    base_name = os.path.splitext(input_file)[0]
    
    with open(input_file, 'r', encoding='utf-8', errors='ignore') as f_in:
        for i in range(num_partes):
            nome_saida = f"{base_name}_parte_{i+1}.epd"
            print(f"Criando parte {i+1}/{num_partes}: {nome_saida}")
            
            with open(nome_saida, 'w', encoding='utf-8') as f_out:
                for _ in tqdm(range(linhas_por_parte), total=linhas_por_parte, desc=f"Escrevendo {nome_saida}"):
                    linha = f_in.readline()
                    if not linha:
                        break
                    f_out.write(linha)
            
            # Se já lemos todas as linhas, paramos o loop externo
            if f_in.tell() == os.path.getsize(input_file):
                break

    print("\nDivisão concluída com sucesso!")

if __name__ == "__main__":
    main()