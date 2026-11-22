#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "lexicon.h"
#include "third_party/json.hpp"
#include "tokenizer.h"

using json = nlohmann::json;
namespace fs = std::filesystem;

struct Posting {
    int docId;
    int titleCount = 0;
    int abstractCount = 0;
    int firstTitle = -1;
    int firstAbstract = -1;
};

std::ofstream openOutput(const fs::path& path) {
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    return file;
}

void writeField(std::ostream& out, Lexicon& lexicon, const std::string& text) {
    const auto tokens = tokenize(text);
    out << '\t' << tokens.size();
    for (const auto& token : tokens) {
        out << '\t' << lexicon.getOrAdd(token);
    }
}

void readField(std::istream& forward, int docId, bool title, std::size_t lexiconSize,
               std::unordered_map<int, Posting>& documentPostings) {
    int count;
    if (!(forward >> count) || count < 0) {
        throw std::runtime_error("Invalid token count in forward index.");
    }
    for (int position = 0; position < count; ++position) {
        int wordId;
        if (!(forward >> wordId) || wordId < 0 ||
            static_cast<std::size_t>(wordId) >= lexiconSize) {
            throw std::runtime_error("Invalid word ID in forward index.");
        }
        auto& posting = documentPostings.try_emplace(wordId, Posting{docId}).first->second;
        auto& frequency = title ? posting.titleCount : posting.abstractCount;
        auto& firstPosition = title ? posting.firstTitle : posting.firstAbstract;
        if (frequency == 0) {
            firstPosition = position;
        }
        ++frequency;
    }
}

void buildInverted(const fs::path& directory, std::size_t lexiconSize, int documentCount) {
    std::ifstream forward(directory / "forward_index.tsv");
    if (!forward) {
        throw std::runtime_error("Cannot reopen the forward index.");
    }
    std::vector<std::vector<Posting>> inverted(lexiconSize);
    for (int docId = 0; docId < documentCount; ++docId) {
        int storedId;
        if (!(forward >> storedId) || storedId != docId) {
            throw std::runtime_error("Unexpected document ID in forward index.");
        }
        std::unordered_map<int, Posting> documentPostings;
        readField(forward, docId, true, lexiconSize, documentPostings);
        readField(forward, docId, false, lexiconSize, documentPostings);
        for (const auto& [wordId, posting] : documentPostings) {
            inverted[wordId].push_back(posting);
        }
    }

    auto out = openOutput(directory / "inverted_index.tsv");
    for (std::size_t wordId = 0; wordId < inverted.size(); ++wordId) {
        for (const auto& posting : inverted[wordId]) {
            out << wordId << '\t' << posting.docId << '\t' << posting.titleCount
                << '\t' << posting.abstractCount << '\t' << posting.firstTitle
                << '\t' << posting.firstAbstract << '\n';
        }
    }
    out.close();
}

void buildIndexes(std::istream& input, const fs::path& directory) {
    auto forward = openOutput(directory / "forward_index.tsv");
    auto documents = openOutput(directory / "documents.jsonl");
    auto offsets = openOutput(directory / "document_offsets.tsv");
    Lexicon lexicon;
    std::unordered_set<std::string> arxivIds;
    std::string line;
    int lineNumber = 0;
    int docId = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (line.find_first_not_of(" \t\r") == std::string::npos) {
            continue;
        }
        try {
            auto paper = json::parse(line);
            const auto arxivId = paper.at("id").get<std::string>();
            const auto title = paper.at("title").get<std::string>();
            const auto abstract = paper.at("abstract").get<std::string>();
            if (arxivId.empty() || !arxivIds.insert(arxivId).second) {
                throw std::runtime_error("Empty or duplicate arXiv ID: " + arxivId);
            }

            forward << docId;
            writeField(forward, lexicon, title);
            writeField(forward, lexicon, abstract);
            forward << '\n';
            paper["doc_id"] = docId;
            offsets << docId << '\t' << static_cast<long long>(documents.tellp()) << '\n'; 
            documents << paper.dump() << '\n';
            ++docId;
        } catch (const std::exception& error) {
            throw std::runtime_error("Input line " + std::to_string(lineNumber) +
                                     ": " + error.what());
        }
    }
    if (input.bad() || !input.eof()) {
        throw std::runtime_error("Error reading the input dataset.");
    }
    if (docId == 0) {
        throw std::runtime_error("The input contains no papers.");
    }
    forward.close();
    documents.close();
    offsets.close();
    lexicon.save((directory / "lexicon.txt").string());
    buildInverted(directory, lexicon.size(), docId);
    std::cout << "Papers indexed: " << docId << "\nUnique words: " << lexicon.size() << '\n';
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: build_indexes INPUT_JSONL NEW_OUTPUT_DIRECTORY\n";
        return 1;
    }
    try {
        std::ifstream input(argv[1]);
        if (!input) {
            throw std::runtime_error("Cannot open the input dataset.");
        }
        const fs::path directory(argv[2]);
        if (!fs::create_directory(directory)) {
            throw std::runtime_error("Choose a new output directory.");
        }
        try {
            buildIndexes(input, directory);
        } catch (...) {
            std::error_code cleanupError;
            fs::remove_all(directory, cleanupError);
            throw;
        }
        std::cout << "Wrote indexes to " << directory << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
