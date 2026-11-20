#pragma once
#include <cctype>
#include <string>
#include <vector>

// Turns text into a list of lowercase words.
// Example: "Deep-Learning, 2024!" -> ["deep", "learning", "2024"]
inline std::vector<std::string> tokenize(const std::string& text) {
    const size_t MIN_LEN = 2;    // shorter words are dropped
    const size_t MAX_LEN = 30;   // longer "words" are dropped (usually junk)

    std::vector<std::string> tokens;  // the finished words
    std::string current;              // the word we are building right now

    // Helper: save the current word if its length is acceptable, then reset it.
    auto finishWord = [&]() {
        if (current.size() >= MIN_LEN && current.size() <= MAX_LEN) {
            tokens.push_back(current);
        }
        current.clear();
    };

    for (unsigned char c : text) {
        if (std::isalnum(c)) {                              // letter or digit
            current += static_cast<char>(std::tolower(c));  // add it, lowercased
        } else {                                            // anything else ends a word
            finishWord();
        }
    }
    finishWord();  // the text may end without a separator, so save the last word

    return tokens;
}