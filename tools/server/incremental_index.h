#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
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

    std::filesystem::path storageFolder;

    // Document ID -> complete paper.
    std::unordered_map<std::string, Json> documents;

    // Word -> IDs of papers containing that word.
    std::unordered_map<
        std::string,
        std::vector<std::string>
    > invertedIndex;

    // Prevent duplicate URLs among locally added papers.
    std::unordered_set<std::string> existingUrls;

    unsigned long long nextId = 1;

    // Protect the index when multiple HTTP requests arrive.
    mutable std::mutex indexMutex;


    static std::string trim(const std::string& text)
    {
        const std::string whitespace = " \t\r\n";

        size_t first = text.find_first_not_of(whitespace);

        if (first == std::string::npos)
        {
            return "";
        }

        size_t last = text.find_last_not_of(whitespace);

        return text.substr(first, last - first + 1);
    }


    static std::string readField(
        const Json& paper,
        const std::string& field,
        size_t maximumLength
    )
    {
        if (!paper.contains(field) ||
            !paper.at(field).is_string())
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

        // Only allow ordinary HTTP or HTTPS links.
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


    void indexPaper(const Json& paper)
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

        documents.emplace(id, paper);

        existingUrls.insert(url);

        // Reuse the project's existing tokenizer.
        std::vector<std::string> words = tokenize(
            title + " " + authors + " " + abstractText
        );

        // A document should appear only once per word.
        std::unordered_set<std::string> uniqueWords(
            words.begin(),
            words.end()
        );

        for (const std::string& word : uniqueWords)
        {
            invertedIndex[word].push_back(id);
        }
    }


    void savePaper(const Json& paper) const
    {
        const std::string id =
            paper.at("id").get<std::string>();

        std::filesystem::path finalPath =
            storageFolder / (id + ".json");

        std::filesystem::path temporaryPath =
            storageFolder / (id + ".tmp");

        if (std::filesystem::exists(finalPath))
        {
            throw std::runtime_error(
                "Document ID already exists."
            );
        }

        // Write to a temporary file first.
        // A failed write should not leave a partial JSON file.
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

    explicit IncrementalIndex(
        const std::filesystem::path& indexFolder
    )
        : storageFolder(indexFolder / "added_papers")
    {
        std::filesystem::create_directories(storageFolder);

        // Reconstruct the in-memory index after a restart.
        for (const auto& entry :
             std::filesystem::directory_iterator(storageFolder))
        {
            if (!entry.is_regular_file() ||
                entry.path().extension() != ".json")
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

            if (!std::regex_match(id, idPattern) ||
                entry.path().stem().string() != id)
            {
                throw std::runtime_error(
                    "Invalid stored document ID."
                );
            }

            if (existingUrls.count(
                    paper.at("url").get<std::string>()))
            {
                throw std::runtime_error(
                    "Duplicate stored paper URL."
                );
            }

            paper["id"] = id;

            unsigned long long number =
                std::stoull(id.substr(6));

            nextId = std::max(nextId, number + 1);

            indexPaper(paper);
        }
    }


    std::string add(const Json& input)
    {
        Json paper = validatePaper(input);

        std::lock_guard<std::mutex> lock(indexMutex);

        const std::string url =
            paper.at("url").get<std::string>();

        if (existingUrls.count(url))
        {
            throw std::invalid_argument(
                "This paper has already been added."
            );
        }

        std::string id =
            "local-" + std::to_string(nextId);

        paper["id"] = id;

        // Save successfully before publishing to searches.
        savePaper(paper);

        ++nextId;

        indexPaper(paper);

        return id;
    }


    std::vector<Json> search(
        const std::string& query
    ) const
    {
        std::vector<std::string> tokens =
            tokenize(query);

        std::unordered_set<std::string> uniqueTokens(
            tokens.begin(),
            tokens.end()
        );

        std::lock_guard<std::mutex> lock(indexMutex);

        // Document ID -> number of matching query words.
        std::unordered_map<std::string, int> scores;

        for (const std::string& word : uniqueTokens)
        {
            auto found = invertedIndex.find(word);

            if (found == invertedIndex.end())
            {
                continue;
            }

            for (const std::string& id : found->second)
            {
                scores[id]++;
            }
        }

        std::vector<std::pair<std::string, int>> ranked(
            scores.begin(),
            scores.end()
        );

        // More matching words receive a higher score.
        // Use ID as a consistent tie-breaker.
        std::sort(
            ranked.begin(),
            ranked.end(),
            [](const auto& a, const auto& b)
            {
                if (a.second != b.second)
                {
                    return a.second > b.second;
                }

                return a.first < b.first;
            }
        );

        std::vector<Json> results;

        for (const auto& item : ranked)
        {
            results.push_back(documents.at(item.first));
        }

        return results;
    }


    size_t paperCount() const
    {
        std::lock_guard<std::mutex> lock(indexMutex);

        return documents.size();
    }


    size_t wordCount() const
    {
        std::lock_guard<std::mutex> lock(indexMutex);

        return invertedIndex.size();
    }
};