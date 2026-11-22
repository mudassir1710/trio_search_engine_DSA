#pragma once
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

// The lexicon gives every unique word a unique number (its word_id).
class Lexicon {
public:
    // Returns the word's id. If the word is new, it gets the next free number.
    int getOrAdd(const std::string& word) {
        auto it = wordToId_.find(word);
        if (it != wordToId_.end()) {
            return it->second;               // already known
        }
        int id = static_cast<int>(words_.size());
        wordToId_[word] = id;                // remember word -> id
        words_.push_back(word);              // remember id -> word
        return id;
    }

    // Returns the id, or -1 if the word is not in the lexicon.
    int find(const std::string& word) const {
        auto it = wordToId_.find(word);
        return it == wordToId_.end() ? -1 : it->second;
    }

    size_t size() const { return words_.size(); }

    // Saves the lexicon: one line per word, "word<TAB>id".
    void save(const std::string& path) const {
        std::ofstream out(path, std::ios::binary);
        for (size_t id = 0; id < words_.size(); id++) {
            out << words_[id] << '\t' << id << '\n';
        }
    }

private:
    std::unordered_map<std::string, int> wordToId_;  // fast lookup by word
    std::vector<std::string> words_;                 // words_[id] = the word
};