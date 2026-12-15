
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "embedding_loader.h"
#include "semantic_search.h"

using namespace std;


// Load the existing lexicon.
bool loadLexicon(
    const string& filePath,
    unordered_map<string, int>& wordToId)
{
    ifstream file(filePath);

    if (!file.is_open())
    {
        cout << "Could not open lexicon.\n";
        return false;
    }

    string word;
    int wordId;

    while (file >> word >> wordId)
    {
        wordToId[word] = wordId;
    }

    return !wordToId.empty();
}


int main()
{
    unordered_map<string, int> wordToId;

    EmbeddingModel model;

    vector<SemanticDocument> documents;

    // ----------------------------------------
    // 1. LOAD LEXICON
    // ----------------------------------------

    cout << "Loading lexicon...\n";

    if (!loadLexicon(
        "sample_output/lexicon.txt",
        wordToId))
    {
        return 1;
    }

    cout << "Lexicon loaded: "
         << wordToId.size() << " words.\n";


    // ----------------------------------------
    // 2. LOAD FASTTEXT EMBEDDINGS
    // ----------------------------------------

    cout << "\nLoading FastText embeddings...\n";

    if (!loadFastTextVectors(
        "models/fasttext/wiki-news-300d-1M-subword.vec",
        wordToId,
        model))
    {
        return 1;
    }


    // ----------------------------------------
    // 3. LOAD SEMANTIC INDEX
    // ----------------------------------------

    cout << "\nLoading semantic index...\n";

    if (!loadSemanticIndex(
        "sample_output/semantic_index.tsv",
        documents,
        model.dimensions))
    {
        return 1;
    }


    // ----------------------------------------
    // 4. ACCEPT USER QUERIES
    // ----------------------------------------

    string query;

    while (true)
    {
        cout << "\nEnter your search query ";
        cout << "(type exit to stop): ";

        getline(cin, query);

        if (query == "exit")
            break;

        if (query.empty())
            continue;

        vector<float> queryVector;

        // Convert the query into a vector.
        if (!createQueryVector(
            query,
            wordToId,
            model,
            queryVector))
        {
            continue;
        }

        // Find the top 10 similar papers.
        vector<SemanticResult> results =
            searchSemantically(
                queryVector,
                documents,
                10
            );

        // Display results.
        cout << "\n========== SEMANTIC RESULTS ==========\n";

        if (results.empty())
        {
            cout << "No results found.\n";
            continue;
        }

        for (int i = 0; i < results.size(); i++)
        {
            cout << "\nRank: " << i + 1;

            cout << "\nDocument ID: "
                 << results[i].docId;

            cout << "\nCosine Similarity: "
                 << results[i].similarity;

            cout << "\n-----------------------------\n";
        }
    }

    return 0;
}

// .\src\test_semantic_search.exe     
