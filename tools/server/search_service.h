#pragma once

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "third_party/json.hpp"
#include "barrel_store.h"
#include "ranking.h"
#include "semantic_search.h"

namespace fs = std::filesystem;

using json = nlohmann::json;


// ======================================================
// FOLIO SEARCH SERVICE
// ======================================================

class SearchService
{
private:

    fs::path indexFolder;

    fs::path documentsPath;

    // Keyword search data structures.

    std::unordered_map<std::string, int> lexicon;

    std::unordered_map<int, long long> offsets;

    BarrelStore barrels;

    // Existing ranking information.

    std::vector<PaperInfo> papers;

    double averageTitleLength = 0.0;

    double averageAbstractLength = 0.0;

    long long latestDate = -1;

    int totalDocuments = 0;

    // Semantic search information.

    bool semanticEnabled = false;

    EmbeddingModel model;

    std::vector<SemanticDocument> semanticDocuments;

    std::unordered_map<std::string, size_t> semanticLookup;


    // ==================================================
    // LOAD LEXICON
    // ==================================================

    bool loadLexicon()
    {
        std::ifstream file(indexFolder / "lexicon.txt");

        if (!file)
        {
            std::cerr << "Could not open lexicon.txt\n";

            return false;
        }

        std::string word;

        int wordId;

        while (file >> word >> wordId)
        {
            lexicon[word] = wordId;
        }

        return !lexicon.empty() && file.eof() && !file.bad();
    }


    // ==================================================
    // LOAD DOCUMENT OFFSETS
    // ==================================================

    bool loadOffsets()
    {
        std::ifstream file(
            indexFolder / "document_offsets.tsv"
        );

        if (!file)
        {
            std::cerr << "Could not open offsets file.\n";

            return false;
        }

        std::ifstream documents(
            documentsPath,
            std::ios::binary | std::ios::ate
        );

        if (!documents)
        {
            std::cerr << "Could not open documents.jsonl\n";

            return false;
        }

        long long fileSize = documents.tellg();

        std::string line;

        while (std::getline(file, line))
        {
            if (line.empty())
            {
                continue;
            }

            std::istringstream row(line);

            int documentId;

            long long offset;

            if (!(row >> documentId >> offset))
            {
                return false;
            }

            if (
                documentId < 0 ||
                offset < 0 ||
                offset >= fileSize
            )
            {
                return false;
            }

            if (!offsets.emplace(documentId, offset).second)
            {
                return false;
            }
        }

        return !offsets.empty() && !file.bad();
    }


    // ==================================================
    // PREPARE KEYWORD QUERY
    // ==================================================

    std::vector<QueryConcept> prepareQuery(
        const std::vector<std::string>& words
    )
    {
        std::vector<QueryConcept> concepts;

        std::unordered_set<std::string> usedForms;

        for (const std::string& word : words)
        {
            if (usedForms.count(word))
            {
                continue;
            }

            QueryConcept item;

            item.word = word;

            // Include singular and plural variations.

            for (const auto& form : wordForms(word))
            {
                usedForms.insert(form);

                auto found = lexicon.find(form);

                if (found == lexicon.end())
                {
                    continue;
                }

                int wordId = found->second;

                item.formIds.push_back(wordId);

                // Use the existing barrel directory and cache.

                auto list = barrels.getPostings(wordId);

                std::vector<Posting> postings;

                postings.reserve(list->size());

                // Convert barrel entries to ranking entries.

                for (const auto& entry : *list)
                {
                    postings.push_back({
                        entry.docId,
                        entry.titleCount,
                        entry.abstractCount
                    });
                }

                mergePostings(item.postings, postings);
            }

            if (!item.postings.empty())
            {
                concepts.push_back(std::move(item));
            }
        }

        return concepts;
    }


    // ==================================================
    // COLLECT UNIQUE DOCUMENT IDS
    // ==================================================

    std::vector<int> collectCandidates(
        const std::vector<QueryConcept>& concepts
    ) const
    {
        std::unordered_set<int> uniqueIds;

        for (const auto& item : concepts)
        {
            for (const auto& posting : item.postings)
            {
                uniqueIds.insert(posting.docId);
            }
        }

        return std::vector<int>(
            uniqueIds.begin(),
            uniqueIds.end()
        );
    }


    // ==================================================
    // SEMANTIC SEARCH
    // ==================================================

    std::unordered_map<int, double> calculateSemanticScores(
        const std::vector<std::string>& words,
        std::vector<int>& candidates
    ) const
    {
        std::unordered_map<int, double> scores;

        if (!semanticEnabled)
        {
            return scores;
        }

        std::string cleanQuery;

        for (const auto& word : words)
        {
            cleanQuery += word + " ";
        }

        std::vector<float> queryVector;

        // Convert the query into its FastText vector.

        if (!createQueryVector(
            cleanQuery,
            lexicon,
            model,
            queryVector
        ))
        {
            return scores;
        }

        // Follow the engine's semantic fallback policy:
        // search the entire collection when keywords find nothing.

        if (candidates.empty())
        {
            auto nearest = searchSemantically(
                queryVector,
                semanticDocuments,
                50
            );

            for (const auto& result : nearest)
            {
                int documentId = std::stoi(result.docId);

                candidates.push_back(documentId);

                scores[documentId] = result.similarity;
            }

            return scores;
        }

        // Otherwise calculate similarity for keyword matches.

        for (int documentId : candidates)
        {
            std::string id = std::to_string(documentId);

            if (!semanticLookup.count(id))
            {
                continue;
            }

            scores[documentId] = getDocumentSemanticScore(
                id,
                queryVector,
                semanticDocuments,
                semanticLookup
            );
        }

        return scores;
    }


    // ==================================================
    // EXTRACT SUBMISSION YEAR
    // ==================================================

    json getYear(const json& paper) const
    {
        if (
            !paper.contains("versions") ||
            !paper["versions"].is_array() ||
            paper["versions"].empty()
        )
        {
            return nullptr;
        }

        const auto& version = paper["versions"][0];

        if (!version.is_object())
        {
            return nullptr;
        }

        std::string date = stringOrEmpty(
            version,
            "created"
        );

        // Example: Mon, 2 Apr 2007 19:18:42 GMT

        std::istringstream input(date);

        std::string weekday;
        std::string month;

        int day;
        int year;

        if (
            input >> weekday >> day >> month >> year
        )
        {
            if (year >= 1900 && year <= 2100)
            {
                return year;
            }
        }

        return nullptr;
    }


    // ==================================================
    // RETRIEVE COMPLETE PAPER
    // ==================================================

    json readPaper(
        int documentId,
        std::ifstream& documents
    ) const
    {
        auto found = offsets.find(documentId);

        if (found == offsets.end())
        {
            throw std::runtime_error(
                "Document offset missing."
            );
        }

        documents.clear();

        documents.seekg(found->second);

        std::string line;

        if (!std::getline(documents, line))
        {
            throw std::runtime_error(
                "Could not retrieve document."
            );
        }

        json paper = json::parse(line);

        if (paper.value("doc_id", -1) != documentId)
        {
            throw std::runtime_error(
                "Document offset mismatch."
            );
        }

        std::string id = stringOrEmpty(paper, "id");

        if (id.empty())
        {
            throw std::runtime_error(
                "Missing arXiv ID."
            );
        }

        json result;

        result["id"] = id;

        result["title"] =
            stringOrEmpty(paper, "title");

        result["authors"] =
            stringOrEmpty(paper, "authors");

        result["abstract"] =
            stringOrEmpty(paper, "abstract");

        result["year"] = getYear(paper);

        result["url"] =
            "https://arxiv.org/abs/" + id;

        return result;
    }


public:

    // ==================================================
    // CONSTRUCTOR
    // ==================================================

    SearchService(
        const fs::path& folder,
        const fs::path& barrelFolder
    )
        : indexFolder(folder),
          documentsPath(folder / "documents.jsonl"),
          barrels(barrelFolder.string(), 256)
    {
    }


    // ==================================================
    // INITIALISE KEYWORD SEARCH
    // ==================================================

    bool initialize()
    {
        std::cout << "Loading lexicon...\n";

        if (!loadLexicon())
        {
            return false;
        }

        std::cout
            << "Indexed words: "
            << lexicon.size()
            << "\n";

        std::cout << "Loading document offsets...\n";

        if (!loadOffsets())
        {
            std::cerr << "Invalid document offsets.\n";

            return false;
        }

        std::cout << "Loading barrel directory...\n";

        if (!barrels.loadDirectory())
        {
            std::cerr << "Could not load barrels.\n";

            return false;
        }

        std::cout << "Preparing ranking information...\n";

        if (!loadPaperInformation(
            documentsPath.string(),
            lexicon,
            papers,
            averageTitleLength,
            averageAbstractLength,
            latestDate,
            totalDocuments
        ))
        {
            return false;
        }

        if (
            totalDocuments <= 0 ||
            static_cast<size_t>(totalDocuments) != offsets.size()
        )
        {
            std::cerr << "Document count mismatch.\n";

            return false;
        }

        std::cout
            << "Papers loaded: "
            << totalDocuments
            << "\n";

        return true;
    }


    // ==================================================
    // OPTIONAL SEMANTIC INITIALISATION
    // ==================================================

    bool enableSemanticSearch(
        const std::string& semanticIndexPath,
        const std::string& modelPath
    )
    {
        std::cout << "Loading FastText model...\n";

        // Keep the embedding cache with its collection.

        std::string cachePath =
            (indexFolder / "folio_embedding_cache.bin").string();

        if (!loadFastTextVectors(
            modelPath,
            lexicon,
            model,
            cachePath
        ))
        {
            std::cerr << "FastText loading failed.\n";

            return false;
        }

        std::cout << "Loading semantic index...\n";

        if (!loadSemanticIndex(
            semanticIndexPath,
            semanticDocuments,
            model.dimensions
        ))
        {
            std::cerr << "Semantic index loading failed.\n";

            return false;
        }

        if (semanticDocuments.empty())
        {
            return false;
        }

        // Map each internal document ID to its vector position.

        for (size_t i = 0; i < semanticDocuments.size(); i++)
        {
            const auto& document = semanticDocuments[i];

            const std::string& id = document.docId;

            size_t consumed = 0;

            int documentId = std::stoi(id, &consumed);

            if (
                consumed != id.size() ||
                !offsets.count(documentId) ||
                document.documentVector.size() !=
                    static_cast<size_t>(model.dimensions) ||
                !semanticLookup.emplace(
                    std::to_string(documentId), i
                ).second
            )
            {
                std::cerr
                    << "Invalid semantic document: "
                    << id << "\n";

                return false;
            }
        }

        semanticEnabled = true;

        std::cout
            << "Semantic vectors loaded: "
            << semanticDocuments.size()
            << "\n";

        return true;
    }


    // ==================================================
    // SERVER INFORMATION
    // ==================================================

    int paperCount() const
    {
        return totalDocuments;
    }

    std::string searchMode() const
    {
        return semanticEnabled ? "hybrid" : "keyword";
    }


    // ==================================================
    // MAIN SEARCH FUNCTION
    // ==================================================

    json search(
        const std::string& query,
        int page,
        int pageSize
    )
    {
        auto start = std::chrono::steady_clock::now();

        // 1. Tokenize and remove common filler words.

        auto words = contentWords(query);

        // 2. Retrieve posting lists.

        auto concepts = prepareQuery(words);

        // 3. Collect matching document IDs.

        auto candidates = collectCandidates(concepts);

        // 4. Calculate semantic similarity when available.

        auto semanticScores = calculateSemanticScores(
            words,
            candidates
        );

        // 5. Apply the existing ranking algorithm.

        std::vector<RankedPaper> ranked;

        if (!candidates.empty())
        {
            ranked = rankPapers(
                candidates,
                semanticScores,
                concepts,
                papers,
                totalDocuments,
                averageTitleLength,
                averageAbstractLength,
                latestDate
            );
        }

        // 6. Calculate pagination boundaries.

        size_t startIndex =
            static_cast<size_t>(page - 1) * pageSize;

        size_t endIndex = std::min(
            startIndex + static_cast<size_t>(pageSize),
            ranked.size()
        );

        json results = json::array();

        // Only retrieve full papers for the requested page.

        if (startIndex < ranked.size())
        {
            std::ifstream documents(
                documentsPath,
                std::ios::binary
            );

            if (!documents)
            {
                throw std::runtime_error(
                    "Could not open documents."
                );
            }

            for (size_t i = startIndex; i < endIndex; i++)
            {
                results.push_back(
                    readPaper(ranked[i].docId, documents)
                );
            }
        }

        auto finish = std::chrono::steady_clock::now();

        double milliseconds =
            std::chrono::duration<double, std::milli>(
                finish - start
            ).count();

        // 7. Return the API response.

        return {
            {"took_ms", milliseconds},
            {"total", ranked.size()},
            {"page", page},
            {"results", std::move(results)}
        };
    }
};