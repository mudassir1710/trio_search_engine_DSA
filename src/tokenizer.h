
#pragma once

#include <iostream>
#include <string>
#include <vector>
#include <cctype>

using namespace std;

vector<string> tokenize(string text)
{
    vector<string> words;

    string currentWord = "";

    for (int i = 0; i < text.length(); i++)
    {
        char ch = text[i];

        if (isalnum((unsigned char)ch))
        {
            currentWord += tolower((unsigned char)ch);
        }
        else
        {
            if (currentWord.length() >= 2 &&
                currentWord.length() <= 30)
            {
                words.push_back(currentWord);
            }

            currentWord = "";
        }
    }

    // Save the last word if the text ends without punctuation
    if (currentWord.length() >= 2 &&
        currentWord.length() <= 30)
    {
        words.push_back(currentWord);
    }

    return words;
}
