#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "barrel_store.h"

int main(int argc, char* argv[]) {
    if (argc != 3) { std::cerr << "Usage: verify_barrels BARREL_FOLDER INVERTED_INDEX\n"; return 1; }
    BarrelStore store(argv[1], 0);                  // no cache: always read from the files
    if (!store.loadDirectory()) { std::cerr << "Cannot load the barrel directory\n"; return 1; }
    std::ifstream input(argv[2], std::ios::binary);
    if (!input) { std::cerr << "Cannot open " << argv[2] << "\n"; return 1; }

    long long words = 0, postings = 0, mismatches = 0;
    int currentWord = -1;
    std::vector<BarrelPosting> expected;

    // Compares the barrel's list for `currentWord` with what we read from the original file.
    auto checkWord = [&]() {
        if (currentWord < 0) return;
        auto got = store.getPostings(currentWord);
        bool same = got->size() == expected.size();
        for (size_t i = 0; same && i < expected.size(); i++) {
            const BarrelPosting& a = expected[i];
            const BarrelPosting& b = (*got)[i];
            same = a.docId == b.docId && a.titleCount == b.titleCount &&
                   a.abstractCount == b.abstractCount && a.firstTitle == b.firstTitle &&
                   a.firstAbstract == b.firstAbstract;
        }
        if (!same) {
            mismatches++;
            if (mismatches <= 5) std::cerr << "MISMATCH for word id " << currentWord << "\n";
        }
        words++;
        postings += static_cast<long long>(expected.size());
        expected.clear();
    };

    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        long long f[6];
        if (!parseInts(line.data(), line.data() + line.size(), f, 6)) {
            std::cerr << "Bad line in the original index: " << line << "\n";
            return 1;
        }
        int wordId = static_cast<int>(f[0]);
        if (wordId != currentWord) { checkWord(); currentWord = wordId; }
        BarrelPosting p;
        p.docId = static_cast<int>(f[1]); p.titleCount = static_cast<int>(f[2]);
        p.abstractCount = static_cast<int>(f[3]); p.firstTitle = static_cast<int>(f[4]);
        p.firstAbstract = static_cast<int>(f[5]);
        expected.push_back(p);
    }
    checkWord();

    if (static_cast<size_t>(words) != store.wordsInDirectory()) {
        std::cerr << "Directory has " << store.wordsInDirectory() << " words but the index has "
                  << words << "\n";
        mismatches++;
    }
    std::cout << (mismatches == 0 ? "VERIFIED: " : "FAILED: ") << words << " words, " << postings
              << " postings checked, " << mismatches << " mismatches\n";
    return mismatches == 0 ? 0 : 1;
}
