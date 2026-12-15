
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

#include "tokenizer.h"
#include "embedding_loader.h"
#include "third_party/json.hpp"

using namespace std;
using json = nlohmann::json;


// --------------------------------------------------
// READ A STRING FIELD FROM A JSON PAPER
// --------------------------------------------------

string getTextField(
    const json& paper,
    const string& fieldName)
{
    if (!paper.contains(fieldName))
        return "";

    if (paper[fieldName].is_string())
        return paper[fieldName].get<string>();

    return "";
}


// --------------------------------------------------
// READ THE DOCUMENT ID FROM A JSON PAPER
// --------------------------------------------------

bool getDocumentID(
    const json& paper,
    string& docId)
{
    if (!paper.contains("doc_id") ||
        paper["doc_id"].is_null())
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


// --------------------------------------------------
// CREATE ONE DOCUMENT'S SEMANTIC VECTOR
// --------------------------------------------------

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

    // Initialize the document vector with zeroes.
    documentVector.assign(model.dimensions, 0.0f);

    int wordsFound = 0;


    // --------------------------------------
    // PROCESS TITLE WORDS
    // --------------------------------------

    for (const string& word : titleWords)
    {
        auto it = wordToId.find(word);

        if (it == wordToId.end())
            continue;

        const vector<float>* embedding =
            model.getVector(it->second);

        if (embedding == nullptr ||
            embedding->size() !=
                static_cast<size_t>(model.dimensions))
        {
            continue;
        }

        // Add the word embedding to the document vector.
        for (int i = 0; i < model.dimensions; i++)
        {
            documentVector[i] += (*embedding)[i];
        }

        wordsFound++;
    }


    // --------------------------------------
    // PROCESS ABSTRACT WORDS
    // --------------------------------------

    for (const string& word : abstractWords)
    {
        auto it = wordToId.find(word);

        if (it == wordToId.end())
            continue;

        const vector<float>* embedding =
            model.getVector(it->second);

        if (embedding == nullptr ||
            embedding->size() !=
                static_cast<size_t>(model.dimensions))
        {
            continue;
        }

        // Add the word embedding to the document vector.
        for (int i = 0; i < model.dimensions; i++)
        {
            documentVector[i] += (*embedding)[i];
        }

        wordsFound++;
    }


    // No usable embeddings were found.
    if (wordsFound == 0)
        return false;


    // --------------------------------------
    // CALCULATE AVERAGE VECTOR
    // --------------------------------------

    for (int i = 0; i < model.dimensions; i++)
    {
        documentVector[i] /= wordsFound;
    }

    return true;
}


// --------------------------------------------------
// MAIN
// --------------------------------------------------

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
    // STEP 3: OPEN RESEARCH PAPERS
    // ==========================================

    ifstream documentsFile(documentsPath);

    if (!documentsFile.is_open())
    {
        cerr << "Error: Could not open documents.jsonl.\n";
        return 1;
    }


    // ==========================================
    // STEP 4: CREATE BINARY SEMANTIC INDEX
    // ==========================================

    ofstream outputFile(
        outputPath,
        ios::binary
    );

    if (!outputFile.is_open())
    {
        cerr << "Error: Could not create semantic index.\n";
        return 1;
    }


    // --------------------------------------
    // WRITE BINARY FILE HEADER
    // --------------------------------------

    const char magic[8] =
    {
        'S', 'E', 'M', 'I', 'D', 'X', '0', '1'
    };

    int32_t dimensions = model.dimensions;

    // We will update this after processing all papers.
    uint64_t documentCount = 0;

    outputFile.write(
        magic,
        sizeof(magic)
    );

    outputFile.write(
        reinterpret_cast<const char*>(&dimensions),
        sizeof(dimensions)
    );

    outputFile.write(
        reinterpret_cast<const char*>(&documentCount),
        sizeof(documentCount)
    );

    if (!outputFile)
    {
        cerr << "Error writing binary file header.\n";
        return 1;
    }


    // --------------------------------------
    // INITIALIZE VARIABLES
    // --------------------------------------

    string line;

    vector<float> documentVector;

    size_t totalPapers = 0;
    size_t indexedPapers = 0;
    size_t skippedPapers = 0;
    size_t invalidPapers = 0;


    // --------------------------------------
    // READ AND PROCESS PAPERS
    // --------------------------------------

    while (getline(documentsFile, line))
    {
        if (line.empty())
            continue;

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


        // ----------------------------------
        // GET DOCUMENT ID
        // ----------------------------------

        string docId;

        if (!getDocumentID(paper, docId))
        {
            invalidPapers++;
            continue;
        }


        // ----------------------------------
        // GET TITLE AND ABSTRACT
        // ----------------------------------

        string title = getTextField(paper, "title");

        string abstractText =
            getTextField(paper, "abstract");


        // ----------------------------------
        // GENERATE DOCUMENT VECTOR
        // ----------------------------------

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


        // ----------------------------------
        // WRITE DOCUMENT ID AND VECTOR
        // ----------------------------------

        uint32_t idLength =
            static_cast<uint32_t>(docId.size());

        // Write the document ID length.
        outputFile.write(
            reinterpret_cast<const char*>(&idLength),
            sizeof(idLength)
        );

        // Write the document ID.
        outputFile.write(
            docId.data(),
            idLength
        );

        // Write all vector values directly as binary floats.
        outputFile.write(
            reinterpret_cast<const char*>(
                documentVector.data()
            ),
            static_cast<streamsize>(
                model.dimensions * sizeof(float)
            )
        );

        if (!outputFile)
        {
            cerr << "Error writing document to semantic index.\n";
            return 1;
        }

        indexedPapers++;


        // Display progress after every 1000 papers.
        if (totalPapers % 1000 == 0)
        {
            cout << "Papers processed: "
                 << totalPapers << '\n';
        }
    }


    // ==========================================
    // STEP 5: FINALIZE BINARY FILE
    // ==========================================

    documentsFile.close();

    // Move to byte 12:
    // 8 bytes for magic identifier
    // 4 bytes for dimensions
    // The document count starts here.

    outputFile.seekp(12, ios::beg);

    uint64_t finalDocumentCount = indexedPapers;

    outputFile.write(
        reinterpret_cast<const char*>(&finalDocumentCount),
        sizeof(finalDocumentCount)
    );

    if (!outputFile)
    {
        cerr << "Error finalizing semantic index.\n";
        return 1;
    }

    outputFile.close();


    // ==========================================
    // STEP 6: DISPLAY FINAL RESULTS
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

    cout << "\nSemantic index created successfully!\n";

    return 0;
}
