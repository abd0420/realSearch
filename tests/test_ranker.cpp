#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include "engine/Ranker.h"

using namespace std;
namespace fs = filesystem;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { failures++; \
    cout << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static void writeFile(const string& path, const string& content) {
    fs::create_directories(fs::path(path).parent_path());
    ofstream f(path, ios::binary);
    f << content;
}

static bool near(double a, double b) { return fabs(a - b) < 1e-9; }

static int positionOf(const vector<Result>& results, DocId doc) {
    for (size_t i = 0; i < results.size(); i++) if (results[i].doc == doc) return static_cast<int>(i);
    return -1;
}

static vector<string> words(const string& a, const string& b = "", const string& c = "") {
    vector<string> w;
    w.push_back(a);
    if (!b.empty()) w.push_back(b);
    if (!c.empty()) w.push_back(c);
    return w;
}

int main() {
    const string root = "rank_corpus";
    fs::remove_all(root);
    string filler;
    for (int i = 0; i < 60; i++) filler += "filler ";
    writeFile(root + "/short.html",   "<title>Alpha</title><p>apple banana</p>");
    writeFile(root + "/long.html",    "<title>Zeta</title><p>apple " + filler + "</p>");
    writeFile(root + "/repeat.html",  "<p>apple apple apple apple apple apple apple apple</p>");
    writeFile(root + "/titled.html",  "<title>apple</title><p>other words here</p>");
    writeFile(root + "/heading.html", "<h1>apple</h1><p>other words</p>");
    writeFile(root + "/hub.html",     "<p>go to <a href=\"linked.html\">apple</a></p>");
    writeFile(root + "/linked.html",  "<p>nothing here</p>");
    writeFile(root + "/near.html",    "<p>cat dog</p>");
    writeFile(root + "/far.html",     "<p>cat x1 x2 x3 x4 x5 dog</p>");
    writeFile(root + "/popular.html", "<p>apple</p>");
    writeFile(root + "/lonely.html",  "<p>apple</p>");
    writeFile(root + "/l1.html",      "<p>page one</p><a href=\"popular.html\"></a>");
    writeFile(root + "/l2.html",      "<p>page two</p><a href=\"popular.html\"></a>");
    writeFile(root + "/l3.html",      "<p>page three</p><a href=\"popular.html\"></a>");

    Trie trie; InvertedIndex index; vector<DocInfo> docs; Graph graph;
    HashTable<string, DocId> pathToDoc; IndexStats stats;
    CHECK(buildFromFolder(root, trie, index, docs, graph, pathToDoc, stats));
    auto id = [&](const string& name) { const DocId* d = pathToDoc.get(root + "/" + name + ".html"); return d ? *d : INVALID_DOC_ID; };
    vector<DocId> all;
    for (int d = 0; d < static_cast<int>(docs.size()); d++) all.push_back(d);

    Ranker ranker(trie, index, docs, stats);
    Weights w = ranker.getWeights();
    CHECK(near(w.lexical, 0.40) && near(w.tag, 0.25) && near(w.anchor, 0.15) && near(w.proximity, 0.10) && near(w.authority, 0.10));
    CHECK(stats.maxInDegree == 3);

    const DocId sh = id("short"), lg = id("long"), rp = id("repeat"), ti = id("titled"), hd = id("heading");
    const DocId lk = id("linked"), hb = id("hub"), nr = id("near"), fr = id("far"), po = id("popular"), lo = id("lonely");
    ScoreBreakdown s, l, r, t, h;

    // ---- BM25 against a hand computation (apple is in the own text of 8 documents) ----
    CHECK(ranker.explain(sh, words("apple"), s));
    {
        double N = stats.numDocs, df = 8, tf = 1, dl = 3, k1 = 1.2, b = 0.75;
        double idf = log(1.0 + (N - df + 0.5) / (df + 0.5));
        double bm25 = idf * tf * (k1 + 1) / (tf + k1 * (1 - b + b * dl / stats.avgDocLength));
        CHECK(near(s.lexical, w.lexical * bm25 / (idf * (k1 + 1))));
    }
    CHECK(ranker.explain(lg, words("apple"), l) && ranker.explain(rp, words("apple"), r));
    CHECK(s.lexical > l.lexical);                                   // same tf, the long page is discounted
    CHECK(r.lexical > s.lexical && r.lexical < 8 * s.lexical);      // 8 mentions help, but far less than 8x
    CHECK(s.lexical > 0 && s.lexical < w.lexical && r.lexical < w.lexical);

    // ---- tag boost ----
    CHECK(ranker.explain(ti, words("apple"), t) && ranker.explain(hd, words("apple"), h));
    CHECK(near(t.tag, w.tag * 1.0) && near(h.tag, w.tag * 0.6) && near(s.tag, 0.0));

    // ---- anchor ----
    ScoreBreakdown a, hub;
    CHECK(ranker.explain(lk, words("apple"), a) && ranker.explain(hb, words("apple"), hub));
    CHECK(near(a.lexical, 0.0) && near(a.anchor, w.anchor / 3.0));  // one link using "apple": 1 / (1 + 2)
    CHECK(near(hub.anchor, 0.0) && hub.lexical > 0);                // anchor words are normal words of the page that holds the link

    // ---- proximity ----
    ScoreBreakdown n1, f1, n2;
    CHECK(ranker.explain(nr, words("cat", "dog"), n1) && ranker.explain(fr, words("cat", "dog"), f1));
    CHECK(near(n1.proximity, w.proximity * 1.0) && near(f1.proximity, w.proximity / 6.0));
    CHECK(ranker.explain(nr, words("dog", "cat"), n2) && near(n2.proximity, n1.proximity));
    CHECK(near(s.proximity, 0.0));                                  // one word: no proximity
    ScoreBreakdown missingWord;
    CHECK(ranker.explain(nr, words("cat", "dog", "apple"), missingWord) && missingWord.proximity < n1.proximity);

    // ---- authority ----
    ScoreBreakdown pop, lon;
    CHECK(ranker.explain(po, words("apple"), pop) && ranker.explain(lo, words("apple"), lon));
    CHECK(near(pop.authority, w.authority) && near(lon.authority, 0.0));    // in-degree 3 of max 3 -> 1.0
    CHECK(near(pop.lexical, lon.lexical) && pop.total > lon.total);

    // ---- total is the sum of the parts ----
    CHECK(near(t.total, t.lexical + t.tag + t.anchor + t.proximity + t.authority));

    // ---- rank(): order, k, edge cases ----
    vector<DocId> appleDocs;
    appleDocs.push_back(sh); appleDocs.push_back(lg); appleDocs.push_back(rp); appleDocs.push_back(ti);
    appleDocs.push_back(hd); appleDocs.push_back(hb); appleDocs.push_back(lk); appleDocs.push_back(po); appleDocs.push_back(lo);
    vector<Result> top = ranker.rank(appleDocs, words("apple"), 100);
    CHECK(top.size() == appleDocs.size());
    bool sorted = true;
    for (size_t i = 1; i < top.size(); i++) if (top[i - 1].score < top[i].score) sorted = false;
    CHECK(sorted);
    CHECK(positionOf(top, ti) < positionOf(top, sh));               // title match beats a plain body match
    CHECK(positionOf(top, hd) < positionOf(top, sh));
    CHECK(positionOf(top, po) < positionOf(top, lo));               // equal text, more links wins
    CHECK(positionOf(top, sh) < positionOf(top, lg));               // shorter page wins
    CHECK(ranker.rank(appleDocs, words("apple"), 3).size() == 3);
    CHECK(ranker.rank(appleDocs, words("apple"), 3)[0].doc == top[0].doc);
    CHECK(ranker.rank(appleDocs, words("apple"), 0).empty() && ranker.rank(appleDocs, words("apple"), -1).empty());
    CHECK(ranker.rank(vector<DocId>(), words("apple"), 5).empty());
    CHECK(ranker.rank(appleDocs, words("zzzunknown"), 5).empty());
    CHECK(ranker.rank(appleDocs, vector<string>(), 5).empty());
    CHECK(ranker.rank(appleDocs, words("Apple!"), 5).empty());      // the Ranker does not normalize: callers pass normalized words
    vector<DocId> withBad = appleDocs; withBad.push_back(-1); withBad.push_back(9999);
    CHECK(ranker.rank(withBad, words("apple"), 100).size() == appleDocs.size());
    CHECK(ranker.rank(appleDocs, words("apple", "apple", "zzzunknown"), 100)[0].doc == top[0].doc);   // duplicates and unknown words ignored
    CHECK(near(ranker.rank(appleDocs, words("apple", "apple"), 1)[0].score, top[0].score));

    // proximity decides between two documents that match both words
    vector<DocId> catDogDocs; catDogDocs.push_back(fr); catDogDocs.push_back(nr);
    vector<Result> cd = ranker.rank(catDogDocs, words("cat", "dog"), 2);
    CHECK(cd.size() == 2 && cd[0].doc == nr);

    // ---- explain edge cases ----
    ScoreBreakdown bad;
    CHECK(!ranker.explain(-1, words("apple"), bad) && !ranker.explain(99999, words("apple"), bad));
    ScoreBreakdown none;
    CHECK(ranker.explain(nr, words("apple"), none) && near(none.total, 0.0) && none.doc == nr);   // valid doc without the word
    CHECK(ranker.explain(nr, vector<string>(), none) && near(none.total, 0.0));

    // ---- weights ----
    Weights tagOnly; tagOnly.lexical = 0; tagOnly.tag = 1.0; tagOnly.anchor = 0; tagOnly.proximity = 0; tagOnly.authority = 0;
    ranker.setWeights(tagOnly);
    vector<Result> byTag = ranker.rank(appleDocs, words("apple"), 100);
    CHECK(byTag[0].doc == ti && near(byTag[0].score, 1.0) && near(byTag[1].score, 0.6) && near(byTag[2].score, 0.0));
    Weights ones; ones.lexical = ones.tag = ones.anchor = ones.proximity = ones.authority = 1.0;
    ranker.setWeights(ones);
    bool inRange = true;                                            // every signal is between 0 and 1 before weighting
    for (size_t i = 0; i < all.size(); i++) {
        ScoreBreakdown x;
        ranker.explain(all[i], words("apple", "banana"), x);
        double parts[5] = {x.lexical, x.tag, x.anchor, x.proximity, x.authority};
        for (int k = 0; k < 5; k++) if (parts[k] < 0.0 || parts[k] > 1.0) inRange = false;
    }
    CHECK(inRange);

    fs::remove_all(root);
    cout << (failures == 0 ? "All ranker tests passed.\n" : "Some ranker checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}