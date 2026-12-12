
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <filesystem>

#include "tokenizer.h"
#include "ranking.h"
#include "third_party/json.hpp"

using namespace std;
using json = nlohmann::json;
namespace fs = std::filesystem;

const int WORDS_PER_BARREL = 1000;


// STEP 1: Load lexicon
bool loadLexicon(
    const string& filename,
    unordered_map<string, int>& wordToId
) {

    ifstream file(filename);

    if (!file.is_open()) {
        cout << "Could not open lexicon file.\n";
        return false;
    }

    string word;
    int wordId;

    while (file >> word >> wordId) {
        wordToId[word] = wordId;
    }

    return true;
}


// STEP 2: Load document offsets
bool loadOffsets(
    const string& filename,
    unordered_map<int, long long>& documentOffsets
) {

    ifstream file(filename);

    if (!file.is_open()) {
        cout << "Could not open offsets file.\n";
        return false;
    }

    int docId;
    long long offset;

    while (file >> docId >> offset) {
        documentOffsets[docId] = offset;
    }

    return true;
}


// STEP 3: Search the correct barrel for a word
vector<Posting> getPostingsForWord(
    int wordId,
    const string& barrelFolder
) {

    vector<Posting> postings;

    int barrelNumber =
        wordId / WORDS_PER_BARREL;

    string filename =
        (fs::path(barrelFolder) /
        ("barrel_" + to_string(barrelNumber) + ".tsv")).string();

    ifstream file(filename);

    if (!file.is_open()) {
        cout << "Could not open barrel: "
             << filename << "\n";

        return postings;
    }

    string line;

    while (getline(file, line)) {

        stringstream ss(line);

        int rowWordId;
        int docId;
        int titleCount;
        int abstractCount;
        int firstTitlePosition;
        int firstAbstractPosition;

        if (!(ss >> rowWordId >> docId
                 >> titleCount >> abstractCount
                 >> firstTitlePosition >> firstAbstractPosition)) {
            continue;
        }

        if (rowWordId == wordId) {

            Posting p;

            p.docId = docId;
            p.titleCount = titleCount;
            p.abstractCount = abstractCount;

            postings.push_back(p);
        }
        else if (rowWordId > wordId) {
            break;
        }
    }

    return postings;
}


// STEP 4: Find common document IDs
vector<int> intersectDocumentIDs(
    const vector<int>& first,
    const vector<Posting>& second
) {

    vector<int> result;

    int i = 0;
    int j = 0;

    while (i < first.size() && j < second.size()) {

        if (first[i] == second[j].docId) {

            result.push_back(first[i]);

            i++;
            j++;
        }
        else if (first[i] < second[j].docId) {
            i++;
        }
        else {
            j++;
        }
    }

    return result;
}


// STEP 5: Retrieve a complete paper
void retrieveDocument(
    int docId,
    const unordered_map<int, long long>& documentOffsets,
    ifstream& documents
) {

    auto found = documentOffsets.find(docId);

    if (found == documentOffsets.end()) {
        cout << "Offset not found for document "
             << docId << "\n";

        return;
    }

    documents.clear();

    documents.seekg(found->second, ios::beg);

    string line;

    if (!getline(documents, line)) {
        cout << "Could not read document.\n";
        return;
    }

    try {

        json paper = json::parse(line);

        cout << "\n----------------------------------------\n";

        cout << "Document ID: " << docId << "\n";

        cout << "Title: "
             << paper.value("title", string("Unknown")) << "\n";

        cout << "Authors: "
             << paper.value("authors", string("Unknown")) << "\n";

        cout << "Abstract: "
             << paper.value("abstract", string("Not available")) << "\n";

        cout << "Categories: "
             << paper.value("categories", string("Unknown")) << "\n";

        cout << "Updated: "
             << paper.value("update_date", string("Unknown")) << "\n";

        cout << "Journal Reference: "
             << paper.value("journal-ref", string("Not available")) << "\n";

        if (paper.contains("versions") &&
            paper["versions"].is_array()) {

            cout << "Versions: "
                 << paper["versions"].size() << "\n";
        }
    }
    catch (...) {
        cout << "Could not parse paper.\n";
    }
}


// MAIN FUNCTION
int main(int argc, char* argv[]) {

    if (argc != 5) {

        cout << "Usage: search_engine "
             << "LEXICON OFFSETS DOCUMENTS BARREL_FOLDER\n";

        return 1;
    }

    string lexiconFile = argv[1];
    string offsetsFile = argv[2];
    string documentsFile = argv[3];
    string barrelFolder = argv[4];


    // Required data structures
    unordered_map<string, int> wordToId;

    unordered_map<int, long long> documentOffsets;

    unordered_map<int, PaperInfo> papers;

    double averageDocumentLength = 0.0;

    long long latestDate = -1;

    int totalDocuments = 0;


    // Load lexicon and offsets
    if (!loadLexicon(lexiconFile, wordToId)) {
        return 1;
    }

    if (!loadOffsets(offsetsFile, documentOffsets)) {
        return 1;
    }


    // Load paper metadata for ranking
    cout << "Loading paper information...\n";

    if (!loadPaperInformation(
        documentsFile,
        papers,
        averageDocumentLength,
        latestDate,
        totalDocuments
    )) {
        cout << "Could not load paper information.\n";
        return 1;
    }

    cout << "Loaded " << totalDocuments
         << " papers.\n";


    // Open document store
    ifstream documents(documentsFile, ios::binary);

    if (!documents.is_open()) {
        cout << "Could not open documents file.\n";
        return 1;
    }


    // Get user query
    string query;

    cout << "\nEnter your search query: ";
    getline(cin, query);

    vector<string> queryWords = tokenize(query);

    if (queryWords.empty()) {
        cout << "Please enter a valid query.\n";
        return 0;
    }


    // Remove duplicate words
    vector<string> uniqueWords;

    for (const string& word : queryWords) {

        if (find(uniqueWords.begin(),
                 uniqueWords.end(),
                 word) == uniqueWords.end()) {

            uniqueWords.push_back(word);
        }
    }


    // Optional category filter for ranking
    string selectedCategory;

    cout << "Enter an arXiv category (e.g. cs.AI), "
         << "or press Enter to skip: ";

    getline(cin, selectedCategory);


    // Store postings for all query words
    vector<vector<Posting>> allPostings;

    vector<int> matchingDocuments;

    bool firstWord = true;


    // Search each query word
    for (const string& word : uniqueWords) {

        auto found = wordToId.find(word);

        if (found == wordToId.end()) {

            cout << "Word not found: "
                 << word << "\n";

            return 0;
        }

        vector<Posting> postings =
            getPostingsForWord(
                found->second,
                barrelFolder
            );

        if (postings.empty()) {

            cout << "No papers found for: "
                 << word << "\n";

            return 0;
        }


        // First word initializes matching documents
        if (firstWord) {

            for (const Posting& p : postings) {
                matchingDocuments.push_back(p.docId);
            }

            firstWord = false;
        }
        else {

            // Keep only common document IDs
            matchingDocuments =
                intersectDocumentIDs(
                    matchingDocuments,
                    postings
                );
        }


        allPostings.push_back(postings);

        if (matchingDocuments.empty()) {

            cout << "No papers contain all query words.\n";
            return 0;
        }
    }


    // CALL THE SEPARATE RANKING ALGORITHM
    vector<RankedPaper> rankedResults =
        rankPapers(
            matchingDocuments,
            allPostings,
            papers,
            totalDocuments,
            averageDocumentLength,
            latestDate,
            selectedCategory
        );


    // Display ranked results
    cout << "\n========================================\n";
    cout << "RANKED SEARCH RESULTS\n";
    cout << "========================================\n";

    cout << "Matching papers: "
         << rankedResults.size() << "\n";


    int rank = 1;

    for (const RankedPaper& result : rankedResults) {

        cout << "\nRank: " << rank++;

        cout << "\nFinal Score: "
             << result.finalScore;

        cout << "\nBM25 Score: "
             << result.bm25Score;

        cout << "\nRecency Score: "
             << result.recencyScore;

        cout << "\nCategory Score: "
             << result.categoryScore;

        cout << "\nPublication Score: "
             << result.publicationScore;

        cout << "\nVersion Score: "
             << result.versionScore << "\n";


        // Retrieve the paper after ranking
        retrieveDocument(
            result.docId,
            documentOffsets,
            documents
        );
    }

    return 0;
}
