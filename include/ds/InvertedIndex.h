#ifndef INVERTEDINDEX_H
#define INVERTEDINDEX_H

#include <cstdint>
#include <vector>
#include "core/Types.h"

using namespace std;

// Positional inverted index (blueprint 5.4): TermId -> postings sorted by DocId.
//
// Caller rules (the Indexer follows them):
//   * documents are indexed in increasing DocId order, one document at a time;
//   * within one document, positions are added in increasing order.
// Then every list is automatically sorted by DocId and every positions list
// is sorted, which the merge helpers below rely on.
class InvertedIndex {
private:
    vector< vector<Posting> > lists_;   // index = TermId

public:
    void clear() { lists_.clear(); }

    int termCount() const { return static_cast<int>(lists_.size()); }

    void addOccurrence(TermId term, DocId doc, int position, uint8_t tagBit) {
        if (term < 0 || doc < 0 || position < 0) return;   // ignore invalid input
        if (term >= termCount()) lists_.resize(term + 1);
        vector<Posting>& list = lists_[term];
        if (list.empty() || list.back().doc != doc) {
            Posting p;
            p.doc = doc;
            list.push_back(p);
        }
        Posting& last = list.back();
        last.tf++;
        last.tags = static_cast<uint8_t>(last.tags | tagBit);
        last.positions.push_back(position);
    }

    // Empty list for an unknown or never-seen TermId.
    // The returned reference is invalidated by the next addOccurrence() call,
    // so only use it after indexing is finished (or copy it).
    const vector<Posting>& getPostings(TermId term) const {
        static const vector<Posting> empty;
        if (term < 0 || term >= termCount()) return empty;
        return lists_[term];
    }

    int documentFrequency(TermId term) const {
        return static_cast<int>(getPostings(term).size());
    }
};

// ---------- helpers for combining lists (all inputs must be sorted) ----------

inline vector<DocId> docIdsOf(const vector<Posting>& list) {
    vector<DocId> ids;
    ids.reserve(list.size());
    for (size_t i = 0; i < list.size(); i++) ids.push_back(list[i].doc);
    return ids;
}

// AND: ids present in both lists. O(a + b).
inline vector<DocId> intersectDocIds(const vector<DocId>& a, const vector<DocId>& b) {
    vector<DocId> out;
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i] == b[j]) { out.push_back(a[i]); i++; j++; }
        else if (a[i] < b[j]) i++;
        else j++;
    }
    return out;
}

// OR: ids present in either list, no duplicates. O(a + b).
inline vector<DocId> unionDocIds(const vector<DocId>& a, const vector<DocId>& b) {
    vector<DocId> out;
    size_t i = 0, j = 0;
    while (i < a.size() || j < b.size()) {
        if (j == b.size() || (i < a.size() && a[i] < b[j])) out.push_back(a[i++]);
        else if (i == a.size() || b[j] < a[i]) out.push_back(b[j++]);
        else { out.push_back(a[i]); i++; j++; }
    }
    return out;
}

// Smallest |p - q| over p in a, q in b (sorted position lists). -1 if either is empty.
inline int minPositionGap(const vector<int>& a, const vector<int>& b) {
    if (a.empty() || b.empty()) return -1;
    size_t i = 0, j = 0;
    int best = -1;
    while (i < a.size() && j < b.size()) {
        int gap = a[i] > b[j] ? a[i] - b[j] : b[j] - a[i];
        if (best < 0 || gap < best) best = gap;
        if (a[i] < b[j]) i++; else j++;
    }
    return best;
}

// Phrase check: is there a position p in a with p + 1 in b ("a b" side by side, in order)?
inline bool hasPhraseMatch(const vector<int>& a, const vector<int>& b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i] + 1 == b[j]) return true;
        if (a[i] + 1 < b[j]) i++; else j++;
    }
    return false;
}

#endif