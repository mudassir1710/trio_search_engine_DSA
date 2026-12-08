#include <algorithm>
#include <chrono>
#include <cctype>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>
#include "barrel_store.h"

using Clock = std::chrono::steady_clock;
static double microsSince(Clock::time_point t) {
    return std::chrono::duration<double, std::micro>(Clock::now() - t).count();
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: test_barrels BARREL_FOLDER LEXICON_FILE [bench]\n";
        return 1;
    }
    bool bench = (argc >= 4 && std::string(argv[3]) == "bench");

    // 1. Lexicon: "word<TAB>id" per line.
    std::unordered_map<std::string, int> wordToId;
    {
        std::ifstream in(argv[2], std::ios::binary);
        if (!in) { std::cerr << "Cannot open " << argv[2] << "\n"; return 1; }
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t tab = line.find('\t');
            if (tab == std::string::npos) continue;
            wordToId[line.substr(0, tab)] = std::stoi(line.substr(tab + 1));
        }
    }

    // 2. Barrel directory (the only thing kept in RAM).
    BarrelStore store(argv[1], bench ? 0 : 256);    // benchmark runs without a cache
    auto t0 = Clock::now();
    if (!store.loadDirectory()) { std::cerr << "Cannot load the barrel directory\n"; return 1; }
    std::cout << "Directory loaded in " << microsSince(t0) / 1000.0 << " ms: "
              << store.wordsInDirectory() << " words in " << store.barrelCount() << " barrels\n";

    if (bench) {
        std::vector<int> ids;
        for (const auto& kv : wordToId) if (store.hasWord(kv.second)) ids.push_back(kv.second);
        std::sort(ids.begin(), ids.end());

        // (a) 2000 random words, no cache: typical query cost.
        std::mt19937 rng(1);
        double total = 0, worst = 0;
        long long postings = 0;
        const int N = 2000;
        for (int i = 0; i < N; i++) {
            int id = ids[rng() % ids.size()];
            auto t = Clock::now();
            auto list = store.getPostings(id);
            double us = microsSince(t);
            total += us; worst = std::max(worst, us); postings += static_cast<long long>(list->size());
        }
        std::cout << "\n2000 random words (no cache): average " << total / N << " us, worst "
                  << worst << " us, " << postings << " postings read\n";

        // (b) the 10 longest lists: worst case for a single-word query.
        std::sort(ids.begin(), ids.end(), [&](int a, int b) { return store.docCount(a) > store.docCount(b); });
        std::cout << "10 longest posting lists:\n";
        for (int i = 0; i < 10 && i < static_cast<int>(ids.size()); i++) {
            auto t = Clock::now();
            auto list = store.getPostings(ids[i]);
            std::cout << "  word id " << ids[i] << ": " << list->size() << " papers loaded in "
                      << microsSince(t) / 1000.0 << " ms\n";
        }
        std::cout << "Total bytes read from barrels: " << store.bytesRead() / (1024.0 * 1024.0) << " MB\n";
        return 0;
    }

    // Interactive lookup.
    std::cout << "Type a word and press Enter (empty line to quit).\n";
    std::string word;
    while (std::cout << "> " && std::getline(std::cin, word) && !word.empty()) {
        for (char& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        auto it = wordToId.find(word);
        if (it == wordToId.end()) { std::cout << "   not in the lexicon\n"; continue; }
        auto t = Clock::now();
        auto list = store.getPostings(it->second);
        double us = microsSince(t);
        std::cout << "   word id " << it->second << ": " << list->size() << " papers (loaded in "
                  << us << " us). First 5:\n";
        for (size_t i = 0; i < list->size() && i < 5; i++) {
            const BarrelPosting& p = (*list)[i];
            std::cout << "     doc " << p.docId << "  title x" << p.titleCount << "  abstract x"
                      << p.abstractCount << "  first title pos " << p.firstTitle
                      << "  first abstract pos " << p.firstAbstract << "\n";
        }
        std::cout << "   cache hits " << store.cacheHits() << ", misses " << store.cacheMisses() << "\n";
    }
    return 0;
}
