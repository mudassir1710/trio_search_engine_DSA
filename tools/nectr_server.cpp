#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "barrel_store.h"
#include "ranking.h"
#include "third_party/httplib.h"
#include "third_party/json.hpp"
#include "tokenizer.h"

namespace fs = std::filesystem;
using nlohmann::json;

template <typename Key, typename Value>
void loadTable(const fs::path& path, std::unordered_map<Key, Value>& table) {
    std::ifstream file(path);
    Key key;
    Value value;
    while (file >> key >> value) {
        table.emplace(key, value);
    }
    if (!file.eof() || table.empty()) {
        throw std::runtime_error("Could not load " + path.string());
    }
}

class PaperSearch {
public:
    PaperSearch(const fs::path& index, const fs::path& barrels)
        : documentPath(index / "documents.jsonl"), barrelStore(barrels.string()) {
        loadTable(index / "lexicon.txt", terms);
        loadTable(index / "document_offsets.tsv", offsets);
        if (!barrelStore.loadDirectory()) {
            throw std::runtime_error("Could not load the barrel directory");
        }
        if (!loadPaperInformation(documentPath.string(), papers, averageLength,
                                  latestDate, paperCount) || paperCount == 0) {
            throw std::runtime_error("Could not load paper metadata");
        }
    }

    json search(const std::vector<std::string>& words, std::size_t page) {
        constexpr std::size_t pageSize = 20;
        json response = {
            {"total", 0}, {"page", 1}, {"pages", 1}, {"results", json::array()}
        };

        std::vector<std::shared_ptr<const std::vector<BarrelPosting>>> lists;
        std::unordered_set<std::string> seen;
        for (const auto& word : words) {
            if (!seen.insert(word).second) continue;
            const auto term = terms.find(word);
            if (term == terms.end()) return response;
            auto postings = barrelStore.getPostings(term->second);
            if (postings->empty()) return response;
            lists.push_back(std::move(postings));
        }

        std::sort(lists.begin(), lists.end(), [](const auto& a, const auto& b) {
            return a->size() < b->size();
        });

        std::vector<int> matches;
        for (const auto& posting : *lists.front()) {
            matches.push_back(posting.docId);
        }

        for (std::size_t i = 1; i < lists.size(); ++i) {
            std::vector<int> ids, overlap;
            for (const auto& posting : *lists[i]) {
                ids.push_back(posting.docId);
            }
            std::set_intersection(matches.begin(), matches.end(), ids.begin(),
                                  ids.end(), std::back_inserter(overlap));
            if (overlap.empty()) return response;
            matches = std::move(overlap);
        }

        std::vector<std::vector<Posting>> rankingLists;
        for (const auto& list : lists) {
            auto& rankingList = rankingLists.emplace_back();
            rankingList.reserve(list->size());
            for (const auto& posting : *list) {
                rankingList.push_back({
                    posting.docId, posting.titleCount, posting.abstractCount
                });
            }
        }

        const auto ranked = rankPapers(matches, rankingLists, papers, paperCount,
                                       averageLength, latestDate, "");
        const auto pages = std::max<std::size_t>(
            1, (ranked.size() + pageSize - 1) / pageSize
        );
        page = std::clamp<std::size_t>(page, 1, pages);
        response["total"] = ranked.size();
        response["page"] = page;
        response["pages"] = pages;

        std::ifstream documents(documentPath, std::ios::binary);
        if (!documents) throw std::runtime_error("Could not open the document store");

        const auto last = std::min(page * pageSize, ranked.size());
        for (std::size_t i = (page - 1) * pageSize; i < last; ++i) {
            documents.seekg(offsets.at(ranked[i].docId));
            std::string line;
            if (!std::getline(documents, line)) {
                throw std::runtime_error("Could not read a ranked document");
            }

            const auto paper = json::parse(line);
            if (paper.at("doc_id") != ranked[i].docId) {
                throw std::runtime_error("The document store and offsets are out of sync");
            }

            response["results"].push_back({
                {"id", paper.value("id", "")},
                {"title", paper.at("title")},
                {"authors", paper.value("authors", json())},
                {"abstract", paper.at("abstract")}
            });
        }
        return response;
    }

private:
    fs::path documentPath;
    BarrelStore barrelStore;
    std::unordered_map<std::string, int> terms;
    std::unordered_map<int, long long> offsets;
    std::unordered_map<int, PaperInfo> papers;
    double averageLength = 0.0;
    long long latestDate = -1;
    int paperCount = 0;
};

void sendJson(httplib::Response& response, const json& data) {
    response.set_content(data.dump(), "application/json; charset=utf-8");
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: nectr_server INDEX_FOLDER BARREL_FOLDER\n";
        return 1;
    }

    try {
        PaperSearch search(argv[1], argv[2]);
        httplib::Server server;
        if (!server.set_mount_point("/", "web")) {
            throw std::runtime_error("Run the server from the repository root");
        }

        server.Get("/api/search", [&](const httplib::Request& request,
                                       httplib::Response& response) {
            const auto query = request.has_param("q") ? request.get_param_value("q") : "";
            const auto words = query.size() <= 160 ? tokenize(query) : std::vector<std::string>{};
            if (words.empty()) {
                response.status = 400;
                sendJson(response, {{"error", "Enter a query with at least one indexable word."}});
                return;
            }

            std::size_t page = 1;
            if (request.has_param("page")) {
                const auto value = request.get_param_value("page");
                const auto end = value.data() + value.size();
                const auto parsed = std::from_chars(value.data(), end, page);
                if (parsed.ec != std::errc{} || parsed.ptr != end || page == 0) {
                    response.status = 400;
                    sendJson(response, {{"error", "Enter a positive page number."}});
                    return;
                }
            }

            try {
                sendJson(response, search.search(words, page));
            } catch (const std::exception& error) {
                std::cerr << error.what() << '\n';
                response.status = 500;
                sendJson(response, {{"error", "Search could not read the index."}});
            }
        });

        std::cout << "nectr is ready at http://127.0.0.1:8080/\n" << std::flush;
        if (!server.listen("127.0.0.1", 8080)) {
            throw std::runtime_error("Could not listen on port 8080");
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}