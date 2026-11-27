#include <iostream>
#include <fstream>
#include <string>
#include <filesystem>

#include "third_party/json.hpp"
#include "tokenizer.h"
#include "lexicon.h"
#include "forward_index.h"
#include "inverted_index.h"

using namespace std;
using json = nlohmann::json;
namespace fs = std::filesystem;


// Add title or abstract words to the inverted index
void addToInverted(vector<string> words,
                   int docId,
                   bool isTitle,
                   Lexicon& lexicon,
                   InvertedIndex& inverted)
{
    for (int i = 0; i < words.size(); i++)
    {
        int wordId = lexicon.getOrAdd(words[i]);

        inverted.addWord(wordId, docId, isTitle, i);
    }
}


int main(int argc, char* argv[])
{
    if (argc != 3)
    {
        cout << "Usage: build_indexes INPUT_JSONL OUTPUT_FOLDER";
        return 1;
    }

    // Open input dataset
    ifstream input(argv[1]);

    if (!input)
    {
        cout << "Cannot open input file.";
        return 1;
    }

    // Create output folder
    fs::path folder(argv[2]);

    if (!fs::create_directory(folder))
    {
        cout << "Cannot create output folder. Use a new folder name.";
        return 1;
    }

    // Open output files
    ofstream forwardFile(folder / "forward_index.tsv");

    // Create our main objects
    Lexicon lexicon;

    ForwardIndex forward;

    InvertedIndex inverted;

    string line;

    int docId = 0;

    // Read research papers one by one
    while (getline(input, line))
    {
        if (line.empty())
        {
            continue;
        }

        // Convert JSON line into a paper
        json paper = json::parse(line);

        // Get title and abstract
        string title = paper["title"];
        string abstractText = paper["abstract"];

        // Tokenize title and abstract
        vector<string> titleWords = tokenize(title);

        vector<string> abstractWords = tokenize(abstractText);

        // Build forward index
        forward.addDocument(
            forwardFile,
            docId,
            title,
            abstractText,
            lexicon
        );

        // Build inverted index
        addToInverted(
            titleWords,
            docId,
            true,
            lexicon,
            inverted
        );

        addToInverted(
            abstractWords,
            docId,
            false,
            lexicon,
            inverted
        );

        docId++;
    }

    // Close forward index file
    forwardFile.close();

    input.close();

    // Save all three structures
    lexicon.save((folder / "lexicon.txt").string());

    inverted.save((folder / "inverted_index.tsv").string());

    cout << "\nIndexing completed!\n";

    cout << "Total documents: " << docId << endl;

    cout << "Unique words: " << lexicon.size() << endl;

    return 0;
}