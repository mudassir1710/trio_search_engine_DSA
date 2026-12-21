#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <regex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "third_party/json.hpp"
#include "tokenizer.h"


class IncrementalIndex
{
private:

    using Json = nlohmann::json;

    // One immutable index snapshot is shared by readers.

    struct IndexData
    {
        std::unordered_map<std::string, Json> documents;

        std::unordered_map<
            std::string,
            std::vector<std::string>
        > invertedIndex;

        std::unordered_set<std::string> existingUrls;
    };

    std::filesystem::path storageFolder;

    std::shared_ptr<const IndexData> currentIndex;

    // Only insertion operations acquire this mutex.
    // Search operations read an immutable snapshot.

    std::mutex writerMutex;

    unsigned long long nextId = 1;


    // ==================================================
    // INPUT VALIDATION
    // ==================================================

    static std::string trim(const std::string& text)
    {
        const std::string whitespace = " \t\r\n";

        size_t first =
            text.find_first_not_of(whitespace);

        if (first == std::string::npos)
        {
            return "";
        }

        size_t last =
            text.find_last_not_of(whitespace);

        return text.substr(first, last - first + 1);
    }


    static std::string readField(
        const Json& paper,
        const std::string& field,
        size_t maximumLength
    )
    {
        if (
            !paper.contains(field) ||
            !paper.at(field).is_string()
        )
        {
            throw std::invalid_argument(
                "Missing or invalid " + field + "."
            );
        }

        std::string value = trim(
            paper.at(field).get<std::string>()
        );

        if (value.empty())
        {
            throw std::invalid_argument(
                field + " cannot be empty."
            );
        }

        if (value.size() > maximumLength)
        {
            throw std::invalid_argument(
                field + " is too long."
            );
        }

        return value;
    }


    static Json validatePaper(const Json& input)
    {
        if (!input.is_object())
        {
            throw std::invalid_argument(
                "Paper must be a JSON object."
            );
        }

        std::string title =
            readField(input, "title", 250);

        std::string authors =
            readField(input, "authors", 1000);

        std::string abstractText =
            readField(input, "abstract", 20000);

        std::string url =
            readField(input, "url", 2048);

        static const std::regex urlPattern(
            R"(^https?://[A-Za-z0-9.-]+(:[0-9]{1,5})?([/?#][^\s]*)?$)",
            std::regex::icase
        );

        if (!std::regex_match(url, urlPattern))
        {
            throw std::invalid_argument(
                "Enter a valid HTTP or HTTPS URL."
            );
        }

        if (tokenize(title).empty())
        {
            throw std::invalid_argument(
                "Title must contain a searchable word."
            );
        }

        return {
            {"title", title},
            {"authors", authors},
            {"abstract", abstractText},
            {"url", url},
            {"year", nullptr}
        };
    }


    // ==================================================
    // BUILD INCREMENTAL POSTING LISTS
    // ==================================================

    static void indexPaper(
        IndexData& index,
        const Json& paper
    )
    {
        const std::string id =
            paper.at("id").get<std::string>();

        const std::string title =
            paper.at("title").get<std::string>();

        const std::string authors =
            paper.at("authors").get<std::string>();

        const std::string abstractText =
            paper.at("abstract").get<std::string>();

        const std::string url =
            paper.at("url").get<std::string>();

        index.documents.emplace(id, paper);

        index.existingUrls.insert(url);

        std::vector<std::string> words = tokenize(
            title + " " + authors + " " + abstractText
        );

        // Store each document once per unique word.

        std::unordered_set<std::string> uniqueWords(
            words.begin(),
            words.end()
        );

        for (const auto& word : uniqueWords)
        {
            index.invertedIndex[word].push_back(id);
        }
    }


    // ==================================================
    // PERSIST DOCUMENT TO DISK
    // ==================================================

    void savePaper(const Json& paper) const
    {
        const std::string id =
            paper.at("id").get<std::string>();

        const auto finalPath =
            storageFolder / (id + ".json");

        const auto temporaryPath =
            storageFolder / (id + ".tmp");

        if (std::filesystem::exists(finalPath))
        {
            throw std::runtime_error(
                "Document ID already exists."
            );
        }

        std::ofstream output(
            temporaryPath,
            std::ios::binary | std::ios::trunc
        );

        if (!output)
        {
            throw std::runtime_error(
                "Could not create document file."
            );
        }

        output << paper.dump(2);

        output.close();

        if (!output)
        {
            throw std::runtime_error(
                "Could not save document."
            );
        }

        std::filesystem::rename(
            temporaryPath,
            finalPath
        );
    }


public:

    // ==================================================
    // RESTORE INDEX WHEN SERVER STARTS
    // ==================================================

    explicit IncrementalIndex(
        const std::filesystem::path& indexFolder
    )
        : storageFolder(indexFolder / "added_papers")
    {
        std::filesystem::create_directories(
            storageFolder
        );

        auto initialIndex =
            std::make_shared<IndexData>();

        for (
            const auto& entry :
            std::filesystem::directory_iterator(
                storageFolder
            )
        )
        {
            if (
                !entry.is_regular_file() ||
                entry.path().extension() != ".json"
            )
            {
                continue;
            }

            std::ifstream input(
                entry.path(),
                std::ios::binary
            );

            if (!input)
            {
                throw std::runtime_error(
                    "Could not open stored paper."
                );
            }

            Json stored;

            input >> stored;

            Json paper = validatePaper(stored);

            const std::string id =
                stored.at("id").get<std::string>();

            static const std::regex idPattern(
                "^local-[1-9][0-9]{0,17}$"
            );

            if (
                !std::regex_match(id, idPattern) ||
                entry.path().stem().string() != id
            )
            {
                throw std::runtime_error(
                    "Invalid stored document ID."
                );
            }

            if (
                initialIndex->existingUrls.count(
                    paper.at("url").get<std::string>()
                )
            )
            {
                throw std::runtime_error(
                    "Duplicate stored paper URL."
                );
            }

            paper["id"] = id;

            unsigned long long number =
                std::stoull(id.substr(6));

            nextId = std::max(
                nextId,
                number + 1
            );

            indexPaper(*initialIndex, paper);
        }

        currentIndex = initialIndex;
    }


    // ==================================================
    // DYNAMIC DOCUMENT INSERTION
    // ==================================================

    std::string add(const Json& input)
    {
        Json paper = validatePaper(input);

        // Serialize writers to prevent duplicate IDs.

        std::lock_guard<std::mutex> lock(writerMutex);

        auto previousIndex =
            std::atomic_load(&currentIndex);

        const std::string url =
            paper.at("url").get<std::string>();

        if (previousIndex->existingUrls.count(url))
        {
            throw std::invalid_argument(
                "This paper has already been added."
            );
        }

        const std::string id =
            "local-" + std::to_string(nextId);

        paper["id"] = id;

        // Copy only the small incremental index.
        // Readers continue using the previous snapshot.

        auto updatedIndex =
            std::make_shared<IndexData>(*previousIndex);

        indexPaper(*updatedIndex, paper);

        // Finish disk storage before publishing changes.

        savePaper(paper);

        std::shared_ptr<const IndexData> published =
            updatedIndex;

        std::atomic_store(
            &currentIndex,
            published
        );

        ++nextId;

        return id;
    }


    // ==================================================
    // STRICT MULTI-WORD SEARCH
    // ==================================================

    std::vector<Json> search(
        const std::string& query
    ) const
    {
        const auto snapshot =
            std::atomic_load(&currentIndex);

        const auto tokens = tokenize(query);

        std::unordered_set<std::string> uniqueTokens(
            tokens.begin(),
            tokens.end()
        );

        if (uniqueTokens.empty())
        {
            return {};
        }

        // Count how many distinct query terms
        // occur in each document.

        std::unordered_map<std::string, size_t> matches;

        for (const auto& word : uniqueTokens)
        {
            auto found =
                snapshot->invertedIndex.find(word);

            // A missing required word rules out every match.

            if (found == snapshot->invertedIndex.end())
            {
                return {};
            }

            for (const auto& id : found->second)
            {
                matches[id]++;
            }
        }

        std::vector<std::string> matchingIds;

        for (const auto& entry : matches)
        {
            // All distinct query words must be present.

            if (entry.second == uniqueTokens.size())
            {
                matchingIds.push_back(entry.first);
            }
        }

        // Stable ordering for consistent pagination.

        std::sort(
            matchingIds.begin(),
            matchingIds.end()
        );

        std::vector<Json> results;

        results.reserve(matchingIds.size());

        for (const auto& id : matchingIds)
        {
            results.push_back(
                snapshot->documents.at(id)
            );
        }

        return results;
    }


    // ==================================================
    // INDEX STATISTICS
    // ==================================================

    size_t paperCount() const
    {
        return std::atomic_load(
            &currentIndex
        )->documents.size();
    }


    size_t wordCount() const
    {
        return std::atomic_load(
            &currentIndex
        )->invertedIndex.size();
    }
};