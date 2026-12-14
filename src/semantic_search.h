#pragma once

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>

#include "tokenizer.h"
#include "embedding_loader.h"

using namespace std;

// Stores one paper's semantic vector.
struct SemanticDocument
{
    string docId;
    vector<float> documentVector;
};

// Stores a paper and its similarity score.
struct SemanticResult
{
    string docId;
    float similarity;
};


// --------------------------------------------------
// STEP 1: LOAD THE SEMANTIC INDEX
// --------------------------------------------------

bool loadSemanticIndex(
    const string& filePath,
    vector<SemanticDocument>& documents,
    int dimensions)
{
    ifstream file(filePath);

    if (!file.is_open())
    {
        cout << "Could not open semantic index.\n";
        return false;
    }

    string line;

    while (getline(file, line))
    {
        if (line.empty())
            continue;

        stringstream row(line);

        SemanticDocument document;

        // Read document ID.
        getline(row, document.docId, '\t');

        if (document.docId.empty())
            continue;

        // Read the vector values.
        float value;
        bool valid = true;

        for (int i = 0; i < dimensions; i++)
        {
            if (!(row >> value) || !isfinite(value))
            {
                valid = false;
                break;
            }

            document.documentVector.push_back(value);
        }

        // Only accept complete vectors.
        if (valid && document.documentVector.size() == dimensions)
        {
            documents.push_back(document);
        }
    }

    if (file.bad())
    {
        cout << "Error while reading semantic index.\n";
        return false;
    }

    cout << "Semantic documents loaded: "
         << documents.size() << "\n";

    return !documents.empty();
}


// --------------------------------------------------
// STEP 2: CREATE THE QUERY VECTOR
// --------------------------------------------------

bool createQueryVector(
    const string& query,
    const unordered_map<string, int>& wordToId,
    const EmbeddingModel& model,
    vector<float>& queryVector)
{
    // Convert the query into individual words.
    vector<string> words = tokenize(query);

    if (words.empty())
    {
        cout << "Query contains no valid words.\n";
        return false;
    }

    // Start with a vector of zeroes.
    queryVector.assign(model.dimensions, 0.0f);

    int wordsFound = 0;

    for (const string& word : words)
    {
        // Check whether this word exists in our lexicon.
        auto it = wordToId.find(word);

        if (it == wordToId.end())
            continue;

        int wordId = it->second;

        // Get the word's FastText vector.
        const vector<float>* wordVector =
            model.getVector(wordId);

        if (wordVector == nullptr)
            continue;

        // Add the word vector to the query vector.
        for (int i = 0; i < model.dimensions; i++)
        {
            queryVector[i] += (*wordVector)[i];
        }

        wordsFound++;
    }

    if (wordsFound == 0)
    {
        cout << "No query words have available embeddings.\n";
        queryVector.clear();
        return false;
    }

    // Calculate the average vector.
    for (int i = 0; i < model.dimensions; i++)
    {
        queryVector[i] /= wordsFound;
    }

    cout << "Query words with embeddings: "
         << wordsFound << "\n";

    return true;
}


// --------------------------------------------------
// STEP 3: CALCULATE COSINE SIMILARITY
// --------------------------------------------------

float calculateCosineSimilarity(
    const vector<float>& queryVector,
    const vector<float>& documentVector)
{
    if (queryVector.size() != documentVector.size())
        return 0.0f;

    float dotProduct = 0.0f;
    float queryMagnitude = 0.0f;
    float documentMagnitude = 0.0f;

    for (int i = 0; i < queryVector.size(); i++)
    {
        dotProduct += queryVector[i] * documentVector[i];

        queryMagnitude +=
            queryVector[i] * queryVector[i];

        documentMagnitude +=
            documentVector[i] * documentVector[i];
    }

    queryMagnitude = sqrt(queryMagnitude);
    documentMagnitude = sqrt(documentMagnitude);

    // Avoid division by zero.
    if (queryMagnitude == 0 || documentMagnitude == 0)
        return 0.0f;

    return dotProduct /
           (queryMagnitude * documentMagnitude);
}


// --------------------------------------------------
// STEP 4: SEARCH SEMANTICALLY
// --------------------------------------------------

vector<SemanticResult> searchSemantically(
    const vector<float>& queryVector,
    const vector<SemanticDocument>& documents,
    int topK)
{
    vector<SemanticResult> results;

    // Compare the query with every paper.
    for (const SemanticDocument& document : documents)
    {
        float similarity = calculateCosineSimilarity(
            queryVector,
            document.documentVector
        );

        SemanticResult result;

        result.docId = document.docId;
        result.similarity = similarity;

        results.push_back(result);
    }

    // Sort papers from highest similarity to lowest.
    sort(
        results.begin(),
        results.end(),
        [](const SemanticResult& a, const SemanticResult& b)
        {
            return a.similarity > b.similarity;
        }
    );

    // Keep only the requested number of results.
    if (topK < 0)
        topK = 0;

    if (results.size() > static_cast<size_t>(topK))
    {
        results.resize(topK);
    }

    return results;
}