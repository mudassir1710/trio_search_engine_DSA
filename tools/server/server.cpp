#include "third_party/httplib.h"
#include "third_party/json.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "search_service.h"
#include "autocomplete.h"
#include "incremental_index.h"
#include "admin_auth.h"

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

    response.set_header(
        "Cache-Control",
        "no-store"
    );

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

    std::string value =
        request.get_param_value(name);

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
    const SearchService& engine,
    const IncrementalIndex& addedPapers
)
{
    server.Get(
        "/health",

        [&engine, &addedPapers](
            const httplib::Request&,
            httplib::Response& response
        )
        {
            size_t addedCount =
                addedPapers.paperCount();

            sendJson(response, {
                {"ok", true},
                {"papers", engine.paperCount() + addedCount},
                {"base_papers", engine.paperCount()},
                {"added_papers", addedCount},
                {"mode", engine.searchMode()}
            });
        }
    );
}


// ======================================================
// ADMIN PASSWORD VERIFICATION
// ======================================================

void registerAdminEndpoint(
    httplib::Server& server,
    const AdminAuth& admin
)
{
    server.Post(
        "/admin/verify",

        [&admin](
            const httplib::Request& request,
            httplib::Response& response
        )
        {
            if (!admin.requireAuthorization(
                request,
                response
            ))
            {
                return;
            }

            sendJson(response, {
                {"ok", true}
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
                    sendJson(response, {
                        {"error", "Query is too long."}
                    }, 400);

                    return;
                }

                if (query.empty())
                {
                    sendJson(response, {
                        {"suggestions", json::array()}
                    });

                    return;
                }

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
                    << error.what() << "\n";

                sendJson(response, {
                    {"error", "Could not retrieve suggestions."}
                }, 500);
            }
        }
    );
}


// ======================================================
// PROTECTED DOCUMENT INSERTION
// ======================================================

void registerDocumentEndpoint(
    httplib::Server& server,
    IncrementalIndex& addedPapers,
    const AdminAuth& admin
)
{
    server.Post(
        "/documents",

        [&addedPapers, &admin](
            const httplib::Request& request,
            httplib::Response& response
        )
        {
            // Every insertion request must be authorized.
            // This also protects direct API submissions.

            if (!admin.requireAuthorization(
                request,
                response
            ))
            {
                return;
            }

            try
            {
                std::string contentType =
                    request.get_header_value(
                        "Content-Type"
                    );

                const size_t separator =
                    contentType.find(';');

                if (separator != std::string::npos)
                {
                    contentType.resize(separator);
                }

                while (!contentType.empty() &&
                       contentType.back() == ' ')
                {
                    contentType.pop_back();
                }

                if (contentType != "application/json")
                {
                    sendJson(response, {
                        {"ok", false},
                        {"error",
                         "Content-Type must be application/json."}
                    }, 415);

                    return;
                }

                if (request.body.size() > 131072)
                {
                    sendJson(response, {
                        {"ok", false},
                        {"error", "Document is too large."}
                    }, 413);

                    return;
                }

                json paper = json::parse(
                    request.body,
                    nullptr,
                    false
                );

                if (paper.is_discarded() ||
                    !paper.is_object())
                {
                    sendJson(response, {
                        {"ok", false},
                        {"error", "Invalid JSON document."}
                    }, 400);

                    return;
                }

                std::string id =
                    addedPapers.add(paper);

                std::cout
                    << "Document added: "
                    << id << "\n"
                    << std::flush;

                sendJson(response, {
                    {"ok", true},
                    {"id", id}
                }, 201);
            }
            catch (const std::invalid_argument& error)
            {
                sendJson(response, {
                    {"ok", false},
                    {"error", error.what()}
                }, 400);
            }
            catch (const std::exception& error)
            {
                std::cerr
                    << "Insertion error: "
                    << error.what() << "\n";

                sendJson(response, {
                    {"ok", false},
                    {"error", "Could not store the document."}
                }, 500);
            }
        }
    );
}


// ======================================================
// COMBINED SEARCH
// ======================================================

json searchCollection(
    SearchService& engine,
    const IncrementalIndex& addedPapers,
    const std::string& query,
    int page,
    int pageSize
)
{
    using Clock = std::chrono::steady_clock;

    const auto start = Clock::now();

    std::vector<json> localResults =
        addedPapers.search(query);

    // Preserve the original search path when there
    // are no matching incremental documents.

    if (localResults.empty())
    {
        json result =
            engine.search(query, page, pageSize);

        result["took_ms"] =
            std::chrono::duration<double, std::milli>(
                Clock::now() - start
            ).count();

        return result;
    }

    const size_t offset =
        static_cast<size_t>(page - 1) * pageSize;

    const size_t limit =
        static_cast<size_t>(pageSize);

    const size_t localCount =
        localResults.size();

    json combined = json::array();

    // Collect incremental documents on this page.

    if (offset < localCount)
    {
        const size_t end =
            std::min(offset + limit, localCount);

        for (size_t i = offset; i < end; ++i)
        {
            combined.push_back(localResults[i]);
        }
    }

    // Shift the original pagination to account
    // for the incremental documents.

    const size_t baseOffset =
        offset > localCount
            ? offset - localCount
            : 0;

    const int basePage =
        static_cast<int>(baseOffset / limit) + 1;

    const size_t skip =
        baseOffset % limit;

    json baseResult =
        engine.search(query, basePage, pageSize);

    const size_t baseTotal =
        baseResult.at("total").get<size_t>();

    const json& baseItems =
        baseResult.at("results");

    for (
        size_t i = skip;
        i < baseItems.size() && combined.size() < limit;
        ++i
    )
    {
        combined.push_back(baseItems.at(i));
    }

    // A shifted page can overlap two original pages.

    const size_t nextBaseOffset =
        static_cast<size_t>(basePage) * limit;

    if (
        combined.size() < limit &&
        nextBaseOffset < baseTotal
    )
    {
        json nextResult =
            engine.search(
                query,
                basePage + 1,
                pageSize
            );

        for (const auto& paper :
             nextResult.at("results"))
        {
            if (combined.size() >= limit)
            {
                break;
            }

            combined.push_back(paper);
        }
    }

    const double milliseconds =
        std::chrono::duration<double, std::milli>(
            Clock::now() - start
        ).count();

    return {
        {"took_ms", milliseconds},
        {"total", baseTotal + localCount},
        {"page", page},
        {"results", combined}
    };
}


// ======================================================
// SEARCH ENDPOINT
// ======================================================


// ======================================================
// SIMILAR PAPERS ENDPOINT
// ======================================================

void registerSimilarEndpoint(
    httplib::Server& server,
    const SearchService& engine
)
{
    server.Get(
        "/similar",
        [&engine](
            const httplib::Request& request,
            httplib::Response& response
        )
        {
            const std::string id =
                request.get_param_value("id");

            if (
                id.empty() ||
                id.size() > 10 ||
                id.find_first_not_of("0123456789")
                    != std::string::npos
            )
            {
                sendJson(response, {
                    {"error", "Invalid document ID."}
                }, 400);

                return;
            }

            int documentId;

            try
            {
                documentId = std::stoi(id);
            }
            catch (const std::exception&)
            {
                sendJson(response, {
                    {"error", "Invalid document ID."}
                }, 400);

                return;
            }

            try
            {
                json result =
                    engine.similarPapers(documentId);

                sendJson(response, result);
            }
            catch (const std::exception& error)
            {
                std::cerr
                    << "Recommendation error: "
                    << error.what() << "\n";

                sendJson(response, {
                    {"error", "Could not retrieve similar papers."}
                }, 500);
            }
        }
    );
}

void registerSearchEndpoint(
    httplib::Server& server,
    SearchService& engine,
    const IncrementalIndex& addedPapers
)
{
    server.Get(
        "/search",

        [&engine, &addedPapers](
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
                    sendJson(response, {
                        {"error", "Enter a search query."}
                    }, 400);

                    return;
                }

                if (query.size() > 1000)
                {
                    sendJson(response, {
                        {"error", "Search query is too long."}
                    }, 400);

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

                json result = searchCollection(
                    engine,
                    addedPapers,
                    query,
                    page,
                    size
                );

                sendJson(response, result);
            }
            catch (const std::invalid_argument& error)
            {
                sendJson(response, {
                    {"error", error.what()}
                }, 400);
            }
            catch (const std::exception& error)
            {
                std::cerr
                    << "Search error: "
                    << error.what() << "\n";

                sendJson(response, {
                    {"error", "Search could not be completed."}
                }, 500);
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
            << "folio_server INDEX_FOLDER "
            << "BARREL_FOLDER WEB_FOLDER\n"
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

        std::cout
            << "Loading incremental index...\n";

        IncrementalIndex addedPapers(indexFolder);

        std::cout
            << "Additional papers loaded: "
            << addedPapers.paperCount()
            << "\n";

        std::cout
            << "Building autocomplete Trie...\n";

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

        // Load administrator configuration.

        AdminAuth admin;

        httplib::Server server;

        if (!server.set_mount_point(
            "/",
            webFolder.string()
        ))
        {
            std::cerr << "Could not serve frontend.\n";

            return 1;
        }

        registerHealthEndpoint(
            server,
            engine,
            addedPapers
        );

        registerSimilarEndpoint(server, engine);

        registerSearchEndpoint(
            server,
            engine,
            addedPapers
        );

        registerAutocompleteEndpoint(
            server,
            autocomplete
        );

        registerAdminEndpoint(
            server,
            admin
        );

        registerDocumentEndpoint(
            server,
            addedPapers,
            admin
        );

        std::cout
            << "\nSearch mode: "
            << engine.searchMode()
            << "\n";

        std::cout
            << "Original papers: "
            << engine.paperCount()
            << "\n";

        std::cout
            << "Added papers: "
            << addedPapers.paperCount()
            << "\n";

        std::cout
            << "Total collection: "
            << engine.paperCount()
                   + addedPapers.paperCount()
            << " papers\n";

        std::cout
            << "Admin insertion: "
            << (admin.enabled()
                    ? "Enabled"
                    : "Disabled")
            << "\n";

        if (!admin.enabled())
        {
            std::cout
                << "Set FOLIO_ADMIN_PASSWORD "
                << "with at least 12 characters "
                << "to enable insertion.\n";
        }

        std::cout
            << "\nFolio: http://127.0.0.1:8080/\n"
            << "Health: http://127.0.0.1:8080/health\n"
            << "Search: http://127.0.0.1:8080/search?q=machine\n"
            << "Autocomplete: http://127.0.0.1:8080/autocomplete?q=mach\n"
            << "Documents: POST /documents\n"
            << "Admin verification: POST /admin/verify\n"
            << "\nPress Ctrl+C to stop.\n"
            << std::flush;

        // Railway (and most hosts) provide the port in PORT and
        // need the server to listen on all interfaces.
        int port = 8080;
        if (const char* portValue = std::getenv("PORT"))
        {
            int parsed = std::atoi(portValue);
            if (parsed > 0 && parsed < 65536) port = parsed;
        }
        const char* hostValue = std::getenv("HOST");
        const std::string host = hostValue ? hostValue : "127.0.0.1";
        std::cout << "Listening on " << host << ":" << port << "\n" << std::flush;

        if (!server.listen(host, port))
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