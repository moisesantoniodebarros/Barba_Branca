import struct
import random

# Nome do arquivo que a engine carrega
FILENAME = "minharede.nnue"

# Arquitetura (tem que bater com o Nnue.h)
INPUT_SIZE = 768
HIDDEN_SIZE = 256

def criar_rede_caotica():
    print(f"Gerando rede EXTREMAMENTE CAOTICA em '{FILENAME}'...")
    
    with open(FILENAME, "wb") as f:
        # Nota: Usamos 'h' (short / int16) que vai de -32768 a 32767.
        
        # 1. Bias da Camada Oculta
        # Gera viéses aleatórios fortes
        for _ in range(HIDDEN_SIZE):
            val = random.randint(-1000, 1000)
            f.write(struct.pack('<h', val))
            
        # 2. Pesos da Entrada -> Oculta (768 * 256 valores)
        # Amplitude GIGANTE (-5000 a 5000). 
        # Isso fará o motor "alucinar" que certas casas valem 50 Damas.
        print("Gerando pesos de entrada...")
        for _ in range(INPUT_SIZE * HIDDEN_SIZE):
            val = random.randint(-5000, 5000)
            f.write(struct.pack('<h', val))
            
        # 3. Pesos da Oculta -> Saída (256 * 2 valores)
        # Também extremos para amplificar a loucura
        print("Gerando pesos de saída...")
        for _ in range(HIDDEN_SIZE * 2):
            val = random.randint(-5000, 5000)
            f.write(struct.pack('<h', val))
            
        # 4. Bias da Saída
        val = random.randint(-500, 500)
        f.write(struct.pack('<h', val))

    print("------------------------------------------------")
    print("SUCESSO! Arquivo gerado.")
    print("Agora seu motor deve jogar lances completamente malucos.")
    print("------------------------------------------------")

if __name__ == "__main__":
    criar_rede_caotica()