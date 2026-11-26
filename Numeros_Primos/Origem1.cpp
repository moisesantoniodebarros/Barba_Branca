#include <iostream>
#include <vector>
#include <clocale>

// Função que verifica se um número é primo
bool ehPrimo(int n) {
    if (n <= 1) return false;
    if (n <= 3) return true;
    if (n % 2 == 0 || n % 3 == 0) return false;
    for (int i = 5; i * i <= n; i += 6) {
        if (n % i == 0 || n % (i + 2) == 0) return false;
    }
    return true;
}

int main() {
    // Configura o console para exibir caracteres acentuados do português corretamente
    std::setlocale(LC_ALL, "Portuguese");

    int limite;
    std::cout << "Digite um número inteiro: ";
    if (!(std::cin >> limite)) {
        std::cout << "Entrada inválida." << std::endl;
        return 1;
    }

    std::vector<int> primos;
    for (int i = 2; i <= limite; ++i) {
        if (ehPrimo(i)) {
            primos.push_back(i);
        }
    }

    // Exibe o resultado na formatação solicitada
    std::cout << "Números primos menores ou igual a " << limite << ": {";
    for (size_t i = 0; i < primos.size(); ++i) {
        std::cout << primos[i];
        if (i < primos.size() - 1) {
            std::cout << ", ";
        }
    }
    std::cout << "}" << std::endl;

    return 0;
}