#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

#include "incremental_index.h"

using json = nlohmann::json;

namespace fs = std::filesystem;


void check(bool condition, const std::string& message)
{
    if (!condition)
    {
        throw std::runtime_error(
            "FAILED: " + message
        );
    }

    std::cout << "[PASS] " << message << "\n";
}


int main(int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr
            << "Usage: test_incremental_index.exe "
            << "<new-test-folder>\n";

        return 1;
    }

    fs::path testFolder = argv[1];

    try
    {
        // Avoid altering any existing collection.
        if (fs::exists(testFolder))
        {
            std::cerr
                << "Test folder already exists.\n"
                << "Please choose a new folder name.\n";

            return 1;
        }

        json firstPaper = {
            {"title", "Folioquartz Machine Learning"},
            {"authors", "Example Researcher"},
            {"abstract",
             "An experimental study of neural networks."},
            {"url", "https://example.org/folio-test-1"}
        };

        json secondPaper = {
            {"title", "Graph Theory and Networks"},
            {"authors", "Sample Author"},
            {"abstract",
             "An investigation of graph traversal algorithms."},
            {"url", "https://example.org/folio-test-2"}
        };

        std::cout
            << "\nTesting incremental indexing...\n\n";

        {
            IncrementalIndex index(testFolder);

            check(
                index.paperCount() == 0,
                "Empty index created"
            );

            std::string firstId =
                index.add(firstPaper);

            check(
                firstId == "local-1",
                "First document receives a unique ID"
            );

            std::string secondId =
                index.add(secondPaper);

            check(
                secondId == "local-2",
                "Second document receives a unique ID"
            );

            check(
                index.paperCount() == 2,
                "Document count updated"
            );

            check(
                index.wordCount() > 0,
                "Inverted index populated"
            );

            auto results =
                index.search("folioquartz");

            check(
                results.size() == 1 &&
                results[0].at("id") == firstId,
                "New title immediately searchable"
            );

            check(
                index.search("FOLIOQUARTZ").size() == 1,
                "Case-insensitive search"
            );

            check(
                index.search("traversal").size() == 1,
                "Abstract search"
            );

            check(
                index.search("researcher").size() == 1,
                "Author search"
            );

            check(
                index.search("networks").size() == 2,
                "Multiple documents share a posting list"
            );

            auto ranked =
                index.search("graph networks");

            check(
                ranked.size() == 2 &&
                ranked[0].at("id") == secondId,
                "Multi-word ranking"
            );

            check(
                index.search("xyzunknownword").empty(),
                "Unknown word returns no results"
            );

            check(
                index.search("").empty(),
                "Empty query handled"
            );

            check(
                index.search("<>&\"").empty(),
                "Special characters handled"
            );

            bool duplicateRejected = false;

            try
            {
                index.add(firstPaper);
            }
            catch (const std::invalid_argument&)
            {
                duplicateRejected = true;
            }

            check(
                duplicateRejected,
                "Duplicate URL rejected"
            );

            json invalidPaper = firstPaper;

            invalidPaper["url"] =
                "https://example.org/folio-test-3";

            invalidPaper["title"] = "   ";

            bool emptyTitleRejected = false;

            try
            {
                index.add(invalidPaper);
            }
            catch (const std::invalid_argument&)
            {
                emptyTitleRejected = true;
            }

            check(
                emptyTitleRejected,
                "Empty title rejected"
            );

            invalidPaper = firstPaper;

            invalidPaper["url"] = "invalid-url";

            bool invalidUrlRejected = false;

            try
            {
                index.add(invalidPaper);
            }
            catch (const std::invalid_argument&)
            {
                invalidUrlRejected = true;
            }

            check(
                invalidUrlRejected,
                "Invalid URL rejected"
            );

            check(
                index.paperCount() == 2,
                "Rejected documents do not change collection"
            );
        }

        // The previous index has been destroyed.
        // Constructing it again simulates a server restart.

        std::cout
            << "\nTesting persistence...\n\n";

        {
            IncrementalIndex restoredIndex(testFolder);

            check(
                restoredIndex.paperCount() == 2,
                "Documents restored from disk"
            );

            check(
                restoredIndex.search("folioquartz").size() == 1,
                "Search works after restart"
            );

            json thirdPaper = {
                {"title", "Persistent Search Systems"},
                {"authors", "Example Author"},
                {"abstract", "Testing persistent indexing."},
                {"url", "https://example.org/folio-test-3"}
            };

            check(
                restoredIndex.add(thirdPaper) == "local-3",
                "Document IDs continue after restart"
            );
        }

        std::cout
            << "\nAll incremental index tests passed.\n";

        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << "\n";

        return 1;
    }
}