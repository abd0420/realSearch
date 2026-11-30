#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include "core/SearchEngine.h"

namespace {

void printHelp() {
    std::cout << "\nCommands:\n"
              << "  <query>            Search (supports AND, OR, NOT, ( ), \"exact phrase\")\n"
              << "  :explain <rank#>   Show score breakdown for result #rank from the last search\n"
              << "  :load <folder>     Load a different HTML dataset folder\n"
              << "  :stats             Show indexed corpus & graph statistics\n"
              << "  :help              Show this help message\n"
              << "  :quit              Exit realSearch\n\n";
}

void printBanner(const IndexStats& stats, const std::string& folder) {
    std::cout << "============================================================\n"
              << "  realSearch CLI | Folder: " << folder << "\n"
              << "  Docs: " << stats.numDocs
              << " | Vocab: " << stats.vocabSize
              << " | Links: " << stats.numEdges
              << " | Indexed in " << std::fixed << std::setprecision(3)
              << stats.buildSeconds << "s\n"
              << "============================================================\n";
}

} // namespace

int main(int argc, char* argv[]) {
    std::string folder = (argc > 1) ? argv[1] : "dataset";
    SearchEngine engine;

    std::cout << "Indexing \"" << folder << "\"...\n";
    if (!engine.load(folder)) {
        std::cerr << "Failed to load folder \"" << folder << "\".\n"
                  << "Usage: ./realSearch <path_to_html_folder>\n"
                  << "Or start and run :load <path_to_html_folder>\n";
    } else {
        printBanner(engine.getStats(), folder);
        printHelp();
    }

    std::string lastQuery;
    std::vector<Result> lastResults;
    std::string line;

    while (true) {
        std::cout << "search> ";
        if (!std::getline(std::cin, line)) break;

        // Trim leading/trailing spaces
        size_t first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) continue;
        size_t last = line.find_last_not_of(" \t\r\n");
        std::string input = line.substr(first, last - first + 1);

        if (input == ":quit" || input == ":exit") {
            break;
        } else if (input == ":help") {
            printHelp();
        } else if (input == ":stats") {
            if (!engine.isLoaded()) {
                std::cout << "No dataset loaded. Use :load <folder>\n";
            } else {
                printBanner(engine.getStats(), folder);
            }
        } else if (input.rfind(":load ", 0) == 0) {
            std::string newFolder = input.substr(6);
            if (engine.load(newFolder)) {
                folder = newFolder;
                lastQuery.clear();
                lastResults.clear();
                printBanner(engine.getStats(), folder);
            } else {
                std::cout << "Could not load folder: " << newFolder << "\n";
            }
        } else if (input.rfind(":explain", 0) == 0) {
            if (lastResults.empty()) {
                std::cout << "Run a search first before calling :explain <rank#>.\n";
                continue;
            }
            std::istringstream iss(input.substr(8));
            int rankNum = 0;
            if (!(iss >> rankNum) || rankNum < 1 || rankNum > static_cast<int>(lastResults.size())) {
                std::cout << "Enter a valid result number between 1 and " << lastResults.size() << ".\n";
                continue;
            }

            DocId targetDoc = lastResults[rankNum - 1].doc;
            ScoreBreakdown bd;
            if (engine.explain(targetDoc, lastQuery, bd)) {
                const DocInfo& info = engine.getDocInfo(targetDoc);
                std::cout << "\n--- Score Breakdown for #" << rankNum
                          << " [" << (info.title.empty() ? info.path : info.title) << "] ---\n"
                          << std::fixed << std::setprecision(4)
                          << "  DocId:     " << bd.doc << " (" << info.path << ")\n"
                          << "  Lexical:   " << bd.lexical << "\n"
                          << "  Tag Boost: " << bd.tag << "\n"
                          << "  Anchor:    " << bd.anchor << "\n"
                          << "  Proximity: " << bd.proximity << "\n"
                          << "  Authority: " << bd.authority << " (in-degree: " << info.inDegree << ")\n"
                          << "  -------------------------\n"
                          << "  Total:     " << bd.total << "\n\n";
            }
        } else {
            if (!engine.isLoaded()) {
                std::cout << "No dataset loaded. Use :load <folder>\n";
                continue;
            }
            SearchResponse res = engine.search(input, 10);
            lastQuery = input;
            lastResults = res.results;

            std::cout << "[Postfix]: " << res.postfixTrace << "\n"
                      << "[Found " << res.results.size() << " result(s) in "
                      << std::fixed << std::setprecision(2) << res.elapsedMs << " ms]\n\n";

            for (size_t i = 0; i < res.results.size(); i++) {
                const DocInfo& info = engine.getDocInfo(res.results[i].doc);
                std::string title = info.title.empty() ? info.path : info.title;
                std::cout << (i + 1) << ". [Score: " << std::fixed << std::setprecision(4)
                          << res.results[i].score << "] " << title
                          << " (" << info.path << ")\n"
                          << "   \"" << engine.generateSnippet(res.results[i].doc, input) << "\"\n\n";
            }
        }
    }

    return 0;
}