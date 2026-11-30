#include "engine/Indexer.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include "algo/sorting.h"
#include "core/Tokenizer.h"
#include "engine/parser/HtmlParser.h"
#include "ds/InvertedIndex.h"

using namespace std;
namespace fs = filesystem;

namespace {   // helpers used only inside this file

string lowerString(const string& s) {
    string r = s;
    for (size_t i = 0; i < r.size(); i++) r[i] = toLowerAscii(r[i]);
    return r;
}

bool isBlank(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

string trimBlanks(const string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isBlank(s[a])) a++;
    while (b > a && isBlank(s[b - 1])) b--;
    return s.substr(a, b - a);
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

// "a%20b.html" -> "a b.html". A '%' not followed by two hex digits is kept as is.
string percentDecode(const string& s) {
    string out;
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] == '%' && i + 2 < s.size() && hexValue(s[i + 1]) >= 0 && hexValue(s[i + 2]) >= 0) {
            out.push_back(static_cast<char>(hexValue(s[i + 1]) * 16 + hexValue(s[i + 2])));
            i += 3;
        } else {
            out.push_back(s[i++]);
        }
    }
    return out;
}

// True for "http:...", "mailto:...", "javascript:...", "C:/..." (a scheme before any '/').
bool hasScheme(const string& s) {
    size_t p = s.find_first_of(":/?#");
    if (p == string::npos || s[p] != ':' || p == 0) return false;
    for (size_t i = 0; i < p; i++) {
        char c = s[i];
        if (!(isWordChar(c) || c == '+' || c == '-' || c == '.')) return false;
    }
    return true;
}

// All .html / .htm files under folder, as canonical paths. False if folder is unusable.
bool collectHtmlPaths(const string& folder, vector<string>& paths) {
    error_code ec;
    fs::path root(folder);
    if (!fs::is_directory(root, ec)) {
        cerr << "[Indexer] folder not found: " << folder << "\n";
        return false;
    }
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
    fs::recursive_directory_iterator endIt;
    if (ec) {
        cerr << "[Indexer] cannot read folder: " << folder << "\n";
        return false;
    }
    for (; it != endIt; it.increment(ec)) {
        if (ec) { cerr << "[Indexer] warning: stopped reading folder early\n"; break; }
        error_code ec2;
        if (!it->is_regular_file(ec2)) continue;
        string ext = lowerString(it->path().extension().string());
        if (ext != ".html" && ext != ".htm") continue;
        paths.push_back(it->path().lexically_normal().generic_string());
    }
    return true;
}

}  // namespace

string resolveLink(const string& sourcePath, const string& href) {
    string h = trimBlanks(href);
    for (size_t i = 0; i < h.size(); i++) if (h[i] == '\\') h[i] = '/';
    size_t cut = h.find_first_of("#?");
    if (cut != string::npos) h = h.substr(0, cut);       // drop #fragment and ?query
    if (h.empty()) return "";
    h = percentDecode(h);
    if (h.empty() || hasScheme(h)) return "";
    if (h[0] == '/') return "";                            // absolute or "//host/..." : not a local relative link

    fs::path target = fs::path(sourcePath).parent_path() / fs::path(h);
    string result = target.lexically_normal().generic_string();
    if (result.empty() || result == "." || result.back() == '/') return "";   // a folder, not a file
    if (result.compare(0, 2, "..") == 0 && (result.size() == 2 || result[2] == '/')) return "";   // leaves the folder
    return result;
}

bool buildFromFolder(const string& folder,
                     Trie& trie,
                     InvertedIndex& index,
                     vector<DocInfo>& docs,
                     Graph& graph,
                     HashTable<string, DocId>& pathToDoc,
                     IndexStats& stats) {
    chrono::steady_clock::time_point startTime = chrono::steady_clock::now();

    trie.clear();
    index.clear();
    docs.clear();
    graph.clear();
    pathToDoc.clear();
    stats = IndexStats();

    // ---------- Pass 1: register files ----------
    vector<string> paths;
    if (!collectHtmlPaths(folder, paths)) return false;
    if (paths.empty()) {
        cerr << "[Indexer] no .html files found in: " << folder << "\n";
        return false;
    }
    mergeSortStrings(paths);                       // directory order is unspecified; sort for stable DocIds
    const int numDocs = static_cast<int>(paths.size());
    for (int id = 0; id < numDocs; id++) {
        DocInfo info;
        info.id = id;
        info.path = paths[id];
        docs.push_back(info);
        string key = lowerString(paths[id]);
        if (!pathToDoc.contains(key)) pathToDoc.put(key, id);   // two files differing only by case: links reach the first
    }

    // ---------- Pass 2: parse, link graph, inbound anchor text ----------
    vector<ParsedDocument> parsed(numDocs);
    vector< vector<string> > inboundAnchors(numDocs);   // inboundAnchors[t] = anchor phrases of links pointing to t
    graph.init(numDocs);
    for (int id = 0; id < numDocs; id++) {
        string html;
        if (!readFile(docs[id].path, html)) {
            cerr << "[Indexer] warning: cannot read " << docs[id].path << " (indexed as empty)\n";
            stats.unreadableFiles++;
        } else {
            parsed[id] = parseHtml(html);
        }
        const ParsedDocument& pd = parsed[id];
        docs[id].title = pd.title.empty() ? fs::path(docs[id].path).stem().string() : pd.title;
        docs[id].wordCount = static_cast<int>(pd.tokens.size());
        stats.totalWords += docs[id].wordCount;

        for (size_t k = 0; k < pd.links.size(); k++) {
            string target = resolveLink(docs[id].path, pd.links[k].href);
            if (target.empty()) continue;
            DocId* targetId = pathToDoc.get(lowerString(target));
            if (targetId == nullptr || *targetId == id) continue;     // not in the corpus, or a self link
            graph.addEdge(id, *targetId);                             // the Graph ignores duplicate edges
            if (!pd.links[k].anchorText.empty())
                inboundAnchors[*targetId].push_back(pd.links[k].anchorText);
        }
    }
    for (int id = 0; id < numDocs; id++) {
        docs[id].inDegree = graph.getInDegree(id);
        docs[id].outDegree = graph.getOutDegree(id);
        if (docs[id].inDegree > stats.maxInDegree) stats.maxInDegree = docs[id].inDegree;
    }

    // ---------- Pass 3: index in increasing DocId order ----------
    for (int id = 0; id < numDocs; id++) {
        const ParsedDocument& pd = parsed[id];

        // the page's own words: positions 0 .. wordCount-1
        for (size_t pos = 0; pos < pd.tokens.size(); pos++) {
            TermId term = trie.getOrCreate(pd.tokens[pos].word);
            if (term == INVALID_TERM_ID) continue;
            index.addOccurrence(term, id, static_cast<int>(pos), pd.tokens[pos].tag);
        }

        // words other pages use to link here: positions after wordCount, tagged TAG_ANCHOR.
        // One position is skipped before the first phrase and after every phrase, so a
        // phrase query can never match across the page's last word or between two phrases.
        int pos = docs[id].wordCount + 1;
        for (size_t p = 0; p < inboundAnchors[id].size(); p++) {
            vector<string> words = tokenize(inboundAnchors[id][p]);
            for (size_t w = 0; w < words.size(); w++) {
                TermId term = trie.getOrCreate(words[w]);
                if (term == INVALID_TERM_ID) continue;
                index.addOccurrence(term, id, pos, TAG_ANCHOR);
                pos++;
            }
            pos++;
        }
        parsed[id] = ParsedDocument();             // free this page's tokens
    }

    stats.numDocs = numDocs;
    stats.vocabSize = trie.size();
    stats.avgDocLength = static_cast<double>(stats.totalWords) / numDocs;
    stats.numEdges = graph.numEdges();
    stats.buildSeconds = chrono::duration<double>(chrono::steady_clock::now() - startTime).count();
    return true;
}