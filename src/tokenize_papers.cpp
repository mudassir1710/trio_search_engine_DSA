
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <cmath>
#include <filesystem>

#include "tokenizer.h"
#include "third_party/json.hpp"

using namespace std;
using json = nlohmann::json;
namespace fs = std::filesystem;

const int WORDS_PER_BARREL = 1000;

// BM25 parameters
const double K1 = 1.2;
const double B = 0.75;


// Information stored for each paper
struct PaperInfo {
    int docId;
    int documentLength;

    string updateDate;
    string categories;
    string journalRef;

    int versionCount;
};


// A posting represents one word's information in one paper
struct Posting {
    int docId;
    int titleCount;
    int abstractCount;
};


// Information used while ranking
struct RankedPaper {
    int docId;

    double bm25Score;
    double normalizedBM25;

    double recencyScore;
    double categoryScore;
    double publicationScore;
    double versionScore;

    double finalScore;
};


// Convert YYYY-MM-DD into a number of days.
// This makes it possible to compare dates.
long long dateToDays(const string& date) {

    if (date.size() < 10) {
        return -1;
    }

    try {
        int year = stoi(date.substr(0, 4));
        int month = stoi(date.substr(5, 2));
        int day = stoi(date.substr(8, 2));

        if (month < 1 || month > 12 ||
            day < 1 || day > 31) {
            return -1;
        }

        year -= (month <= 2);

        int era = year / 400;
        unsigned yearOfEra = year - era * 400;

        unsigned adjustedMonth =
            month + (month > 2 ? -3 : 9);

        unsigned dayOfYear =
            (153 * adjustedMonth + 2) / 5 + day - 1;

        unsigned dayOfEra =
            yearOfEra * 365 +
            yearOfEra / 4 -
            yearOfEra / 100 +
            dayOfYear;

        return era * 146097LL + dayOfEra;

    }
    catch (...) {
        return -1;
    }
}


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


// STEP 3: Load metadata and calculate document lengths
bool loadPaperInformation(
    const string& filename,
    unordered_map<int, PaperInfo>& papers,
    double& averageDocumentLength,
    long long& latestDate,
    int& totalDocuments
) {
    ifstream file(filename, ios::binary);

    if (!file.is_open()) {
        cout << "Could not open documents file.\n";
        return false;
    }

    string line;

    long long totalLength = 0;
    latestDate = -1;
    totalDocuments = 0;

    while (getline(file, line)) {

        try {
            json paper = json::parse(line);

            int docId = paper.value("doc_id", -1);

            if (docId == -1) {
                continue;
            }

            string title =
                paper.value("title", string(""));

            string abstractText =
                paper.value("abstract", string(""));

            // Calculate the document length using our tokenizer
            int titleLength = tokenize(title).size();
            int abstractLength = tokenize(abstractText).size();

            int documentLength =
                titleLength + abstractLength;

            PaperInfo info;

            info.docId = docId;
            info.documentLength = documentLength;

            info.updateDate =
                paper.value("update_date", string(""));

            info.categories =
                paper.value("categories", string(""));

            info.journalRef =
                paper.value("journal-ref", string(""));

            // Count the available versions
            info.versionCount = 0;

            if (paper.contains("versions") &&
                paper["versions"].is_array()) {

                info.versionCount =
                    paper["versions"].size();
            }

            papers[docId] = info;

            totalLength += documentLength;
            totalDocuments++;

            long long currentDate =
                dateToDays(info.updateDate);

            if (currentDate > latestDate) {
                latestDate = currentDate;
            }
        }
        catch (...) {
            // Skip malformed JSON records
            continue;
        }
    }

    if (totalDocuments == 0) {
        cout << "No valid documents were loaded.\n";
        return false;
    }

    averageDocumentLength =
        static_cast<double>(totalLength) / totalDocuments;

    return true;
}


// STEP 4: Find all papers containing a word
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


// STEP 5: Find documents containing every query word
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


// STEP 6: Find a paper's posting for a particular word
const Posting* findPosting(
    int docId,
    const vector<Posting>& postings
) {
    int low = 0;
    int high = postings.size() - 1;

    while (low <= high) {

        int mid = low + (high - low) / 2;

        if (postings[mid].docId == docId) {
            return &postings[mid];
        }

        if (postings[mid].docId < docId) {
            low = mid + 1;
        }
        else {
            high = mid - 1;
        }
    }

    return nullptr;
}


// STEP 7: Calculate BM25 for one paper
double calculateBM25(
    int docId,
    const vector<vector<Posting>>& allPostings,
    const unordered_map<int, PaperInfo>& papers,
    int totalDocuments,
    double averageDocumentLength
) {
    auto paperFound = papers.find(docId);

    if (paperFound == papers.end()) {
        return 0.0;
    }

    int documentLength =
        paperFound->second.documentLength;

    double score = 0.0;

    for (const auto& postings : allPostings) {

        const Posting* p =
            findPosting(docId, postings);

        if (p == nullptr) {
            continue;
        }

        // Give title occurrences twice the importance
        double termFrequency =
            2.0 * p->titleCount + p->abstractCount;

        // Number of documents containing this word
        double documentFrequency = postings.size();

        // BM25 inverse document frequency
        double idf = log(
            1.0 +
            (totalDocuments - documentFrequency + 0.5) /
            (documentFrequency + 0.5)
        );

        double lengthFactor =
            K1 * (
                1.0 - B +
                B * documentLength / averageDocumentLength
            );

        double termScore =
            idf *
            (termFrequency * (K1 + 1.0)) /
            (termFrequency + lengthFactor);

        score += termScore;
    }

    return score;
}


// STEP 8: Calculate recency score
double calculateRecencyScore(
    const string& updateDate,
    long long latestDate
) {
    long long paperDate = dateToDays(updateDate);

    if (paperDate == -1 || latestDate == -1) {
        return 0.0;
    }

    long long age = latestDate - paperDate;

    if (age < 0) {
        age = 0;
    }

    // A paper's recency score gradually decreases over time
    return exp(-static_cast<double>(age) / 3650.0);
}


// STEP 9: Check whether a category matches
double calculateCategoryScore(
    const string& paperCategories,
    const string& selectedCategory
) {
    if (selectedCategory.empty()) {
        return 0.0;
    }

    stringstream ss(paperCategories);

    string category;

    while (ss >> category) {

        if (category == selectedCategory) {
            return 1.0;
        }
    }

    return 0.0;
}


// STEP 10: Calculate publication score
double calculatePublicationScore(
    const string& journalRef
) {
    if (journalRef.empty()) {
        return 0.0;
    }

    return 1.0;
}


// STEP 11: Calculate version score
double calculateVersionScore(
    int versionCount
) {
    if (versionCount <= 1) {
        return 0.0;
    }

    // Limit the score so many revisions do not dominate
    int revisions = versionCount - 1;

    return min(revisions, 5) / 5.0;
}


// STEP 12: Retrieve a paper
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

        cout << "Versions: ";

        if (paper.contains("versions") &&
            paper["versions"].is_array()) {

            cout << paper["versions"].size();
        }
        else {
            cout << "Unknown";
        }

        cout << "\nJournal Reference: "
             << paper.value("journal-ref", string("Not published / unavailable"))
             << "\n";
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

    unordered_map<string, int> wordToId;

    unordered_map<int, long long> documentOffsets;

    unordered_map<int, PaperInfo> papers;

    double averageDocumentLength = 0.0;

    long long latestDate = -1;

    int totalDocuments = 0;


    // Load all required information
    if (!loadLexicon(lexiconFile, wordToId)) {
        return 1;
    }

    if (!loadOffsets(offsetsFile, documentOffsets)) {
        return 1;
    }

    cout << "Loading paper metadata...\n";

    if (!loadPaperInformation(
        documentsFile,
        papers,
        averageDocumentLength,
        latestDate,
        totalDocuments
    )) {
        return 1;
    }

    ifstream documents(documentsFile, ios::binary);

    if (!documents.is_open()) {
        cout << "Could not open documents file.\n";
        return 1;
    }

    cout << "Loaded " << totalDocuments
         << " papers successfully.\n";


    // Get the query
    string query;

    cout << "\nEnter your search query: ";
    getline(cin, query);

    vector<string> queryWords = tokenize(query);

    if (queryWords.empty()) {
        cout << "Please enter a valid query.\n";
        return 0;
    }


    // Remove repeated query words
    vector<string> uniqueWords;

    for (const string& word : queryWords) {

        if (find(uniqueWords.begin(),
                 uniqueWords.end(),
                 word) == uniqueWords.end()) {

            uniqueWords.push_back(word);
        }
    }


    // Ask for an optional category
    string selectedCategory;

    cout << "Enter an arXiv category (e.g. cs.AI), "
         << "or press Enter to skip: ";

    getline(cin, selectedCategory);


    // Get postings for every query word
    vector<vector<Posting>> allPostings;

    vector<int> matchingDocuments;

    bool firstWord = true;

    for (const string& word : uniqueWords) {

        auto found = wordToId.find(word);

        if (found == wordToId.end()) {

            cout << "\nWord not found in lexicon: "
                 << word << "\n";

            return 0;
        }

        vector<Posting> postings =
            getPostingsForWord(found->second, barrelFolder);

        if (postings.empty()) {

            cout << "\nNo papers found for: "
                 << word << "\n";

            return 0;
        }

        if (firstWord) {

            for (const Posting& p : postings) {
                matchingDocuments.push_back(p.docId);
            }

            firstWord = false;
        }
        else {

            matchingDocuments =
                intersectDocumentIDs(
                    matchingDocuments,
                    postings
                );
        }

        allPostings.push_back(postings);

        if (matchingDocuments.empty()) {

            cout << "\nNo papers contain all query words.\n";
            return 0;
        }
    }


    // Calculate scores for every matching paper
    vector<RankedPaper> rankedPapers;

    double minimumBM25 = 1e100;
    double maximumBM25 = -1e100;

    for (int docId : matchingDocuments) {

        RankedPaper result;

        result.docId = docId;

        result.bm25Score =
            calculateBM25(
                docId,
                allPostings,
                papers,
                totalDocuments,
                averageDocumentLength
            );

        minimumBM25 =
            min(minimumBM25, result.bm25Score);

        maximumBM25 =
            max(maximumBM25, result.bm25Score);

        rankedPapers.push_back(result);
    }


    // Normalize BM25 scores and calculate metadata scores
    for (RankedPaper& result : rankedPapers) {

        const PaperInfo& paper = papers.at(result.docId);

        if (maximumBM25 > minimumBM25) {

            result.normalizedBM25 =
                (result.bm25Score - minimumBM25) /
                (maximumBM25 - minimumBM25);
        }
        else {

            result.normalizedBM25 = 0.5;
        }

        result.recencyScore =
            calculateRecencyScore(
                paper.updateDate,
                latestDate
            );

        result.categoryScore =
            calculateCategoryScore(
                paper.categories,
                selectedCategory
            );

        result.publicationScore =
            calculatePublicationScore(
                paper.journalRef
            );

        result.versionScore =
            calculateVersionScore(
                paper.versionCount
            );


        // Final ranking formula
        result.finalScore =

            0.70 * result.normalizedBM25 +

            0.10 * result.recencyScore +

            0.12 * result.categoryScore +

            0.05 * result.publicationScore +

            0.03 * result.versionScore;
    }


    // Sort from highest score to lowest score
    sort(
        rankedPapers.begin(),
        rankedPapers.end(),

        [](const RankedPaper& a, const RankedPaper& b) {
            return a.finalScore > b.finalScore;
        }
    );


    // Display ranked papers
    cout << "\n========================================\n";

    cout << "RANKED SEARCH RESULTS\n";

    cout << "========================================\n";

    cout << "Total matching papers: "
         << rankedPapers.size() << "\n";


    int rank = 1;

    for (const RankedPaper& result : rankedPapers) {

        cout << "\nRank: " << rank++;

        cout << "\nFinal Score: "
             << result.finalScore;

        cout << "\nBM25 Score: "
             << result.bm25Score;

        cout << "\nRecency: "
             << result.recencyScore;

        cout << "\nCategory Match: "
             << result.categoryScore;

        cout << "\nPublication: "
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
