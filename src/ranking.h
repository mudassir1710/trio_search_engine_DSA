#ifndef RESEARCH_PAPER_RANKING_H
#define RESEARCH_PAPER_RANKING_H

// ======================================================
// PRIORITY RANKING
//
// Papers are sorted by TIER first, then by SCORE inside a tier.
//
//   Tier 1: the query appears as a phrase in the title
//   Tier 2: every query word is in the title
//   Tier 3: every query word is present, as a phrase or close together
//   Tier 4: every query word is present somewhere
//   Tier 5: most of the query is present (>= 60% by word importance)
//   Tier 6: weak keyword match, or semantic match only
//
// A higher tier always wins, so recency or a high similarity
// value can never push an off-topic paper above an exact match.
// ======================================================

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <cmath>

#include "third_party/json.hpp"
#include "tokenizer.h"

using namespace std;
using json = nlohmann::json;


// ---------- Tuning constants ----------

const double BM25_K1 = 1.2;
const double BM25_TITLE_B = 0.3;
const double BM25_ABSTRACT_B = 0.75;
const double TITLE_BOOST = 3.0;

// Weights used to order papers INSIDE a tier (they add up to 1).
const double W_BM25 = 0.40;
const double W_SEMANTIC = 0.22;
const double W_COVERAGE = 0.18;
const double W_PROXIMITY = 0.12;
const double W_TITLE = 0.05;
const double W_RECENCY = 0.02;
const double W_PUBLICATION = 0.01;

const double MOSTLY_MATCHED = 0.60;
const int CLOSE_WINDOW_EXTRA = 4;   // extra words allowed between query words


// ---------- Data types ----------

struct PaperInfo
{
    int docId = -1;
    int titleLength = 0;
    int abstractLength = 0;

    // Word IDs without filler words, prepared once at startup.
    vector<int> titleIds;
    vector<int> abstractIds;

    long long day = -1;
    bool published = false;
};

struct Posting
{
    int docId;
    int titleCount;
    int abstractCount;
};

// One meaningful query word together with its singular/plural forms.
struct QueryConcept
{
    string word;
    vector<int> formIds;
    vector<Posting> postings;   // merged over all forms, sorted by docId
};

struct RankedPaper
{
    int docId = -1;
    int tier = 6;

    double finalScore = 0.0;
    double bm25Score = 0.0;
    double normalizedBM25 = 0.0;
    double semanticScore = 0.0;     // raw cosine similarity
    double semanticRelative = 0.0;  // rescaled to 0..1 over the candidates
    double coverageScore = 0.0;
    double titleCoverageScore = 0.0;
    double proximityScore = 0.0;
};


// ---------- Query processing ----------

inline bool isStopWord(const string& word)
{
    static const unordered_set<string> stopWords =
    {
        "a", "an", "and", "are", "as", "at", "be", "by", "can", "do",
        "does", "for", "from", "how", "in", "into", "is", "it", "its",
        "of", "on", "or", "that", "the", "their", "this", "to", "using",
        "use", "via", "we", "what", "when", "which", "with", "about",
        "paper", "papers", "research"
    };

    return stopWords.count(word) > 0;
}

// Tokens without filler words. If the query is ONLY filler words,
// keep them so that the search still works.
inline vector<string> contentWords(const string& text)
{
    vector<string> all = tokenize(text);
    vector<string> kept;

    for (const string& word : all)
    {
        if (!isStopWord(word))
            kept.push_back(word);
    }

    return kept.empty() ? all : kept;
}

inline bool endsWith(const string& word, const string& suffix)
{
    return word.size() >= suffix.size() &&
           word.compare(word.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// Possible singular/plural forms. Forms that are not real words are
// harmless because they are not found in the lexicon.
inline vector<string> wordForms(const string& word)
{
    vector<string> forms = { word };
    size_t n = word.size();

    if (n > 4 && endsWith(word, "ies"))
        forms.push_back(word.substr(0, n - 3) + "y");
    else if (n > 4 && (endsWith(word, "ches") || endsWith(word, "shes") ||
                       endsWith(word, "sses") || endsWith(word, "xes")))
        forms.push_back(word.substr(0, n - 2));
    else if (n > 3 && endsWith(word, "s") && !endsWith(word, "ss") &&
             !endsWith(word, "is") && !endsWith(word, "us"))
        forms.push_back(word.substr(0, n - 1));
    else if (n > 2)
    {
        if (n > 3 && endsWith(word, "y"))
            forms.push_back(word.substr(0, n - 1) + "ies");
        else if (endsWith(word, "ch") || endsWith(word, "sh") ||
                 endsWith(word, "ss") || endsWith(word, "x"))
            forms.push_back(word + "es");

        forms.push_back(word + "s");
    }

    return forms;
}

// Adds the postings of one word form. Both lists are sorted by docId,
// so a single linear pass is enough.
inline void mergePostings(vector<Posting>& target, const vector<Posting>& extra)
{
    if (target.empty())
    {
        target = extra;
        return;
    }

    vector<Posting> merged;
    merged.reserve(target.size() + extra.size());
    size_t i = 0, j = 0;

    while (i < target.size() || j < extra.size())
    {
        if (j == extra.size() ||
            (i < target.size() && target[i].docId < extra[j].docId))
            merged.push_back(target[i++]);
        else if (i == target.size() || extra[j].docId < target[i].docId)
            merged.push_back(extra[j++]);
        else
        {
            merged.push_back({ target[i].docId,
                               target[i].titleCount + extra[j].titleCount,
                               target[i].abstractCount + extra[j].abstractCount });
            i++;
            j++;
        }
    }

    target.swap(merged);
}


// ---------- Paper information ----------

inline long long dateToDays(const string& date)
{
    if (date.size() < 10)
        return -1;

    try
    {
        int year = stoi(date.substr(0, 4));
        int month = stoi(date.substr(5, 2));
        int day = stoi(date.substr(8, 2));

        // Approximate day number; precise enough for a recency boost.
        return year * 365LL + month * 30LL + day;
    }
    catch (...)
    {
        return -1;
    }
}

inline string stringOrEmpty(const json& paper, const string& key)
{
    if (paper.contains(key) && paper[key].is_string())
        return paper[key].get<string>();

    return "";
}

inline vector<int> toIds(
    const string& text,
    const unordered_map<string, int>& wordToId)
{
    vector<int> ids;

    for (const string& word : tokenize(text))
    {
        if (isStopWord(word))
            continue;

        auto found = wordToId.find(word);
        ids.push_back(found == wordToId.end() ? -1 : found->second);
    }

    return ids;
}

// papers[docId] holds the data of that document (IDs are 0, 1, 2, ...).
inline bool loadPaperInformation(
    const string& filename,
    const unordered_map<string, int>& wordToId,
    vector<PaperInfo>& papers,
    double& averageTitleLength,
    double& averageAbstractLength,
    long long& latestDate,
    int& totalDocuments)
{
    ifstream file(filename, ios::binary);

    if (!file.is_open())
    {
        cout << "Could not open documents file.\n";
        return false;
    }

    string line;
    long long titleTotal = 0;
    long long abstractTotal = 0;

    latestDate = -1;
    totalDocuments = 0;

    while (getline(file, line))
    {
        try
        {
            json paper = json::parse(line);
            int docId = paper.value("doc_id", -1);

            if (docId < 0)
                continue;

            string title = stringOrEmpty(paper, "title");
            string abstractText = stringOrEmpty(paper, "abstract");

            PaperInfo info;
            info.docId = docId;
            info.day = dateToDays(stringOrEmpty(paper, "update_date"));
            info.published = !stringOrEmpty(paper, "journal-ref").empty();
            info.titleLength = static_cast<int>(tokenize(title).size());
            info.abstractLength = static_cast<int>(tokenize(abstractText).size());
            info.titleIds = toIds(title, wordToId);
            info.abstractIds = toIds(abstractText, wordToId);

            titleTotal += info.titleLength;
            abstractTotal += info.abstractLength;
            totalDocuments++;
            latestDate = max(latestDate, info.day);

            if (docId >= static_cast<int>(papers.size()))
                papers.resize(docId + 1);

            papers[docId] = move(info);
        }
        catch (...)
        {
            continue;
        }
    }

    if (totalDocuments == 0)
        return false;

    averageTitleLength = static_cast<double>(titleTotal) / totalDocuments;
    averageAbstractLength = static_cast<double>(abstractTotal) / totalDocuments;

    return true;
}


// ---------- Scoring helpers ----------

inline const Posting* findPosting(int docId, const vector<Posting>& postings)
{
    auto it = lower_bound(
        postings.begin(), postings.end(), docId,
        [](const Posting& p, int id) { return p.docId < id; });

    if (it == postings.end() || it->docId != docId)
        return nullptr;

    return &*it;
}

// Which query concept each word of a text belongs to (-1 = none).
inline vector<int> labelTokens(
    const vector<int>& ids,
    const unordered_map<int, int>& formToConcept)
{
    vector<int> labels(ids.size(), -1);

    for (size_t i = 0; i < ids.size(); i++)
    {
        auto found = formToConcept.find(ids[i]);

        if (found != formToConcept.end())
            labels[i] = found->second;
    }

    return labels;
}

// True if concepts 0,1,2,... appear consecutively and in query order.
inline bool hasPhrase(const vector<int>& labels, const vector<int>& phrase)
{
    return !phrase.empty() &&
           search(labels.begin(), labels.end(),
                  phrase.begin(), phrase.end()) != labels.end();
}

// Length of the smallest window containing every concept present in
// the text. Also reports how many different concepts are present.
inline int smallestWindow(const vector<int>& labels, int conceptCount, int& present)
{
    vector<int> count(conceptCount, 0);
    present = 0;

    for (int label : labels)
    {
        if (label >= 0 && count[label]++ == 0)
            present++;
    }

    if (present == 0)
        return 0;

    fill(count.begin(), count.end(), 0);

    int inside = 0;
    int best = static_cast<int>(labels.size());
    size_t left = 0;

    for (size_t right = 0; right < labels.size(); right++)
    {
        if (labels[right] >= 0 && count[labels[right]]++ == 0)
            inside++;

        while (inside == present)
        {
            best = min(best, static_cast<int>(right - left + 1));

            if (labels[left] >= 0 && --count[labels[left]] == 0)
                inside--;

            left++;
        }
    }

    return best;
}


// ---------- Ranking ----------

inline vector<RankedPaper> rankPapers(
    const vector<int>& candidates,
    const unordered_map<int, double>& semanticScores,
    const vector<QueryConcept>& queryConcepts,
    const vector<PaperInfo>& papers,
    int totalDocuments,
    double averageTitleLength,
    double averageAbstractLength,
    long long latestDate)
{
    // Words that occur in no paper cannot separate results, so skip them.
    vector<const QueryConcept*> active;
    vector<double> idf;
    double idfTotal = 0.0;
    unordered_map<int, int> formToConcept;

    for (const QueryConcept& queryConcept : queryConcepts)
    {
        if (queryConcept.postings.empty())
            continue;

        int index = static_cast<int>(active.size());
        double df = static_cast<double>(queryConcept.postings.size());
        double value = log(1.0 + (totalDocuments - df + 0.5) / (df + 0.5));

        active.push_back(&queryConcept);
        idf.push_back(value);
        idfTotal += value;

        for (int id : queryConcept.formIds)
            formToConcept[id] = index;
    }

    int conceptCount = static_cast<int>(active.size());

    vector<int> phrase;
    for (int i = 0; i < conceptCount; i++)
        phrase.push_back(i);

    vector<RankedPaper> results;
    double maxBM25 = 0.0;
    double minSemantic = 1.0;
    double maxSemantic = -1.0;

    for (int docId : candidates)
    {
        if (docId < 0 || docId >= static_cast<int>(papers.size()) ||
            papers[docId].docId < 0)
            continue;

        const PaperInfo& paper = papers[docId];

        RankedPaper result;
        result.docId = docId;

        double matchedIdf = 0.0;
        double titleIdf = 0.0;
        int matched = 0;
        int inTitle = 0;

        // BM25F: title and abstract are length-normalised separately.
        for (int i = 0; i < conceptCount; i++)
        {
            const Posting* p = findPosting(docId, active[i]->postings);

            if (p == nullptr)
                continue;

            double titleNorm = 1.0 - BM25_TITLE_B + BM25_TITLE_B *
                paper.titleLength / max(1.0, averageTitleLength);

            double abstractNorm = 1.0 - BM25_ABSTRACT_B + BM25_ABSTRACT_B *
                paper.abstractLength / max(1.0, averageAbstractLength);

            double tf = TITLE_BOOST * p->titleCount / titleNorm +
                        p->abstractCount / abstractNorm;

            result.bm25Score += idf[i] * tf * (BM25_K1 + 1.0) / (tf + BM25_K1);

            matched++;
            matchedIdf += idf[i];

            if (p->titleCount > 0)
            {
                inTitle++;
                titleIdf += idf[i];
            }
        }

        if (idfTotal > 0.0)
        {
            result.coverageScore = matchedIdf / idfTotal;
            result.titleCoverageScore = titleIdf / idfTotal;
        }

        bool titlePhrase = false;
        bool abstractPhrase = false;
        bool close = false;

        if (matched > 0)
        {
            vector<int> titleLabels = labelTokens(paper.titleIds, formToConcept);
            vector<int> abstractLabels = labelTokens(paper.abstractIds, formToConcept);

            titlePhrase = hasPhrase(titleLabels, phrase);
            abstractPhrase = hasPhrase(abstractLabels, phrase);

            // Closeness only means something for two or more words.
            if (conceptCount > 1)
            {
                for (const vector<int>* labels : { &titleLabels, &abstractLabels })
                {
                    int present = 0;
                    int window = smallestWindow(*labels, conceptCount, present);

                    if (present < 2)
                        continue;

                    double closeness = static_cast<double>(present) / window *
                                       (present - 1) / (conceptCount - 1);

                    result.proximityScore = max(result.proximityScore, closeness);

                    if (present == conceptCount &&
                        window <= conceptCount + CLOSE_WINDOW_EXTRA)
                        close = true;
                }

                if (titlePhrase || abstractPhrase)
                    result.proximityScore = 1.0;
            }
        }

        bool all = conceptCount > 0 && matched == conceptCount;

        if (all && titlePhrase)
            result.tier = 1;
        else if (all && inTitle == conceptCount)
            result.tier = 2;
        else if (all && conceptCount > 1 && (abstractPhrase || close))
            result.tier = 3;
        else if (all)
            result.tier = 4;
        else if (result.coverageScore >= MOSTLY_MATCHED)
            result.tier = 5;
        else
            result.tier = 6;

        auto semantic = semanticScores.find(docId);

        if (semantic != semanticScores.end())
        {
            result.semanticScore = semantic->second;
            minSemantic = min(minSemantic, result.semanticScore);
            maxSemantic = max(maxSemantic, result.semanticScore);
        }

        maxBM25 = max(maxBM25, result.bm25Score);
        results.push_back(result);
    }

    for (RankedPaper& result : results)
    {
        const PaperInfo& paper = papers[result.docId];

        if (maxBM25 > 0.0)
            result.normalizedBM25 = result.bm25Score / maxBM25;

        // Averaged word vectors give similarities that are all close
        // together, so stretch them over the candidate set.
        if (semanticScores.count(result.docId) && maxSemantic > minSemantic)
        {
            result.semanticRelative =
                (result.semanticScore - minSemantic) / (maxSemantic - minSemantic);
        }

        long long date = paper.day;
        double recency = 0.0;

        if (date >= 0 && latestDate >= 0)
            recency = exp(-static_cast<double>(latestDate - date) / 3650.0);

        result.finalScore =
            W_BM25 * result.normalizedBM25 +
            W_SEMANTIC * result.semanticRelative +
            W_COVERAGE * result.coverageScore +
            W_PROXIMITY * result.proximityScore +
            W_TITLE * result.titleCoverageScore +
            W_RECENCY * recency +
            W_PUBLICATION * (paper.published ? 1.0 : 0.0);
    }

    sort(results.begin(), results.end(),
         [](const RankedPaper& a, const RankedPaper& b)
         {
             if (a.tier != b.tier)
                 return a.tier < b.tier;
             if (a.finalScore != b.finalScore)
                 return a.finalScore > b.finalScore;
             return a.docId < b.docId;
         });

    return results;
}

inline string tierName(int tier)
{
    switch (tier)
    {
        case 1: return "Exact phrase in title";
        case 2: return "All words in title";
        case 3: return "All words, close together";
        case 4: return "All words present";
        case 5: return "Most of the query";
        default: return "Related";
    }
}

#endif // RESEARCH_PAPER_RANKING_H