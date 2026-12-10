
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <filesystem>
#include <vector>

#include "tokenizer.h"
#include "third_party/json.hpp"

using namespace std;
using json = nlohmann::json;

namespace fs = std::filesystem;

const int WORDS_PER_BARREL = 1000;


// --------------------------------------------------
// STEP 1: LOAD LEXICON
// --------------------------------------------------

bool loadLexicon(
    string filename,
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


// --------------------------------------------------
// STEP 2: LOAD DOCUMENT OFFSETS
// --------------------------------------------------

bool loadOffsets(
    string filename,
    unordered_map<int, long long>& documentOffsets)
{
    ifstream file(filename);

    if (!file)
    {
        cout << "Cannot open document offsets file.\n";
        return false;
    }

    int docId;
    long long offset;

    while (file >> docId >> offset)
    {
        documentOffsets[docId] = offset;
    }

    file.close();

    return true;
}


// --------------------------------------------------
// STEP 3: RETRIEVE ACTUAL PAPER
// --------------------------------------------------

void retrieveDocument(
    int docId,
    unordered_map<int, long long>& documentOffsets,
    ifstream& documents)
{
    // Check whether this document ID exists
    auto it = documentOffsets.find(docId);

    if (it == documentOffsets.end())
    {
        cout << "Document offset not found.\n";
        return;
    }

    // Get the document's byte position
    long long offset = it->second;

    // Move directly to that position
    documents.clear();

    documents.seekg(offset, ios::beg);

    if (!documents)
    {
        cout << "Cannot access document position.\n";
        return;
    }

    // Read the complete JSON line
    string line;

    if (!getline(documents, line))
    {
        cout << "Cannot read document.\n";
        return;
    }

    // Convert JSON text into a JSON object
    try
    {
        json paper = json::parse(line);

        cout << "\n----------------------------------\n";

        cout << "DOCUMENT ID: " << docId << '\n';

        cout << "\nTITLE:\n";
        cout << paper.value("title", string("Unknown")) << '\n';

        cout << "\nAUTHORS:\n";
        cout << paper.value("authors", string("Unknown")) << '\n';

        cout << "\nABSTRACT:\n";
        cout << paper.value("abstract", string("Unknown")) << '\n';

        cout << "\nCATEGORIES:\n";
        cout << paper.value("categories", string("Unknown")) << '\n';

        cout << "\nDOI:\n";
        cout << paper.value("doi", string("Not available")) << '\n';

        cout << "\nARXIV ID:\n";
        cout << paper.value("id", string("Unknown")) << '\n';

        cout << "----------------------------------\n";
    }
    catch (const exception& error)
    {
        cout << "Error reading JSON: " << error.what() << '\n';
    }
}


// --------------------------------------------------
// STEP 4: SEARCH INSIDE A BARREL
// --------------------------------------------------

void searchWord(
    string word,
    int wordId,
    string barrelFolder,
    unordered_map<int, long long>& documentOffsets,
    ifstream& documents)
{
    // Calculate barrel number
    int barrelNumber = wordId / WORDS_PER_BARREL;

    string filename =
        "barrel_" + to_string(barrelNumber) + ".tsv";

    fs::path path = fs::path(barrelFolder) / filename;

    ifstream file(path);

    if (!file)
    {
        cout << "Cannot open " << filename << '\n';
        return;
    }

    cout << "\nSearching for: " << word << '\n';

    cout << "Word ID: " << wordId << '\n';

    cout << "Barrel: " << filename << '\n';

    string line;

    int totalResults = 0;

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

        // Since the barrel is sorted,
        // we can stop after passing our word ID.
        if (rowWordId > wordId)
        {
            break;
        }

        if (rowWordId == wordId)
        {
            totalResults++;

            cout << "\nMatching document found!\n";

            cout << "Title frequency: "
                 << titleCount << '\n';

            cout << "Abstract frequency: "
                 << abstractCount << '\n';

            // Retrieve the actual research paper
            retrieveDocument(
                docId,
                documentOffsets,
                documents
            );
        }
    }

    file.close();

    cout << "\nTotal documents found: "
         << totalResults << '\n';
}


// --------------------------------------------------
// STEP 5: MAIN FUNCTION
// --------------------------------------------------

int main(int argc, char* argv[])
{
    if (argc != 5)
    {
        cout << "Usage:\n";

        cout << "search_engine LEXICON OFFSETS "
             << "DOCUMENTS BARREL_FOLDER\n";

        return 1;
    }

    string lexiconFile = argv[1];
    string offsetsFile = argv[2];
    string documentsFile = argv[3];
    string barrelFolder = argv[4];


    // Load lexicon
    unordered_map<string, int> wordToId;

    if (!loadLexicon(lexiconFile, wordToId))
    {
        return 1;
    }


    // Load document offsets
    unordered_map<int, long long> documentOffsets;

    if (!loadOffsets(offsetsFile, documentOffsets))
    {
        return 1;
    }


    // Open document store in binary mode
    ifstream documents(documentsFile, ios::binary);

    if (!documents)
    {
        cout << "Cannot open documents file.\n";
        return 1;
    }


    cout << "Search Engine Ready!\n";

    string query;

    cout << "\nEnter your search query: ";

    getline(cin, query);


    // Tokenize query
    vector<string> words = tokenize(query);

    if (words.empty())
    {
        cout << "No valid words entered.\n";
        return 0;
    }


    // Search every query word
    for (int i = 0; i < words.size(); i++)
    {
        string word = words[i];

        auto it = wordToId.find(word);

        if (it == wordToId.end())
        {
            cout << "\nWord not found: " << word << '\n';
            continue;
        }

        int wordId = it->second;

        searchWord(
            word,
            wordId,
            barrelFolder,
            documentOffsets,
            documents
        );
    }

    documents.close();

    return 0;
}
