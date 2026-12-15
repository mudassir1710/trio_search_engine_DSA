
#pragma once

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <queue>
#include <utility>
#include <cstdint>

#include "tokenizer.h"
#include "embedding_loader.h"

using namespace std;


// One paper's normalized semantic vector.
struct SemanticDocument
{
    string docId;
    vector<float> documentVector;
};


// One semantic search result.
struct SemanticResult
{
    string docId;
    float similarity;
};


// Normalize a vector once.
// After normalization, cosine similarity becomes a dot product.
bool normalizeVector(vector<float>& values)
{
    double magnitudeSquared = 0.0;

    for (float value : values)
    {
        magnitudeSquared +=
            static_cast<double>(value) * value;
    }

    if (magnitudeSquared <= 0.0)
        return false;

    float magnitude =
        static_cast<float>(sqrt(magnitudeSquared));

    for (float& value : values)
        value /= magnitude;

    return true;
}


// --------------------------------------------------
// STEP 1: LOAD BINARY SEMANTIC INDEX
// --------------------------------------------------

bool loadSemanticIndex(
    const string& filePath,
    vector<SemanticDocument>& documents,
    int dimensions)
{
    ifstream file(filePath, ios::binary);

    if (!file.is_open())
    {
        cout << "Could not open binary semantic index.\n";
        return false;
    }

    // --------------------------------------
    // READ FILE HEADER
    // --------------------------------------

    char magic[8];

    const char expectedMagic[8] =
    {
        'S', 'E', 'M', 'I', 'D', 'X', '0', '1'
    };

    int32_t storedDimensions;
    uint64_t documentCount;

    file.read(magic, sizeof(magic));

    file.read(
        reinterpret_cast<char*>(&storedDimensions),
        sizeof(storedDimensions)
    );

    file.read(
        reinterpret_cast<char*>(&documentCount),
        sizeof(documentCount)
    );

    // Check whether the file has the correct format.
    if (!file ||
        !equal(magic, magic + 8, expectedMagic))
    {
        cout << "Invalid semantic index file.\n";
        return false;
    }

    // Check vector dimensions.
    if (storedDimensions != dimensions)
    {
        cout << "Semantic index dimensions do not match.\n";
        return false;
    }

    // Prevent unreasonable memory allocation.
    if (documentCount > 10000000)
    {
        cout << "Invalid number of semantic documents.\n";
        return false;
    }

    // --------------------------------------
    // READ DOCUMENT VECTORS
    // --------------------------------------

    documents.clear();

    documents.reserve(
        static_cast<size_t>(documentCount)
    );

    for (uint64_t i = 0; i < documentCount; i++)
    {
        uint32_t idLength;

        // Read the length of the document ID.
        file.read(
            reinterpret_cast<char*>(&idLength),
            sizeof(idLength)
        );

        if (!file || idLength == 0 || idLength > 1000000)
        {
            cout << "Invalid document ID in semantic index.\n";
            return false;
        }

        SemanticDocument document;

        // Read the document ID.
        document.docId.resize(idLength);

        file.read(
            &document.docId[0],
            idLength
        );

        if (!file)
        {
            cout << "Error reading document ID.\n";
            return false;
        }

        // Read the document's vector.
        document.documentVector.resize(dimensions);

        file.read(
            reinterpret_cast<char*>(
                document.documentVector.data()
            ),
            static_cast<streamsize>(
                dimensions * sizeof(float)
            )
        );

        if (!file)
        {
            cout << "Error reading document vector.\n";
            return false;
        }

        // Normalize the vector once at startup.
        if (!normalizeVector(document.documentVector))
            continue;

        documents.push_back(move(document));
    }

    cout << "Semantic documents loaded: "
         << documents.size() << "\n";

    return !documents.empty();
}


// --------------------------------------------------
// STEP 2: CREATE A NORMALIZED QUERY VECTOR
// --------------------------------------------------

bool createQueryVector(
    const string& query,
    const unordered_map<string, int>& wordToId,
    const EmbeddingModel& model,
    vector<float>& queryVector)
{
    vector<string> words = tokenize(query);

    if (words.empty())
    {
        queryVector.clear();
        return false;
    }

    queryVector.assign(model.dimensions, 0.0f);

    int wordsFound = 0;

    for (const string& word : words)
    {
        auto found = wordToId.find(word);

        if (found == wordToId.end())
            continue;

        const vector<float>* wordVector =
            model.getVector(found->second);

        if (wordVector == nullptr ||
            wordVector->size() !=
                static_cast<size_t>(model.dimensions))
        {
            continue;
        }

        for (int i = 0; i < model.dimensions; i++)
            queryVector[i] += (*wordVector)[i];

        wordsFound++;
    }

    if (wordsFound == 0)
    {
        queryVector.clear();
        return false;
    }

    // Average the available word vectors.
    for (float& value : queryVector)
        value /= wordsFound;

    // Normalize the query vector.
    if (!normalizeVector(queryVector))
    {
        queryVector.clear();
        return false;
    }

    return true;
}


// --------------------------------------------------
// STEP 3: DOT PRODUCT = COSINE SIMILARITY
// --------------------------------------------------

// Both vectors must be normalized first.
// Document vectors are normalized when the index loads.
// Query vectors are normalized when they are created.

float calculateCosineSimilarity(
    const vector<float>& queryVector,
    const vector<float>& documentVector)
{
    if (queryVector.size() != documentVector.size())
        return 0.0f;

    float dotProduct = 0.0f;

    for (size_t i = 0; i < queryVector.size(); i++)
        dotProduct += queryVector[i] * documentVector[i];

    return dotProduct;
}


// --------------------------------------------------
// STEP 4: TOP-K SEARCH USING A MIN-HEAP
// --------------------------------------------------

vector<SemanticResult> searchSemantically(
    const vector<float>& queryVector,
    const vector<SemanticDocument>& documents,
    int topK)
{
    vector<SemanticResult> results;

    if (topK <= 0 || queryVector.empty())
        return results;

    // A min-heap keeps the weakest selected result at the top.
    auto compare = [](
        const SemanticResult& a,
        const SemanticResult& b)
    {
        return a.similarity > b.similarity;
    };

    priority_queue<
        SemanticResult,
        vector<SemanticResult>,
        decltype(compare)
    > bestResults(compare);

    for (const SemanticDocument& document : documents)
    {
        if (document.documentVector.size() != queryVector.size())
            continue;

        float similarity = calculateCosineSimilarity(
            queryVector,
            document.documentVector
        );

        SemanticResult result{
            document.docId,
            similarity
        };

        if (static_cast<int>(bestResults.size()) < topK)
        {
            bestResults.push(move(result));
        }
        else if (similarity > bestResults.top().similarity)
        {
            bestResults.pop();
            bestResults.push(move(result));
        }
    }

    // Extract results from weakest to strongest.
    while (!bestResults.empty())
    {
        results.push_back(bestResults.top());
        bestResults.pop();
    }

    // Return strongest first.
    reverse(results.begin(), results.end());

    return results;
}


// --------------------------------------------------
// STEP 5: BUILD DOCUMENT-ID LOOKUP
// --------------------------------------------------

void buildSemanticDocumentLookup(
    const vector<SemanticDocument>& documents,
    unordered_map<string, size_t>& documentLookup)
{
    documentLookup.clear();
    documentLookup.reserve(documents.size());

    for (size_t i = 0; i < documents.size(); i++)
        documentLookup.emplace(documents[i].docId, i);
}


// --------------------------------------------------
// STEP 6: GET ONE DOCUMENT'S SEMANTIC SCORE
// --------------------------------------------------

float getDocumentSemanticScore(
    const string& docId,
    const vector<float>& queryVector,
    const vector<SemanticDocument>& documents,
    const unordered_map<string, size_t>& documentLookup)
{
    auto found = documentLookup.find(docId);

    if (found == documentLookup.end())
        return 0.0f;

    return calculateCosineSimilarity(
        queryVector,
        documents[found->second].documentVector
    );
}
