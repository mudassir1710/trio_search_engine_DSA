
#ifndef RANKING_H
#define RANKING_H

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>


#include "third_party/json.hpp"
#include "tokenizer.h";
using namespace std;
using json = nlohmann::json;


// Information about each research paper
struct PaperInfo {
    int docId;
    int documentLength;

    string updateDate;
    string categories;
    string journalRef;

    int versionCount;
};


// Information about a word in a paper
struct Posting {
    int docId;
    int titleCount;
    int abstractCount;
};


// Final ranking information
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


// BM25 parameters
const double BM25_K1 = 1.2;
const double BM25_B = 0.75;


// Convert date into a comparable number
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
            month > 2 ? month - 3 : month + 9;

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


// Load metadata and calculate document lengths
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

            int titleLength = tokenize(title).size();
            int abstractLength = tokenize(abstractText).size();

            PaperInfo info;

            info.docId = docId;

            info.documentLength =
                titleLength + abstractLength;

            info.updateDate =
                paper.value("update_date", string(""));

            info.categories =
                paper.value("categories", string(""));

            info.journalRef = paper.contains("journal-ref") &&
                              paper["journal-ref"].is_string()
                    ? paper["journal-ref"].get<string>()
                    : string("");

            info.versionCount = 0;

            if (paper.contains("versions") &&
                paper["versions"].is_array()) {

                info.versionCount =
                    paper["versions"].size();
            }

            papers[docId] = info;

            totalLength += info.documentLength;
            totalDocuments++;

            long long currentDate =
                dateToDays(info.updateDate);

            if (currentDate > latestDate) {
                latestDate = currentDate;
            }
        }
        catch (...) {
            continue;
        }
    }

    if (totalDocuments == 0) {
        return false;
    }

    averageDocumentLength =
        static_cast<double>(totalLength) / totalDocuments;

    return true;
}


// Find a paper's posting using binary search
const Posting* findPosting(
    int docId,
    const vector<Posting>& postings
) {

    int low = 0;
    int high = static_cast<int>(postings.size()) - 1;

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


// Calculate BM25 text relevance
double calculateBM25(
    int docId,
    const vector<vector<Posting>>& allPostings,
    const unordered_map<int, PaperInfo>& papers,
    int totalDocuments,
    double averageDocumentLength
) {

    auto found = papers.find(docId);

    if (found == papers.end() ||
        averageDocumentLength <= 0) {
        return 0.0;
    }

    int documentLength =
        found->second.documentLength;

    double score = 0.0;

    for (const auto& postings : allPostings) {

        const Posting* p =
            findPosting(docId, postings);

        if (p == nullptr) {
            continue;
        }

        // Title occurrences have twice the importance
        double tf =
            2.0 * p->titleCount + p->abstractCount;

        double df = postings.size();

        double idf = log(
            1.0 +
            (totalDocuments - df + 0.5) /
            (df + 0.5)
        );

        double lengthFactor =
            BM25_K1 *
            (
                1.0 - BM25_B +
                BM25_B * documentLength / averageDocumentLength
            );

        double termScore =
            idf *
            (tf * (BM25_K1 + 1.0)) /
            (tf + lengthFactor);

        score += termScore;
    }

    return score;
}


// Calculate recency score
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

    return exp(-static_cast<double>(age) / 3650.0);
}


// Calculate category match score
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


// Calculate publication score
double calculatePublicationScore(
    const string& journalRef
) {

    if (journalRef.empty()) {
        return 0.0;
    }

    return 1.0;
}


// Calculate version score
double calculateVersionScore(int versionCount) {

    if (versionCount <= 1) {
        return 0.0;
    }

    int revisions = versionCount - 1;

    return min(revisions, 5) / 5.0;
}


// Calculate final score and sort papers
vector<RankedPaper> rankPapers(
    const vector<int>& matchingDocuments,
    const vector<vector<Posting>>& allPostings,
    const unordered_map<int, PaperInfo>& papers,
    int totalDocuments,
    double averageDocumentLength,
    long long latestDate,
    const string& selectedCategory
) {

    vector<RankedPaper> results;

    double minimumBM25 = 1e100;
    double maximumBM25 = -1e100;


    // First calculate BM25 for every matching paper
    for (int docId : matchingDocuments) {

        auto found = papers.find(docId);

        if (found == papers.end()) {
            continue;
        }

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

        results.push_back(result);
    }


    // Now calculate metadata scores
    for (RankedPaper& result : results) {

        const PaperInfo& paper =
            papers.at(result.docId);

        // Normalize BM25 between 0 and 1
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


        // Final weighted ranking formula
        result.finalScore =

            0.70 * result.normalizedBM25 +

            0.10 * result.recencyScore +

            0.12 * result.categoryScore +

            0.05 * result.publicationScore +

            0.03 * result.versionScore;
    }


    // Sort highest score first
    sort(
        results.begin(),
        results.end(),

        [](const RankedPaper& a, const RankedPaper& b) {

            return a.finalScore > b.finalScore;
        }
    );

    return results;
}

#endif
