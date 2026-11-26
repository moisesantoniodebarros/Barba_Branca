import sys

def head_20(caminho):
    try:
        with open(caminho, 'r', encoding='utf-8', errors='ignore') as f:
            for i in range(20):
                linha = f.readline()
                if not linha:
                    break
                print(f"{i+1:02d}: {linha.rstrip()}")
    except FileNotFoundError:
        print("Arquivo não encontrado.")
    except Exception as e:
        print("Erro:", e)

if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("Uso: python head20.py arquivo.txt")
    else:
        head_20(sys.argv[1])
