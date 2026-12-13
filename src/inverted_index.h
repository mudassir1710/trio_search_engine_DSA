#pragma once

#include <iostream>
#include <fstream>
#include <vector>

using namespace std;

struct Posting
{
    int docId;

    int titleCount = 0;
    int abstractCount = 0;

    int firstTitle = -1;
    int firstAbstract = -1;
};

class InvertedIndex
{
private:

    vector<vector<Posting>> index;

public:

    // Create space for all word IDs
    void initialize(int totalWords)
    {
        index.resize(totalWords);
    }

    // Add one occurrence of a word
    void addWord(int wordId,
                 int docId,
                 bool isTitle,
                 int position)
    {   // Make room for new word IDs (the lexicon grows while indexing)
        if (wordId >= (int)index.size())
        {
            index.resize(wordId + 1);
        }

        // Get the list of documents for this word
        vector<Posting>& documents = index[wordId];

        // Check whether this document is already present
        if (documents.empty() ||
            documents.back().docId != docId)
        {
            Posting newPosting;

            newPosting.docId = docId;

            documents.push_back(newPosting);
        }

        // Get the last posting for this document
        Posting& posting = documents.back();

        if (isTitle)
        {
            if (posting.titleCount == 0)
            {
                posting.firstTitle = position;
            }

            posting.titleCount++;
        }
        else
        {
            if (posting.abstractCount == 0)
            {
                posting.firstAbstract = position;
            }

            posting.abstractCount++;
        }
    }

    // Save the inverted index
    void save(string filename)
    {
        ofstream file(filename);

        for (int wordId = 0; wordId < index.size(); wordId++)
        {
            for (int i = 0; i < index[wordId].size(); i++)
            {
                Posting p = index[wordId][i];

                file << wordId << "\t"
                     << p.docId << "\t"
                     << p.titleCount << "\t"
                     << p.abstractCount << "\t"
                     << p.firstTitle << "\t"
                     << p.firstAbstract << endl;
            }
        }

        file.close();
    }
};