#include "third_party/httplib.h"
#include "third_party/json.hpp"

#include <filesystem>
#include <iostream>
#include <string>
#include <stdexcept>

#include "search_service.h"
#include "autocomplete.h"

using json = nlohmann::json;

namespace fs = std::filesystem;


// ======================================================
// JSON RESPONSE HELPER
// ======================================================

void sendJson(
    httplib::Response& response,
    const json& data,
    int status = 200
)
{
    response.status = status;

    response.set_content(
        data.dump(),
        "application/json; charset=utf-8"
    );
}


// ======================================================
// PAGINATION VALIDATION
// ======================================================

int readNumber(
    const httplib::Request& request,
    const std::string& name,
    int defaultValue,
    int maximum
)
{
    if (!request.has_param(name))
    {
        return defaultValue;
    }

    std::string value = request.get_param_value(name);

    if (
        value.empty() ||
        value.size() > 9 ||
        value.find_first_not_of("0123456789")
            != std::string::npos
    )
    {
        throw std::invalid_argument(
            "Invalid " + name + " parameter."
        );
    }

    int number = std::stoi(value);

    if (number < 1 || number > maximum)
    {
        throw std::invalid_argument(
            "Invalid " + name + " parameter."
        );
    }

    return number;
}


// ======================================================
// HEALTH ENDPOINT
// ======================================================

void registerHealthEndpoint(
    httplib::Server& server,
    const SearchService& engine
)
{
    server.Get(
        "/health",

        [&engine](
            const httplib::Request&,
            httplib::Response& response
        )
        {
            sendJson(response, {
                {"ok", true},
                {"papers", engine.paperCount()},
                {"mode", engine.searchMode()}
            });
        }
    );
}


// ======================================================
// AUTOCOMPLETE ENDPOINT
// ======================================================

void registerAutocompleteEndpoint(
    httplib::Server& server,
    const Autocomplete& autocomplete
)
{
    server.Get(
        "/autocomplete",

        [&autocomplete](
            const httplib::Request& request,
            httplib::Response& response
        )
        {
            try
            {
                const std::string query =
                    request.get_param_value("q");

                if (query.size() > 1000)
                {
                    sendJson(
                        response,
                        {{"error", "Query is too long."}},
                        400
                    );

                    return;
                }

                if (query.empty())
                {
                    sendJson(response, {
                        {"suggestions", json::array()}
                    });

                    return;
                }

                // Retrieve suggestions from the existing Trie.

                const auto suggestions =
                    autocomplete.suggest(query);

                sendJson(response, {
                    {"suggestions", suggestions}
                });
            }

            catch (const std::exception& error)
            {
                std::cerr
                    << "Autocomplete error: "
                    << error.what()
                    << "\n";

                sendJson(
                    response,
                    {{"error", "Could not retrieve suggestions."}},
                    500
                );
            }
        }
    );
}


// ======================================================
// SEARCH ENDPOINT
// ======================================================

void registerSearchEndpoint(
    httplib::Server& server,
    SearchService& engine
)
{
    server.Get(
        "/search",

        [&engine](
            const httplib::Request& request,
            httplib::Response& response
        )
        {
            try
            {
                std::string query =
                    request.get_param_value("q");

                if (
                    query.empty() ||
                    query.find_first_not_of(" \t\r\n")
                        == std::string::npos
                )
                {
                    sendJson(
                        response,
                        {{"error", "Enter a search query."}},
                        400
                    );

                    return;
                }

                if (query.size() > 1000)
                {
                    sendJson(
                        response,
                        {{"error", "Search query is too long."}},
                        400
                    );

                    return;
                }

                int page = readNumber(
                    request,
                    "page",
                    1,
                    1000000
                );

                int size = readNumber(
                    request,
                    "size",
                    8,
                    50
                );

                json result = engine.search(
                    query,
                    page,
                    size
                );

                sendJson(response, result);
            }

            catch (const std::invalid_argument& error)
            {
                sendJson(
                    response,
                    {{"error", error.what()}},
                    400
                );
            }

            catch (const std::exception& error)
            {
                std::cerr
                    << "Search error: "
                    << error.what()
                    << "\n";

                sendJson(
                    response,
                    {{"error", "Search could not be completed."}},
                    500
                );
            }
        }
    );
}


// ======================================================
// MAIN PROGRAM
// ======================================================

int main(int argc, char* argv[])
{
    if (argc != 4 && argc != 6)
    {
        std::cerr
            << "Usage:\n"
            << "folio_server INDEX_FOLDER BARREL_FOLDER WEB_FOLDER\n"
            << "Optional: SEMANTIC_INDEX FASTTEXT_MODEL\n";

        return 1;
    }

    fs::path indexFolder = argv[1];

    fs::path barrelFolder = argv[2];

    fs::path webFolder = argv[3];

    if (!fs::is_regular_file(webFolder / "index.html"))
    {
        std::cerr << "Could not find Folio homepage.\n";

        return 1;
    }

    try
    {
        std::cout << "Starting Folio...\n";

        SearchService engine(
            indexFolder,
            barrelFolder
        );

        if (!engine.initialize())
        {
            std::cerr << "Search initialization failed.\n";

            return 1;
        }

        if (argc == 6)
        {
            if (!engine.enableSemanticSearch(
                argv[4],
                argv[5]
            ))
            {
                std::cerr
                    << "Semantic initialization failed.\n";

                return 1;
            }
        }

        // Build the Trie once from the collection's titles.

        std::cout << "Building autocomplete Trie...\n";

        Autocomplete autocomplete;

        const fs::path documentsPath =
            indexFolder / "documents.jsonl";

        if (!autocomplete.build(documentsPath.string()))
        {
            std::cerr
                << "Autocomplete initialization failed.\n";

            return 1;
        }

        std::cout << "Autocomplete ready.\n";

        httplib::Server server;

        if (!server.set_mount_point("/", webFolder.string()))
        {
            std::cerr << "Could not serve frontend.\n";

            return 1;
        }

        registerHealthEndpoint(server, engine);

        registerSearchEndpoint(server, engine);

        registerAutocompleteEndpoint(server, autocomplete);

        std::cout
            << "\nSearch mode: "
            << engine.searchMode()
            << "\n";

        std::cout
            << "Collection: "
            << engine.paperCount()
            << " papers\n";

        std::cout
            << "\nFolio: http://127.0.0.1:8080/\n"
            << "Health: http://127.0.0.1:8080/health\n"
            << "Search: http://127.0.0.1:8080/search?q=machine\n"
            << "Autocomplete: http://127.0.0.1:8080/autocomplete?q=mach\n"
            << "\nPress Ctrl+C to stop.\n"
            << std::flush;

        if (!server.listen("127.0.0.1", 8080))
        {
            std::cerr << "Could not start HTTP server.\n";

            return 1;
        }
    }

    catch (const std::exception& error)
    {
        std::cerr
            << "Server error: "
            << error.what()
            << "\n";

        return 1;
    }

    return 0;
}