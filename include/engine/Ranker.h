#ifndef RANKER_H
#define RANKER_H

#include <string>
#include <vector>
#include "core/Types.h"
#include "ds/Trie.h"
#include "ds/InvertedIndex.h"
#include "engine/Indexer.h"

using namespace std;

class Ranker {
public:
    Ranker(const Trie& trie, const InvertedIndex& index,
           const vector<DocInfo>& docs, const IndexStats& stats);

    void setWeights(const Weights& weights) { weights_ = weights; }
    const Weights& getWeights() const { return weights_; }

    // queryWords: normalized positive words (no NOT words). Returns the best k, best first.
    vector<Result> rank(const vector<DocId>& candidates,
                        const vector<string>& queryWords, int k) const;

    // Weighted score parts for one document; false if the DocId is invalid.
    bool explain(DocId doc, const vector<string>& queryWords, ScoreBreakdown& out) const;

private:
    struct QueryTerm {
        const vector<Posting>* postings;
        double idf;
    };
    struct PreparedQuery {
        vector<QueryTerm> terms;
        double bm25Bound;
    };

    PreparedQuery prepare(const vector<string>& queryWords) const;
    void scoreDoc(DocId doc, const PreparedQuery& query, ScoreBreakdown& out) const;

    const Trie& trie_;
    const InvertedIndex& index_;
    const vector<DocInfo>& docs_;
    const IndexStats& stats_;
    Weights weights_;
};

#endif