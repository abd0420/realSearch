#ifndef INDEXER_H
#define INDEXER_H

#include <string>
#include <vector>
#include "core/Types.h"
#include "ds/Trie.h"
#include "ds/InvertedIndex.h"
#include "ds/Graph.h"
#include "ds/HashTable.h"

using namespace std;

// Numbers gathered while indexing (for the CLI banner and the Ranker).
struct IndexStats {
    int numDocs = 0;
    int vocabSize = 0;
    long long totalWords = 0;     // sum of every page's OWN word count (anchor words not included)
    double avgDocLength = 0.0;    // totalWords / numDocs (BM25 "avgdl")
    int numEdges = 0;
    int maxInDegree = 0;          // the Ranker divides by this to scale authority to [0,1]
    int unreadableFiles = 0;      // registered as empty documents, they can never match
    double buildSeconds = 0.0;
};

// Turns a link found on page `sourcePath` into the canonical path of its target
// (forward slashes, no "./", no "..", no #fragment or ?query), or "" when the link
// must be ignored (empty, "#top", http:, mailto:, javascript:, "/absolute", a link to
// a folder such as "sub/" or "..", or it leaves the folder). It does not check that the file exists.
string resolveLink(const string& sourcePath, const string& href);

// Builds the whole index from a folder of .html/.htm files (searched recursively).
//
// Pass 1  register files   sorted canonical paths -> DocId 0,1,2,... (same on every run)
// Pass 2  parse + graph    DocInfo (title, wordCount), link graph, inbound anchor text
// Pass 3  index            documents in increasing DocId order: the page's own words
//                          first (positions 0..wordCount-1), then its inbound anchor
//                          words tagged TAG_ANCHOR (positions >= wordCount + 1)
//
// Anything passed in is cleared first. pathToDoc keys are the canonical paths in
// LOWERCASE (so links match regardless of letter case); DocInfo::path keeps the
// original case for display. Returns false (and prints why) if the folder is
// missing or contains no HTML files.
bool buildFromFolder(const string& folder,
                     Trie& trie,
                     InvertedIndex& index,
                     vector<DocInfo>& docs,
                     Graph& graph,
                     HashTable<string, DocId>& pathToDoc,
                     IndexStats& stats);

#endif