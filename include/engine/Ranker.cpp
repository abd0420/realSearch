#include "engine/Ranker.h"

#include <cmath>
#include "algo/Sorting.h"

using namespace std;

namespace {

const double K1 = 1.2;
const double B = 0.75;
const double TITLE_SCORE = 1.0;
const double HEADING_SCORE = 0.6;
const double ANCHOR_SATURATION = 2.0;

const Posting* findPosting(const vector<Posting>& list, DocId doc) {
    int lo = 0, hi = static_cast<int>(list.size()) - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (list[mid].doc == doc) return &list[mid];
        if (list[mid].doc < doc) lo = mid + 1;
        else hi = mid - 1;
    }
    return nullptr;
}

// positions below wordCount belong to the page's own text, the rest is anchor text
int ownCount(const Posting& p, int wordCount) {
    int n = 0;
    while (n < static_cast<int>(p.positions.size()) && p.positions[n] < wordCount) n++;
    return n;
}

int smallestGap(const Posting* a, int na, const Posting* b, int nb) {
    if (a == nullptr || b == nullptr || na == 0 || nb == 0) return -1;
    int i = 0, j = 0, best = -1;
    while (i < na && j < nb) {
        int x = a->positions[i], y = b->positions[j];
        int gap = x > y ? x - y : y - x;
        if (best < 0 || gap < best) best = gap;
        if (x < y) i++; else j++;
    }
    return best;
}

}  // namespace

Ranker::Ranker(const Trie& trie, const InvertedIndex& index,
               const vector<DocInfo>& docs, const IndexStats& stats)
    : trie_(trie), index_(index), docs_(docs), stats_(stats) {}

Ranker::PreparedQuery Ranker::prepare(const vector<string>& queryWords) const {
    PreparedQuery query;
    query.bm25Bound = 0.0;
    vector<TermId> seen;
    const double numDocs = static_cast<double>(docs_.size());

    for (size_t w = 0; w < queryWords.size(); w++) {
        TermId term = trie_.find(queryWords[w]);
        if (term == INVALID_TERM_ID) continue;
        bool duplicate = false;
        for (size_t s = 0; s < seen.size(); s++) if (seen[s] == term) duplicate = true;
        if (duplicate) continue;
        seen.push_back(term);

        const vector<Posting>& list = index_.getPostings(term);
        int df = 0;
        for (size_t i = 0; i < list.size(); i++)
            if (!list[i].positions.empty() && list[i].positions[0] < docs_[list[i].doc].wordCount) df++;
        if (df == 0) continue;

        QueryTerm qt;
        qt.postings = &list;
        qt.idf = log(1.0 + (numDocs - df + 0.5) / (df + 0.5));
        query.terms.push_back(qt);
        query.bm25Bound += qt.idf * (K1 + 1.0);
    }
    return query;
}

void Ranker::scoreDoc(DocId doc, const PreparedQuery& query, ScoreBreakdown& out) const {
    out = ScoreBreakdown();
    out.doc = doc;
    if (doc < 0 || doc >= static_cast<int>(docs_.size()) || query.terms.empty()) return;

    const DocInfo& info = docs_[doc];
    const int n = static_cast<int>(query.terms.size());
    const double avgLength = stats_.avgDocLength > 0 ? stats_.avgDocLength : 1.0;
    const double lengthNorm = 1.0 - B + B * info.wordCount / avgLength;

    vector<const Posting*> found(n, nullptr);
    vector<int> own(n, 0);
    double bm25 = 0.0, tagSum = 0.0, anchorSum = 0.0;

    for (int i = 0; i < n; i++) {
        const Posting* p = findPosting(*query.terms[i].postings, doc);
        if (p == nullptr) continue;
        found[i] = p;
        own[i] = ownCount(*p, info.wordCount);
        int anchorCount = static_cast<int>(p->positions.size()) - own[i];

        if (own[i] > 0) {
            bm25 += query.terms[i].idf * own[i] * (K1 + 1.0) / (own[i] + K1 * lengthNorm);
            if (p->tags & TAG_TITLE) tagSum += TITLE_SCORE;
            else if (p->tags & TAG_HEADING) tagSum += HEADING_SCORE;
        }
        if (anchorCount > 0) anchorSum += anchorCount / (anchorCount + ANCHOR_SATURATION);
    }

    double proximitySum = 0.0;
    for (int i = 0; i + 1 < n; i++) {
        int gap = smallestGap(found[i], own[i], found[i + 1], own[i + 1]);
        if (gap > 0) proximitySum += 1.0 / gap;
    }

    double lexical = bm25 / query.bm25Bound;
    double tag = tagSum / n;
    double anchor = anchorSum / n;
    double proximity = n > 1 ? proximitySum / (n - 1) : 0.0;
    double authority = 0.0;
    if (stats_.maxInDegree > 0) authority = log(1.0 + info.inDegree) / log(1.0 + stats_.maxInDegree);

    out.lexical   = weights_.lexical   * lexical;
    out.tag       = weights_.tag       * tag;
    out.anchor    = weights_.anchor    * anchor;
    out.proximity = weights_.proximity * proximity;
    out.authority = weights_.authority * authority;
    out.total = out.lexical + out.tag + out.anchor + out.proximity + out.authority;
}

vector<Result> Ranker::rank(const vector<DocId>& candidates,
                            const vector<string>& queryWords, int k) const {
    PreparedQuery query = prepare(queryWords);
    if (query.terms.empty()) return vector<Result>();

    vector<Result> results;
    for (size_t i = 0; i < candidates.size(); i++) {
        DocId doc = candidates[i];
        if (doc < 0 || doc >= static_cast<int>(docs_.size())) continue;
        ScoreBreakdown parts;
        scoreDoc(doc, query, parts);
        Result r;
        r.doc = doc;
        r.score = parts.total;
        results.push_back(r);
    }
    return getTopK(results, k);
}

bool Ranker::explain(DocId doc, const vector<string>& queryWords, ScoreBreakdown& out) const {
    if (doc < 0 || doc >= static_cast<int>(docs_.size())) return false;
    scoreDoc(doc, prepare(queryWords), out);
    return true;
}