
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
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <cstdio>

using namespace std;


// Stores the word embeddings loaded from FastText.
struct EmbeddingModel
{
    int dimensions = 0;

    // Each index represents a word ID.
    vector<vector<float>> embeddings;

    const vector<float>* getVector(int wordId) const
    {
        if (wordId < 0 || wordId >= (int)embeddings.size())
            return nullptr;

        if (embeddings[wordId].empty())
            return nullptr;

        return &embeddings[wordId];
    }
};


// --------------------------------------------------
// CREATE A HASH FOR THE CURRENT LEXICON
// --------------------------------------------------

uint64_t calculateLexiconHash(
    const unordered_map<string, int>& wordToId)
{
    // Sort words so the hash is always calculated
    // in the same order.
    vector<pair<string, int>> sortedWords(
        wordToId.begin(),
        wordToId.end()
    );

    sort(sortedWords.begin(), sortedWords.end());

    uint64_t hash = 14695981039346656037ULL;

    for (const auto& entry : sortedWords)
    {
        for (unsigned char character : entry.first)
        {
            hash ^= character;
            hash *= 1099511628211ULL;
        }

        // Separate each word from the next one.
        hash ^= 0;
        hash *= 1099511628211ULL;

        uint32_t wordId = (uint32_t)entry.second;

        for (int i = 0; i < 4; i++)
        {
            unsigned char byte =
                (wordId >> (i * 8)) & 255;

            hash ^= byte;
            hash *= 1099511628211ULL;
        }
    }

    return hash;
}


// --------------------------------------------------
// LOAD EMBEDDINGS FROM BINARY CACHE
// --------------------------------------------------

bool loadEmbeddingCache(
    const string& cachePath,
    const unordered_map<string, int>& wordToId,
    EmbeddingModel& model,
    int maximumId)
{
    ifstream file(cachePath, ios::binary);

    if (!file.is_open())
        return false;

    char magic[8];

    uint32_t version;
    int32_t dimensions;

    uint64_t savedHash;
    uint64_t savedLexiconSize;
    uint64_t vectorCount;

    uint32_t savedMaximumId;

    file.read(magic, sizeof(magic));
    file.read((char*)&version, sizeof(version));
    file.read((char*)&dimensions, sizeof(dimensions));
    file.read((char*)&savedHash, sizeof(savedHash));
    file.read((char*)&savedLexiconSize, sizeof(savedLexiconSize));
    file.read((char*)&vectorCount, sizeof(vectorCount));
    file.read((char*)&savedMaximumId, sizeof(savedMaximumId));

    const char expectedMagic[8] =
        { 'F', 'T', 'C', 'A', 'C', 'H', 'E', '1' };

    if (!file ||
        memcmp(magic, expectedMagic, 8) != 0 ||
        version != 1 ||
        dimensions <= 0 ||
        dimensions > 10000 ||
        savedHash != calculateLexiconHash(wordToId) ||
        savedLexiconSize != wordToId.size() ||
        savedMaximumId != (uint32_t)maximumId ||
        vectorCount > wordToId.size())
    {
        return false;
    }

    // Check which IDs actually exist in our lexicon.
    vector<bool> validIds(maximumId + 1, false);

    for (const auto& entry : wordToId)
        validIds[entry.second] = true;

    EmbeddingModel loadedModel;

    loadedModel.dimensions = dimensions;
    loadedModel.embeddings.resize(maximumId + 1);

    size_t loadedCount = 0;

    for (uint64_t i = 0; i < vectorCount; i++)
    {
        uint32_t wordId;

        file.read((char*)&wordId, sizeof(wordId));

        if (!file ||
            wordId > (uint32_t)maximumId ||
            !validIds[wordId] ||
            !loadedModel.embeddings[wordId].empty())
        {
            return false;
        }

        vector<float> wordVector(dimensions);

        file.read(
            (char*)wordVector.data(),
            dimensions * sizeof(float)
        );

        if (!file)
            return false;

        // Check that all saved values are valid.
        for (float value : wordVector)
        {
            if (!isfinite(value))
                return false;
        }

        loadedModel.embeddings[wordId] = move(wordVector);

        loadedCount++;
    }

    if (loadedCount == 0)
        return false;

    model = move(loadedModel);

    cout << "\n========== EMBEDDING CACHE ==========\n";
    cout << "Cache loaded successfully.\n";
    cout << "Vectors loaded: " << loadedCount << '\n';
    cout << "Embedding dimensions: " << dimensions << '\n';

    return true;
}


// --------------------------------------------------
// SAVE EMBEDDINGS INTO BINARY CACHE
// --------------------------------------------------

bool saveEmbeddingCache(
    const string& cachePath,
    const unordered_map<string, int>& wordToId,
    const EmbeddingModel& model)
{
    string temporaryPath = cachePath + ".tmp";

    ofstream file(temporaryPath, ios::binary);

    if (!file.is_open())
    {
        cerr << "Warning: Could not create embedding cache.\n";
        return false;
    }

    const char magic[8] =
        { 'F', 'T', 'C', 'A', 'C', 'H', 'E', '1' };

    uint32_t version = 1;
    int32_t dimensions = model.dimensions;

    uint64_t lexiconHash = calculateLexiconHash(wordToId);
    uint64_t lexiconSize = wordToId.size();

    uint64_t vectorCount = 0;

    for (const auto& entry : wordToId)
    {
        int id = entry.second;

        if (id >= 0 &&
            id < (int)model.embeddings.size() &&
            !model.embeddings[id].empty())
        {
            vectorCount++;
        }
    }

    uint32_t maximumId = 0;

    for (const auto& entry : wordToId)
        maximumId = max(maximumId, (uint32_t)entry.second);

    file.write(magic, sizeof(magic));
    file.write((char*)&version, sizeof(version));
    file.write((char*)&dimensions, sizeof(dimensions));
    file.write((char*)&lexiconHash, sizeof(lexiconHash));
    file.write((char*)&lexiconSize, sizeof(lexiconSize));
    file.write((char*)&vectorCount, sizeof(vectorCount));
    file.write((char*)&maximumId, sizeof(maximumId));

    // Save each available word ID and its vector.
    for (const auto& entry : wordToId)
    {
        int id = entry.second;

        if (id < 0 ||
            id >= (int)model.embeddings.size() ||
            model.embeddings[id].empty())
        {
            continue;
        }

        uint32_t wordId = (uint32_t)id;

        file.write((char*)&wordId, sizeof(wordId));

        file.write(
            (char*)model.embeddings[id].data(),
            dimensions * sizeof(float)
        );
    }

    file.close();

    if (!file)
    {
        remove(temporaryPath.c_str());
        cerr << "Warning: Could not write embedding cache completely.\n";
        return false;
    }

    // Replace the old cache with the new one.
    remove(cachePath.c_str());

    if (rename(temporaryPath.c_str(), cachePath.c_str()) != 0)
    {
        remove(temporaryPath.c_str());
        cerr << "Warning: Could not finalize embedding cache.\n";
        return false;
    }

    cout << "\nEmbedding cache saved successfully.\n";

    return true;
}


// --------------------------------------------------
// LOAD FASTTEXT VECTORS
// --------------------------------------------------

bool loadFastTextVectors(
    const string& modelPath,
    const unordered_map<string, int>& wordToId,
    EmbeddingModel& model,
    const string& cachePath = "models/fasttext/embedding_cache.bin")
{
    if (wordToId.empty())
    {
        cerr << "Error: Lexicon is empty.\n";
        return false;
    }

    // Find the largest word ID.
    int maximumId = -1;

    for (const auto& entry : wordToId)
    {
        int wordId = entry.second;

        if (wordId < 0)
        {
            cerr << "Error: Negative word ID found.\n";
            return false;
        }

        maximumId = max(maximumId, wordId);
    }

    if (maximumId == numeric_limits<int>::max())
    {
        cerr << "Error: Word ID is too large.\n";
        return false;
    }

    // ----------------------------------------------
    // STEP 1: TRY LOADING THE CACHE
    // ----------------------------------------------

    cout << "\nChecking embedding cache...\n";

    if (loadEmbeddingCache(
        cachePath,
        wordToId,
        model,
        maximumId))
    {
        cout << "FastText embeddings ready.\n";
        return true;
    }

    cout << "Cache not found or invalid.\n";
    cout << "Loading original FastText model...\n";


    // ----------------------------------------------
    // STEP 2: OPEN ORIGINAL FASTTEXT MODEL
    // ----------------------------------------------

    ifstream file(modelPath, ios::in | ios::binary);

    if (!file.is_open())
    {
        cerr << "Error: Could not open FastText model.\n";
        return false;
    }

    string header;

    if (!getline(file, header))
    {
        cerr << "Error: FastText model is empty.\n";
        return false;
    }

    long long vocabularySize;
    int dimensions;

    stringstream headerStream(header);

    if (!(headerStream >> vocabularySize >> dimensions) ||
        vocabularySize <= 0 ||
        dimensions <= 0)
    {
        cerr << "Error: Invalid FastText model header.\n";
        return false;
    }

    cout << "Lexicon words: " << wordToId.size() << '\n';
    cout << "FastText vocabulary: " << vocabularySize << '\n';
    cout << "Embedding dimensions: " << dimensions << '\n';


    // ----------------------------------------------
    // STEP 3: PREPARE EMBEDDING STORAGE
    // ----------------------------------------------

    model.dimensions = dimensions;
    model.embeddings.clear();
    model.embeddings.resize(maximumId + 1);

    string line;
    string word;

    size_t loadedCount = 0;
    size_t processedCount = 0;
    size_t invalidCount = 0;


    // ----------------------------------------------
    // STEP 4: READ FASTTEXT WORD VECTORS
    // ----------------------------------------------

    while (getline(file, line))
    {
        stringstream lineStream(line);

        if (!(lineStream >> word))
            continue;

        processedCount++;

        auto it = wordToId.find(word);

        // Ignore words not present in our lexicon.
        if (it == wordToId.end())
            continue;

        int wordId = it->second;

        if (!model.embeddings[wordId].empty())
            continue;

        vector<float> wordVector;
        wordVector.reserve(dimensions);

        float value;
        bool validVector = true;

        for (int i = 0; i < dimensions; i++)
        {
            if (!(lineStream >> value) || !isfinite(value))
            {
                validVector = false;
                break;
            }

            wordVector.push_back(value);
        }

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

    bool reachedEnd = file.eof();
    bool readError = file.bad();

    file.close();


    // ----------------------------------------------
    // STEP 5: CHECK MODEL LOADING
    // ----------------------------------------------

    cout << "\n========== EMBEDDING RESULTS ==========\n";

    cout << "Words processed: " << processedCount << '\n';
    cout << "Vectors loaded: " << loadedCount << '\n';

    cout << "Words without vectors: "
         << wordToId.size() - loadedCount << '\n';

    cout << "Invalid vectors: " << invalidCount << '\n';

    cout << "\n========== FILE DIAGNOSTICS ==========\n";

    cout << "EOF reached: "
         << (reachedEnd ? "Yes" : "No") << '\n';

    cout << "Read error: "
         << (readError ? "Yes" : "No") << '\n';

    if (readError || !reachedEnd)
    {
        cerr << "Error: FastText model could not be read completely.\n";
        return false;
    }

    if (loadedCount == 0)
    {
        cerr << "Error: No matching vectors were loaded.\n";
        return false;
    }


    // ----------------------------------------------
    // STEP 6: SAVE THE CACHE FOR FUTURE RUNS
    // ----------------------------------------------

    cout << "\nSaving embedding cache...\n";

    if (!saveEmbeddingCache(
        cachePath,
        wordToId,
        model))
    {
        cout << "Warning: Cache could not be saved.\n";
        cout << "Embeddings are still available for this run.\n";
    }

    cout << "\nEmbedding loading completed successfully.\n";

    return true;
}
