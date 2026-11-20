#include <iostream>
#include "tokenizer.h"

// Prints the input text and the tokens we get from it.
void show(const std::string& text) {
    std::cout << "\"" << text << "\"  ->  ";
    for (const std::string& t : tokenize(text)) {
        std::cout << "[" << t << "] ";
    }
    std::cout << "\n";
}

int main() {
    show("Deep-Learning, 2024!");
    show("Data structures and Algorithms");
    show("Prompt diphoton production\n  at LHC energies");
    show("E=mc^2 and the k-means algorithm");
    show("   ");
    return 0;
}