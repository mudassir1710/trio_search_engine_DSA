//  .\src\test.exe                                                                                                
#include <iostream>
#include <fstream>
#include <string>
#include <unordered_map>

#include "embedding_loader.h"

using namespace std;

int main()
{
    unordered_map<string, int> wordToId;

    // Load our lexicon.
    ifstream lexicon("sample_output/lexicon.txt");

    if (!lexicon.is_open())
    {
        cout << "Could not open lexicon.\n";
        return 1;
    }

    string word;
    int wordId;

    while (lexicon >> word >> wordId)
    {
        wordToId[word] = wordId;
    }

    lexicon.close();

    cout << "Lexicon words: " << wordToId.size() << '\n';

    // Load FastText embeddings.
    EmbeddingModel model;

    if (!loadFastTextVectors(
        "models/fasttext/wiki-news-300d-1M-subword.vec",
        wordToId,
        model))
    {
        cout << "Embedding loading failed.\n";
        return 1;
    }

    // Test one word.
    auto it = wordToId.find("machine");

    if (it != wordToId.end())
    {
        const vector<float>* embedding =
            model.getVector(it->second);

        if (embedding != nullptr)
        {
            cout << "\nEmbedding for machine:\n";

            for (int i = 0; i < 10 && i < (int)embedding->size(); i++)
            {
                cout << (*embedding)[i] << " ";
            }

            cout << '\n';
        }
        else
        {
            cout << "No embedding found for machine.\n";
        }
    }

    return 0;
}