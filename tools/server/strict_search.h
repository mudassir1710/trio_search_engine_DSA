#pragma once

#include <algorithm>
#include <string>
#include <unordered_set>
#include <vector>

#include "ranking.h"
#include "tokenizer.h"


// ======================================================
// STRICT MULTI-WORD QUERY PROCESSING
// ======================================================

namespace StrictSearch
{

    // Retain all indexed query words, including stopwords.
    // Repeated words only need one posting-list lookup.

    inline std::vector<std::string> uniqueWords(
        const std::string& query
    )
    {
        std::vector<std::string> result;

        std::unordered_set<std::string> seen;

        for (const auto& word : tokenize(query))
        {
            if (seen.insert(word).second)
            {
                result.push_back(word);
            }
        }

        return result;
    }


    // Find documents present in every posting list.

    inline std::vector<int> intersect(
        const std::vector<QueryConcept>& concepts
    )
    {
        std::vector<int> candidates;

        if (concepts.empty())
        {
            return candidates;
        }

        // Sort pointers instead of copying posting lists.

        std::vector<const QueryConcept*> ordered;

        ordered.reserve(concepts.size());

        for (const auto& item : concepts)
        {
            if (item.postings.empty())
            {
                return {};
            }

            ordered.push_back(&item);
        }

        // Begin with the rarest query word.

        std::sort(
            ordered.begin(),
            ordered.end(),

            [](const QueryConcept* first,
               const QueryConcept* second)
            {
                return first->postings.size()
                    < second->postings.size();
            }
        );

        const auto& smallest =
            ordered.front()->postings;

        candidates.reserve(smallest.size());

        for (const auto& posting : smallest)
        {
            candidates.push_back(posting.docId);
        }

        // Intersect sorted lists using two pointers.

        for (
            size_t i = 1;
            i < ordered.size();
            ++i
        )
        {
            const auto& postings =
                ordered[i]->postings;

            std::vector<int> intersection;

            intersection.reserve(
                std::min(
                    candidates.size(),
                    postings.size()
                )
            );

            size_t left = 0;
            size_t right = 0;

            while (
                left < candidates.size() &&
                right < postings.size()
            )
            {
                int candidateId = candidates[left];

                int postingId = postings[right].docId;

                if (candidateId == postingId)
                {
                    intersection.push_back(candidateId);

                    ++left;
                    ++right;
                }
                else if (candidateId < postingId)
                {
                    ++left;
                }
                else
                {
                    ++right;
                }
            }

            candidates.swap(intersection);

            // No document can satisfy the remaining terms.

            if (candidates.empty())
            {
                break;
            }
        }

        return candidates;
    }

}