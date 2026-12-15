#pragma once

// Query autocomplete: a trie over words and phrases taken from paper titles.
// Every node stores its best suggestions, so a lookup only walks the prefix.

#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "tokenizer.h"
#include "third_party/json.hpp"

class Autocomplete
{
    static const int TOP = 5;

    struct Node
    {
        std::vector<std::pair<char, int>> children;
        std::vector<int> best;          // indexes into phrases
    };

    std::vector<Node> nodes = std::vector<Node>(1);
    std::vector<std::string> phrases;

    int child(int node, char c) const
    {
        for (const auto& edge : nodes[node].children)
            if (edge.first == c)
                return edge.second;
        return -1;
    }

    // Must be called from most to least frequent.
    void insert(const std::string& phrase)
    {
        int id = static_cast<int>(phrases.size());
        phrases.push_back(phrase);
        int node = 0;

        for (char c : phrase)
        {
            int next = child(node, c);

            if (next < 0)
            {
                next = static_cast<int>(nodes.size());
                nodes[node].children.push_back({ c, next });
                nodes.push_back(Node());
            }

            node = next;

            if (nodes[node].best.size() < TOP)
                nodes[node].best.push_back(id);
        }
    }

    std::vector<std::string> lookup(const std::string& prefix) const
    {
        std::vector<std::string> result;
        int node = 0;

        for (char c : prefix)
        {
            node = child(node, c);

            if (node < 0)
                return result;
        }

        for (int id : nodes[node].best)
            result.push_back(phrases[id]);

        return result;
    }

public:
    // Call once at startup with documents.jsonl.
    bool build(const std::string& documentsFile)
    {
        static const std::vector<std::string> filler = {
            "a", "an", "and", "as", "at", "by", "for", "from", "in", "is",
            "of", "on", "or", "the", "to", "via", "with", "using" };

        auto isFiller = [&](const std::string& w)
        {
            return std::find(filler.begin(), filler.end(), w) != filler.end();
        };

        std::ifstream file(documentsFile, std::ios::binary);

        if (!file.is_open())
            return false;

        std::unordered_map<std::string, int> counts;
        std::string line;

        while (std::getline(file, line))
        {
            auto paper = nlohmann::json::parse(line, nullptr, false);

            if (paper.is_discarded() || !paper.contains("title") ||
                !paper["title"].is_string())
                continue;

            std::vector<std::string> words =
                tokenize(paper["title"].get<std::string>());

            // Phrases of 1 to 3 words that do not start or end with filler.
            for (size_t i = 0; i < words.size(); i++)
            {
                std::string phrase;

                for (size_t j = i; j < words.size() && j < i + 3; j++)
                {
                    phrase += (j > i ? " " : "") + words[j];

                    if (!isFiller(words[i]) && !isFiller(words[j]))
                        counts[phrase]++;
                }
            }
        }

        std::vector<std::pair<int, std::string>> sorted;

        for (const auto& entry : counts)
        {
            // Keep all single words, but only repeated phrases.
            if (entry.second >= 2 || entry.first.find(' ') == std::string::npos)
                sorted.push_back({ entry.second, entry.first });
        }

        std::sort(sorted.begin(), sorted.end(),
            [](const std::pair<int, std::string>& a,
               const std::pair<int, std::string>& b)
            {
                return a.first != b.first ? a.first > b.first : a.second < b.second;
            });

        for (const auto& entry : sorted)
            insert(entry.second);

        return true;
    }

    // Call on every keystroke.
    std::vector<std::string> suggest(const std::string& typed) const
    {
        std::string text;

        for (char c : typed)
        {
            if (std::isalnum(static_cast<unsigned char>(c)))
                text += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            else if (!text.empty() && text.back() != ' ')
                text += ' ';
        }

        if (text.empty())
            return {};

        std::vector<std::string> result = lookup(text);

        // No phrase matches the whole input: complete the last word only.
        size_t space = text.rfind(' ');

        if (result.empty() && space != std::string::npos && space + 1 < text.size())
        {
            for (const std::string& s : lookup(text.substr(space + 1)))
                result.push_back(text.substr(0, space + 1) + s);
        }

        return result;
    }
};