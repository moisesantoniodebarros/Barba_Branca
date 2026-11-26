import torch
import torch.nn as nn
import torch.optim as optim
from torch.utils.data import TensorDataset, DataLoader
import argparse
import struct
import numpy as np
import os
from tqdm import tqdm

# --- CONFIGURAÇÃO NNUE (MANTIDA RIGOROSAMENTE IGUAL) ---
INPUT_SIZE = 49152
HIDDEN_SIZE = 1024  # --- Nova rede => a rede anterior era 256
QA, QB = 255, 64
MAGIC_NUMBER = 0x77332211
PADDING_IDX = 49152 

class FastNet(nn.Module):
    def __init__(self):
        super().__init__()
        self.ft = nn.EmbeddingBag(INPUT_SIZE + 1, HIDDEN_SIZE, mode='sum', padding_idx=PADDING_IDX)
        self.ft_bias = nn.Parameter(torch.zeros(HIDDEN_SIZE))
        self.out = nn.Linear(HIDDEN_SIZE * 2, 1)

    def forward(self, stm, nstm):
        # Ativação Clamp 0.0 a 2.5 (Idêntica à sua rede C++)
        t_stm = torch.clamp(self.ft(stm) + self.ft_bias, 0.0, 2.5)
        t_nstm = torch.clamp(self.ft(nstm) + self.ft_bias, 0.0, 2.5)
        combined = torch.cat([t_stm, t_nstm], dim=1)
        return self.out(combined)

def export_nnue(model, filename):
    """Exporta para o formato binário lido pelo motor C++"""
    model.eval()
    ft_weight = model.ft.weight.data[:-1, :].cpu().numpy()
    w1 = (ft_weight * QA).astype(np.int16)
    b1 = (model.ft_bias.data.cpu().numpy() * QA).astype(np.int16)
    w2 = (model.out.weight.data.cpu().numpy().flatten() * QB).astype(np.int16)
    
    # Cálculo do Bias de saída seguindo sua fórmula original
    b2 = int(max(-32767, min(32767, model.out.bias.data.item() * QA * QB)))
    
    with open(filename, "wb") as f:
        f.write(struct.pack("<I", MAGIC_NUMBER))
        f.write(w1.tobytes())
        f.write(b1.tobytes())
        f.write(w2.tobytes())
        f.write(struct.pack("<h", b2))
    print(f"Arquivo NNUE exportado: {filename}")

def main():
    parser = argparse.ArgumentParser(description="Treinador Barba_Branca NNUE - Versão Colab Binária")
    parser.add_argument("--dataset", required=True, help="Caminho do arquivo .pt binário")
    parser.add_argument("--output", default="barba_branca_v2.nnue")
    parser.add_argument("--epochs", type=int, default=40)
    parser.add_argument("--resume", type=str, default=None)
    parser.add_argument("--batch", type=int, default=16384)
    parser.add_argument("--lr", type=float, default=0.001)
    args = parser.parse_args()

    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"Dispositivo: {device}")

    # 1. Carregamento Ultra-Rápido do Dataset Binário
    print(f"Carregando dataset binário na RAM: {args.dataset}")
    data = torch.load(args.dataset)
    
    # Criamos o TensorDataset com os dados prontos
    # stm e nstm são convertidos para long() apenas na hora do batch para economizar RAM
    train_ds = TensorDataset(data['stm'], data['nstm'], data['targets'])
    
    train_loader = DataLoader(
        train_ds, 
        batch_size=args.batch, 
        shuffle=True, 
        num_workers=0, # Com TensorDataset em GPU, num_workers=0 costuma ser mais rápido
        pin_memory=True
    )

    # 2. Inicialização do Modelo
    model = FastNet().to(device)
    
    if args.resume and os.path.exists(args.resume):
        print(f"Retomando treino de: {args.resume}")
        model.load_state_dict(torch.load(args.resume, map_location=device))

    optimizer = optim.Adam(model.parameters(), lr=args.lr)
    
    # Mantive o Scheduler que você usava na versão "pro" original
    scheduler = optim.lr_scheduler.ReduceLROnPlateau(
        optimizer, mode='min', factor=0.5, patience=1, threshold=0.003, min_lr=1e-5
    )
    
    criterion = nn.L1Loss()
    best_loss = 999.0

    # 3. Loop de Treinamento
    for ep in range(args.epochs):
        model.train()
        sum_loss, count = 0, 0
        current_lr = optimizer.param_groups[0]['lr']
        
        pbar = tqdm(train_loader, desc=f"Época {ep+1}/{args.epochs}")
        
        for stm, nstm, y in pbar:
            # Move para GPU e converte índices para Long (necessário para EmbeddingBag)
            stm = stm.to(device, non_blocking=True).long()
            nstm = nstm.to(device, non_blocking=True).long()
            y = y.to(device, non_blocking=True).unsqueeze(1)

            # --- ESCALA TURBO BARBA_BRANCA 3.4 (kScale=100) ---
            # 1. Posições de meio-jogo (até ~9 peões de vantagem):
            #    Mantemos y intacto (Dama ~ 8.0 = 800cp).
            # 2. Posições de Final/Mate (y >= 10.0):
            #    Multiplicamos por 10.0.
            #    O Mate de 20.0 (2.000cp) vira 200.0 (20.000cp).
            #y = torch.where(torch.abs(y) >= 10.0, y * 10.0, y)
            # -------------------------------------------------
            
            optimizer.zero_grad(set_to_none=True)
            output = model(stm, nstm)
            loss = criterion(output, y)
            loss.backward()
            optimizer.step()
            
            sum_loss += loss.item()
            count += 1
        
            # Atualiza a cada 50 batches para não sobrecarregar o console
            if count % 50 == 0:
                running_avg = (sum_loss / count) * 100  # Calcula a média do que já passou
                current_loss = loss.item() * 100       # Perda do batch atual
                pbar.set_postfix_str(f"Média: {running_avg:.2f} cp | Atual: {current_loss:.2f} cp | LR: {current_lr:.2e}")
        
        avg_loss = sum_loss / count
        scheduler.step(avg_loss)
        print(f"Final da Época {ep+1}: Loss Média = {avg_loss*100:.2f} cp")
        
        # Salva checkpoint do PyTorch
        torch.save(model.state_dict(), f"{args.output}.pt")
        
        # Exporta binário NNUE se for a melhor loss
        if avg_loss < best_loss:
            best_loss = avg_loss
            export_nnue(model, args.output)

if __name__ == "__main__":
    main()