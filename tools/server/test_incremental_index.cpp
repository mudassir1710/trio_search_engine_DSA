#include <atomic>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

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

    fs::path folder = argv[1];

    try
    {
        if (fs::exists(folder))
        {
            std::cerr
                << "Choose a new test folder.\n";

            return 1;
        }

        json firstPaper = {
            {"title", "Folioquartz Machine Learning"},
            {"authors", "Example Researcher"},
            {"abstract", "Research on neural networks."},
            {"url", "https://example.org/test-1"}
        };

        json secondPaper = {
            {"title", "Graph Theory and Networks"},
            {"authors", "Sample Author"},
            {"abstract", "Graph traversal algorithms."},
            {"url", "https://example.org/test-2"}
        };

        {
            IncrementalIndex index(folder);

            check(
                index.paperCount() == 0,
                "Empty index created"
            );

            check(
                index.add(firstPaper) == "local-1",
                "First document inserted"
            );

            check(
                index.add(secondPaper) == "local-2",
                "Second document inserted"
            );

            check(
                index.paperCount() == 2,
                "Correct document count"
            );

            check(
                index.wordCount() > 0,
                "Posting lists populated"
            );

            check(
                index.search("networks").size() == 2,
                "Single-word search"
            );

            check(
                index.search("FOLIOQUARTZ").size() == 1,
                "Case-insensitive matching"
            );

            check(
                index.search("researcher").size() == 1,
                "Author search"
            );

            check(
                index.search("traversal").size() == 1,
                "Abstract search"
            );

            auto results =
                index.search("graph networks");

            check(
                results.size() == 1 &&
                results[0].at("id") == "local-2",
                "Strict multi-word matching"
            );

            check(
                index.search("machine graph").empty(),
                "Partial matches rejected"
            );

            check(
                index.search("graph unknownxyz").empty(),
                "Missing required word rejected"
            );

            check(
                index.search("graph graph").size() == 1,
                "Repeated query words handled"
            );

            check(
                index.search("graph and networks").size() == 1,
                "Required stopwords retained"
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
                "Duplicate rejected"
            );

            json invalid = firstPaper;

            invalid["title"] = "   ";

            bool titleRejected = false;

            try
            {
                index.add(invalid);
            }
            catch (const std::invalid_argument&)
            {
                titleRejected = true;
            }

            check(
                titleRejected,
                "Empty title rejected"
            );

            invalid = firstPaper;

            invalid["url"] = "invalid-url";

            bool urlRejected = false;

            try
            {
                index.add(invalid);
            }
            catch (const std::invalid_argument&)
            {
                urlRejected = true;
            }

            check(
                urlRejected,
                "Invalid URL rejected"
            );

            // Exercise searches during document insertion.

            std::atomic<bool> running{true};
            std::atomic<bool> failed{false};
            std::atomic<int> searches{0};

            std::thread reader([&]()
            {
                while (running.load())
                {
                    auto matches =
                        index.search("folioquartz");

                    if (matches.size() != 1)
                    {
                        failed = true;
                    }

                    searches++;
                }
            });

            try
            {
                while (searches.load() == 0)
                {
                    std::this_thread::yield();
                }

                int before = searches.load();

                for (int i = 0; i < 30; ++i)
                {
                    json paper = {
                        {"title",
                         "Concurrent Indexing " +
                         std::to_string(i)},

                        {"authors", "Example Author"},

                        {"abstract",
                         "Testing concurrent document insertion."},

                        {"url",
                         "https://example.org/concurrent-" +
                         std::to_string(i)}
                    };

                    index.add(paper);
                }

                running = false;

                reader.join();

                check(
                    !failed.load(),
                    "Existing search results remain consistent"
                );

                check(
                    searches.load() > before,
                    "Search thread progressed during insertions"
                );

                std::cout
                    << "Concurrent searches completed: "
                    << searches.load() - before
                    << "\n";

                check(
                    index.paperCount() == 32,
                    "All new documents stored"
                );
            }
            catch (...)
            {
                running = false;

                if (reader.joinable())
                {
                    reader.join();
                }

                throw;
            }
        }

        IncrementalIndex restored(folder);

        check(
            restored.paperCount() == 32,
            "Documents restored after restart"
        );

        check(
            restored.search("folioquartz").size() == 1,
            "Search works after restart"
        );

        check(
            restored.search("machine graph").empty(),
            "Strict matching preserved after restart"
        );

        check(
            restored.search("concurrent indexing").size() == 30,
            "Inserted documents searchable"
        );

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