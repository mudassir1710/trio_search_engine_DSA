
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


// ======================================================
// STEP 1: LOAD LEXICON
// ======================================================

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


// ======================================================
// STEP 2: LOAD DOCUMENT OFFSETS
// ======================================================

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


// ======================================================
// STEP 3: GET POSTINGS FOR A WORD FROM ITS BARREL
// ======================================================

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

            cout << "Invalid row in barrel file.\n";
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
            // No need to read further.
            break;
        }
    }

    return true;
}


// ======================================================
// STEP 4: AND SEARCH - INTERSECTION
// ======================================================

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


// ======================================================
// STEP 5: OR SEARCH - UNION
// ======================================================

vector<int> unionDocumentIDs(
    const vector<vector<Posting>>& allPostings
) {

    unordered_set<int> uniqueDocuments;

    // Collect document IDs from every posting list.
    for (const vector<Posting>& postings : allPostings) {

        for (const Posting& p : postings) {

            uniqueDocuments.insert(p.docId);
        }
    }

    // Convert set into vector.
    vector<int> result(
        uniqueDocuments.begin(),
        uniqueDocuments.end()
    );

    // Keep document IDs sorted.
    sort(result.begin(), result.end());

    return result;
}


// ======================================================
// STEP 6: GET A STRING FIELD FROM JSON SAFELY
// ======================================================

string getStringField(
    const json& paper,
    const string& fieldName
) {

    if (!paper.contains(fieldName) ||
        !paper[fieldName].is_string()) {

        return "";
    }

    return paper[fieldName].get<string>();
}


// ======================================================
// STEP 7: CHECK WHETHER A PHRASE EXISTS IN TEXT
// ======================================================

bool containsPhrase(
    const vector<string>& textWords,
    const vector<string>& phraseWords
) {

    if (phraseWords.empty() ||
        phraseWords.size() > textWords.size()) {

        return false;
    }

    // Try every possible starting position.
    for (size_t i = 0;
         i <= textWords.size() - phraseWords.size();
         i++) {

        bool matched = true;

        // Compare consecutive words.
        for (size_t j = 0; j < phraseWords.size(); j++) {

            if (textWords[i + j] != phraseWords[j]) {

                matched = false;
                break;
            }
        }

        if (matched) {
            return true;
        }
    }

    return false;
}


// ======================================================
// STEP 8: CHECK PHRASE IN A DOCUMENT
// ======================================================

bool documentContainsPhrase(
    int docId,
    const unordered_map<int, long long>& documentOffsets,
    ifstream& documents,
    const vector<string>& phraseWords
) {

    auto found = documentOffsets.find(docId);

    if (found == documentOffsets.end()) {
        return false;
    }

    documents.clear();

    documents.seekg(found->second, ios::beg);

    if (!documents) {
        return false;
    }

    string line;

    if (!getline(documents, line)) {
        return false;
    }

    try {

        json paper = json::parse(line);

        string title =
            getStringField(paper, "title");

        string abstractText =
            getStringField(paper, "abstract");

        // Tokenize title and abstract separately.
        vector<string> titleWords = tokenize(title);

        vector<string> abstractWords =
            tokenize(abstractText);

        // Phrase can occur in either field.
        if (containsPhrase(titleWords, phraseWords)) {
            return true;
        }

        if (containsPhrase(abstractWords, phraseWords)) {
            return true;
        }
    }
    catch (...) {

        return false;
    }

    return false;
}


// ======================================================
// STEP 9: DISPLAY JSON FIELDS
// ======================================================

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


// ======================================================
// STEP 10: RETRIEVE COMPLETE PAPER
// ======================================================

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

        cout << "Could not seek to document.\n";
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

        cout << "Could not parse paper: "
             << e.what() << "\n";
    }
}


// ======================================================
// STEP 11: MAIN FUNCTION
// ======================================================

int main(int argc, char* argv[]) {

    // Check command-line arguments.
    if (argc != 5) {

        cout << "Usage: search_engine "
             << "LEXICON OFFSETS DOCUMENTS BARREL_FOLDER\n";

        return 1;
    }

    string lexiconFile = argv[1];
    string offsetsFile = argv[2];
    string documentsFile = argv[3];
    string barrelFolder = argv[4];


    // --------------------------------------------------
    // LOAD LEXICON
    // --------------------------------------------------

    unordered_map<string, int> wordToId;

    if (!loadLexicon(lexiconFile, wordToId)) {
        return 1;
    }

    cout << "Lexicon loaded successfully.\n";


    // --------------------------------------------------
    // SELECT SEARCH MODE
    // --------------------------------------------------

    cout << "\n========== SEARCH MODES ==========\n";

    cout << "1. AND Search\n";
    cout << "2. OR Search\n";
    cout << "3. Phrase Search\n";

    cout << "\nSelect search mode: ";

    string mode;

    getline(cin, mode);

    if (mode != "1" &&
        mode != "2" &&
        mode != "3") {

        cout << "Invalid search mode.\n";
        return 0;
    }


    // --------------------------------------------------
    // GET QUERY
    // --------------------------------------------------

    string query;

    cout << "\nEnter your search query: ";

    getline(cin, query);

    vector<string> queryWords = tokenize(query);

    if (queryWords.empty()) {

        cout << "Please enter a valid query.\n";
        return 0;
    }


    // --------------------------------------------------
    // REMOVE DUPLICATE WORDS
    // --------------------------------------------------

    vector<string> uniqueWords;

    unordered_set<string> seenWords;

    for (const string& word : queryWords) {

        if (seenWords.insert(word).second) {

            uniqueWords.push_back(word);
        }
    }


    // --------------------------------------------------
    // VALIDATE QUERY WORDS
    // --------------------------------------------------

    vector<string> activeWords;

    vector<int> queryWordIDs;

    for (const string& word : uniqueWords) {

        auto found = wordToId.find(word);

        if (found == wordToId.end()) {

            cout << "\nWord not found in lexicon: "
                 << word << "\n";

            // AND and phrase searches require every word.
            if (mode == "1" || mode == "3") {

                cout << "No results found.\n";
                return 0;
            }

            // OR search can continue using known words.
            continue;
        }

        activeWords.push_back(word);

        queryWordIDs.push_back(found->second);
    }


    if (activeWords.empty()) {

        cout << "\nNo query words exist in the lexicon.\n";
        return 0;
    }


    cout << "\nQuery validated successfully.\n";


    // --------------------------------------------------
    // GET POSTINGS FOR EVERY KNOWN QUERY WORD
    // --------------------------------------------------

    vector<vector<Posting>> allPostings;

    for (size_t i = 0; i < queryWordIDs.size(); i++) {

        vector<Posting> postings;

        if (!getPostingsForWord(
            queryWordIDs[i],
            barrelFolder,
            postings
        )) {

            cout << "Search stopped because of a barrel error.\n";
            return 1;
        }

        // AND and phrase searches need every word
        // to have at least one posting.
        if (postings.empty() &&
            (mode == "1" || mode == "3")) {

            cout << "\nNo papers found for: "
                 << activeWords[i] << "\n";

            return 0;
        }

        allPostings.push_back(postings);
    }


    // --------------------------------------------------
    // LOAD DOCUMENT OFFSETS
    // --------------------------------------------------

    unordered_map<int, long long> documentOffsets;

    if (!loadOffsets(offsetsFile, documentOffsets)) {
        return 1;
    }


    // Open document store.
    ifstream documents(documentsFile, ios::binary);

    if (!documents.is_open()) {

        cout << "Could not open documents file.\n";
        return 1;
    }


    // --------------------------------------------------
    // PERFORM SELECTED SEARCH
    // --------------------------------------------------

    vector<int> matchingDocuments;


    // ================= AND SEARCH =================

    if (mode == "1") {

        cout << "\nPerforming AND search...\n";

        // Sort posting-list indices by size.
        // Search the rarest word first.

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


        // Start with the smallest posting list.
        for (const Posting& p :
             allPostings[searchOrder[0]]) {

            matchingDocuments.push_back(p.docId);
        }


        // Intersect with remaining lists.
        for (size_t i = 1; i < searchOrder.size(); i++) {

            matchingDocuments =
                intersectDocumentIDs(
                    matchingDocuments,
                    allPostings[searchOrder[i]]
                );

            if (matchingDocuments.empty()) {
                break;
            }
        }
    }


    // ================= OR SEARCH =================

    else if (mode == "2") {

        cout << "\nPerforming OR search...\n";

        matchingDocuments =
            unionDocumentIDs(allPostings);
    }


    // ================= PHRASE SEARCH =================

    else if (mode == "3") {

        cout << "\nPerforming phrase search...\n";

        // First find documents containing all words.
        // Start with the smallest posting list.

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


        // Initial candidate documents.
        for (const Posting& p :
             allPostings[searchOrder[0]]) {

            matchingDocuments.push_back(p.docId);
        }


        // Perform AND intersection.
        for (size_t i = 1; i < searchOrder.size(); i++) {

            matchingDocuments =
                intersectDocumentIDs(
                    matchingDocuments,
                    allPostings[searchOrder[i]]
                );

            if (matchingDocuments.empty()) {
                break;
            }
        }


        // Now verify exact consecutive word order.
        vector<int> phraseMatches;

        for (int docId : matchingDocuments) {

            if (documentContainsPhrase(
                docId,
                documentOffsets,
                documents,
                queryWords
            )) {

                phraseMatches.push_back(docId);
            }
        }

        matchingDocuments = phraseMatches;
    }


    // --------------------------------------------------
    // CHECK SEARCH RESULTS
    // --------------------------------------------------

    if (matchingDocuments.empty()) {

        cout << "\nNo matching papers found.\n";
        return 0;
    }

    cout << "\nMatching papers before ranking: "
         << matchingDocuments.size() << "\n";


    // --------------------------------------------------
    // OPTIONAL CATEGORY INPUT
    // --------------------------------------------------

    string selectedCategory;

    cout << "\nEnter an arXiv category (e.g. cs.AI), "
         << "or press Enter to skip: ";

    getline(cin, selectedCategory);


    // --------------------------------------------------
    // LOAD PAPER INFORMATION FOR RANKING
    // --------------------------------------------------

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


    // --------------------------------------------------
    // CALL SEPARATE RANKING ALGORITHM
    // --------------------------------------------------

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


    // --------------------------------------------------
    // DISPLAY RANKED RESULTS
    // --------------------------------------------------

    if (rankedResults.empty()) {

        cout << "\nNo ranked results available.\n";
        return 0;
    }

    cout << "\n========================================\n";
    cout << "RANKED SEARCH RESULTS\n";
    cout << "========================================\n";

    cout << "Search mode: ";

    if (mode == "1") {
        cout << "AND Search\n";
    }
    else if (mode == "2") {
        cout << "OR Search\n";
    }
    else {
        cout << "Phrase Search\n";
    }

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


        retrieveDocument(
            result.docId,
            documentOffsets,
            documents
        );
    }

    return 0;
}
