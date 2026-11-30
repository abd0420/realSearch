#ifndef SEARCH_ENGINE_H
#define SEARCH_ENGINE_H

#include <string>
#include <vector>
#include "core/QueryProcessor.h"
#include "core/Types.h"
#include "ds/Graph.h"
#include "ds/HashTable.h"
#include "ds/InvertedIndex.h"
#include "ds/Trie.h"
#include "engine/Indexer.h"
#include "engine/Ranker.h"

struct SearchResponse {
    std::vector<Result> results;
    std::string postfixTrace;
    double elapsedMs = 0.0;
};

class SearchEngine {
private:
    Trie trie_;
    InvertedIndex index_;
    std::vector<DocInfo> docs_;
    Graph graph_;
    HashTable<std::string, DocId> pathToDoc_;
    IndexStats stats_;
    Weights weights_;
    std::string corpusFolder_;
    bool loaded_ = false;

public:
    bool load(const std::string& corpusFolder);
    bool isLoaded() const { return loaded_; }

    SearchResponse search(const std::string& rawQuery, int k = 10) const;
    bool explain(DocId doc, const std::string& rawQuery, ScoreBreakdown& out) const;

    void setWeights(const Weights& weights) { weights_ = weights; }
    const Weights& getWeights() const { return weights_; }

    const DocInfo& getDocInfo(DocId doc) const;
    std::string generateSnippet(DocId doc, const std::string& rawQuery) const;

    const IndexStats& getStats() const { return stats_; }
    int getDocumentCount() const { return stats_.numDocs; }
    int getVocabularySize() const { return stats_.vocabSize; }
};

#endif // SEARCH_ENGINE_H