
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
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
// Returns false only when the barrel cannot be opened.
bool getPostingsForWord(
    int wordId,
    const string& barrelFolder,
    vector<Posting>& postings
) {

    postings.clear();

    int barrelNumber =
        wordId / WORDS_PER_BARREL;

    string filename =
        (fs::path(barrelFolder) /
        ("barrel_" + to_string(barrelNumber) + ".tsv")).string();

    ifstream file(filename);

    if (!file.is_open()) {

        cout << "Could not open barrel: "
             << filename << "\n";

        return false;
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

            cout << "Invalid posting row in: "
                 << filename << "\n";

            return false;
        }

        if (rowWordId == wordId) {

            Posting p;

            p.docId = docId;
            p.titleCount = titleCount;
            p.abstractCount = abstractCount;

            postings.push_back(p);
        }
        else if (rowWordId > wordId) {

            // Barrel is sorted by word ID.
            // No need to read the remaining rows.
            break;
        }
    }

    return true;
}


// STEP 4: Find common document IDs
// Both inputs must be sorted by document ID.
vector<int> intersectDocumentIDs(
    const vector<int>& first,
    const vector<Posting>& second
) {

    vector<int> result;

    size_t i = 0;
    size_t j = 0;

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


// STEP 5: Display a JSON field safely
// Handles strings, arrays, and missing fields.
void displayField(
    const json& paper,
    const string& fieldName,
    const string& defaultValue
) {

    cout << fieldName << ": ";

    if (!paper.contains(fieldName) ||
        paper[fieldName].is_null()) {

        cout << defaultValue << "\n";
        return;
    }

    const json& value = paper[fieldName];

    if (value.is_string()) {

        cout << value.get<string>() << "\n";
    }
    else if (value.is_array()) {

        for (size_t i = 0; i < value.size(); i++) {

            if (i > 0) {
                cout << ", ";
            }

            if (value[i].is_string()) {
                cout << value[i].get<string>();
            }
            else {
                cout << value[i].dump();
            }
        }

        cout << "\n";
    }
    else {

        cout << value.dump() << "\n";
    }
}


// STEP 6: Retrieve a complete paper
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

    if (!documents) {

        cout << "Could not seek to document "
             << docId << "\n";

        return;
    }

    string line;

    if (!getline(documents, line)) {

        cout << "Could not read document.\n";
        return;
    }

    try {

        json paper = json::parse(line);

        cout << "\n----------------------------------------\n";

        cout << "Document ID: "
             << docId << "\n";

        displayField(paper, "title", "Unknown");

        displayField(paper, "authors", "Unknown");

        displayField(
            paper,
            "abstract",
            "Not available"
        );

        displayField(
            paper,
            "categories",
            "Unknown"
        );

        displayField(
            paper,
            "update_date",
            "Unknown"
        );

        displayField(
            paper,
            "journal-ref",
            "Not available"
        );

        if (paper.contains("versions") &&
            paper["versions"].is_array()) {

            cout << "Versions: "
                 << paper["versions"].size() << "\n";
        }

        cout << "----------------------------------------\n";
    }
    catch (const exception& e) {

        cout << "Could not parse paper "
             << docId << ": "
             << e.what() << "\n";
    }
}


// MAIN FUNCTION
int main(int argc, char* argv[]) {

    // STEP 1: Check command-line arguments
    if (argc != 5) {

        cout << "Usage: search_engine "
             << "LEXICON OFFSETS DOCUMENTS BARREL_FOLDER\n";

        return 1;
    }

    string lexiconFile = argv[1];
    string offsetsFile = argv[2];
    string documentsFile = argv[3];
    string barrelFolder = argv[4];


    // STEP 2: Load lexicon
    unordered_map<string, int> wordToId;

    if (!loadLexicon(lexiconFile, wordToId)) {
        return 1;
    }

    cout << "Lexicon loaded successfully.\n";


    // STEP 3: Get user query
    string query;

    cout << "\nEnter your search query: ";
    getline(cin, query);


    // STEP 4: Tokenize query
    vector<string> queryWords = tokenize(query);

    if (queryWords.empty()) {

        cout << "Please enter a valid query.\n";
        return 0;
    }


    // STEP 5: Remove duplicate words
    vector<string> uniqueWords;

    unordered_set<string> seenWords;

    for (const string& word : queryWords) {

        if (seenWords.insert(word).second) {
            uniqueWords.push_back(word);
        }
    }


    // STEP 6: Validate all query words
    // Do this before opening any barrel files.

    vector<int> queryWordIDs;

    for (const string& word : uniqueWords) {

        auto found = wordToId.find(word);

        if (found == wordToId.end()) {

            cout << "\nWord not found in lexicon: "
                 << word << "\n";

            cout << "No results found.\n";

            return 0;
        }

        queryWordIDs.push_back(found->second);
    }

    cout << "\nQuery validated successfully.\n";


    // STEP 7: Get postings for every query word
    // Keep the original query order in allPostings.

    vector<vector<Posting>> allPostings;

    for (int wordId : queryWordIDs) {

        vector<Posting> postings;

        if (!getPostingsForWord(
            wordId,
            barrelFolder,
            postings
        )) {

            cout << "Search stopped because of a barrel error.\n";
            return 1;
        }

        if (postings.empty()) {

            cout << "No papers found for: ";

            for (size_t i = 0; i < queryWordIDs.size(); i++) {

                if (queryWordIDs[i] == wordId) {
                    cout << uniqueWords[i];
                    break;
                }
            }

            cout << "\nNo results found.\n";

            return 0;
        }

        allPostings.push_back(postings);
    }


    // STEP 8: Find the smallest posting list first
    // This reduces the number of comparisons during AND search.

    vector<size_t> searchOrder;

    for (size_t i = 0; i < allPostings.size(); i++) {
        searchOrder.push_back(i);
    }

    sort(
        searchOrder.begin(),
        searchOrder.end(),
        [&](size_t a, size_t b) {
            return allPostings[a].size() <
                   allPostings[b].size();
        }
    );


    // STEP 9: Perform AND search

    vector<int> matchingDocuments;

    // Start with the smallest posting list.
    for (const Posting& p : allPostings[searchOrder[0]]) {

        matchingDocuments.push_back(p.docId);
    }

    // Intersect with the remaining posting lists.
    for (size_t i = 1; i < searchOrder.size(); i++) {

        size_t currentIndex = searchOrder[i];

        matchingDocuments =
            intersectDocumentIDs(
                matchingDocuments,
                allPostings[currentIndex]
            );

        // Stop if no common documents remain.
        if (matchingDocuments.empty()) {

            cout << "\nNo papers contain all query words.\n";
            return 0;
        }
    }


    cout << "\nDocuments matching all query words: "
         << matchingDocuments.size() << "\n";


    // STEP 10: Ask for optional category
    string selectedCategory;

    cout << "\nEnter an arXiv category (e.g. cs.AI), "
         << "or press Enter to skip: ";

    getline(cin, selectedCategory);


    // STEP 11: Load document offsets
    unordered_map<int, long long> documentOffsets;

    if (!loadOffsets(offsetsFile, documentOffsets)) {
        return 1;
    }


    // STEP 12: Load paper information for ranking

    unordered_map<int, PaperInfo> papers;

    double averageDocumentLength = 0.0;

    long long latestDate = -1;

    int totalDocuments = 0;

    cout << "\nLoading paper information...\n";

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

    cout << "Loaded "
         << totalDocuments
         << " papers.\n";


    // STEP 13: Open document store

    ifstream documents(documentsFile, ios::binary);

    if (!documents.is_open()) {

        cout << "Could not open documents file.\n";
        return 1;
    }


    // STEP 14: Call the separate ranking algorithm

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


    // STEP 15: Display ranked results

    if (rankedResults.empty()) {

        cout << "\nNo ranked results available.\n";
        return 0;
    }

    cout << "\n========================================\n";
    cout << "RANKED SEARCH RESULTS\n";
    cout << "========================================\n";

    cout << "Matching papers: "
         << rankedResults.size() << "\n";


    int rank = 1;

    for (const RankedPaper& result : rankedResults) {

        cout << "\nRank: "
             << rank++;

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


        // Retrieve paper after ranking
        retrieveDocument(
            result.docId,
            documentOffsets,
            documents
        );
    }

    return 0;
}
