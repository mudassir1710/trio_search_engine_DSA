
#pragma once

#include <iostream>
#include <fstream>
#include <string>
#include <vector>

#include "tokenizer.h"
#include "lexicon.h"

using namespace std;

class ForwardIndex
{
public:

    // Write one field (title or abstract) into the index
    void writeField(ofstream& file,
                    string text,
                    Lexicon& lexicon)
    {
        // Convert text into individual words
        vector<string> words = tokenize(text);

        // Save the total number of words
        file << "\t" << words.size();

        // Convert every word into its ID
        for (int i = 0; i < words.size(); i++)
        {
            int wordId = lexicon.getOrAdd(words[i]);

            file << "\t" << wordId;
        }
    }

    // Write one complete document
    void addDocument(ofstream& file,
                     int docId,
                     string title,
                     string abstractText,
                     Lexicon& lexicon)
    {
        // Write document ID
        file << docId;

        // Write title words
        writeField(file, title, lexicon);

        // Write abstract words
        writeField(file, abstractText, lexicon);

        // Move to next line for next document
        file << endl;
    }
};
