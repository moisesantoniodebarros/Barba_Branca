#include <iostream>
#include <vector>
#include <string>

// --- CONFIGURAÇÃO DA ARQUITETURA HALFKP ---
// 64 (Rei) * [ 2 (Cores) * 6 (Tipos) * 64 (Casas) ] = 49.152
constexpr int kInputSize = 49152;

// Mapeamento Fixo: 0=Peao, 1=Cavalo, 2=Bispo, 3=Torre, 4=Dama, 5=Rei
int tipo_peca_para_int(char p) {
    p = tolower(p);
    switch (p) {
    case 'p': return 0;
    case 'n': return 1;
    case 'b': return 2;
    case 'r': return 3;
    case 'q': return 4;
    case 'k': return 5;
    default: return -1;
    }
}

// Lógica de Espelhamento Vertical (A1 <-> A8)
// 0->56, 1->57, ..., 56->0
int mirror_square(int sq) {
    return sq ^ 56;
}

// A FÓRMULA SAGRADA
// Calcula os índices ativos para uma determinada configuração
// k_sq: Casa do Rei (0..63) da perspectiva atual
// p_type: Tipo da peça sendo adicionada (0..5)
// p_color: Cor da peça sendo adicionada (0=Amigo, 1=Inimigo RELATIVO à perspectiva)
// p_sq: Casa da peça (0..63) RELATIVO à perspectiva
int make_index(int k_sq, int p_type, int p_color, int p_sq) {
    // Offset do Rei: Cada casa do rei pula 768 entradas
    int king_offset = k_sq * 768;

    // Offset da Peça: (Cor * 6 * 64) + (Tipo * 64) + Casa
    int piece_offset = (p_color * 384) + (p_type * 64) + p_sq;

    return king_offset + piece_offset;
}

void debug_fen(std::string fen) {
    std::cout << "--- DEBUG C++ (HalfKP) ---" << std::endl;
    std::cout << "FEN: " << fen << std::endl;

    // Parse manual simples da FEN para extrair peças
    int sq = 56; // Começa em A8
    int board[64];
    for (int i = 0; i < 64; i++) board[i] = -1; // Vazio
    int king_w = -1, king_b = -1;

    // 1. Decodificar FEN para Array
    for (char c : fen) {
        if (c == ' ') break;
        if (c == '/') { sq -= 16; continue; }
        if (isdigit(c)) { sq += (c - '0'); continue; }

        int type = tipo_peca_para_int(c);
        int color = isupper(c) ? 0 : 1; // 0=Branco, 1=Preto

        // Salva reis para referência
        if (type == 5) {
            if (color == 0) king_w = sq;
            else king_b = sq;
        }

        // Codifica peça: Cor * 8 + Tipo (apenas para armazenamento temp)
        board[sq] = color * 8 + type;
        sq++;
    }

    std::cout << "Rei Branco em: " << king_w << ", Rei Preto em: " << king_b << std::endl;

    // 2. Gerar Índices para Perspectiva BRANCA (King White)
    std::cout << "\n[Indices Perspectiva BRANCA (Rei em " << king_w << ")]" << std::endl;
    for (int i = 0; i < 64; ++i) {
        if (board[i] == -1) continue;
        int p_raw = board[i];
        int type = p_raw % 8;
        int color = p_raw / 8; // 0=Branco, 1=Preto

        // Na perspectiva Branca:
        // Peça Branca = Amiga (0)
        // Peça Preta = Inimiga (1)
        // Se a peça for o próprio Rei da perspectiva, geralmente ignoramos no HalfKP padrão,
        // mas vamos incluir para bater com o cálculo simples de 768.

        int rel_color = color; // 0 se igual ao rei, 1 se oposto
        int rel_sq = i;        // Casa original

        int idx = make_index(king_w, type, rel_color, rel_sq);
        std::cout << "Peca=" << type << " CorReal=" << color << " Casa=" << i << " -> IDX=" << idx << std::endl;
    }

    // 3. Gerar Índices para Perspectiva PRETA (King Black)
    // AQUI É ONDE GERALMENTE DÁ ERRO
    std::cout << "\n[Indices Perspectiva PRETA (Rei em " << king_b << ")]" << std::endl;
    // O rei preto "vê" o tabuleiro de cabeça para baixo.
    // O próprio rei preto vira "Rei Amigo" em uma casa espelhada.
    int king_b_mirror = mirror_square(king_b);

    for (int i = 0; i < 64; ++i) {
        if (board[i] == -1) continue;
        int p_raw = board[i];
        int type = p_raw % 8;
        int color = p_raw / 8; // 0=Branco, 1=Preto

        // Na perspectiva Preta:
        // Peça Preta = Amiga (0)
        // Peça Branca = Inimiga (1)
        int rel_color = (color == 1) ? 0 : 1;

        // Espelhamos a casa da peça
        int rel_sq = mirror_square(i);

        int idx = make_index(king_b_mirror, type, rel_color, rel_sq);
        std::cout << "Peca=" << type << " CorReal=" << color << " Casa=" << i << " (Espelho " << rel_sq << ") -> IDX=" << idx << std::endl;
    }
}

int main() {
    // Posição de Teste (Startpos simples)
    debug_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR");

    // Posição Assimétrica para teste rigoroso
    // "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1"
    std::cout << "\n-----------------------------------\n";
    debug_fen("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1");

    return 0;
}