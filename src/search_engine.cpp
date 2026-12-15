
#include <iostream>
#include <fstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <chrono>
#include <cstdlib>
#include <cmath>

#include "tokenizer.h"
#include "semantic_search.h"
#include "ranking.h"
#include "autocomplete.h"
#include "third_party/json.hpp"

using namespace std;
using json = nlohmann::json;
namespace fs = std::filesystem;

// Stage 1 keeps this many papers for detailed ranking.
const int RERANK_LIMIT = 300;
const int RESULTS_SHOWN = 10;

// Full semantic scan only when keyword matches are below this value.
const int SEMANTIC_FALLBACK_BELOW = 1;
const int SEMANTIC_FALLBACK_SIZE = 50;


// ======================================================
// TIME MEASUREMENT HELPER
// ======================================================

double getMilliseconds(chrono::steady_clock::time_point start)
{
    return chrono::duration<double, milli>(
        chrono::steady_clock::now() - start
    ).count();
}


// ======================================================
// STEP 1: LOAD LEXICON
// ======================================================

bool loadLexicon(
    const string& filename,
    unordered_map<string, int>& wordToId
)
{
    ifstream file(filename);

    if (!file.is_open())
    {
        cout << "Could not open lexicon file.\n";
        return false;
    }

    string word;
    int wordId;

    while (file >> word >> wordId)
    {
        wordToId[word] = wordId;
    }

    return true;
}


// ======================================================
// STEP 2: LOAD DOCUMENT OFFSETS
// ======================================================

bool loadOffsets(
    const string& filename,
    unordered_map<int, long long>& documentOffsets
)
{
    ifstream file(filename);

    if (!file.is_open())
    {
        cout << "Could not open offsets file.\n";
        return false;
    }

    int docId;
    long long offset;

    while (file >> docId >> offset)
    {
        documentOffsets[docId] = offset;
    }

    return true;
}


// ======================================================
// LOAD THE WHOLE INVERTED INDEX INTO MEMORY
// ======================================================

bool loadBarrels(
    const string& folder,
    unordered_map<int, vector<Posting>>& index
)
{
    error_code error;

    for (const auto& entry : fs::directory_iterator(folder, error))
    {
        if (entry.path().extension() != ".tsv")
            continue;

        ifstream file(entry.path(), ios::binary);
        string line;

        while (getline(file, line))
        {
            // Each row contains six columns.
            const char* text = line.c_str();
            char* end = nullptr;
            long values[6];

            for (long& value : values)
            {
                value = strtol(text, &end, 10);

                if (end == text)
                    return false;

                text = end;
            }

            index[values[0]].push_back(
                {
                    static_cast<int>(values[1]),
                    static_cast<int>(values[2]),
                    static_cast<int>(values[3])
                }
            );
        }
    }

    // Sort postings by document ID.
    for (auto& entry : index)
    {
        sort(
            entry.second.begin(),
            entry.second.end(),
            [](const Posting& a, const Posting& b)
            {
                return a.docId < b.docId;
            }
        );
    }

    return !error && !index.empty();
}


// ======================================================
// SHOW ONE RESULT
// ======================================================

void showPaper(
    int docId,
    const unordered_map<int, long long>& offsets,
    ifstream& documents
)
{
    auto found = offsets.find(docId);
    string line;

    if (found == offsets.end())
        return;

    documents.clear();
    documents.seekg(found->second);

    if (!getline(documents, line))
        return;

    json paper = json::parse(line, nullptr, false);

    if (paper.is_discarded())
        return;

    cout << stringOrEmpty(paper, "title") << "\n"
         << stringOrEmpty(paper, "authors") << " | "
         << stringOrEmpty(paper, "update_date") << "\n"
         << stringOrEmpty(paper, "abstract").substr(0, 200)
         << "...\n";
}


// ======================================================
// MAIN FUNCTION
// ======================================================

int main(int argc, char* argv[])
{
    if (argc != 7)
    {
        cout << "Usage: search_engine LEXICON OFFSETS DOCUMENTS "
             << "BARREL_FOLDER SEMANTIC_INDEX FASTTEXT_MODEL\n";

        return 1;
    }


    // ==================================================
    // STARTUP: LOAD EVERYTHING ONCE
    // ==================================================

    cout << "Loading (this happens only once)...\n";

    auto startupStart = chrono::steady_clock::now();
    auto operationStart = startupStart;

    unordered_map<string, int> wordToId;
    unordered_map<int, long long> offsets;
    unordered_map<int, vector<Posting>> index;

    vector<PaperInfo> papers;

    double averageTitle = 0.0;
    double averageAbstract = 0.0;

    long long latestDate = -1;
    int totalDocuments = 0;


    // Load lexicon.
    operationStart = chrono::steady_clock::now();

    if (!loadLexicon(argv[1], wordToId))
        return 1;

    cout << "Lexicon loading: "
         << getMilliseconds(operationStart) << " ms\n";


    // Load document offsets.
    operationStart = chrono::steady_clock::now();

    if (!loadOffsets(argv[2], offsets))
        return 1;

    cout << "Offsets loading: "
         << getMilliseconds(operationStart) << " ms\n";


    // Load inverted index.
    operationStart = chrono::steady_clock::now();

    if (!loadBarrels(argv[4], index))
        return 1;

    cout << "Inverted index loading: "
         << getMilliseconds(operationStart) << " ms\n";


    // Load paper information.
    operationStart = chrono::steady_clock::now();

    if (!loadPaperInformation(
            argv[3],
            wordToId,
            papers,
            averageTitle,
            averageAbstract,
            latestDate,
            totalDocuments))
    {
        return 1;
    }

    cout << "Paper information loading: "
         << getMilliseconds(operationStart) << " ms\n";


    // Load FastText embeddings.
    EmbeddingModel model;

    operationStart = chrono::steady_clock::now();

    if (!loadFastTextVectors(argv[6], wordToId, model))
        return 1;

    cout << "FastText loading: "
         << getMilliseconds(operationStart) << " ms\n";


    // Load semantic index and prepare document vectors.
    operationStart = chrono::steady_clock::now();

    const size_t dimensions = model.dimensions;

    vector<float> vectors(
        papers.size() * dimensions,
        0.0f
    );

    vector<char> hasVector(papers.size(), 0);

    {
        vector<SemanticDocument> loaded;

        if (!loadSemanticIndex(argv[5], loaded, model.dimensions))
            return 1;

        for (SemanticDocument& document : loaded)
        {
            int docId = atoi(document.docId.c_str());

            if (docId >= 0 &&
                docId < static_cast<int>(papers.size()))
            {
                copy(
                    document.documentVector.begin(),
                    document.documentVector.end(),
                    vectors.begin() + docId * dimensions
                );

                hasVector[docId] = 1;
            }

            vector<float>().swap(document.documentVector);
        }
    }

    cout << "Semantic index loading and preparation: "
         << getMilliseconds(operationStart) << " ms\n";


    // Open document file.
    ifstream documents(argv[3], ios::binary);


    // Reusable arrays for searching.
    vector<float> score(papers.size(), 0.0f);

    vector<int> matched(papers.size(), 0);
    vector<int> inTitle(papers.size(), 0);

    vector<int> touched;
    touched.reserve(papers.size());


    // Build autocomplete.
    Autocomplete autocomplete;

    operationStart = chrono::steady_clock::now();

    autocomplete.build(argv[3]);

    cout << "Autocomplete preparation: "
         << getMilliseconds(operationStart) << " ms\n";


    cout << "Total startup time: "
         << getMilliseconds(startupStart) << " ms\n";

    cout << "\nReady: " << totalDocuments << " papers.\n";


    // ==================================================
    // QUERY LOOP
    // ==================================================

    string query;

    while (cout << "\nSearch (empty line to exit): " &&
           getline(cin, query) &&
           !query.empty())
    {
        // Show autocomplete suggestions.
        if (query.back() == '?')
        {
            query.pop_back();

            for (const string& suggestion : autocomplete.suggest(query))
                cout << "  " << suggestion << "\n";

            continue;
        }


        // Start measuring this search.
        auto start = chrono::steady_clock::now();
        auto phaseStart = start;


        // ==================================================
        // STEP 1: KEYWORD PROCESSING
        // ==================================================

        vector<string> words = contentWords(query);

        vector<QueryConcept> concepts;
        unordered_set<string> usedForms;

        string cleanQuery;

        for (const string& word : words)
        {
            cleanQuery += word + " ";

            if (usedForms.count(word))
                continue;

            QueryConcept item;
            item.word = word;

            for (const string& form : wordForms(word))
            {
                usedForms.insert(form);

                auto id = wordToId.find(form);

                if (id == wordToId.end())
                    continue;

                item.formIds.push_back(id->second);

                auto list = index.find(id->second);

                if (list != index.end())
                    mergePostings(item.postings, list->second);
            }

            if (!item.postings.empty())
                concepts.push_back(move(item));
        }

        double keywordProcessingTime =
            getMilliseconds(phaseStart);


        // ==================================================
        // STEP 2: INITIAL KEYWORD SCORING
        // ==================================================

        phaseStart = chrono::steady_clock::now();

        touched.clear();

        const int conceptCount =
            static_cast<int>(concepts.size());

        for (const QueryConcept& item : concepts)
        {
            float df = static_cast<float>(item.postings.size());

            float idf = log(
                1.0f +
                (totalDocuments - df + 0.5f) / (df + 0.5f)
            );

            for (const Posting& p : item.postings)
            {
                if (p.docId < 0 ||
                    p.docId >= static_cast<int>(papers.size()))
                {
                    continue;
                }

                if (matched[p.docId]++ == 0)
                    touched.push_back(p.docId);

                if (p.titleCount > 0)
                    inTitle[p.docId]++;

                float length = 0.25f + 0.75f *
                    papers[p.docId].abstractLength /
                    static_cast<float>(averageAbstract);

                float tf =
                    3.0f * p.titleCount +
                    p.abstractCount / length;

                score[p.docId] +=
                    idf * tf * 2.2f / (tf + 1.2f);
            }
        }


        // ==================================================
        // STEP 3: CANDIDATE SELECTION
        // ==================================================

        vector<pair<float, int>> first;

        first.reserve(touched.size());

        for (int docId : touched)
        {
            float value = score[docId];

            if (matched[docId] == conceptCount)
                value += 1000.0f;

            if (inTitle[docId] == conceptCount)
                value += 1000.0f;

            first.push_back({ value, docId });
        }

        size_t keep = min<size_t>(
            RERANK_LIMIT,
            first.size()
        );

        partial_sort(
            first.begin(),
            first.begin() + keep,
            first.end(),
            greater<pair<float, int>>()
        );

        vector<int> candidates;

        for (size_t i = 0; i < keep; i++)
            candidates.push_back(first[i].second);

        double candidateSelectionTime =
            getMilliseconds(phaseStart);


        // ==================================================
        // STEP 4: SEMANTIC SEARCH
        // ==================================================

        phaseStart = chrono::steady_clock::now();

        vector<float> queryVector;

        bool semantic = createQueryVector(
            cleanQuery,
            wordToId,
            model,
            queryVector
        );

        auto similarity = [&](int docId)
        {
            const float* v = &vectors[docId * dimensions];

            float sum = 0.0f;

            for (size_t i = 0; i < dimensions; i++)
                sum += queryVector[i] * v[i];

            return sum;
        };


        // Full semantic scan only when keywords find nothing.
        if (semantic &&
            touched.size() < SEMANTIC_FALLBACK_BELOW)
        {
            vector<pair<float, int>> nearest;

            nearest.reserve(papers.size());

            for (int docId = 0;
                 docId < static_cast<int>(papers.size());
                 docId++)
            {
                if (hasVector[docId] &&
                    matched[docId] == 0)
                {
                    nearest.push_back({
                        similarity(docId),
                        docId
                    });
                }
            }

            size_t take = min<size_t>(
                SEMANTIC_FALLBACK_SIZE,
                nearest.size()
            );

            partial_sort(
                nearest.begin(),
                nearest.begin() + take,
                nearest.end(),
                greater<pair<float, int>>()
            );

            for (size_t i = 0; i < take; i++)
                candidates.push_back(nearest[i].second);
        }


        // Calculate semantic scores for candidates.
        unordered_map<int, double> semanticScores;

        if (semantic)
        {
            for (int docId : candidates)
            {
                if (hasVector[docId])
                    semanticScores[docId] = similarity(docId);
            }
        }

        double semanticProcessingTime =
            getMilliseconds(phaseStart);


        // ==================================================
        // STEP 5: DETAILED RANKING
        // ==================================================

        phaseStart = chrono::steady_clock::now();

        vector<RankedPaper> ranked = rankPapers(
            candidates,
            semanticScores,
            concepts,
            papers,
            totalDocuments,
            averageTitle,
            averageAbstract,
            latestDate
        );

        double rankingTime =
            getMilliseconds(phaseStart);


        // ==================================================
        // STEP 6: RESET SEARCH ARRAYS
        // ==================================================

        phaseStart = chrono::steady_clock::now();

        for (int docId : touched)
        {
            score[docId] = 0.0f;
            matched[docId] = 0;
            inTitle[docId] = 0;
        }

        double resetTime =
            getMilliseconds(phaseStart);


        // ==================================================
        // STEP 7: TOTAL SEARCH TIME
        // ==================================================

        double milliseconds =
            getMilliseconds(start);


        // ==================================================
        // PERFORMANCE REPORT
        // ==================================================

        cout << "\n========== PERFORMANCE REPORT ==========\n";

        cout << "Keyword processing: "
             << keywordProcessingTime << " ms\n";

        cout << "Initial scoring: "
             << (candidateSelectionTime -
                 getMilliseconds(start) * 0.0) << " ms\n";

        cout << "Candidate selection: "
             << candidateSelectionTime << " ms\n";

        cout << "Semantic processing: "
             << semanticProcessingTime << " ms\n";

        cout << "Detailed ranking: "
             << rankingTime << " ms\n";

        cout << "Array reset: "
             << resetTime << " ms\n";

        cout << "Total search time: "
             << milliseconds << " ms\n";

        cout << "Keyword matches: "
             << touched.size() << "\n";

        cout << "Candidates reranked: "
             << candidates.size() << "\n";

        cout << "========================================\n";


        // ==================================================
        // STEP 8: DISPLAY RESULTS
        // ==================================================

        if (ranked.empty())
            cout << "No matching papers found.\n";

        int shown = min<int>(
            RESULTS_SHOWN,
            ranked.size()
        );

        for (int i = 0; i < shown; i++)
        {
            cout << "\n" << i + 1
                 << ". [Tier " << ranked[i].tier
                 << ": " << tierName(ranked[i].tier)
                 << "] ";

            showPaper(
                ranked[i].docId,
                offsets,
                documents
            );
        }
    }

    return 0;
}


// Compile:
// g++ -std=c++17 -O3 -march=native -ffast-math -Isrc src/search_engine.cpp -o search_engine.exe
