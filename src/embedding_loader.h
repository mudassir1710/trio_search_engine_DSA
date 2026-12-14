
#pragma once

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <limits>

using namespace std;

// Stores the word embeddings loaded from FastText.
struct EmbeddingModel
{
    int dimensions = 0;

    // Vector index represents the word ID.
    // Each inner vector contains the word's embedding.
    vector<vector<float>> embeddings;

    // Returns the embedding of a word using its ID.
    // Returns nullptr if the word has no embedding.
    const vector<float>* getVector(int wordId) const
    {
        if (wordId < 0 || wordId >= (int)embeddings.size())
        {
            return nullptr;
        }

        if (embeddings[wordId].empty())
        {
            return nullptr;
        }

        return &embeddings[wordId];
    }
};


// Loads only the FastText words that exist in our lexicon.
bool loadFastTextVectors(
    const string& modelPath,
    const unordered_map<string, int>& wordToId,
    EmbeddingModel& model)
{
    ifstream file(modelPath);

    if (!file.is_open())
    {
        cerr << "Error: Could not open FastText model.\n";
        return false;
    }

    // First line contains vocabulary size and dimensions.
    string header;
    if (!getline(file, header))
    {
        cerr << "Error: FastText model is empty.\n";
        return false;
    }

    long long vocabularySize;
    int dimensions;

    stringstream headerStream(header);

    if (!(headerStream >> vocabularySize >> dimensions))
    {
        cerr << "Error: Invalid FastText model header.\n";
        return false;
    }

    if (vocabularySize <= 0 || dimensions <= 0)
    {
        cerr << "Error: Invalid model dimensions or vocabulary size.\n";
        return false;
    }

    cout << "FastText vocabulary: " << vocabularySize << '\n';
    cout << "Embedding dimensions: " << dimensions << '\n';

    // Find the largest word ID in our lexicon.
    int maximumId = -1;

    for (const auto& entry : wordToId)
    {
        if (entry.second < 0)
        {
            cerr << "Error: Negative word ID found in lexicon.\n";
            return false;
        }

        if (entry.second > maximumId)
        {
            maximumId = entry.second;
        }
    }

    if (maximumId == numeric_limits<int>::max())
    {
        cerr << "Error: Word ID is too large.\n";
        return false;
    }

    // Allocate storage based on our lexicon IDs.
    model.dimensions = dimensions;
    model.embeddings.clear();
    model.embeddings.resize(maximumId + 1);

    string line;
    string word;

    size_t loadedCount = 0;
    size_t processedCount = 0;

    // Read the model one word at a time.
    while (getline(file, line))
    {
        stringstream lineStream(line);

        if (!(lineStream >> word))
        {
            continue;
        }

        processedCount++;

        // Check whether this word exists in our lexicon.
        auto it = wordToId.find(word);

        // If it does not exist, skip its vector.
        if (it == wordToId.end())
        {
            continue;
        }

        int wordId = it->second;

        // Avoid loading a duplicate vector.
        if (!model.embeddings[wordId].empty())
        {
            continue;
        }

        vector<float> wordVector;
        wordVector.reserve(dimensions);

        float value;
        bool validVector = true;

        // Read all 300 numerical values.
        for (int i = 0; i < dimensions; i++)
        {
            if (!(lineStream >> value))
            {
                validVector = false;
                break;
            }

            wordVector.push_back(value);
        }

        // Save only complete vectors.
        if (validVector)
        {
            model.embeddings[wordId] = move(wordVector);
            loadedCount++;
        }
    }

    file.close();

    cout << "\nEmbedding loading completed.\n";
    cout << "Words processed: " << processedCount << '\n';
    cout << "Vectors loaded: " << loadedCount << '\n';
    cout << "Words without vectors: "
         << wordToId.size() - loadedCount << '\n';

    if (loadedCount == 0)
    {
        cerr << "Error: No matching word vectors were loaded.\n";
        return false;
    }

    return true;
}
