#include <filesystem>
#include <fstream>
#include <iostream>
#include "engine/Indexer.h"
#include "engine/parser/HtmlParser.h"
#include "ds/InvertedIndex.h"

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

struct Built {
    Trie trie; InvertedIndex index; vector<DocInfo> docs; Graph graph;
    HashTable<string, DocId> pathToDoc; IndexStats stats;
    DocId idOf(const string& path) const {
        const DocId* id = pathToDoc.get(path);
        return id ? *id : INVALID_DOC_ID;
    }
    // the posting of `word` in document `doc`, or nullptr
    const Posting* posting(const string& word, DocId doc) const {
        const vector<Posting>& list = index.getPostings(trie.find(word));
        for (size_t i = 0; i < list.size(); i++) if (list[i].doc == doc) return &list[i];
        return nullptr;
    }
};

static bool positionsAre(const Posting* p, const vector<int>& expected) {
    if (!p || (int)expected.size() != (int)p->positions.size()) return false;
    for (size_t i = 0; i < expected.size(); i++) if (p->positions[i] != expected[i]) return false;
    return true;
}

static void testResolveLink() {
    const string src = "d/a/page.html";
    CHECK(resolveLink(src, "b.html") == "d/a/b.html");
    CHECK(resolveLink(src, "../x.html") == "d/x.html");
    CHECK(resolveLink(src, "./y.html") == "d/a/y.html");
    CHECK(resolveLink(src, "sub/../z.html") == "d/a/z.html");
    CHECK(resolveLink(src, "x.html#sec") == "d/a/x.html");
    CHECK(resolveLink(src, "x.html?q=1#s") == "d/a/x.html");
    CHECK(resolveLink(src, "  spaced.html  ") == "d/a/spaced.html");
    CHECK(resolveLink(src, "a%20b.html") == "d/a/a b.html");
    CHECK(resolveLink(src, "%zz.html") == "d/a/%zz.html");
    CHECK(resolveLink(src, "sub\\page.html") == "d/a/sub/page.html");
    CHECK(resolveLink(src, "sub/a:b.html") == "d/a/sub/a:b.html");     // ':' after a '/' is not a scheme
    CHECK(resolveLink("page.html", "x.html") == "x.html");
    CHECK(resolveLink(src, "") == "" && resolveLink(src, "   ") == "" && resolveLink(src, "#top") == "");
    CHECK(resolveLink(src, "http://e.com/x.html") == "" && resolveLink(src, "HTTPS://e.com") == "");
    CHECK(resolveLink(src, "mailto:a@b.c") == "" && resolveLink(src, "javascript:void(0)") == "");
    CHECK(resolveLink(src, "tel:123") == "" && resolveLink(src, "data:text/html,x") == "");
    CHECK(resolveLink(src, "//cdn.com/x.html") == "" && resolveLink(src, "/abs.html") == "");
    CHECK(resolveLink(src, "%2Fabs.html") == "");                      // decodes to an absolute path
    CHECK(resolveLink(src, "../../../escape.html") == "");             // leaves the folder
    CHECK(resolveLink(src, "..") == "" && resolveLink(src, "sub/") == "" && resolveLink(src, ".") == "");   // folders
}

int main() {
    testResolveLink();

    // ---------- main corpus (the three blueprint pages + extras) ----------
    const string root = "idx_corpus";
    fs::remove_all(root);
    writeFile(root + "/trees.html",
        "<html><head><title>Binary Tree Notes</title></head>\n"
        "<body><h1>Tree Basics</h1>\n"
        "<p>A binary tree stores nodes. See <a href=\"graphs.html\">graphs</a> for more.</p>\n"
        "<a href=\"sorting.html\"></a>\n</body></html>");
    writeFile(root + "/graphs.html",
        "<html><head><title>Graph Basics</title></head>\n"
        "<body><p>A graph has vertices and edges. A tree is a special graph.</p>\n"
        "<a href=\"sorting.html\"></a></body></html>");
    writeFile(root + "/sorting.html",
        "<html><head><title>Sorting Algorithms</title></head>\n"
        "<body><p>Sorting arranges items. A binary tree can help sorting.</p>\n"
        "<a href=\"trees.html\"></a></body></html>");
    writeFile(root + "/sub/deep.html",
        "<html><head><title>Deep Page</title></head><body><p>deep words</p>\n"
        "<a href=\"../trees.html#intro\">binary tree notes</a>\n"
        "<a href=\"../graphs.html?x=1\">graph page</a>\n"
        "<a href=\"http://example.com/x.html\">ext</a>\n"
        "<a href=\"../missing.html\">gone</a>\n"
        "<a href=\"deep.html\">self</a>\n"
        "<a href=\"mailto:a@b.c\">mail</a>\n"
        "<a href=\"../trees.html\">again</a></body></html>");
    writeFile(root + "/empty.html", "");
    writeFile(root + "/UPPER.HTML", "<title>Caps</title><p>shout</p>");
    writeFile(root + "/notes.txt", "binary tree");

    Built b;
    CHECK(buildFromFolder(root, b.trie, b.index, b.docs, b.graph, b.pathToDoc, b.stats));

    const DocId trees   = b.idOf(root + "/trees.html");
    const DocId graphs  = b.idOf(root + "/graphs.html");
    const DocId sorting = b.idOf(root + "/sorting.html");
    const DocId deep    = b.idOf(root + "/sub/deep.html");
    const DocId empty   = b.idOf(root + "/empty.html");
    const DocId upper   = b.idOf(root + "/upper.html");           // keys are lowercase
    CHECK(trees >= 0 && graphs >= 0 && sorting >= 0 && deep >= 0 && empty >= 0 && upper >= 0);
    CHECK(b.pathToDoc.size() == 6 && !b.pathToDoc.contains(root + "/notes.txt"));

    // DocIds follow the sorted paths and are the same on every run
    CHECK(b.stats.numDocs == 6 && b.docs.size() == 6);
    CHECK(upper == 0 && empty == 1 && graphs == 2 && sorting == 3 && deep == 4 && trees == 5);
    CHECK(b.docs[upper].path == root + "/UPPER.HTML");               // display path keeps its case
    for (int i = 0; i < 6; i++) CHECK(b.docs[i].id == i);

    // titles and word counts
    CHECK(b.docs[trees].title == "Binary Tree Notes" && b.docs[upper].title == "Caps");
    CHECK(b.docs[empty].title == "empty" && b.docs[empty].wordCount == 0);   // title falls back to the file name
    CHECK(b.docs[trees].wordCount == 14 && b.docs[graphs].wordCount == 14);  // blueprint 2.3 counts
    CHECK(b.docs[sorting].wordCount == 11 && b.docs[deep].wordCount == 14 && b.docs[upper].wordCount == 2);
    CHECK(b.stats.totalWords == 55);
    CHECK(b.stats.avgDocLength > 55.0 / 6 - 1e-9 && b.stats.avgDocLength < 55.0 / 6 + 1e-9);

    // link graph: self link, http, mailto, missing page, duplicate link all ignored
    CHECK(b.stats.numEdges == 6 && b.graph.numEdges() == 6 && b.stats.maxInDegree == 2);
    CHECK(b.docs[trees].outDegree == 2 && b.docs[trees].inDegree == 2);
    CHECK(b.docs[graphs].outDegree == 1 && b.docs[graphs].inDegree == 2);
    CHECK(b.docs[sorting].outDegree == 1 && b.docs[sorting].inDegree == 2);
    CHECK(b.docs[deep].outDegree == 2 && b.docs[deep].inDegree == 0);
    CHECK(b.docs[empty].outDegree == 0 && b.docs[empty].inDegree == 0);
    CHECK(b.graph.getNeighbors(sorting).size() == 1 && b.graph.getNeighbors(sorting)[0] == trees);

    // vocabulary
    CHECK(b.stats.vocabSize == b.trie.size() && b.trie.find("binary") != INVALID_TERM_ID);
    CHECK(b.trie.find("mail") != INVALID_TERM_ID);                   // anchor words of a page are normal words of that page

    // anchor text: words of links INTO a page are added to that page, tagged TAG_ANCHOR
    // trees (14 own words) is linked from deep with "binary tree notes" and "again"
    const Posting* binaryInTrees = b.posting("binary", trees);
    CHECK(binaryInTrees && binaryInTrees->tf == 3 && binaryInTrees->tags == (TAG_TITLE | TAG_BODY | TAG_ANCHOR));
    CHECK(positionsAre(binaryInTrees, {0, 6, 15}));                  // anchor words start at wordCount + 1
    CHECK(positionsAre(b.posting("tree", trees), {1, 3, 7, 16}) && b.posting("tree", trees)->tags == (TAG_TITLE | TAG_HEADING | TAG_BODY | TAG_ANCHOR));
    CHECK(positionsAre(b.posting("notes", trees), {2, 17}));
    const Posting* againInTrees = b.posting("again", trees);         // appears ONLY as anchor text in trees
    CHECK(againInTrees && againInTrees->tags == TAG_ANCHOR && positionsAre(againInTrees, {19}));   // one skipped position between phrases
    CHECK(b.posting("again", deep) && b.posting("again", deep)->tags == TAG_BODY);
    // graphs is linked from deep ("graph page") and trees ("graphs"), deep has the smaller DocId
    CHECK(positionsAre(b.posting("graph", graphs), {0, 3, 13, 15}));
    CHECK(positionsAre(b.posting("page", graphs), {16}) && b.posting("page", graphs)->tags == TAG_ANCHOR);
    CHECK(positionsAre(b.posting("graphs", graphs), {18}) && b.posting("graphs", graphs)->tags == TAG_ANCHOR);
    CHECK(positionsAre(b.posting("graphs", trees), {11}) && b.posting("graphs", trees)->tags == TAG_BODY);
    CHECK(b.posting("shout", upper) && b.posting("shout", upper)->tags == TAG_BODY);
    CHECK(b.posting("ext", sorting) == nullptr);                     // anchors of ignored links go nowhere
    CHECK(b.posting("gone", trees) == nullptr && b.posting("mail", trees) == nullptr);
    CHECK(b.posting("self", deep) && b.posting("self", deep)->tf == 1);   // only the page's own text, no boost to itself
    CHECK(b.posting("binary", sorting) && b.posting("binary", sorting)->tags == TAG_BODY);   // sorting has no inbound anchor words

    // invariants over EVERY term and document
    vector<int> ownPositions(b.docs.size(), 0);
    bool sortedDocs = true, sortedPositions = true, tfOk = true, anchorOk = true, boundaryOk = true;
    for (TermId t = 0; t < b.trie.size(); t++) {
        const vector<Posting>& list = b.index.getPostings(t);
        for (size_t i = 0; i < list.size(); i++) {
            const Posting& p = list[i];
            if (i > 0 && list[i - 1].doc >= p.doc) sortedDocs = false;
            if ((int)p.positions.size() != p.tf) tfOk = false;
            int wc = b.docs[p.doc].wordCount;
            bool sawAnchor = false;
            for (size_t k = 0; k < p.positions.size(); k++) {
                if (k > 0 && p.positions[k - 1] >= p.positions[k]) sortedPositions = false;
                if (p.positions[k] == wc) boundaryOk = false;        // position wordCount is never used
                if (p.positions[k] < wc) ownPositions[p.doc]++; else sawAnchor = true;
            }
            if (sawAnchor && !(p.tags & TAG_ANCHOR)) anchorOk = false;
        }
    }
    CHECK(sortedDocs && sortedPositions && tfOk && anchorOk && boundaryOk);
    bool coverage = true;                                            // every own word got exactly one position
    for (size_t d = 0; d < b.docs.size(); d++) if (ownPositions[d] != b.docs[d].wordCount) coverage = false;
    CHECK(coverage);

    // building again into the same objects and into fresh ones gives the same index
    Built again;
    CHECK(buildFromFolder(root, again.trie, again.index, again.docs, again.graph, again.pathToDoc, again.stats));
    CHECK(buildFromFolder(root, b.trie, b.index, b.docs, b.graph, b.pathToDoc, b.stats));   // clears first
    bool same = b.trie.size() == again.trie.size() && b.docs.size() == again.docs.size() && b.stats.numEdges == 6;
    for (TermId t = 0; same && t < b.trie.size(); t++) {
        if (b.trie.getWord(t) != again.trie.getWord(t)) same = false;
        if (b.index.documentFrequency(t) != again.index.documentFrequency(t)) same = false;
    }
    CHECK(same && b.pathToDoc.size() == 6 && b.stats.totalWords == 55);

    // ---------- failure cases ----------
    Built f;
    CHECK(!buildFromFolder("idx_does_not_exist", f.trie, f.index, f.docs, f.graph, f.pathToDoc, f.stats));
    fs::create_directories("idx_empty_folder");
    CHECK(!buildFromFolder("idx_empty_folder", f.trie, f.index, f.docs, f.graph, f.pathToDoc, f.stats));
    writeFile("idx_txt_only/a.txt", "binary tree");
    CHECK(!buildFromFolder("idx_txt_only", f.trie, f.index, f.docs, f.graph, f.pathToDoc, f.stats));
    CHECK(f.docs.empty() && f.trie.size() == 0);

    // a file over the size limit is registered as an empty document, not skipped
    writeFile("idx_big/ok.html", "<title>Fine</title><p>readable text</p>");
    writeFile("idx_big/big.html", string(MAX_HTML_BYTES + 1, 'a'));
    Built g;
    CHECK(buildFromFolder("idx_big", g.trie, g.index, g.docs, g.graph, g.pathToDoc, g.stats));
    CHECK(g.stats.numDocs == 2 && g.stats.unreadableFiles == 1);
    DocId big = g.idOf("idx_big/big.html"), ok = g.idOf("idx_big/ok.html");
    CHECK(big == 0 && ok == 1 && g.docs[big].wordCount == 0 && g.docs[big].title == "big");
    CHECK(g.docs[ok].wordCount == 3 && g.trie.find("readable") != INVALID_TERM_ID);

    fs::remove_all(root); fs::remove_all("idx_empty_folder"); fs::remove_all("idx_txt_only"); fs::remove_all("idx_big");
    cout << (failures == 0 ? "All indexer tests passed.\n" : "Some indexer checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}