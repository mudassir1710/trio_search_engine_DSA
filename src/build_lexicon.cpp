#include <fstream>
#include <iostream>
#include <string>
#include "third_party/json.hpp"
#include "tokenizer.h"
#include "lexicon.h"

using json = nlohmann::json;

int main(int argc, char* argv[]) {
    // Input file can be given on the command line; default is the small sample.
    std::string inputPath = (argc > 1) ? argv[1] : "sample/sample_1000.json";
    std::string outputPath = (argc > 2) ? argv[2] : "lexicon.txt";

    std::ifstream file(inputPath);
    if (!file) {
        std::cerr << "Cannot open " << inputPath << " (run from the project folder)\n";
        return 1;
    }

    Lexicon lexicon;
    std::string line;
    int papers = 0;

    while (std::getline(file, line)) {
        json paper = json::parse(line);

        // Every word of the title and the abstract goes into the lexicon.
        for (const std::string& w : tokenize(paper.value("title", ""))) {
            lexicon.getOrAdd(w);
        }
        for (const std::string& w : tokenize(paper.value("abstract", ""))) {
            lexicon.getOrAdd(w);
        }
        papers++;
    }

    lexicon.save(outputPath);

    std::cout << "Papers read:  " << papers << "\n";
    std::cout << "Unique words: " << lexicon.size() << "\n";
    std::cout << "Saved to:     " << outputPath << "\n";
    return 0;
}