#include <fstream>
#include <iostream>
#include "third_party/json.hpp"
#include "tokenizer.h"

using json = nlohmann::json;

int main() {
    std::ifstream file("sample/sample_1000.json");
    if (!file) {
        std::cerr << "Cannot open sample/sample_1000.json (run from the project folder)\n";
        return 1;
    }

    std::string line;
    int shown = 0;
    while (shown < 3 && std::getline(file, line)) {
        json paper = json::parse(line);
        auto titleTokens = tokenize(paper.value("title", ""));
        auto abstractTokens = tokenize(paper.value("abstract", ""));

        std::cout << "Paper " << paper.value("id", "") << "\n";
        std::cout << "  title words: " << titleTokens.size()
                  << ", abstract words: " << abstractTokens.size()
                  << "\n  first 8 abstract words: ";
        for (size_t i = 0; i < abstractTokens.size() && i < 8; i++)
            std::cout << abstractTokens[i] << " ";
        std::cout << "\n";
        shown++;
    }
}