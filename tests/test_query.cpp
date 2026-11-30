#include <cassert>
#include <iostream>
#include <string>
#include <vector>
#include "core/QueryProcessor.h"
#include "core/Tokenizer.h"
#include "ds/InvertedIndex.h"
#include "ds/Trie.h"

int main() {
    Trie trie;
    InvertedIndex index;

    // Build a 4-document mock corpus (DocIds 0, 1, 2, 3)
    // Doc 0: "binary search tree in c"
    // Doc 1: "binary tree traversal"
    // Doc 2: "graph search algorithms"
    // Doc 3: "search binary tree" (reversed order, NOT the phrase "binary search tree")
    TermId tBinary = trie.getOrCreate("binary");
    TermId tSearch = trie.getOrCreate("search");
    TermId tTree   = trie.getOrCreate("tree");
    TermId tC      = trie.getOrCreate("c");
    TermId tGraph  = trie.getOrCreate("graph");

    // Doc 0 positions: binary(0), search(1), tree(2), c(3)
    index.addOccurrence(tBinary, 0, 0, TAG_TITLE);
    index.addOccurrence(tSearch, 0, 1, TAG_TITLE);
    index.addOccurrence(tTree,   0, 2, TAG_TITLE);
    index.addOccurrence(tC,      0, 3, TAG_BODY);

    // Doc 1 positions: binary(0), tree(1)
    index.addOccurrence(tBinary, 1, 0, TAG_BODY);
    index.addOccurrence(tTree,   1, 1, TAG_BODY);

    // Doc 2 positions: graph(0), search(1)
    index.addOccurrence(tGraph,  2, 0, TAG_HEADING);
    index.addOccurrence(tSearch, 2, 1, TAG_BODY);

    // Doc 3 positions: search(0), binary(1), tree(2)
    index.addOccurrence(tSearch, 3, 0, TAG_BODY);
    index.addOccurrence(tBinary, 3, 1, TAG_BODY);
    index.addOccurrence(tTree,   3, 2, TAG_BODY);

    QueryProcessor qp(trie, index, 4);

    // 1. Stop-word filtering + implicit AND ("how to search a tree" -> search AND tree)
    {
        QueryResult r = qp.evaluate("how to search a tree");
        assert(r.postfixTrace == "search tree AND");
        assert((r.candidates == std::vector<DocId>{0, 3}));
        assert((r.positiveWords == std::vector<std::string>{"search", "tree"}));
    }

    // 2. Exact phrase matching ("binary search tree" -> only Doc 0, NOT Doc 3)
    {
        QueryResult r = qp.evaluate("\"binary search tree\"");
        assert(r.postfixTrace == "\"binary search tree\"");
        assert((r.candidates == std::vector<DocId>{0}));
        assert((r.positiveWords == std::vector<std::string>{"binary", "search", "tree"}));
    }

    // 3. Operator precedence & parentheses: (graph OR c) AND search -> Doc 0 and Doc 2
    {
        QueryResult r = qp.evaluate("(graph OR c) AND search");
        assert(r.postfixTrace == "graph c OR search AND");
        assert((r.candidates == std::vector<DocId>{0, 2}));
    }

    // 4. NOT negation & positiveWords exclusion: tree AND NOT search -> Doc 1 only
    {
        QueryResult r = qp.evaluate("tree AND NOT search");
        assert(r.postfixTrace == "tree search NOT AND");
        assert((r.candidates == std::vector<DocId>{1}));
        assert((r.positiveWords == std::vector<std::string>{"tree"}));
    }

    // 5. Unknown term returns empty result cleanly
    {
        QueryResult r = qp.evaluate("nonexistent");
        assert(r.candidates.empty());
    }

    std::cout << "[PASS] QueryProcessor passed all tests!\n";
    return 0;
}