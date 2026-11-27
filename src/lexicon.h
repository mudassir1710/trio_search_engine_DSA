
#pragma once

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>

using namespace std;

class Lexicon
{
private:

    unordered_map<string, int> wordToId;

    vector<string> idToWord;

public:

    // Find an existing word or add a new word
    int getOrAdd(string word)
    {
        // Check whether the word already exists
        if (wordToId.find(word) != wordToId.end())
        {
            return wordToId[word];
        }

        // Give the new word the next available ID
        int id = idToWord.size();

        // Store word and its ID
        wordToId[word] = id;

        // Store word at its corresponding position
        idToWord.push_back(word);

        return id;
    }

    // Find the ID of an existing word
    int find(string word)
    {
        if (wordToId.find(word) != wordToId.end())
        {
            return wordToId[word];
        }

        return -1;
    }

    // Return total number of unique words
    int size()
    {
        return idToWord.size();
    }

    // Save lexicon into a file
    void save(string filename)
    {
        ofstream file(filename);

        for (int i = 0; i < idToWord.size(); i++)
        {
            file << idToWord[i] << "\t" << i << endl;
        }

        file.close();
    }
};
