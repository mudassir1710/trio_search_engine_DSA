
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <filesystem>

#include "tokenizer.h"

using namespace std;
namespace fs = std::filesystem;

// Must be the same value used in build_barrels.cpp
const int WORDS_PER_BARREL = 1000;


// Load all words and their IDs from lexicon.txt
bool loadLexicon(string filename,
                 unordered_map<string, int>& wordToId)
{
    ifstream file(filename);

    if (!file)
    {
        cout << "Cannot open lexicon file.\n";
        return false;
    }

    string line;

    while (getline(file, line))
    {
        stringstream row(line);

        string word;
        int wordId;

        if (getline(row, word, '\t') && row >> wordId)
        {
            wordToId[word] = wordId;
        }
    }

    file.close();

    return true;
}


// Search for one word inside its barrel
void searchWord(string word,
                int wordId,
                string barrelFolder)
{
    // Calculate which barrel contains this word
    int barrelNumber = wordId / WORDS_PER_BARREL;

    // Construct the barrel filename
    string filename =
        "barrel_" + to_string(barrelNumber) + ".tsv";

    fs::path path = fs::path(barrelFolder) / filename;

    // Open the required barrel
    ifstream file(path);

    if (!file)
    {
        cout << "Cannot open " << filename << '\n';
        return;
    }

    cout << "\nResults for: " << word << '\n';
    cout << "Word ID: " << wordId << '\n';
    cout << "Barrel: " << filename << "\n\n";

    string line;

    int totalResults = 0;

    // Read the barrel line by line
    while (getline(file, line))
    {
        stringstream row(line);

        int rowWordId;
        int docId;
        int titleCount;
        int abstractCount;
        int firstTitle;
        int firstAbstract;

        if (!(row >> rowWordId >> docId
                  >> titleCount >> abstractCount
                  >> firstTitle >> firstAbstract))
        {
            continue;
        }

        // Barrel is sorted by word ID.
        // If we have passed the required word, stop.
        if (rowWordId > wordId)
        {
            break;
        }

        // Check whether this posting belongs to our word
        if (rowWordId == wordId)
        {
            cout << "Document ID: " << docId << '\n';

            cout << "Title frequency: "
                 << titleCount << '\n';

            cout << "Abstract frequency: "
                 << abstractCount << "\n\n";

            totalResults++;
        }
    }

    file.close();

    cout << "Total documents found: "
         << totalResults << '\n';
}


int main(int argc, char* argv[])
{
    // Check command-line arguments
    if (argc != 3)
    {
        cout << "Usage: search_engine LEXICON_FILE BARREL_FOLDER\n";
        return 1;
    }

    string lexiconFile = argv[1];
    string barrelFolder = argv[2];

    // Store word -> word ID mappings
    unordered_map<string, int> wordToId;

    // Load lexicon
    if (!loadLexicon(lexiconFile, wordToId))
    {
        return 1;
    }

    cout << "Search Engine Ready!\n";

    // Take query from user
    string query;

    cout << "\nEnter your search query: ";
    getline(cin, query);

    // Convert query into lowercase tokens
    vector<string> words = tokenize(query);

    if (words.empty())
    {
        cout << "No valid words entered.\n";
        return 0;
    }

    // Search each query word independently
    for (int i = 0; i < words.size(); i++)
    {
        string word = words[i];

        // Find the word in the lexicon
        auto it = wordToId.find(word);

        if (it == wordToId.end())
        {
            cout << "\nWord not found in lexicon: "
                 << word << '\n';

            continue;
        }

        int wordId = it->second;

        // Search its barrel
        searchWord(word, wordId, barrelFolder);
    }

    return 0;
}
