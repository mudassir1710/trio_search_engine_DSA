#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "semantic_search.h"

// Find papers that are semantically similar to a selected paper.
//
// The semantic index already contains normalized document vectors.
// We reuse the existing cosine similarity and min-heap implementation.

inline std::vector<SemanticResult> findSimilarPapers(
    const std::string& sourceId,
    const std::vector<SemanticDocument>& documents,
    const std::unordered_map<std::string, std::size_t>& lookup,
    int limit = 5)
{
    std::vector<SemanticResult> recommendations;

    if (limit <= 0 || documents.empty())
        return recommendations;

    // Locate the selected paper using the existing hash table.
    auto found = lookup.find(sourceId);

    if (found == lookup.end())
        return recommendations;

    if (found->second >= documents.size())
        return recommendations;

    const SemanticDocument& source = documents[found->second];

    if (source.docId != sourceId || source.documentVector.empty())
        return recommendations;

    // Limit the number of recommendations returned.
    limit = std::min(limit, 20);

    // Request one extra result because the selected paper
    // will normally be its own closest match.
    auto candidates = searchSemantically(
        source.documentVector,
        documents,
        limit + 1
    );

    for (const auto& candidate : candidates)
    {
        // Never recommend the original paper to itself.
        if (candidate.docId == sourceId)
            continue;

        recommendations.push_back(candidate);

        if (static_cast<int>(recommendations.size()) >= limit)
            break;
    }

    return recommendations;
}