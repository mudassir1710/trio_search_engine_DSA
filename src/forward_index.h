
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

    // Write  title or abstract into the index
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
       
        file << docId;

        
        writeField(file, title, lexicon);

        
        writeField(file, abstractText, lexicon);

        
        file << endl;
    }
};
