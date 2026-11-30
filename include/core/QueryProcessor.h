#ifndef QUERY_PROCESSOR_H
#define QUERY_PROCESSOR_H

#include <string>
#include <vector>
#include "core/Types.h"
#include "ds/InvertedIndex.h"
#include "ds/Stack.h"
#include "ds/Trie.h"

struct QueryResult {
    std::vector<DocId> candidates;          // Sorted matching document IDs
    std::vector<std::string> positiveWords; // Non-negated normalized keywords for Ranker
    std::string postfixTrace;               // Human-readable postfix expression for CLI
};

class QueryProcessor {
private:
    const Trie& trie_;
    const InvertedIndex& index_;
    int totalDocs_;

    static bool isStopWord(const std::string& word);
    static int precedence(QueryTokenType type);
    static bool isOperand(QueryTokenType type);

    // Evaluates a quoted phrase ("word1 word2 ...") using positional postings
    std::vector<DocId> evalPhrase(const std::string& rawPhrase) const;

    // Complement of sorted doc list against [0 .. totalDocs_ - 1]
    std::vector<DocId> negateDocs(const std::vector<DocId>& docs) const;

    // Formats postfix token stream into a readable string for CLI display
    static std::string formatPostfix(const std::vector<QueryToken>& postfixTokens);

public:
    QueryProcessor(const Trie& trie, const InvertedIndex& index, int totalDocs);

    // Scans quotes, parentheses, AND/OR/NOT, filters stop-words outside quotes,
    // and inserts implicit AND operators between adjacent operands
    std::vector<QueryToken> tokenize(const std::string& rawQuery) const;

    // Converts infix tokens to postfix order using your custom Stack<QueryToken>
    std::vector<QueryToken> toPostfix(const std::vector<QueryToken>& infixTokens) const;

    // Runs full pipeline: tokenize -> toPostfix -> Boolean & phrase evaluation
    QueryResult evaluate(const std::string& rawQuery) const;
};

#endif 