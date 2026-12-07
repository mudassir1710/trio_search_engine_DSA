#include <charconv>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include "barrel_store.h"

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    if (argc < 3 || argc > 4) {
        std::cerr << "Usage: build_barrels INVERTED_INDEX NEW_OUTPUT_FOLDER [TARGET_KB]\n";
        return 1;
    }
    long long targetBytes = (argc == 4 ? std::stoll(argv[3]) : 8192) * 1024;
    if (targetBytes <= 0) { std::cerr << "TARGET_KB must be positive\n"; return 1; }

    std::ifstream input(argv[1], std::ios::binary);
    if (!input) { std::cerr << "Cannot open " << argv[1] << "\n"; return 1; }

    fs::path folder(argv[2]);
    if (!fs::create_directory(folder)) {
        std::cerr << "Cannot create output folder. Use a new folder name.\n";
        return 1;
    }

    auto start = std::chrono::steady_clock::now();
    std::ofstream directory(directoryFileName(folder.string()), std::ios::binary);
    int barrelNo = 0;
    std::ofstream barrel(barrelFileName(folder.string(), 0), std::ios::binary);
    long long barrelSize = 0;                       // bytes written to the current barrel

    long long words = 0, postings = 0, totalBytes = 0;
    long long longestList = 0; int longestWord = -1;
    int currentWord = -1;                           // word whose lines we are collecting
    std::string block;                              // the lines of that word, without word_id
    long long blockLines = 0;

    // Writes the collected word into a barrel and records it in the directory.
    auto flushWord = [&]() {
        if (currentWord < 0) return;
        // Start a new barrel if this word would make the current one too big.
        // (A word is never split, and an empty barrel always accepts a word.)
        if (barrelSize > 0 && barrelSize + static_cast<long long>(block.size()) > targetBytes) {
            barrel.close();
            barrelNo++;
            barrel.open(barrelFileName(folder.string(), barrelNo), std::ios::binary);
            barrelSize = 0;
        }
        directory << currentWord << '\t' << barrelNo << '\t' << barrelSize << '\t'
                  << block.size() << '\t' << blockLines << '\n';
        barrel.write(block.data(), static_cast<std::streamsize>(block.size()));
        barrelSize += static_cast<long long>(block.size());
        totalBytes += static_cast<long long>(block.size());
        words++;
        postings += blockLines;
        if (blockLines > longestList) { longestList = blockLines; longestWord = currentWord; }
        block.clear();
        blockLines = 0;
    };

    auto fail = [&](const std::string& message) {
        std::cerr << message << "\n";
        barrel.close(); directory.close();
        std::error_code ignored;
        fs::remove_all(folder, ignored);            // do not leave a half-written folder
        return 1;
    };

    std::string line;
    long long lineNo = 0;
    while (std::getline(input, line)) {
        lineNo++;
        if (!line.empty() && line.back() == '\r') line.pop_back();   // accept \r\n files too
        if (line.empty()) continue;
        size_t tab = line.find('\t');
        int wordId = 0;
        if (tab == std::string::npos) return fail("Line " + std::to_string(lineNo) + ": no tab");
        auto parsed = std::from_chars(line.data(), line.data() + tab, wordId);
        if (parsed.ec != std::errc() || parsed.ptr != line.data() + tab || wordId < 0) {
            return fail("Line " + std::to_string(lineNo) + ": bad word id");
        }
        if (wordId < currentWord) {
            return fail("Line " + std::to_string(lineNo) + ": input is not sorted by word id");
        }
        if (wordId != currentWord) {                // a new word starts: store the previous one
            flushWord();
            currentWord = wordId;
        }
        block.append(line, tab + 1, std::string::npos);   // keep everything after word_id
        block += '\n';
        blockLines++;
    }
    flushWord();
    barrel.close();
    directory.close();
    if (words == 0) return fail("The input has no postings.");

    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << "Words stored:     " << words << "\n"
              << "Postings stored:  " << postings << "\n"
              << "Barrels created:  " << (barrelNo + 1) << "\n"
              << "Barrel data size: " << totalBytes / (1024.0 * 1024.0) << " MB\n"
              << "Longest list:     word id " << longestWord << " in " << longestList << " papers\n"
              << "Build time:       " << seconds << " s\n"
              << "Wrote barrels to " << folder << "\n";
    return 0;
}
