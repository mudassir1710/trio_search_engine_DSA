// Folio HTTP server
// Serves the frontend and provides access to the paper collection.

#include "third_party/httplib.h"
#include "third_party/json.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>

using json = nlohmann::json;

namespace fs = std::filesystem;


// ======================================================
// 1. DOCUMENT STORE
// ======================================================

// Each document ID maps to its byte position in documents.jsonl.

struct DocumentStore
{
    fs::path documentsPath;

    std::unordered_map<int, long long> offsets;
};


// ======================================================
// 2. LOAD DOCUMENT OFFSETS
// ======================================================

bool loadDocumentStore(
    const fs::path& indexFolder,
    DocumentStore& store
)
{
    fs::path offsetsPath =
        indexFolder / "document_offsets.tsv";

    fs::path documentsPath =
        indexFolder / "documents.jsonl";

    std::ifstream documents(
        documentsPath,
        std::ios::binary
    );

    if (!documents.is_open())
    {
        std::cerr
            << "Could not open documents file: "
            << documentsPath
            << "\n";

        return false;
    }

    // Find the file size so invalid offsets can be detected.

    documents.seekg(0, std::ios::end);

    long long fileSize = documents.tellg();

    if (fileSize <= 0)
    {
        std::cerr << "Documents file is empty or unreadable.\n";

        return false;
    }

    std::ifstream offsetsFile(offsetsPath);

    if (!offsetsFile.is_open())
    {
        std::cerr
            << "Could not open offsets file: "
            << offsetsPath
            << "\n";

        return false;
    }

    std::string line;

    int lineNumber = 0;

    while (std::getline(offsetsFile, line))
    {
        lineNumber++;

        if (line.empty())
        {
            continue;
        }

        std::istringstream row(line);

        int documentId;
        long long offset;

        if (!(row >> documentId >> offset))
        {
            std::cerr
                << "Invalid offset at line "
                << lineNumber
                << "\n";

            return false;
        }

        if (
            documentId < 0 ||
            offset < 0 ||
            offset >= fileSize
        )
        {
            std::cerr
                << "Offset outside valid range at line "
                << lineNumber
                << "\n";

            return false;
        }

        // Each document ID should occur exactly once.

        if (!store.offsets.emplace(documentId, offset).second)
        {
            std::cerr
                << "Duplicate document ID: "
                << documentId
                << "\n";

            return false;
        }
    }

    if (offsetsFile.bad())
    {
        std::cerr << "Error reading the offsets file.\n";

        return false;
    }

    if (store.offsets.empty())
    {
        std::cerr << "No document offsets were loaded.\n";

        return false;
    }

    store.documentsPath = documentsPath;

    return true;
}


// ======================================================
// 3. HEALTH ENDPOINT
// ======================================================

void registerHealthEndpoint(
    httplib::Server& server,
    const DocumentStore& store
)
{
    server.Get(
        "/health",

        [&store](
            const httplib::Request&,
            httplib::Response& response
        )
        {
            json result;

            result["ok"] = true;

            result["papers"] = store.offsets.size();

            response.set_content(
                result.dump(),
                "application/json; charset=utf-8"
            );
        }
    );
}


// ======================================================
// 4. MAIN PROGRAM
// ======================================================

int main(int argc, char* argv[])
{
    if (argc != 3)
    {
        std::cerr
            << "Usage: folio_server INDEX_FOLDER WEB_FOLDER\n";

        return 1;
    }

    // Both paths are supplied when starting the server.

    fs::path indexFolder = argv[1];

    fs::path webFolder = argv[2];

    if (!fs::is_regular_file(webFolder / "index.html"))
    {
        std::cerr
            << "Could not find index.html inside "
            << webFolder
            << "\n";

        return 1;
    }

    std::cout << "Starting Folio server...\n";

    DocumentStore store;

    if (!loadDocumentStore(indexFolder, store))
    {
        return 1;
    }

    std::cout
        << "Document offsets loaded: "
        << store.offsets.size()
        << "\n";

    httplib::Server server;

    // Serve the HTML, CSS, JavaScript and font files.

    if (!server.set_mount_point("/", webFolder.string()))
    {
        std::cerr << "Could not serve the web folder.\n";

        return 1;
    }

    // Register the API routes.

    registerHealthEndpoint(server, store);

    const std::string host = "127.0.0.1";

    const int port = 8080;

    std::cout
        << "Folio GUI: http://127.0.0.1:8080/\n"
        << "Health API: http://127.0.0.1:8080/health\n"
        << "Press Ctrl+C to stop the server.\n"
        << std::flush;

    if (!server.listen(host, port))
    {
        std::cerr
            << "Could not start server on port "
            << port
            << ". Check whether the port is already in use.\n";

        return 1;
    }

    return 0;
}