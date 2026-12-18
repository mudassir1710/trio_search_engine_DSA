#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "similar_papers.h"

using namespace std;

int failures = 0;

void check(bool condition, const string& description)
{
    if (condition)
    {
        cout << "[PASS] " << description << '\n';
    }
    else
    {
        cout << "[FAIL] " << description << '\n';
        failures++;
    }
}

int main(int argc, char* argv[])
{
    if (argc < 2 || argc > 3)
    {
        cerr << "Usage: test_similar_papers.exe "
             << "SEMANTIC_INDEX [DOCUMENT_ID]\n";

        return 1;
    }

    cout << "\n========================================\n";
    cout << "   FOLIO | SIMILAR PAPERS TEST\n";
    cout << "========================================\n\n";

    // First verify the algorithm using predictable vectors.
    vector<SemanticDocument> sample = {
        {"A", {1.0f, 0.0f}},
        {"B", {0.8f, 0.6f}},
        {"C", {0.0f, 1.0f}},
        {"D", {-1.0f, 0.0f}}
    };

    unordered_map<string, size_t> sampleLookup;

    buildSemanticDocumentLookup(sample, sampleLookup);

    auto sampleResults = findSimilarPapers(
        "A",
        sample,
        sampleLookup,
        2
    );

    check(
        sampleResults.size() == 2,
        "Correct number of sample recommendations"
    );

    check(
        sampleResults.size() == 2 &&
        sampleResults[0].docId == "B" &&
        sampleResults[1].docId == "C",
        "Correct similarity ranking"
    );

    check(
        !sampleResults.empty() &&
        abs(sampleResults[0].similarity - 0.8f) < 0.0001f,
        "Correct cosine similarity"
    );

    check(
        findSimilarPapers(
            "unknown",
            sample,
            sampleLookup
        ).empty(),
        "Unknown document handled"
    );

    check(
        findSimilarPapers(
            "A",
            sample,
            sampleLookup,
            0
        ).empty(),
        "Zero recommendation limit handled"
    );

    // Now test the actual semantic index.
    cout << "\nLoading full semantic index...\n\n";

    vector<SemanticDocument> documents;

    if (!loadSemanticIndex(argv[1], documents, 300))
    {
        cerr << "Could not load semantic index.\n";
        return 1;
    }

    if (documents.empty())
    {
        cerr << "Semantic index is empty.\n";
        return 1;
    }

    unordered_map<string, size_t> lookup;

    buildSemanticDocumentLookup(documents, lookup);

    cout << "\nDocuments loaded: " << documents.size() << '\n';
    cout << "Lookup entries: " << lookup.size() << "\n\n";

    check(
        lookup.size() == documents.size(),
        "All document IDs are unique"
    );

    string sourceId = argc == 3
        ? argv[2]
        : documents.front().docId;

    if (lookup.find(sourceId) == lookup.end())
    {
        cerr << "Document ID does not exist: "
             << sourceId << '\n';

        return 1;
    }

    cout << "\nSelected document ID: " << sourceId << '\n';

    auto start = chrono::steady_clock::now();

    auto results = findSimilarPapers(
        sourceId,
        documents,
        lookup,
        5
    );

    auto finish = chrono::steady_clock::now();

    double elapsedMs =
        chrono::duration<double, milli>(
            finish - start
        ).count();

    cout << "\n";
    cout << left
         << setw(10) << "Rank"
         << setw(20) << "Document ID"
         << "Cosine similarity\n";

    cout << string(50, '-') << '\n';

    bool excludesOriginal = true;
    bool descending = true;
    bool validScores = true;
    bool validIds = true;

    unordered_set<string> uniqueIds;

    for (size_t i = 0; i < results.size(); i++)
    {
        const auto& result = results[i];

        cout << left
             << setw(10) << i + 1
             << setw(20) << result.docId
             << fixed << setprecision(6)
             << result.similarity << '\n';

        if (result.docId == sourceId)
            excludesOriginal = false;

        if (i > 0 &&
            result.similarity > results[i - 1].similarity)
        {
            descending = false;
        }

        if (!isfinite(result.similarity) ||
            result.similarity < -1.0001f ||
            result.similarity > 1.0001f)
        {
            validScores = false;
        }

        if (lookup.find(result.docId) == lookup.end())
            validIds = false;

        uniqueIds.insert(result.docId);
    }

    cout << "\nRecommendation time: "
         << fixed << setprecision(2)
         << elapsedMs << " ms\n\n";

    check(
        results.size() == 5,
        "Five recommendations returned"
    );

    check(
        excludesOriginal,
        "Original paper excluded"
    );

    check(
        descending,
        "Recommendations sorted by similarity"
    );

    check(
        validScores,
        "Cosine similarity scores are valid"
    );

    check(
        validIds,
        "Recommended document IDs exist"
    );

    check(
        uniqueIds.size() == results.size(),
        "No duplicate recommendations"
    );

    cout << "\n========================================\n";

    if (failures == 0)
    {
        cout << "All similar paper tests passed.\n";
        return 0;
    }

    cout << failures << " test(s) failed.\n";

    return 1;
}