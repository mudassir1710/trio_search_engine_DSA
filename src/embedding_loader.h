#pragma once

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <limits>
#include <utility>
#include <cmath>

using namespace std;


// Stores the word embeddings loaded from FastText.
struct EmbeddingModel
{
    int dimensions = 0;

    // Each index represents a word ID.
    // Each inner vector contains 300 embedding values.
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


// Loads FastText vectors only for words present in our lexicon.
bool loadFastTextVectors(
    const string& modelPath,
    const unordered_map<string, int>& wordToId,
    EmbeddingModel& model)
{
    // Open the large model file in binary mode.
    ifstream file(modelPath, ios::in | ios::binary);

    if (!file.is_open())
    {
        cerr << "Error: Could not open FastText model.\n";
        return false;
    }

    // Read the first line containing vocabulary size and dimensions.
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
        cerr << "Error: Invalid vocabulary size or dimensions.\n";
        return false;
    }

    cout << "Lexicon words: " << wordToId.size() << '\n';
    cout << "FastText vocabulary: " << vocabularySize << '\n';
    cout << "Embedding dimensions: " << dimensions << '\n';


    // Find the largest word ID in our lexicon.
    int maximumId = -1;

    for (const auto& entry : wordToId)
    {
        int wordId = entry.second;

        if (wordId < 0)
        {
            cerr << "Error: Negative word ID found.\n";
            return false;
        }

        if (wordId > maximumId)
        {
            maximumId = wordId;
        }
    }

    if (maximumId == numeric_limits<int>::max())
    {
        cerr << "Error: Word ID is too large.\n";
        return false;
    }


    // Allocate embedding storage using our word IDs.
    model.dimensions = dimensions;
    model.embeddings.clear();
    model.embeddings.resize(maximumId + 1);


    string line;
    string word;

    size_t loadedCount = 0;
    size_t processedCount = 0;
    size_t invalidCount = 0;


    // Read every word and its embedding from the model.
    while (getline(file, line))
    {
        stringstream lineStream(line);

        // Read the word at the beginning of the line.
        if (!(lineStream >> word))
        {
            continue;
        }

        processedCount++;

        // Check whether the word exists in our lexicon.
        auto it = wordToId.find(word);

        // Skip words that are not in our lexicon.
        if (it == wordToId.end())
        {
            continue;
        }

        int wordId = it->second;

        // Avoid loading the same word twice.
        if (!model.embeddings[wordId].empty())
        {
            continue;
        }

        vector<float> wordVector;
        wordVector.reserve(dimensions);

        float value;
        bool validVector = true;


        // Read all embedding values.
        for (int i = 0; i < dimensions; i++)
        {
            if (!(lineStream >> value) || !isfinite(value))
            {
                validVector = false;
                break;
            }

            wordVector.push_back(value);
        }


        // Save only complete and valid vectors.
        if (validVector)
        {
            model.embeddings[wordId] = move(wordVector);
            loadedCount++;
        }
        else
        {
            invalidCount++;
        }
    }


    // Check whether the file was read completely.
    bool reachedEnd = file.eof();
    bool readError = file.bad();

    file.close();


    // Display loading results.
    cout << "\n========== EMBEDDING RESULTS ==========\n";

    cout << "Words processed: "
         << processedCount << '\n';

    cout << "Vectors loaded: "
         << loadedCount << '\n';

    cout << "Words without vectors: "
         << wordToId.size() - loadedCount << '\n';

    cout << "Invalid vectors: "
         << invalidCount << '\n';


    // Display file reading diagnostics.
    cout << "\n========== FILE DIAGNOSTICS ==========\n";

    cout << "EOF reached: "
         << (reachedEnd ? "Yes" : "No") << '\n';

    cout << "Read error: "
         << (readError ? "Yes" : "No") << '\n';


    // Handle incomplete file reading.
    if (readError || !reachedEnd)
    {
        cerr << "\nError: FastText model could not be read completely.\n";
        return false;
    }


    // Ensure at least one embedding was loaded.
    if (loadedCount == 0)
    {
        cerr << "Error: No matching vectors were loaded.\n";
        return false;
    }

    cout << "\nEmbedding loading completed successfully.\n";

    return true;
}