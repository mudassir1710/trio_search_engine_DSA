#pragma once
// ---------------------------------------------------------------------------
// Barrels: the inverted index split into several smaller files.
//
// Input  (made by build_indexes):  inverted_index.tsv
//        one line per (word, paper):  word_id, doc_id, title_count,
//        abstract_count, first_title_pos, first_abstract_pos
//        sorted by word_id, and by doc_id inside one word.
//
// Output (made by build_barrels):
//   barrel_0.tsv, barrel_1.tsv, ...   the postings, grouped word by word.
//        One line per paper:  doc_id, title_count, abstract_count,
//        first_title_pos, first_abstract_pos     (word_id is NOT repeated)
//   barrel_directory.tsv              one line per word:
//        word_id, barrel_no, byte_offset, byte_length, doc_count
//
// To read one word the search engine keeps ONLY the small directory in RAM,
// jumps to byte_offset inside the right barrel (seekg) and reads byte_length
// bytes. A word's postings never span two barrels.
// All files are written and read in binary mode, so byte offsets are exact on
// Windows and Linux (no \r\n translation).
// ---------------------------------------------------------------------------
#include <charconv>
#include <cstring>
#include <cstdint>
#include <fstream>
#include <list>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

// One entry of a word's posting list (same fields as the inverted index).
struct BarrelPosting {
    int docId = 0;
    int titleCount = 0;
    int abstractCount = 0;
    int firstTitle = -1;      // -1 = the word is not in the title
    int firstAbstract = -1;   // -1 = the word is not in the abstract
};

// Where one word's postings live.
struct DirectoryEntry {
    int barrel = -1;          // -1 = this word has no postings
    long long offset = 0;     // first byte inside the barrel file
    int length = 0;           // number of bytes to read
    int docCount = 0;         // number of papers containing the word
};

inline std::string barrelFileName(const std::string& folder, int barrelNo) {
    return folder + "/barrel_" + std::to_string(barrelNo) + ".tsv";
}
inline std::string directoryFileName(const std::string& folder) {
    return folder + "/barrel_directory.tsv";
}

// Reads `count` integers separated by single tabs from [begin, end).
// Returns false if the text does not have exactly that shape.
inline bool parseInts(const char* begin, const char* end, long long* out, int count) {
    const char* p = begin;
    for (int i = 0; i < count; i++) {
        auto result = std::from_chars(p, end, out[i]);
        if (result.ec != std::errc()) return false;
        p = result.ptr;
        if (i + 1 < count) {
            if (p >= end || *p != '\t') return false;
            p++;
        }
    }
    return p == end;
}

class BarrelStore {
public:
    // cacheCapacity = how many posting lists to keep in memory (0 = no cache).
    explicit BarrelStore(const std::string& folder, size_t cacheCapacity = 256)
        : folder_(folder), capacity_(cacheCapacity) {}

    // Loads barrel_directory.tsv into memory. Returns false if it cannot.
    bool loadDirectory() {
        std::ifstream in(directoryFileName(folder_), std::ios::binary);
        if (!in) return false;
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            long long f[5];
            if (!parseInts(line.data(), line.data() + line.size(), f, 5)) return false;
            size_t wordId = static_cast<size_t>(f[0]);
            if (wordId >= directory_.size()) directory_.resize(wordId + 1);
            directory_[wordId].barrel = static_cast<int>(f[1]);
            directory_[wordId].offset = f[2];
            directory_[wordId].length = static_cast<int>(f[3]);
            directory_[wordId].docCount = static_cast<int>(f[4]);
            wordsInDirectory_++;
            if (f[1] + 1 > barrelCount_) barrelCount_ = static_cast<int>(f[1]) + 1;
        }
        return wordsInDirectory_ > 0;
    }

    size_t wordSlots() const { return directory_.size(); }      // highest word id + 1
    size_t wordsInDirectory() const { return wordsInDirectory_; }
    int barrelCount() const { return barrelCount_; }
    bool hasWord(int wordId) const {
        return wordId >= 0 && static_cast<size_t>(wordId) < directory_.size() &&
               directory_[wordId].barrel >= 0;
    }
    int docCount(int wordId) const { return hasWord(wordId) ? directory_[wordId].docCount : 0; }

    // Returns the posting list of a word (empty list if the word is unknown).
    // Checks the cache first; otherwise reads only that word's bytes from disk.
    std::shared_ptr<const std::vector<BarrelPosting>> getPostings(int wordId) {
        std::lock_guard<std::mutex> lock(mutex_);   // safe if several threads search
        if (!hasWord(wordId)) {
            return std::make_shared<const std::vector<BarrelPosting>>();
        }
        auto hit = cache_.find(wordId);
        if (hit != cache_.end()) {                  // cache hit: mark as most recent
            cacheHits_++;
            order_.splice(order_.begin(), order_, hit->second.position);
            return hit->second.data;
        }
        cacheMisses_++;

        const DirectoryEntry& entry = directory_[wordId];
        std::ifstream& file = streamFor(entry.barrel);
        file.clear();
        file.seekg(entry.offset);                   // jump straight to the word
        std::string block(static_cast<size_t>(entry.length), '\0');
        file.read(&block[0], entry.length);
        if (file.gcount() != entry.length) {
            throw std::runtime_error("Short read in " + barrelFileName(folder_, entry.barrel));
        }
        bytesRead_ += entry.length;

        auto postings = std::make_shared<std::vector<BarrelPosting>>();
        parseBlock(block, entry.docCount, *postings);
        std::shared_ptr<const std::vector<BarrelPosting>> result = postings;

        if (capacity_ > 0) {                        // remember it; drop the oldest if full
            order_.push_front(wordId);
            cache_[wordId] = CacheItem{result, order_.begin()};
            if (cache_.size() > capacity_) {
                cache_.erase(order_.back());
                order_.pop_back();
            }
        }
        return result;
    }

    long long cacheHits() const { return cacheHits_; }
    long long cacheMisses() const { return cacheMisses_; }
    long long bytesRead() const { return bytesRead_; }

private:
    struct CacheItem {
        std::shared_ptr<const std::vector<BarrelPosting>> data;
        std::list<int>::iterator position;
    };

    // Barrel files are opened the first time they are needed and kept open.
    std::ifstream& streamFor(int barrelNo) {
        auto it = streams_.find(barrelNo);
        if (it == streams_.end()) {
            std::ifstream file(barrelFileName(folder_, barrelNo), std::ios::binary);
            if (!file) throw std::runtime_error("Cannot open " + barrelFileName(folder_, barrelNo));
            it = streams_.emplace(barrelNo, std::move(file)).first;
        }
        return it->second;
    }

    // Turns the bytes of one word's block into posting structs.
    static void parseBlock(const std::string& block, int expected,
                           std::vector<BarrelPosting>& out) {
        out.reserve(static_cast<size_t>(expected));
        const char* p = block.data();
        const char* end = p + block.size();
        while (p < end) {
            const char* newline = static_cast<const char*>(std::memchr(p, '\n', end - p));
            if (!newline) throw std::runtime_error("Barrel line without newline");
            long long f[5];
            if (!parseInts(p, newline, f, 5)) throw std::runtime_error("Bad barrel line");
            BarrelPosting bp;
            bp.docId = static_cast<int>(f[0]);
            bp.titleCount = static_cast<int>(f[1]);
            bp.abstractCount = static_cast<int>(f[2]);
            bp.firstTitle = static_cast<int>(f[3]);
            bp.firstAbstract = static_cast<int>(f[4]);
            out.push_back(bp);
            p = newline + 1;
        }
    }

    std::string folder_;
    size_t capacity_;
    std::vector<DirectoryEntry> directory_;      // indexed by word id
    size_t wordsInDirectory_ = 0;
    int barrelCount_ = 0;
    std::unordered_map<int, std::ifstream> streams_;
    std::list<int> order_;                       // front = most recently used
    std::unordered_map<int, CacheItem> cache_;
    long long cacheHits_ = 0, cacheMisses_ = 0, bytesRead_ = 0;
    std::mutex mutex_;
};