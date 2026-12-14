
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <iomanip>

#include "tokenizer.h"
#include "embedding_loader.h"
#include "third_party/json.hpp"

using namespace std;
using json = nlohmann::json;


// Reads a string field from a JSON paper.
string getTextField(const json& paper, const string& fieldName)
{
    if (!paper.contains(fieldName))
    {
        return "";
    }

    if (paper[fieldName].is_string())
    {
        return paper[fieldName].get<string>();
    }

    return "";
}


// Reads the document ID from a JSON paper.
bool getDocumentID(const json& paper, string& docId)
{
    if (!paper.contains("doc_id") || paper["doc_id"].is_null())
    {
        return false;
    }

    if (paper["doc_id"].is_string() ||
        paper["doc_id"].is_number())
    {
        docId = paper["doc_id"].dump();

        // Remove quotation marks from string IDs.
        if (paper["doc_id"].is_string())
        {
            docId = paper["doc_id"].get<string>();
        }

        return true;
    }

    return false;
}


// Creates one semantic vector for a research paper.
bool createDocumentVector(
    const string& title,
    const string& abstractText,
    const unordered_map<string, int>& wordToId,
    const EmbeddingModel& model,
    vector<float>& documentVector)
{
    // Tokenize the title and abstract separately.
    vector<string> titleWords = tokenize(title);
    vector<string> abstractWords = tokenize(abstractText);

    // Initialize the document vector with 300 zeroes.
    documentVector.assign(model.dimensions, 0.0f);

    int wordsFound = 0;


    // Process the title words.
    for (const string& word : titleWords)
    {
        auto it = wordToId.find(word);

        if (it == wordToId.end())
        {
            continue;
        }

        const vector<float>* embedding =
            model.getVector(it->second);

        if (embedding == nullptr)
        {
            continue;
        }

        // Add this word's embedding to the document vector.
        for (int i = 0; i < model.dimensions; i++)
        {
            documentVector[i] += (*embedding)[i];
        }

        wordsFound++;
    }


    // Process the abstract words.
    for (const string& word : abstractWords)
    {
        auto it = wordToId.find(word);

        if (it == wordToId.end())
        {
            continue;
        }

        const vector<float>* embedding =
            model.getVector(it->second);

        if (embedding == nullptr)
        {
            continue;
        }

        // Add this word's embedding to the document vector.
        for (int i = 0; i < model.dimensions; i++)
        {
            documentVector[i] += (*embedding)[i];
        }

        wordsFound++;
    }


    // No usable embeddings were found.
    if (wordsFound == 0)
    {
        return false;
    }


    // Calculate the average of all word embeddings.
    for (int i = 0; i < model.dimensions; i++)
    {
        documentVector[i] /= wordsFound;
    }

    return true;
}


int main(int argc, char* argv[])
{
    // Read file paths from command-line arguments.
    if (argc != 5)
    {
        cout << "Usage:\n";
        cout << "build_semantic_index.exe "
             << "<lexicon> <fasttext_model> "
             << "<documents.jsonl> <output_index>\n";

        return 1;
    }

    string lexiconPath = argv[1];
    string modelPath = argv[2];
    string documentsPath = argv[3];
    string outputPath = argv[4];


    // ==========================================
    // STEP 1: LOAD THE LEXICON
    // ==========================================

    unordered_map<string, int> wordToId;

    ifstream lexiconFile(lexiconPath);

    if (!lexiconFile.is_open())
    {
        cerr << "Error: Could not open lexicon.\n";
        return 1;
    }

    string word;
    int wordId;

    while (lexiconFile >> word >> wordId)
    {
        wordToId[word] = wordId;
    }

    lexiconFile.close();

    cout << "Lexicon loaded: "
         << wordToId.size() << " words.\n";


    // ==========================================
    // STEP 2: LOAD FASTTEXT EMBEDDINGS
    // ==========================================

    EmbeddingModel model;

    if (!loadFastTextVectors(modelPath, wordToId, model))
    {
        cerr << "Error: Could not load embeddings.\n";
        return 1;
    }


    // ==========================================
    // STEP 3: OPEN THE RESEARCH PAPERS
    // ==========================================

    ifstream documentsFile(documentsPath);

    if (!documentsFile.is_open())
    {
        cerr << "Error: Could not open documents.jsonl.\n";
        return 1;
    }


    // ==========================================
    // STEP 4: CREATE THE SEMANTIC INDEX
    // ==========================================

    ofstream outputFile(outputPath);

    if (!outputFile.is_open())
    {
        cerr << "Error: Could not create semantic index.\n";
        return 1;
    }

    // Store decimal values with sufficient precision.
    outputFile << setprecision(9);

    string line;

    vector<float> documentVector;

    size_t totalPapers = 0;
    size_t indexedPapers = 0;
    size_t skippedPapers = 0;
    size_t invalidPapers = 0;


    // Read one research paper at a time.
    while (getline(documentsFile, line))
    {
        if (line.empty())
        {
            continue;
        }

        totalPapers++;

        json paper;

        // Convert the JSON line into a JSON object.
        try
        {
            paper = json::parse(line);
        }
        catch (const exception&)
        {
            invalidPapers++;
            continue;
        }


        // Get the document ID.
        string docId;

        if (!getDocumentID(paper, docId))
        {
            invalidPapers++;
            continue;
        }


        // Get the title and abstract.
        string title = getTextField(paper, "title");
        string abstractText = getTextField(paper, "abstract");


        // Generate the 300-dimensional document vector.
        bool success = createDocumentVector(
            title,
            abstractText,
            wordToId,
            model,
            documentVector
        );


        if (!success)
        {
            skippedPapers++;
            continue;
        }


        // Write the document ID followed by its 300 values.
        outputFile << docId;

        for (int i = 0; i < model.dimensions; i++)
        {
            outputFile << '\t' << documentVector[i];
        }

        outputFile << '\n';

        indexedPapers++;


        // Display progress after every 1000 papers.
        if (totalPapers % 1000 == 0)
        {
            cout << "Papers processed: "
                 << totalPapers << '\n';
        }
    }


    documentsFile.close();
    outputFile.close();


    // ==========================================
    // STEP 5: DISPLAY FINAL RESULTS
    // ==========================================

    cout << "\n========== SEMANTIC INDEX RESULTS ==========\n";

    cout << "Total papers processed: "
         << totalPapers << '\n';

    cout << "Papers indexed: "
         << indexedPapers << '\n';

    cout << "Papers skipped: "
         << skippedPapers << '\n';

    cout << "Invalid papers: "
         << invalidPapers << '\n';

    cout << "Vector dimensions: "
         << model.dimensions << '\n';

    cout << "Output file: "
         << outputPath << '\n';


    if (!outputFile)
    {
        cerr << "Error: Problem writing semantic index.\n";
        return 1;
    }

    cout << "\nSemantic index created successfully!\n";

    return 0;
}
